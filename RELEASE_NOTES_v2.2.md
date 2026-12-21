# Mother 3 v2.2 — Multilingual Update

- Supports the checked English 1.3a, Spanish 1.21, French 1.9, German 1.2 (Madokami), Portuguese-BR 1.0, Italian 1.2 (snifit), Polish 1.1 and Russian 1.06 ROMs, each in Standard and HQ Audio editions. Exact CRC32, SHA-256 and size validation remains required. Bring your own translated ROM and BIOS; neither is included.
- Localizes the native interface into all eight languages, with accented and Cyrillic font support. A one-time dialog offers English or the detected ROM language and remembers that choice across Standard/HQ editions. Change it anytime through Quick Menu → System → Language.
- Isolates battery saves, manual states, quick states and auto-resume by ROM variant. Original English Standard paths remain unchanged; shared settings migrate without resetting preferences. Changing ROMs does not import another variant's progress.
- Fixes encounter-transition framing: borders close early, mask late-arriving narrow effects immediately when needed, and reopen smoothly once battle scenery is ready. Active battles stay widescreen.
- Fixes duplicated SELECT party-status HUD fragments with four members. HUD backgrounds, numbers and names stay inside the native viewport while surrounding scenery remains widescreen, including opening/closing animations and walking.
- Adds optional shader-specific GPU Boost: Ask, Automatic or Off. Recommendations are 166 MHz for LCD3x and 222 MHz for Scale2x. Higher externally configured clocks are preserved; owned changes are restored when appropriate. CPU, BUS and XBAR clocks are untouched.
- Removes xBR 2x Fast, Bicubic and CRT Easymode for poor Vita performance. Removed selections migrate to Off; retained shader IDs remain compatible.
- New installations and Restore Defaults now use 100% Game, Menu Music and Sound Effects volumes. Fast-forward Volume stays 65%. Existing saved volume preferences are unchanged.
- Updates translation, HQ Audio, font and implementation credits. Preserves the sunflower correction, cinematic/menu borders, touch shortcuts, fast-forward, auto-resume, media and saves.

Install `Mother-3-v2.2.vpk` over the existing application with VitaShell. Title ID remains `M3VT00007`; do not uninstall first. Back up `ux0:data/mother3/` before upgrading. ROM and BIOS paths remain `ux0:data/mother3/mother3.gba` and `ux0:data/mother3/gba_bios.bin`.

Known limitations: occasional stuttering and scene-specific widescreen artifacts remain possible; requested fast-forward speeds are not guaranteed. The sixteen-variant matrix passed host tests; full physical Vita coverage, including HQ sound quality and rhythm battles, remains pending. See the compatibility matrix for the exact test scope. Raw battery-save portability across translations is not guaranteed, and states from other cores/versions are not supported.

The corresponding GPL source archive accompanies the VPK. Included approved media and artwork retain their authors' rights.
