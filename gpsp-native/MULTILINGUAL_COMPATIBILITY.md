# Multilingual / HQ Audio compatibility

Host verification record for v2.2. Full physical Vita coverage of the sixteen variants remains pending. CRC32, SHA-256, size and headers were measured from actual supplied files (`rom_manifest.json`); patch revision labels were supplied by the user. All images are 33,554,432-byte raw GBA images, including the Italian `.zip.gba` file.

| ROM identity | CRC32 | Host boot | Enhanced profile | Field, sunflower, pause, states, frameskip | Encounter, battle, return | Physical Vita |
| --- | --- | --- | --- | --- | --- | --- |
| en-v13a-standard | E73B0F7D | Pass | Shared | Pass | Pass | Pending |
| en-v13a-hq | 789605CD | Pass | Shared | Pass | Pass | Pending |
| fr-v19-standard | 81429453 | Pass | Shared | Pass | Pass | Pending |
| fr-v19-hq | 1EEF9EE3 | Pass | Shared | Pass | Pass | Pending |
| de-v12-hq | 5D28B916 | Pass | Shared | Pass | Pass | Pending |
| de-v12-standard | C285B3A6 | Pass | Shared | Pass | Pass | Pending |
| it-v12-hq | 98FFC486 | Pass | Shared | Pass | Pass | Pending |
| it-v12-standard | 0752CE36 | Pass | Shared | Pass | Pass | Pending |
| pl-v11-standard | B439DC34 | Pass | Shared | Pass | Pass | Pending |
| pl-v11-hq | 2B94D684 | Pass | Shared | Pass | Pass | Pending |
| pt-br-v10-standard | 00508B53 | Pass | Shared | Pass | Pass | Pending |
| pt-br-v10-hq | 9FFD81E3 | Pass | Shared | Pass | Pass | Pending |
| ru-v106-standard | AF92CA7B | Pass | Shared | Pass | Pass | Pending |
| ru-v106-hq | 303FC0CB | Pass | Shared | Pass | Pass | Pending |
| es-v121-standard | B0A357F3 | Pass | Shared | Pass | Pass | Pending |
| es-v121-hq | 2F0E5D43 | Pass | Shared | Pass | Pass | Pending |

## Evidence and scope

- `rom_profile_evidence.json` contains hashes of 20 identical hook entry/return spans and eight larger identical camera, map-decoder, actor, mode/menu and encounter code ranges across all supplied images. Translated helpers and text handlers differ elsewhere; no relocated helper address was substituted speculatively.
- Each ROM independently booted with a read-only copy of a battery fixture, reaching map `01F5`. Additional fixtures reached `017C` and Chapter 6 `0044` (explicit top-slot selection). No emulator state was transferred across ROMs or original save modified.
- Live layout probes matched: engine `02004848`, mode `02005C00`, map `0200C3AC`, camera `02001004`, layers `02005C1C` / `02005C5C`, graphics `02009C88`, scroll `0200B4B0`.
- Each variant passed two 600-frame Enhanced replays: movement in four directions, pause navigation, same-ROM state restoration and actual core frameskip. Each produced 480 rendered frames, 120 null-video frames and 658,350 stereo audio callback frames. The composed center matched that frame's native renderer. Sunflower signature and scripted-state detection were exercised.
- A controlled private fixture invoked each ROM's real encounter setup against an existing enemy object and exercised entry, active battle and return. Every presented frame containing narrow encounter artwork had opaque borders. This does not establish exhaustive front/rear/boss coverage or rhythm-combat accuracy.
- All 1,240 original-English full-frame baseline comparisons passed: exploration, menus, cinematic, sunflower, save menu, renderer kernels and active battle.
- The actual C++ identity reader accepted all sixteen measured files. The SHA-256 library passed a known-answer functional test. Identification precedes core initialization, save loading and game hooks.
- Persistence passed 1,792 manual/quick/auto identity assertions across sixteen variants, including immutable job paths/identity, old settings prefixes and all nine language preferences. Existing BIOS/core/format/checksum, stale-battery, corruption and atomic recovery tests passed. General cross-translation battery-save portability is not promised or automatically imported.
- The catalog has 253 complete, format-checked keys in eight languages. UTF-8, all-language menu/editor drawing and navigation, five layouts, remapping, GPU prompts and diagnostic activation passed host tests. Required characters have 124 supplemental glyphs in seven faces. Host Russian/Portuguese captures exposed and helped fix long-label clipping. Native-speaker proofreading remains desirable.
- Host audio is nonzero signed stereo, with equal callback frame counts across variants. Existing continuous-phase, filtered fast-forward and asynchronous buffer-ownership tests passed. The audio frontend and ASCII atlas are unchanged. HQ can change guest RNG; identical input need not give identical Standard/HQ battles.

## Outstanding physical testing

Verify stock-clock speed, actual ARM hook execution/admissions, sound quality, suspend/resume, rhythm battles, long cutscenes, borders and fast-forward on Vita with each chosen ROM. Callback counts and host screenshots cannot establish these properties. Original-English hardware history does not establish the new sixteen-variant matrix.

Only tested exact identities enable `shared-v13a-layout`. Future recognized-but-unverified profiles must select profile zero: Normal mode without actor hooks. Unknown identities are rejected. ROMs, BIOS, save fixtures, maps and screenshots remain private.

First-run language dialog: host tests cover all seven non-English languages, English bypass, physical/touch confirmation, translated explanations, Standard/HQ and restart persistence, manual overrides, and migration from the previous 105-byte settings format. Vita confirmation remains pending.
