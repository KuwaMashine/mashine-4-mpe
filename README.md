# Mashine 4 MPE · Public playtest 0.5.5-lab

[Play and edit](https://kuwamashine.com/mashine-4-mpe/lab/) · [Illustrated guide](https://kuwamashine.com/mashine-4-mpe/guide/) · [Download and source](https://github.com/KuwaMashine/mashine-4-mpe/releases/tag/v0.5.5-lab) · [Back up and install](https://kuwamashine.com/mashine-4-mpe/install-lab/) · [Manual](BEATBOX.md)

Save your music and back up the complete FM-1 before installing. MacroLab sets need lab firmware. Push 3 testing is pending. Please report live MPE feel, bugs, ideas and working sets via Issues.

## Design decision

Keep the clock, MPE routing, scanner, renderer and storage from the working code. The purpose-built layer owns player modes, sound banks, panel gestures and prompts. The offline editor compiles the same C layer and LCD into WebAssembly. This keeps mode changes, latch release and save confirmation testable across the device and browser. The browser’s drawing, timing and audio output have different costs from hardware.

- [SLOOP](https://github.com/isod89/sloop-fm1/blob/main/GUIDE.md) informed the distinction between taps for pages and holds for momentary shortcuts. The big SELECT rotates. Confirmation requires a prompted second turn. Octave buttons and menu-specific gestures still exist on deeper pages.
- [Clipper](https://github.com/isod89/clipper-fm1) supplies the split voice renderer. It can use both cores, with a single-core fallback. The eight melodic voices remain shared. Decorative updates run at most every 80 ms and yield under high load. Transport, mode, scale and knob labels have priority.
- [FM-1 emulator](https://github.com/joakimeriksson/fm1-emu) provides a panel reference and a way to boot a packaged build. The [M-VAVE SDK](https://github.com/m-vave/fm1_open) provides hardware context. [REA](https://github.com/thavelin/Reverse-engineer-anything/blob/main/.agents/skills/reverse-engineer-anything/SKILL.md) recommends using available source for ordinary architecture work. The packaged build, hardware response and recordings were checked separately.
- MacroLab implements the folded FM voice, with 16 new presets. LBB2 identifies sets using that engine. LBB1 remains readable. The browser transfers only the working set and explicitly verifies firmware, stopped transport, checksum and readback. No automatic sync or firmware flashing.

## Build and test the offline editor

After generating the firmware tables, install Python Markdown and use Zig 0.14.1. Run `python tools/build_play_lab.py zig --test`. Open `build/Mashine 4 MPE Lab.html` in Chrome. To check it with Chrome and Playwright Core, run `node tests/play_lab_browser.cjs`. Set PLAYWRIGHT_CORE to your local module directory if necessary. The USB peer used here is the C editor protocol compiled into a second WebAssembly instance.

## Listening test still open

Software tests cover routing and gesture response. On 0.5-lab, two six-second four-track NoteFold takes on the FM-1 logged no new late renders or clipping. A solo take across USB stream startup logged one late render, 16 USB overruns and 9 missed packets. Large sample-to-sample jumps also occur with the drum part isolated in software. These findings cannot establish what caused popping at the analog output. Test sustained per-finger bends, Y movement and pressure with the same groove and with K1 off during the public test. No new measurement of end-to-end latency is available.


[Build firmware](docs/build-mashine-4-mpe.md) · [Licences](LICENSING.md) · [Previous 0.4.3 release](https://github.com/KuwaMashine/mashine-4-mpe/releases/tag/v0.4.3)
