#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Build the browser DSP and pack the checked-in 16 native factory projects."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

here = Path(__file__).resolve().parent
root = here.parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--zig", default=os.environ.get("ZIG") or shutil.which("zig") or "zig")
args = parser.parse_args()
gen = root / "build/browser-gen"
gen.mkdir(parents=True, exist_ok=True)
for script, filename, options in (
    ("gen_tables", "felucca_tables", []),
    ("gen_samples", "felucca_samples", ["--compact"]),
    ("gen_drumkits", "felucca_drumkits", []),
    ("gen_fm6_patches", "felucca_fm6", []),
):
    subprocess.run([sys.executable, str(root/"tools"/(script+".py")), str(gen/(filename+".h")), *options],
                   cwd=root, check=True, env={**os.environ,"BEATBOX":"1"})
subprocess.run([args.zig,"cc","-target","wasm32-freestanding","-std=gnu11","-O2","-fno-builtin","-fwrapv",
                "-Wno-unused-value","-Wno-unknown-attributes","-DBEATBOX=1","-DCLIPPER_SYNTH=0","-nostdlib",
                "-Wl,--no-entry","-Wl,--export-memory","-Wl,-s","-Ifirmware/src","-I"+str(gen),
                str(here/"engine.c"),"-o",str(here/"mashine.wasm")],cwd=root,check=True)
source = root / "assets/beatbox-sets"
bank = json.loads((source/"index.json").read_text(encoding="utf-8"))["sets"]
if len(bank) != 16:
    raise ValueError("Expected 16 factory sets")
data = bytearray()
for index, entry in enumerate(bank,1):
    blob = (source/entry["file"]).read_bytes()
    if len(blob)!=3840 or entry["slot"]!=index or hashlib.sha256(blob).hexdigest()!=entry["sha256"]:
        raise ValueError(entry["name"])
    data.extend(blob)
(here/"factory.bin").write_bytes(data)
metadata = [{k:v for k,v in row.items() if k not in {"sha256","file"}} for row in bank]
(here/"factory.json").write_text(json.dumps(metadata,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
