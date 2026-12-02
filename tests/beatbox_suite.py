#!/usr/bin/env python3
"""Build and run the Beatbox audio, panel, player, expression and storage checks."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
import sys
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("--cc", default=os.environ.get("CC", "gcc"))
parser.add_argument("--reference-flash", type=Path, help="optional local FX4-family backup, read into simulated storage")
args = parser.parse_args()
out = root / "build" / "beatbox-tests"
out.mkdir(parents=True, exist_ok=True)
subprocess.run([sys.executable, str(root / "tools/gen_beatbox_factory.py"),
                str(root / "build/gen/beatbox_factory_sets.h")], check=True)
environment = os.environ.copy()
if Path(args.cc).is_absolute():
    environment["PATH"] = str(Path(args.cc).parent) + os.pathsep + environment["PATH"]
sources = sorted((root / "tests").glob("beatbox_*_test.c"))

def check(source):
    target = out / (source.stem + (".exe" if os.name == "nt" else ""))
    subprocess.run([args.cc, "-O2", "-w", "-DBEATBOX=1", "-DCLIPPER_SYNTH=0", "-Ibuild/gen",
                    "-Ifirmware/src", "-Ifirmware/hal", "-o", target.relative_to(root).as_posix(), source.relative_to(root).as_posix(), "-lm"],
                   cwd=root, env=environment, check=True)
    run_args = []
    if source.stem in ("beatbox_ui_test", "beatbox_factory_test"):
        run_args.append(out.relative_to(root).as_posix())
    elif source.stem in ("beatbox_storage_test", "beatbox_user_store_test") and args.reference_flash:
        run_args.append(str(args.reference_flash.resolve()))
    result = subprocess.run([str(target), *run_args], cwd=root, env=environment, capture_output=True, text=True)
    if result.returncode:
        raise RuntimeError(f"{source.name} failed ({result.returncode})\n{result.stdout}{result.stderr}")
    return source.name + "\n" + result.stdout

with ThreadPoolExecutor(max_workers=3) as executor:
    for report in executor.map(check, sources):
        print(report, flush=True)
