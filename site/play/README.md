# Mashine 4 MPE browser instrument

The browser renders the same 44.1 kHz synthesis blocks, musical clock, MPE interpreter, percussion, effects and 16 serialized factory performances as the firmware. The adapter processes both synth engines on one audio thread. At other hardware sample rates the worklet interpolates its native output to the device rate. Touch and typing use MIDI member channels. An explicitly selected Web MIDI input can play the same lead. The browser uses the internal clock and keeps edits in memory for the session.

## Build and play

From the repository root with Python 3 and Zig 0.13.0 on PATH, run:

```sh
python site/play/build.py
node site/play/test.mjs
python -m http.server 8080 --bind 127.0.0.1 --directory site
```

Open [the instrument](http://localhost:8080/play/) and tap **Play groove** or a note. The build accepts `--zig /path/to/zig`. It regenerates the native DSP tables, builds a freestanding module, checks the SHA-256 of each source project, concatenates the project files, and copies their public descriptions. The browser checks each selected project's native header and checksum before use.

Serve `index.html`, `instrument.css`, `instrument.js`, `processor.js`, `mashine.wasm`, `factory.bin`, `factory.json` and `credits.html` together over HTTPS or localhost. Audio needs WebAssembly and Web Audio AudioWorklet. MIDI needs browser Web MIDI support and input permission. The browser opens no hardware output and requests no SysEx permission.

## Controls

The optional real-browser regression runs with `node site/play/test-browser.mjs` against the local server. Install the Playwright package and a full Chromium/Chrome browser, or set `PLAYWRIGHT_MODULE` and `CHROME_BIN` to existing installations. `PLAY_URL` changes the test address. The test exercises the audio worklet, keyboard, simulated touch/pen pressure, two-note virtual MIDI input, pedal release and controller removal without opening physical MIDI ports.

The three lane buttons gate drums, bass and chords. Play/Stop controls the groove. The lead works with a stopped transport, including its free-running arpeggiator. Hold a pad and drag horizontally to bend, upwards to brighten; a pressure-capable pen or touch surface can swell individual notes. The lower **A–J** and upper **Q–U** rows follow the factory set’s root and scale. The octave buttons transpose those pads. Use the two sound banks to choose from 32 lead presets. Edit sound exposes each engine’s four panel macros. The all-notes-off button releases the input and clears sustain. Losing page focus stops playback and releases notes.

Lower-zone MPE uses MIDI channel 1 for global expression and channels 2–16 for member notes with a ±48-semitone range. Conventional channel-1 notes are allocated to the expressive lead. An external controller and the on-screen pads share the available 15 member channels. The standard MIDI input and the browser keyboard can be selected independently.

The firmware history, asset notices and source licences are in [LICENSING.md](../../LICENSING.md). The browser adapter and app are GPL-3.0-only.
