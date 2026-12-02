"""Build the sixteen Beatbox factory projects and verify them with the native host DSP.

Requires the normal generated headers in build/gen and a C compiler with pthreads.
No hardware or MIDI libraries are used. The three original performances are native
project fixtures. Their published hashes are checked before and after each run.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import math
import os
from pathlib import Path
import re
import subprocess
import tempfile

from performance_set_scores import SCORES

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "assets" / "beatbox-sets"
FROZEN = {
    1: ("Bass and Arp", "C minor", "Bass and arp", "Hold C and G on the LinnStrument for Ace's two-octave eighth-note arp.",
        "9c0f9219b34fc92cbe46b068870bf5bb2fc4e8a2725f184ec840cd4adf46fcb8"),
    2: ("Dock Pocket", "D Dorian", "Swung organ pocket", "Answer the two-bar bass line on RIBBON LEAD between organ stabs.",
        "704f83e8fdc97f5a68d0f56d7fe61adc2598766c168522d135b8a225f74048a7"),
    4: ("Tide Room", "E minor", "Ambient", "Let a single high COPPER BELL note ring against the string-like pad.",
        "dd53795d4d2cb46cd3bdb04cd1319f504ec4558d2a4df43713c2be4ccd09c981"),
}
TONES = {"C":0, "D":2, "E":4, "F":5, "G":7, "A":9, "B":11}
SCALES = {
    "major": (1, (0,2,4,5,7,9,11)), "minor": (2, (0,2,3,5,7,8,10)),
    "Dorian": (3, (0,2,3,5,7,9,10)), "Mixolydian": (4, (0,2,4,5,7,9,10)),
}
LANES = ("kick","snare","clap","hat","open","tom","rim","cowbell")
DYNAMICS = {"!":"LV_HARD","":"LV_NORM","s":"LV_SOFT","g":"LV_GHOST"}


def digest(data):
    return hashlib.sha256(data).hexdigest()


def pitch(name):
    match = re.fullmatch(r"([A-G])([#b]?)(-?\d+)", name)
    if not match:
        raise ValueError(f"Invalid note {name}")
    letter, accidental, octave = match.groups()
    return (int(octave) + 1) * 12 + TONES[letter] + {"":0,"#":1,"b":-1}[accidental]


def file_name(slot, title):
    return f"{slot:02}-" + re.sub(r"[^a-z0-9]+", "-", title.lower()).strip("-") + ".bin"


def row(part, text, length, root, degrees):
    occupied = set()
    for cell in text.split():
        start, duration, velocity, names = cell.split(":")
        start, duration, velocity = map(int, (start, duration, velocity))
        notes = [pitch(name) for name in names.split(",")]
        steps = set(range(start, start+duration))
        if not (1 <= start <= start+duration-1 <= length and 0 < velocity < 128 and 1 <= len(notes) <= 4):
            raise ValueError(f"Invalid cell {cell}")
        if occupied & steps or any((n-root)%12 not in degrees or not 0 <= n <= 127 for n in notes):
            raise ValueError(f"Out-of-scale or overlapping cell {cell}")
        occupied |= steps
        yield f"note_cell({part},{start},{duration},{velocity},{len(notes)},(uint8_t[]){{{','.join(map(str,notes))}}});"


def native_score(scene):
    key, scale = scene["key"].split()
    root = pitch(key + "4") % 12
    scale_id, degrees = SCALES[scale]
    length = scene["length"]
    lines = [f"case {scene['slot']}:",
             f"song.g[G_BPM]={scene['bpm']}; song.g[G_SWING]={scene['swing']};",
             f"beatbox_set_root({root}); beatbox_set_scale({scale_id});",
             f"for (unsigned i=0; i<NTRK; i++) trk[i].p[P_SLEN]={length};"]
    for part, role in enumerate(("bass","chords","lead")):
        lines += [f"patch_by_name({part},{json.dumps(scene['sounds'][part])});",
                  f"trk[{part}].p[P_LEVEL]={scene['levels'][part]};"]
        if part == 0:
            for effect in ("P_DIST","P_CHOR","P_DLY","P_REV"):
                lines.append(f"trk[0].p[{effect}]=0;")
        for param,value in scene.get("edits",{}).get(role,{}).items():
            lines.append(f"trk[{part}].p[{param}]={value};")
        if part < 2:
            lines.append(f"trk[{part}].p[P_SGATE]={scene['gates'][part]};")
            lines.extend(row(part, scene[role], length, root, degrees))
    if "lead_arp" in scene:
        lines.append("beatbox_set_mode(&trk[2],BB_ARP);")
        for key,value in zip(("P_AMODE","P_ARATE","P_AOCT","P_AGATE"),scene["lead_arp"],strict=True):
            lines.append(f"trk[2].p[{key}]={value};")
    lines.append(f"song.g[G_DRLVL]={scene['levels'][3]};")
    for param,value in scene.get("global_fx",{}).items():
        lines.append(f"song.g[{param}]={value};")
    for index,value in enumerate(scene["kit"],1):
        lines.append(f"TDRUM->p[P_E{index}]={value};")
    for lane,hits in scene["drums"].items():
        used=set()
        for token in hits.split():
            digits, dynamic=re.fullmatch(r"(\d+)([!sg]?)",token).groups()
            step=int(digits)
            if not 1<=step<=length or step in used:
                raise ValueError(f"Invalid {lane} hit {token} in {scene['name']}")
            used.add(step)
            lines.append(f"dstep_set(&TDRUM->dstep[{step-1}],{LANES.index(lane)},{DYNAMICS[dynamic]},0);")
    return "\n".join([*lines,"break;"])


def write_bytes(path, data):
    if not path.exists() or path.read_bytes() != data:
        path.write_bytes(data)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out",type=Path,default=ROOT/"build"/"performance-sets")
    parser.add_argument("--cc",default=os.environ.get("CC","gcc"))
    parser.add_argument("--check",action="store_true",help="verify the checked-in bank byte for byte")
    parser.add_argument("--report", type=Path, default=ROOT/"build"/"performance-sets-verification.json")
    args=parser.parse_args()
    by_slot={s["slot"]:s for s in SCORES}
    if (set(by_slot) & set(FROZEN) or len(by_slot)!=len(SCORES)
            or set(by_slot) | set(FROZEN) != set(range(1,17))):
        raise ValueError("Each of 16 slots must have exactly one source")
    out=args.out.resolve()
    env=os.environ.copy()
    if Path(args.cc).is_absolute():
        env["PATH"]=str(Path(args.cc).parent)+os.pathsep+env["PATH"]
    rows=[]
    report=[]
    with tempfile.TemporaryDirectory() as tmp:
        work=Path(tmp)
        header=work/"performance_scores.h"
        source="\n".join(native_score(s) for s in SCORES)
        header.write_text("static void set_score(unsigned slot) { switch(slot) {\n"+source+
                          "\ndefault: abort(); } }\n",encoding="ascii")
        exe=work/("bank-host.exe" if os.name=="nt" else "bank-host")
        includes=[work,ROOT/"tests",ROOT/"build"/"gen",ROOT/"firmware"/"src",ROOT/"firmware"/"hal"]
        subprocess.run([args.cc,"-O2","-w","-DBEATBOX=1","-DCLIPPER_SYNTH=0",
                        *[f"-I{p}" for p in includes],str(ROOT/"tools"/"performance_set_host.c"),
                        "-o",str(exe),"-lm","-lpthread"],check=True,env=env)

        for slot in range(1,17):
            if slot in FROZEN:
                name,key,style,play,expected=FROZEN[slot]
                path=work/file_name(slot,name)
                data=(ASSETS/path.name).read_bytes()
                if digest(data)!=expected:
                    raise ValueError(f"Original 0.3 project changed: {name}")
                path.write_bytes(data)
            else:
                s=by_slot[slot]
                name,key,style,play=s["name"],s["key"],s["style"],s["play"]
                path=work/file_name(slot,name)
                subprocess.run([str(exe),"write",str(path),str(slot)],check=True,env=env)
                data=path.read_bytes()
            if len(data)!=3840 or len(name)>21 or not name.isascii():
                raise ValueError(f"Invalid project record {name}")
            rows.append(dict(name=name,file=path.name,sha256=digest(data),slot=slot,key=key,style=style,play=play))

        def render(item):
            slot,solo=item
            entry=rows[slot-1]
            bars=max(2,math.ceil(by_slot.get(slot,{}).get("length",32)/16))
            result=subprocess.run([str(exe),"render",str(work/entry["file"]),str(solo),str(bars)],
                                  capture_output=True,text=True,env=env)
            if result.returncode:
                raise RuntimeError(f"{entry['name']} part {solo}: {result.stdout}{result.stderr}")
            return json.loads(result.stdout)

        jobs=[(slot,part) for slot in range(1,17) for part in (-1,0,1,2,3)]
        with ThreadPoolExecutor(max_workers=min(8,os.cpu_count() or 1)) as pool:
            results=dict(zip(jobs,pool.map(render,jobs),strict=True))
        for entry in rows:
            slot=entry["slot"]
            runs=[results[slot,k] for k in (-1,0,1,2,3)]
            full=runs[0]
            if slot not in FROZEN and (full["drum_triggers"]<1 or full["observed_parts"]!=3):
                raise ValueError(f"Incomplete backing in set {slot}")
            entry.update(bpm=full["bpm"],sounds=full["sounds"],lead_mode="ARP" if full["lead_mode"]==2 else "NOTES")
            levels={label: {"rms_dbfs": data["rms_dbfs"],"peak_dbfs": data["peak_dbfs"]}
                    for label,data in zip(("backing","bass","chords","lead","drums"),runs,strict=True)}
            report.append(dict(slot=slot,name=entry["name"],levels=levels,
                               faders=full["levels"],steps=full["length"],native_round_trip=True))
            print(f"{slot:02} {entry['name']:<18} {entry['bpm']:3} BPM "
                  f"bass {runs[1]['rms_dbfs']:6.1f}, chords {runs[2]['rms_dbfs']:6.1f}, "
                  f"lead {runs[3]['rms_dbfs']:6.1f}, drums {runs[4]['rms_dbfs']:6.1f} dBFS")

        manifest=(json.dumps({"sets":rows},indent=2)+"\n").encode()
        if args.check:
            if (ASSETS/"index.json").read_bytes()!=manifest:
                raise ValueError("Checked-in performance index differs")
            for entry in rows:
                if (ASSETS/entry["file"]).read_bytes()!=(work/entry["file"]).read_bytes():
                    raise ValueError(f"Checked-in factory set differs: {entry['name']}")
        else:
            out.mkdir(parents=True,exist_ok=True)
            for entry in rows:
                write_bytes(out/entry["file"],(work/entry["file"]).read_bytes())
            write_bytes(out/"index.json",manifest)
        args.report.parent.mkdir(parents=True,exist_ok=True)
        write_bytes(args.report,(json.dumps(report,indent=2)+"\n").encode())


if __name__=="__main__":
    main()
