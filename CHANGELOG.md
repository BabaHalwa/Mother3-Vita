# Changelog

## v2.3 hotfix — 2026-12-25

- Add default-Cancel confirmation for all five numbered manual state loads and a persistent, default-On Confirm Before Loading toggle below the slots.
- Return to the main quick menu after successful manual loads; preserve the selected slot when confirming by touch. Quick-load and auto-resume keep their existing behaviour.
- Localize the new controls/dialog into all eight languages and migrate existing preferences without resetting them.
- Add a beginner ROM Patching Guide with eight translation-project links, exact supported revisions, optional HQ configuration/checksum checks and troubleshooting.
- Keep v2.3, APP_VER 02.30, title ID and save formats unchanged. The existing release's appended hotfix notes identify the new source commit; its corresponding-source archive also records it in SOURCE_REVISION.

## v2.3 — Christmas Edition 🎄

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


See [the Christmas announcement, installation notes and limitations](RELEASE_NOTES_v2.3.md). Vita APP_VER is `02.30`; title ID, saves and checkpoint formats are unchanged.

## v2.2 — Multilingual Update

See [v2.2 release notes](RELEASE_NOTES_v2.2.md) for all changes since v2.1.1: sixteen checked ROM variants, eight-language native UI and Unicode fonts, remembered first-run language selection, isolated progress, encounter framing, party-status HUD clipping, optional GPU Boost, shader selection cleanup and revised volume defaults that preserve saved preferences.

## v2.1.1 — Widescreen Stability Update

See [v2.1.1 release notes](RELEASE_NOTES_v2.1.1.md): sunflower sky correction, scenery continuity and stable exploration borders.

## v2.1 — Touch & Quality of Life Update

See [v2.1 release notes](RELEASE_NOTES_v2.1.md): configurable touchscreen layouts, fast-forward, auto-resume, quick states, controller remapping and interface stability.
