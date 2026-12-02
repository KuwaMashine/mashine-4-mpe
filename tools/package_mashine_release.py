#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Assemble a player ZIP and its corresponding buildable source from named inputs."""
import argparse
import hashlib
from pathlib import Path
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

from build import SDK_SHA256


ROOT = Path(__file__).resolve().parents[1]
BASE = "mashine-4-mpe-0.4.3"
FIRMWARE = BASE + ".fwsc"
SOURCE_ZIP = BASE + "-source.zip"
MANUAL = "Mashine 4 MPE - Player's manual.pdf"
SOURCE_TOOLS = (
    "build.py", "fm1pkg_make.py", "lz4blk.py", "sampleio.py", "get_toolchain.sh",
    "gen_beatbox_factory.py", "gen_font.py", "gen_icons.py", "gen_tables.py",
    "gen_samples.py", "gen_drumkits.py", "gen_fm6_patches.py", "gen_wavetables.py",
    "gen_logo.py", "draw_icons.py", "drumkit_levels.json", "build_performance_sets.py",
    "performance_set_host.c", "performance_set_scores.py", "package_mashine_release.py",
    "gen_uac_fir.py", "gen_fmx.py", "gen_vector.py", "gen_terrain.py",
)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def write_archive(path, prefix, files):
    with ZipFile(path, "w", compression=ZIP_DEFLATED) as archive:
        for name, data in sorted(files.items()):
            entry = ZipInfo(prefix + "/" + name)
            entry.create_system = 3
            entry.compress_type = ZIP_DEFLATED
            entry.external_attr = (0o100755 if name.endswith(".sh") else 0o100644) << 16
            archive.writestr(entry, data)
    with ZipFile(path) as archive:
        if archive.testzip() is not None:
            raise ValueError("Archive failed CRC verification")


def source_files(sdk):
    paths = {ROOT / name for name in (
        "LICENSE", "LICENSING.md", "BEATBOX.md", "assets/icons.png", "assets/icons.json",
        "assets/fonts/ter-u16n.bdf", "assets/fonts/Terminus-LICENSE.txt",
        "docs/build-mashine-4-mpe.md", "docs/mashine-4-mpe-release.md",
        "docs/install-mashine-4-mpe.md", "web/mashine-set-export.html",
        "web/test_mashine_set_export.mjs", "web/FUKIAI-LICENSE.txt",
    )}
    for folder, extensions in [
        ("firmware", {".c", ".h", ".ld", ".S"}), ("tests", {".c", ".h", ".py", ".txt", ".sh"}),
        ("LICENSES", {".md", ".txt"}), ("assets/beatbox-sets", {".bin", ".json"}),
        ("docs/beatbox-panel", {".png"}),
    ]:
        paths.update(p for p in (ROOT / folder).rglob("*") if p.is_file() and p.suffix in extensions)
    paths.update(ROOT / "tools" / tool for tool in SOURCE_TOOLS)
    files = {path.relative_to(ROOT).as_posix(): path.read_bytes() for path in paths}
    files["README.md"] = files["docs/build-mashine-4-mpe.md"]
    files["BUILDING.md"] = files["docs/build-mashine-4-mpe.md"]
    files["vendor/ac79/LICENSE"] = files["LICENSES/JieLi-AC79.txt"]
    for name, expected in SDK_SHA256.items():
        location = "cpu/wl82/tools/" + name
        data = (sdk / location).read_bytes()
        if digest(data) != expected:
            raise ValueError("Unexpected SDK input: " + name)
        files["vendor/ac79/" + location] = data
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", required=True, type=Path)
    parser.add_argument("--manual", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    sources = source_files(args.sdk)
    with tempfile.TemporaryDirectory(dir=args.output) as scratch:
        temp = Path(scratch)
        src = temp / SOURCE_ZIP
        write_archive(src, BASE + "-source", sources)
        player = {
            FIRMWARE: (ROOT / "build" / FIRMWARE).read_bytes(),
            MANUAL: args.manual.read_bytes(), SOURCE_ZIP: src.read_bytes(),
            "Release notes.md": sources["docs/mashine-4-mpe-release.md"],
            "Install and restore.md": sources["docs/install-mashine-4-mpe.md"],
            "Export a set.html": sources["web/mashine-set-export.html"],
            "Licences/GPL-3.0.txt": sources["LICENSE"],
            "Licences/Credits.txt": (
                "Mashine 4 MPE 0.4.3 firmware and update loader\n"
                "Kuwa Mashine, 2 December 2026. GNU GPL version 3 only.\n"
                "Based on Clipper by 3dSam and SLOOP/Felucca by Leo Kuroshita, Hügelton Instruments.\n"
                "Stallion parameter icons and DJ filter contribution: Copyright (C) 2026 Eberon Limited (John Gorman).\n"
                "Terminus font by Dimitar Toshkov Zhekov, SIL Open Font License 1.1.\n"
                "JieLi AC79 SDK package inputs, Apache License 2.0.\n"
                f"Full component credits and editable build sources are in {SOURCE_ZIP} / LICENSING.md.\n"
            ).encode("utf-8"),
            "Licences/Terminus-LICENSE.txt": sources["assets/fonts/Terminus-LICENSE.txt"],
        }
        for name, data in sorted(sources.items()):
            if name.startswith("LICENSES/"):
                player["Licences/" + Path(name).name] = data
        player["SHA256SUMS.txt"] = "".join(
            f"{digest(data)}  {name}\n" for name, data in sorted(player.items())
        ).encode("utf-8")
        ready = temp / (BASE + ".zip")
        write_archive(ready, "Mashine 4 MPE 0.4.3", player)
        for archive in (src, ready):
            target = args.output / archive.name
            archive.replace(target)
            print(f"{digest(target.read_bytes())}  {target.name}")


if __name__ == "__main__":
    main()
