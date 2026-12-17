# Mother 3

Mother 3 v2.0 is a standalone PlayStation Vita application for the English v1.3a fan translation. It uses gpSP's ARM dynarec and runs independently of RetroArch.

## Install

1. Install `Mother-3-v2.0.vpk` with VitaShell. The ARM dynarec requires unsafe homebrew permission.
2. Patch your own Japanese MOTHER 3 ROM with the [English v1.3a translation](https://github.com/Lorenzooone/M3_Eng_1_3) and name it `mother3.gba`.
3. Copy it and your own `gba_bios.bin` into `ux0:data/mother3/`, then launch **Mother 3**.

The title ID remains `M3VT00007`. Battery saves, settings and save states continue to use `ux0:data/mother3/`. Back up that folder before upgrading if you want a rollback copy.

## Controls

| Vita input | Default action |
| --- | --- |
| D-pad or left stick | Move |
| Cross / Circle | GBA A / B |
| L / R | GBA L / R |
| START / SELECT | GBA START / SELECT on release |
| START + SELECT | Open or close the quick menu. Hold either button and press the other. |
| Square | Toggle Normal and Enhanced display modes |
| Triangle | Toggle aspect-preserving fullscreen and 3× scaling |
| D-pad, Cross, Circle in the quick menu | Navigate, select, go back |

Enhanced mode widens supported exploration and battles using live game scenery. Animated borders restore original framing during cutscenes and game menus. The quick menu offers five save-state slots with thumbnails, Integrated and Overlay layouts, remappable controls, display and audio settings, and credits.

## Known limitations

- Some scenes retain original framing, and widescreen margins may have scene-specific rendering artifacts.
- Save states are tied to this ROM, BIOS and pinned gpSP state format. Use in-game battery saves for portable progress.
- The redistribution build omits the private intro, menu sound assets and custom LiveArea artwork. Game audio is included through emulation. The complete private package retains the optional media.
- See `ux0:data/mother3/gpsp-native.log` for startup, performance and audio diagnostics.

The release includes a GPL corresponding-source archive. See the [VitaSDK build instructions](gpsp-native/README.md), [credits and notices](CREDITS.md), and [GPL-2.0 license](COPYING).
