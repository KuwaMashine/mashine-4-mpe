# Mashine 4 MPE · Private 0.5.1-lab

[Read the 0.5.1 manual](BEATBOX.md). Start in F01 Undertow. Public links further down this page still refer to version 0.4.3. Do not use the public installer for this experiment.

## Design decision

Keep the clock, MPE routing, scanner, renderer and storage from the working code. The purpose-built layer owns player modes, sound banks, panel gestures and prompts. The offline editor compiles the same C layer and LCD into WebAssembly. This keeps mode changes, latch release and save confirmation testable across the device and browser. The browser’s drawing, timing and audio output have different costs from hardware.

- [SLOOP](https://github.com/isod89/sloop-fm1/blob/main/GUIDE.md) informed the distinction between taps for pages and holds for momentary shortcuts. The big SELECT rotates. Confirmation requires a prompted second turn. Octave buttons and menu-specific gestures still exist on deeper pages.
- [Clipper](https://github.com/isod89/clipper-fm1) supplies the split voice renderer. It can use both cores, with a single-core fallback. The eight melodic voices remain shared. Decorative updates run at most every 80 ms and yield under high load. Transport, mode, scale and knob labels have priority.
- [FM-1 emulator](https://github.com/joakimeriksson/fm1-emu) provides a panel reference and a way to boot a packaged build. The [M-VAVE SDK](https://github.com/m-vave/fm1_open) provides hardware context. [REA](https://github.com/thavelin/Reverse-engineer-anything/blob/main/.agents/skills/reverse-engineer-anything/SKILL.md) recommends using available source for ordinary architecture work. The packaged build, hardware response and recordings were checked separately.
- MacroLab implements the folded FM voice, with 16 new presets. LBB2 identifies sets using that engine. LBB1 remains readable. The browser transfers only the working set and explicitly verifies firmware, stopped transport, checksum and readback. No automatic sync or firmware flashing.

## Build and test the offline editor

After generating the firmware tables, install Python Markdown and use Zig 0.14.1. Run `python tools/build_play_lab.py zig --test`. Open `build/Mashine 4 MPE Lab.html` in Chrome. To check it with Chrome and Playwright Core, run `node tests/play_lab_browser.cjs`. Set PLAYWRIGHT_CORE to your local module directory if necessary. The USB peer used here is the C editor protocol compiled into a second WebAssembly instance.

## Listening test still open

Software tests cover routing and gesture response. On 0.5-lab, two six-second four-track NoteFold takes on the FM-1 logged no new late renders or clipping. A solo take across USB stream startup logged one late render, 16 USB overruns and 9 missed packets. Large sample-to-sample jumps also occur with the drum part isolated in software. These findings cannot establish what caused popping at the analog output. Test sustained per-finger bends, Y movement and pressure with the same groove and with K1 off before release. No new measurement of end-to-end latency is available.

## Public 0.4.3 reference

A four-track MPE groovebox for the M-VAVE FM-1 by Kuwa Mashine. Bring in Circuit 8 drums, bass and chords with the first three knobs. Play the fourth part from a LinnStrument or another lower-zone MPE controller, with oscillator cross-modulation under knob four.

[Play in your browser](https://kuwamashine.com/mashine-4-mpe/play/) · [Visit Kuwa Mashine](https://kuwamashine.com/mashine-4-mpe/) · [Download 0.4.3](https://github.com/KuwaMashine/mashine-4-mpe/releases/download/v0.4.3/mashine-4-mpe-0.4.3.zip) · [Install on an FM-1](https://kuwamashine.com/mashine-4-mpe/install/)

![Mashine 4 MPE startup screen](docs/beatbox-panel/mashine-4-mpe-startup.png)

## Your first jam

Load **F03 Sounding Line**. On the FM-1, press HOME, then tap the small SEL button twice. Turn ALGORITHM left for FACTORY, turn SELECT to Sounding Line, and tap SEL. Press PLAY/STOP and play track four. Hold two notes, bend one and add pressure to the other while the backing runs. For a lead arpeggio try **F01 Bass and Arp**.

The instrument has 16 factory sets, 16 writable user slots and 32 melodic presets. The manual covers scale and mode, the drum grid, note entry, playback methods and building a set from scratch. [Player’s manual](BEATBOX.md) · [PDF](https://github.com/KuwaMashine/mashine-4-mpe/releases/download/v0.4.3/mashine-4-mpe-0.4.3-manual.pdf)

## Test the release

0.4.3 is a public playtest. Tell us how the lead responds at a jam or gig, how the three backing parts sit in the mix, what went wrong or which control you reached for. For a working set, recall and play it on the FM-1, export its user slot and zip the single set file. Include the title, the credit you want and whether we can include it in a future bank. [Give feedback or submit a set](https://github.com/KuwaMashine/mashine-4-mpe/issues/new/choose) · [Export one set](https://kuwamashine.com/mashine-4-mpe/export-a-set.html)

## Source and credits

Build instructions, third-party notices and original author credits accompany the source. [Build the firmware](BUILDING.md) · [Installation and recovery](docs/install-mashine-4-mpe.md) · [Licensing and credits](LICENSING.md)
