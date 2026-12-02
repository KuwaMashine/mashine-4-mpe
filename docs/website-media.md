# Mashine 4 MPE website media

The landing page for version 0.4.3 uses the release’s own oscillator output, factory performances and native screen capture. The five files are in [site/m4-assets](../site/m4-assets/).

## Attractor cover

The `attractor-sweep.webp` print uses one C4 from Attractor’s SOFT GLASS preset. The host run used the single-voice `render_lane` fixture in [the engine test](../tests/beatbox_engines_test.c) with engine 0, preset 0 and engine parameter 7 set successively to 0–127. Each trace uses samples 360–689 of its own capture at 44.1 kHz. All traces share the same amplitude scale. The print plots 74 evenly spaced knob settings in perspective on a copper field. The website adds the preset, note and modulation labels in HTML.

## Factory previews

Each preview uses the corresponding [factory .bin](../assets/beatbox-sets/) and the full stereo backing mix from the `audition` function in [the native set host](../tools/performance_set_host.c). The settings are `BEATBOX=1`, `CLIPPER_SYNTH=0`, `solo=-1` and four bars. Samples were captured directly after `mix_block`, interleaved as signed 16-bit stereo at 44.1 kHz. These excerpts contain the saved backing without a lead overdub.

| File | Tempo | Duration before encoding |
| --- | --- | --- |
| 01-bass-and-arp.mp3 | 100 BPM | 9.60 s |
| 03-sounding-line.mp3 | 78 BPM | 12.31 s |
| 04-tide-room.mp3 | 70 BPM | 13.71 s |

The MP3s use 144 kbps stereo, a 9 ms fade in and a 280 ms fade out. The mix levels are those of the saved set.

## Display

`player-screen.png` is the unaltered 240 × 240 [release PLAYER capture](beatbox-panel/beatbox-player.png). The website scales it with nearest-neighbour sampling to preserve the firmware lettering.
