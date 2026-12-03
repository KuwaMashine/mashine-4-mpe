# Build Mashine 4 MPE 0.5.5-lab

Mashine 4 MPE is Kuwa Mashine’s four-track MPE groovebox for the M-VAVE FM-1. The source archive includes the instrument, update loader, display assets, factory projects, validation tools and the three pinned JieLi SDK inputs used in the firmware package. The installable package targets the FM-1.

## Build the firmware

Extract the source archive into a new directory. Open a terminal in the directory containing `tools` and `firmware`. Install Python 3.12 and Pillow. For example, run `python -m pip install Pillow` in a virtual environment.

On Windows, use the JieLi pi32v2 toolchain. Set `JIELI_WINDOWS_BIN` to the directory that contains `clang.exe`, `pi32v2-ld.exe`, `llvm-objdump.exe` and `llvm-objcopy.exe`. In PowerShell, with your toolchain path substituted, run:

```powershell
$env:JIELI_WINDOWS_BIN = 'C:\JL\pi32\bin'
python tools/build.py --sdk vendor/ac79
```

On Linux x86-64, install the JieLi toolchain with the included helper, then run:

```sh
sh tools/get_toolchain.sh
export JIELI_TOOLCHAIN="$HOME/.jieli/toolchain"
python3 tools/build.py --sdk vendor/ac79
```

When building from a repository checkout, `--sdk` can point to a full AC79 SDK checkout instead. The build checks the SDK file hashes and reports app size, RAM use and package identity. Find the finished `mashine-4-mpe-lab-0.5.5.fwsc` in `build/`. The release archive’s SHA256SUMS.txt identifies the distributed binary.

## Run the tests

After building, run the firmware host tests with GCC and POSIX threads. On Windows, pass the absolute path to the MSYS2 GCC executable with `--cc`.

```sh
python3 tests/beatbox_suite.py --cc gcc
```

The tests exercise the four parts, per-note expression, arp, SETS controls, flash storage and interrupted saves. The 16 factory project fixtures and their SHA-256 values are in `assets/beatbox-sets/`. Run `python3 tools/build_performance_sets.py --cc gcc --check` to compare regenerated factory material. Credits and redistribution terms are in `LICENSING.md`, `LICENSE` and `LICENSES/`.
