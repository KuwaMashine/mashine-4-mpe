# Mashine 4 MPE licensing

Public playtest 0.5.5-lab, dated 3 December 2026, adds MacroLab, performance controls, new sets and a browser panel.

Kuwa Mashine modified Clipper for the M-VAVE FM-1. Release 0.4.3, dated 2 December 2026, includes its four-track player, MPE handling, Attractor and NoteFold instruments, Circuit 8 percussion, factory performances and startup artwork. Clipper is by 3dSam (isod89), following SLOOP and Felucca by Leo Kuroshita and Hügelton Instruments. [Clipper](https://github.com/isod89/clipper-fm1) · [Felucca](https://github.com/hugelton/Felucca)

The application and update loader are available under GNU GPL version 3 only. The same terms cover Kuwa Mashine's firmware additions, project authoring scripts and sixteen factory sets. The build instructions, editable sources and original copyright notices accompany the release. Keep the corresponding source available alongside the firmware when redistributing the download. [GNU GPL version 3](LICENSE) · [Build instructions](BUILDING.md)

| Material | Licence and source |
| --- | --- |
| Device parameter icons and DJ filter correction | Copyright (C) 2026 Eberon Limited (John Gorman). GPL-3.0-only with Stallion's additional attribution and trademark terms. The editable drawing is `tools/draw_icons.py`, which reproduces all 86 glyphs in `assets/icons.png`. The filter credit is in `firmware/src/fx.c`. [Stallion terms](LICENSES/Stallion-terms.md) |
| Device font | Terminus by Dimitar Toshkov Zhekov, copyright 2020. The build converts `assets/fonts/ter-u16n.bdf` into its display glyphs. [SIL Open Font License 1.1](assets/fonts/Terminus-LICENSE.txt) |
| Factory performances and sound data | The two synth engines and Circuit 8 produce their audio in firmware. The factory set files in `assets/beatbox-sets/` hold editable project data. The compact build embeds zero sample-bank bytes. |
| JieLi package components | The package contains `uboot.boot`, `cfg_tool.bin` and `cfg/eq_cfg_hw.bin` from JieLi AC79 SDK tag `AC79NN_SDK_V1.2.1_2023-12-13`. SHA-256 values are recorded in `tools/build.py`. [Apache License 2.0](LICENSES/JieLi-AC79.txt) · [Tagged SDK](https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK/tree/AC79NN_SDK_V1.2.1_2023-12-13) |
| Additional engine code in the source tree | The msfa FM core includes its Apache copyright and porting notice. The DaisySP and Rings model files carry their MIT copyright and permission notices. [msfa and Apache 2.0](LICENSES/Apache-2.0-msfa.txt) · [DaisySP](firmware/src/phys_dsp.c) · [Rings](firmware/src/phys_symp.c) |
| Web editor font | Fukiai by Hügelton Instruments accompanies copies of the Clipper web editor under the MIT licence. [Fukiai MIT notice](web/FUKIAI-LICENSE.txt) |

## Original Felucca licensing

The historical notice below describes upstream Felucca's own tree, including its original reserved icon atlas and sample pack. Mashine 4 MPE uses the independently drawn Stallion atlas identified above. The release omits the Felucca panel photograph and Hügelton samples.

Felucca is free software. Its **code** is licensed under the GNU General Public License,
version 3 only (`GPL-3.0-only`, full text in `LICENSE`). Its **assets** are not part of
that licence: the icon atlas `assets/icons.png`, the panel image `docs/panel.jpg` and the drum sounds made by
`tools/gen_waves.py` (the Hügelton Sample Pack) are Copyright (C) 2026 Hügelton Instruments,
all rights reserved. Their licence terms will be published later. SLOOP's firmware does not contain the
Hügelton Sample Pack: its sampled drum kit is made of CC0 recordings (`assets/samples-cc0/KIT`), and
`gen_waves.py` only feeds the SLICE engine's demo loop, which SLOOP does not build.

Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments

## What is code (GPL-3.0-only)

Every file in this tree that carries an `SPDX-License-Identifier: GPL-3.0-only` header (one source file
carries another: `firmware/src/fm6_core.c`, msfa, Apache-2.0, below; the firmware built with it is
GPL-3.0-only as a whole):

- the firmware: `firmware/` (app, HAL, update loader)
- the build script and tools: `build.sh`, `tools/`
- the web pages (installer, editor) and their tests: `web/` (not the Fukiai font, below)
- the host tests: `tests/`

You may use, study, change and share it under the GPL. If you distribute Felucca, or
firmware derived from it, you must also give your recipients its complete corresponding
source under the same licence. That includes devices that ship with modified Felucca
inside.

## Additional permission (GPL-3.0 section 7)

As an additional permission under GPL-3.0 section 7, you may combine Felucca, or a work
based on it, with the Felucca Assets (above), and convey the combination.
This is allowed even though the Felucca Assets are not licensed under the GPL, provided
that:

- you follow the GPL for every part that is not a Felucca Asset; and
- you follow the terms published for the assets.

The Felucca Assets are data (wavetables, icons, sample data). They are not program
code. A firmware image built from the GPL sources with replacement assets, or with no
assets, is entirely governed by the GPL.

## Third-party material

| What | Licence | Where |
| --- | --- | --- |
| Instrument and drum samples (Versilian Studios VSCO-2 CE, VCSL; Sonic Pi: SCRCH) | CC0 1.0 | `assets/samples-cc0/`, provenance in `ATTRIBUTION.txt` there |
| Terminus font 8x16 (ter-u16n): the FM-1's screen, and the web editor's font (`tools/gen_webfont.py` makes it a TrueType font inlined in `web/editor.html`) | SIL OFL 1.1 | `assets/fonts/ter-u16n.bdf`, `assets/fonts/Terminus-LICENSE.txt` |
| Fukiai icon font (Hügelton Instruments), web editor only | MIT | `web/fukiai.ttf`, `web/FUKIAI-LICENSE.txt` |
| CrispyZebra by Leo Kuroshita (<https://github.com/hugelton/CrispyZebra>): the PHASE engine's waveforms are a C port of its oscillator | GPL-3.0 | `firmware/src/eng_phase.c` |
| klattsch by Tony Gies (<https://github.com/tgies/klattsch>): design reference for the VOICE (formant) engine; no code copied. Formant data from Klatt (1980) / Hillenbrand et al. (1995) | MIT (klattsch) | credit only |
| msfa by Google Inc. and Pascal Gauthier, from Dexed (<https://github.com/asb2m10/dexed>): the FM6 engine's synthesis (SLOOP 2.4), ported to integer C for Felucca 1.0 by Leo Kuroshita (Dexed itself is GPL-3.0; only msfa is used; the FM6 factory patches are Felucca's own) | Apache-2.0 | `firmware/src/fm6_core.c`, `LICENSES/Apache-2.0-msfa.txt` |
| DaisySP (Electrosmith, Emilie Gillet) and Rings' sympathetic strings (Emilie Gillet): the PHYS engine's models (SLOOP 2.5, from Felucca 1.0, ported to fixed point by Leo Kuroshita) | MIT | `firmware/src/phys_dsp.c`, `firmware/src/phys_symp.c` (the notice is in each file) |
| The second core's HAL (Clipper 0.7): Charles Vestal's X0X (<https://github.com/charlesvestal/fm1-x0x>), after Kerem Kilic's Melodee; `cpu1.c`, `cpu1.h` and the host double by Andre Rezemini (<https://github.com/andrerezemini/sloop-lab>), through SLOOP 2.7 | GPL-3.0 | `firmware/hal/fm1_cpu1.h`, `firmware/hal/fm1_cpu1.S`, `firmware/src/cpu1.c`, `firmware/src/cpu1.h`, `tests/cpu1_host.c` (the notice is in each file) |
| JieLi AC79 SDK: `uboot.boot`, `cfg_tool.bin`, `eq_cfg_hw.bin` are read from your SDK checkout at build time and placed in the package; no SDK files are in this tree | Apache-2.0 | <https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK> |

## Contributions

Contributions are welcome under GPL-3.0-only. By submitting one, you agree that it may be
combined with the Felucca Assets under the section 7 permission above.

## Trademarks

"Felucca" and "Hügelton Instruments" are names of Hügelton Instruments.

"M-VAVE" and "FM-1" are trademarks of their respective owners. Felucca is independent
firmware that runs on FM-1 hardware. It is not affiliated with, endorsed by or supported
by those owners.

## Radio

Felucca never enables the Bluetooth / Wi-Fi radio of the hardware.
