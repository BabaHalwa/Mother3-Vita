# Mother 3

Mother 3 v2.1.1 is a standalone PlayStation Vita application for the English v1.3a fan translation. It uses gpSP's ARM dynarec and runs independently of RetroArch. This release includes the approved startup video, menu music, sound effects, LiveArea artwork and precompiled display shaders.

This maintenance update corrects the Chapter 6 sunflower sky, improves scenery continuity, and keeps cinematic borders stable during normal exploration.

## Installation and upgrading

1. Install `Mother-3-v2.1.1.vpk` with VitaShell. The ARM dynarec requires unsafe homebrew permission.
2. Apply the [English v1.3a translation](https://github.com/Lorenzooone/M3_Eng_1_3) to your own Japanese MOTHER 3 ROM. Rename the patched file `mother3.gba` (32 MiB, CRC32 `E73B0F7D`).
3. Copy it and your own `gba_bios.bin` (16 KiB, CRC32 `81977335`) into `ux0:data/mother3/`.
4. Launch **Mother 3**. No RetroArch installation or PC preparation is required.

ROM and BIOS files are not included. The application name remains Mother 3 and the title ID remains `M3VT00007`. Install over the existing application to update; do not uninstall it first. Existing v2.0, v2.01 and experimental v2.02 settings migrate without resetting your other preferences. Back up `ux0:data/mother3/` before updating if you want a rollback copy.

## Default controls

| Vita input | Action |
| --- | --- |
| D-pad or left stick | Move |
| Cross / Circle | GBA A / B |
| L / R | GBA L / R |
| START / SELECT | GBA START / SELECT on release |
| START + SELECT | Open or close the quick menu; hold either and press the other |
| Square | Toggle Normal / Enhanced display |
| Triangle | Toggle aspect-preserving fullscreen / 3x scaling |
| Double-tap the left half of the front touchscreen | Toggle fast-forward |
| Double-tap the right half | Open the quick menu |
| D-pad, Cross, Circle in the quick menu | Navigate, select, go back |

The quick menu supports touch navigation, sliders, confirmations and credits scrolling. Gameplay pauses while it is open. START+SELECT and physical menu navigation remain available independently of gameplay remapping.

## Touchscreen shortcuts and controller mapping

Open **Controls > Touchscreen Shortcuts** for the animated visual editor. Choose Two Sides, Four Quadrants, Split Left, Split Right or Six Zones using the miniature screen diagrams. Select a zone on the gameplay preview, select single-tap or double-tap, then assign an action from the icon grid. Each layout remembers its own assignments: Six Zones supports twelve independently assigned gestures.

Available actions include the quick menu, fast-forward, fast-forward speed, widescreen, screen scale, shaders, GBA color correction, game audio, save/load menus, quick-save/load and the FPS display. Full action names and larger previews appear in the configuration panel. **Test Layout** demonstrates gestures without executing them.

In the editor, L/R changes focus, the D-pad selects, Cross confirms, Triangle changes gesture, Square toggles testing, and Circle goes back. Touch-menu navigation and gameplay shortcuts have independent switches.

Gameplay gestures accept movement within one zone and distant second taps. A release is required between contacts. If a zone has both single- and double-tap actions, the single action waits for the approximately 400 ms double-tap window; only one action runs. A single-only binding runs on release. Held contacts, zone crossings and ambiguous multitouch are rejected. Zones cover the full physical display regardless of game scaling or borders.

**Controls > Button mappings** uses press-to-remap capture. Select an action, release the confirmation button, then press the desired physical button. Cancel using touch Cancel or START+SELECT. Duplicate mappings require confirmation and retain both actions; conflicts are marked and frontend-shortcut conflicts are warned explicitly. Restore Controls remains available.

## Fast-forward and audio

**System > Fast-forward Speed** selects 2x, 3x, 4x or 5x; 2x is the default. These are upper limits, not guaranteed speeds. Actual throughput depends on the scene, shaders and device. Physical presentation is scheduled independently of guest execution.

**Fast-forward Frameskip** offers Automatic, Aggressive and Off. It skips rendering work during fast-forward while continuing guest CPU, timers, interrupts, DMA and audio. Automatic aims for roughly 60 displayed FPS, reducing toward 30 when needed; Aggressive permits about 20. Normal-speed gameplay uses complete frames.

**Audio > Fast-forward Audio** selects Accelerated or Muted. Accelerated is the default and plays faster, higher-pitched audio using filtered resampling adapted to achieved speed. Its separate volume defaults to 65% of normal game volume. Muted disables gameplay audio only during fast-forward. Ordinary gameplay audio and timing are unchanged. No mandatory overclocking is used.

## Auto-resume and saves

**System > Auto-resume** has three modes:

- **Off:** no periodic, exit or suspend checkpoints and no startup prompt. Existing checkpoints and manual saves are retained.
- **Ask on Startup** (default): after the startup video, choose Continue or Start Normally using the checkpoint's timestamp and thumbnail.
- **Automatic:** restore a valid checkpoint without prompting. Hold physical **L during launch** to bypass restoration and boot normally.

**Auto-save Interval** offers 30 seconds, 1, 2, 3, 4, 5 or 10 minutes; the default is five minutes. Only active gameplay time counts, excluding the frontend intro, quick menu and suspension. Changing the interval restarts the timer. Periodic checkpoints defer during poor frame pacing. The application also attempts a checkpoint on normal exit and suspension when possible.

Compression, checksumming and disk writes run on the storage worker using immutable snapshots and atomic replacement. The previous complete checkpoint remains recoverable until replacement succeeds. Startup validates ROM/BIOS identity, core format and checksum. An incompatible checkpoint or one conflicting with newer battery-save progress is skipped. Failed restoration falls back to normal startup.

**Auto-save Notifications** defaults to On and is disabled when Auto-resume is Off. A quiet bottom-right indicator shows saving, then worker-confirmed success or failure. It respects Motion Effects and does not pause gameplay or play a sound.

The five numbered manual slots, quick-save slot and auto-resume checkpoint are separate:

- Battery save: `ux0:data/mother3/mother3-gpsp.sav` (64 KiB raw format).
- Manual states: `ux0:data/mother3/states/slot-1.dat` through `slot-5.dat`.
- Quick state: `ux0:data/mother3/states/quick-save.dat`; quick-load requires confirmation.
- Auto-resume: `ux0:data/mother3/states/auto-resume.dat`.
- Preferences: `ux0:data/mother3/settings.dat`.

State restoration preserves the current battery save. Use in-game saves for portable progress and keep backups. Forced closure cannot guarantee an exit checkpoint; progress since the last completed checkpoint may be lost.

## Display and presentation

Normal and Enhanced modes, fullscreen and 3x scaling, Integrated and Overlay menus, animated cinematic/menu borders, battle widescreen and environmental rendering fixes are retained. Enhanced and fullscreen remain the defaults. Eight shader choices, combinable GBA color correction and shader intensity remain available under Display.

## Known limitations

- 5x fast-forward is not guaranteed. Some scenes or heavier shaders can still stutter.
- Some scenes retain original framing, and widescreen margins may have scene-specific artifacts.
- Save states require the supported ROM, BIOS and pinned gpSP state format; compatibility with other gpSP versions is not assumed.
- Suspend checkpointing is best-effort. Keep normal in-game saves and backups.
- Automatic diagnostics are written to `ux0:data/mother3/gpsp-native.log`.

See the [v2.1.1 release notes](RELEASE_NOTES_v2.1.1.md), [build instructions](gpsp-native/README.md), [credits](CREDITS.md) and [GPL-2.0 license](COPYING). The release includes the matching corresponding-source archive. Included media and artwork retain their respective authors' rights; their inclusion does not relicense them under the GPL.
