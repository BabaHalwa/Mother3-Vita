# Mother 3 v2.3 — Christmas Edition 🎄

Merry Christmas, everyone!

I wanted to share a little Christmas update and say thank you for playing, testing, reporting problems, and being patient while I work on this port. I'm really happy to see people enjoying Mother 3 on their Vita.

I've spent this update polishing the little things: a friendlier HQ Audio warning, a choice of confirmation sounds, and a personal note in the credits. I tried my best with HQ Audio, but I couldn't get it running smoothly enough on the Vita. I'd much rather be honest about that than promise a performance fix I haven't achieved. Standard ROMs are still my recommendation.

Thank you to everyone credited in the project, to my best friend Deebs, and to in_fires. I hope this gives you a cozy excuse to spend some time with Mother 3 over the holidays. Take care of yourselves, and thank you for playing!

-Halwa

## Complete changes since v2.2

### HQ Audio compatibility and startup

- Retains all sixteen checked Standard/HQ ROM identities across eight languages. Exact file size, CRC32, SHA-256 and GBA header checks remain enforced; compatibility profiles do not gate ROM identification.
- Adds a personalized HQ Audio warning in all eight interface languages. It explains the mixer/recompilation overhead and recommends Standard ROMs without removing HQ support.
- Shows the warning once per HQ launch, after any first-time language selection and before gameplay or auto-resume. Standard ROMs boot without it.
- Offers **Exit Game — Recommended** first, selected by default, and **Continue Anyway** beneath it. Continuing runs the supported HQ ROM normally; exiting does not replace a ROM, write a new checkpoint, or overwrite battery-save progress.
- Protects confirmation from held startup buttons/touches, resets input after the dialog, and remembers the physical L auto-resume bypass while the warning is open. Suspend/resume retains release protection.
- Redesigns the cream-and-burgundy popup with lighter body text, comfortable wrapping and paragraph spacing, an emphasized Standard-ROM recommendation, a smaller right-aligned oblique **-Halwa** signature, and a subtle separator above the actions. Controller/touch navigation and Motion Effects remain supported. The FPS counter is hidden while the warning is visible.
- Adds explicit startup diagnostic reasons for failed file opening/reading, invalid headers, unsupported size or CRC32, and SHA-256 mismatches. The supported manifest and strict validation rules remain unchanged.
- Keeps the stable v2.2 gpSP runtime. The unsuccessful experimental HQ RAM-translation/cache-reuse optimization is **not included**, and this release makes no HQ performance-improvement claim.

### Sound

- Adds **Sound → Confirmation Sound** with **Original** (`yes.mp3`, default) and **Alternate** (`confirm.mp3`). Switching previews the selected sound and remembers the choice across launches.
- Migrates older settings to Original while preserving existing preferences. Restore Defaults also selects Original; invalid sound selections recover without resetting unrelated settings.
- Includes the alternate confirmation sound with the latest supplied volume, converted to stereo 48 kHz signed 16-bit PCM without normalization or gain changes.
- Uses the chosen confirmation sound for Cross and touchscreen selections. Navigation/value adjustments keep the existing `yes.mp3` sound; cancel/back remains `no.mp3`, quick-menu opening remains `pause.mp3`, and menu music remains `menutheme.mp3`.
- Separates navigation and confirmation events, prevents simultaneous navigation/confirmation playback, and sends the selected sound with its event so a preview cannot use the previous choice. Existing effect-volume/mute controls and the Vita audio-buffer ownership fix are preserved.

### Credits and interface polish

- Adds **in_fires** under Special Thanks while preserving Deebs and every existing credit.
- Adds the exact lowercase developer note beneath the Credits heading. It uses smaller, softer typography and scrolls naturally with the list.
- Adds a precompiled notice-font atlas from the bundled licensed fonts, with regular body text, recommendation emphasis and an oblique signature. No runtime font-generation dependency is introduced; applicable font notices are included.
- Updates the README, build/source notes and corresponding-source packaging for the new interface assets and alternate confirmation sound.

## Installation and compatibility

Install **Mother-3-v2.3.vpk** over the existing application using VitaShell; do not uninstall first. The application is still **Mother 3**, title ID **M3VT00007**, with Vita APP_VER **02.30**.

Keep your own supported ROM at `ux0:data/mother3/mother3.gba` and BIOS at `ux0:data/mother3/gba_bios.bin`. Neither is included. Back up `ux0:data/mother3/` before updating. Battery saves, manual/quick states, auto-resume, settings migration, per-ROM progress isolation, language preferences, widescreen fixes, shaders, GPU Boost, fast-forward, controls and approved startup/LiveArea media are preserved. No save-state format or guest timing change is introduced.

## Known limitations and verification

HQ Audio can run substantially below full speed and cause audio stuttering. Standard ROMs are recommended. Occasional stuttering and scene-specific widescreen artifacts remain possible; requested fast-forward speeds are upper limits rather than guarantees. States from other ROM identities or core versions are not assumed compatible.

The original Christmas test build was approved on physical Vita by the maintainer. Focused host checks additionally covered controller/touch confirmation, held-input protection, settings migration/persistence, sound routing, all eight 960×544 warning layouts and credits scrolling. This does not imply exhaustive physical testing of every ROM variant or rhythm-battle situation. The December 25 manual-load interaction has focused host coverage; its physical Vita verification is still pending.

The initial Christmas package reused the tested gameplay executable and core; its packaging updated metadata and documentation. The hotfix below rebuilds the affected frontend components while keeping that core. The GPL corresponding-source archive includes the pinned core, frontend modifications, preparation/build scripts, font/shader inputs and required notices. ROMs, BIOS images, saves, logs, crash dumps, private test fixtures and experimental ROM-derived artifacts are excluded. Approved media/artwork retain their authors' rights.

## December 25 hotfix (still v2.3)

Numbered manual save states now ask before loading, with Cancel selected by default. Confirm Before Loading is a persistent, default-On toggle below the five slots. Successful manual loads return to the main quick menu, and touch confirmation keeps the intended slot. Quick-load and auto-resume are unchanged. The README now includes a beginner ROM Patching Guide for all eight supported translations. The gpSP core, media, title ID, version and save-state format are unchanged; this hotfix rebuilds only the required frontend components. The release's appended hotfix notes link the exact new source commit, also recorded in the attached archive's SOURCE_REVISION.
