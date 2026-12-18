# Mother 3 v2.1 — Touch & Quality of Life Update

A stable release bringing touchscreen customization, more flexible fast-forward, automatic checkpoints and clearer controller configuration to Mother 3 on PS Vita.

## Touchscreen customization

- Navigate the quick menu by touch, including sliders, confirmations and credits scrolling.
- Choose from five layouts: Two Sides, Four Quadrants, Split Left, Split Right and Six Zones.
- Assign single-tap and double-tap actions independently, with up to twelve shortcuts in Six Zones. Each layout remembers its own assignments.
- Configure everything in an animated visual editor with selectable zones over a gameplay preview, miniature layout diagrams and an icon grid.
- Larger, higher-contrast icons, separate gesture cards and full action-name previews make assignments easier to read. Changes receive a brief animated highlight.
- Test Layout demonstrates bindings without triggering real actions. Gameplay shortcuts and touch-menu navigation can be enabled independently.
- More forgiving gestures accept small swipes and distant second taps within the same zone. Single and double taps never both execute for one gesture.

Defaults remain double-tap left for fast-forward and double-tap right for the quick menu.

## Fast-forward

- Select a 2x, 3x, 4x or 5x speed limit under System; 2x remains the default.
- Choose accelerated gameplay audio or muted fast-forward. Accelerated audio has an independent volume control, defaulting to 65% of normal game volume.
- An animated indicator shows the selected multiplier.
- Adaptive core-level frameskip skips expensive rendering during fast-forward while continuing guest execution, hardware events and audio timing.
- Automatic, Aggressive and Off frameskip choices balance display responsiveness and throughput. Normal-speed gameplay retains complete frames.

Selected multipliers are upper limits. Actual speed depends on the scene, shader and device; sustained 5x is not guaranteed. No mandatory overclocking is required.

## Auto-resume and saves

- Auto-resume supports Off, Ask on Startup and Automatic. Ask is the default and shows a timestamp and gameplay thumbnail after the startup animation.
- Hold L during launch to bypass restoration. Start Normally preserves battery saves and boots the original game startup sequence.
- Automatic checkpoints use active gameplay time, excluding the frontend intro, quick menu and suspension.
- Choose 30 seconds, 1, 2, 3, 4, 5 or 10 minutes; five minutes is the default. Periodic checkpoints defer when frame pacing is struggling.
- The application also attempts checkpoints on normal exit and suspension. Background compression, checksumming and atomic writes preserve the previous completed checkpoint until replacement succeeds.
- Assign quick-save and confirmed quick-load shortcuts. Their dedicated slot is separate from all five manual slots and auto-resume.
- Quiet bottom-right auto-save notifications animate while saving and show success only after worker confirmation, or a brief error on failure. Notifications respect motion settings and can be disabled.
- Auto-resume Off disables every automatic checkpoint and its notifications without deleting existing states. Battery saves and manual saves remain available.

Restoration validates identity, state format and checksums, preserves current battery-save data and rejects incompatible or stale auto-resume checkpoints. Keep normal in-game saves and backups: forced closure cannot guarantee a final checkpoint, and suspension saving is best-effort.

## Controller customization

- Highlight an action and press Cross or tap its row to capture the next deliberate physical button press.
- Release the confirmation button before capture; cancel without changing the mapping.
- Conflicts are highlighted and require confirmation. Intentionally overlapping assignments are retained, so both actions activate.
- Shared frontend shortcuts receive an explicit warning. Physical menu navigation and START+SELECT remain independent of remapping.

## Polish and stability

- Fixed the touchscreen editor's graphical-memory exhaustion crash with a checked larger drawing pool, cached icons and guarded allocations.
- Added pool diagnostics and selective recovery of malformed touch settings without resetting unrelated preferences or saves.
- Preserved shaders, GBA color correction, Enhanced widescreen, animated cinematic/menu borders, battle widescreen, fullscreen scaling and the corrected Vita audio-buffer ownership.
- Updated credits, including Special Thanks to “My best friend Deebs”.
- Retained the approved startup video, menu music, sound effects and custom LiveArea artwork.

## Installing or updating

Install **Mother-3-v2.1.vpk** over the current Mother 3 application with VitaShell. The name stays **Mother 3**, title ID stays **M3VT00007**, and Vita APP_VER is **02.10**. Existing v2.0, v2.01 and experimental v2.02 preferences migrate automatically. Back up `ux0:data/mother3/` before updating; do not uninstall first.

Provide your own English v1.3a `mother3.gba` and `gba_bios.bin` in `ux0:data/mother3/`. Neither is included. The accompanying **Mother-3-v2.1-source.tar.gz** contains the corresponding GPL source, pinned dependencies, modifications, patches, build scripts and notices.

Occasional stuttering and scene-specific widescreen artifacts remain possible. Save states are tied to the supported ROM, BIOS and pinned core format.
