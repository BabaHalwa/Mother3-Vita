# Mother 3

**Mother 3 v2.3 — Christmas Edition 🎄** is a standalone PlayStation Vita application using gpSP's ARM dynarec, independently of RetroArch. It supports eight translated ROMs and their HQ Audio variants, a localized native interface, isolated progress, true widescreen and native Vita controls. Approved startup media, artwork and compiled shaders are included.

This Christmas update adds a personalized, fully localized HQ Audio warning, selectable confirmation sounds with previews and persistent preferences, lighter popup typography, credits updates and clearer ROM-validation diagnostics. It keeps the tested v2.2 gameplay runtime. See the [complete changelog](CHANGELOG.md) and [Christmas announcement and v2.3 notes](RELEASE_NOTES_v2.3.md).

## ROM Patching Guide — start here

You need a **user-owned Japanese MOTHER 3 ROM** and a translation **patch**, which contains changes rather than the complete game. No ROM or BIOS download is provided here. Keep an untouched backup of your original dump and work on a copy.

### 1. Choose the exact supported translation

These versions come from [rom_manifest.json](gpsp-native/rom_manifest.json), not whichever version happens to be newest on a project's website:

| Language | Supported version | Patch project |
| --- | --- | --- |
| English | **1.3a** | [English translation / v1.3 maintenance project](https://github.com/Lorenzooone/M3_Eng_1_3/releases) |
| Spanish | **1.21** | [Jimmytrius / Danionel](https://github.com/DanionelP/Mother-3-Spanish-Translation) |
| French | **1.9** | [Mother VF](http://mother3vf.free.fr/) |
| German | **1.2, Madokami** | [Mother3German releases](https://github.com/Madokamiiiiii/Mother3German/releases) |
| Brazilian Portuguese | **1.0** | [EarthBound Brasil translation downloads](https://www.earthboundbrasil.com/p/download.html) |
| Italian | **1.2, snifit** | [MOTHER 3 in Italiano](https://snifit.altervista.org/mother-3-in-italiano/) |
| Polish | **1.1, Voxar** | [Voxar's translation project thread](https://grajpopolsku.pl/forum/viewtopic.php?t=3678) |
| Russian | **1.06** | [Mother3RUS](https://github.com/ThatOneMeganium/Mother3RUS) |

**Standard ROMs are strongly recommended on Vita.** HQ Audio can cause substantial slowdown and audio stuttering.

### 2. Apply the patch

1. Download the required **patch revision** from its project and read its included instructions. Extract the patch archive; do not download an already-patched game.
2. Use a compatible patcher, such as [Rom Patcher JS](https://www.marcrobledo.com/RomPatcher.js/). Select your ROM as **ROM file**, then the translation patch as **Patch file**, and apply it. Keep the original unchanged and save the patched output separately.
3. Follow the patch's stated input requirements. A full translation patch generally expects the original Japanese image; an incremental update may require a specific older translation instead. Do not force an input-checksum failure or enable checksum-repair options to disguise one.

[Mother International](https://www.mother4ever.net/motherinternational/) ([project and supported-version list](https://github.com/JumpmanFR/MotherInternational)) is a convenient alternative when it offers the **exact revision and translator** above. Choose your user-owned ROM, the supported translation and **Standard audio**, then save the output. Its available versions can change: French 1.9.1 is not our supported French 1.9, and an older German release is not Madokami 1.2. If the exact revision is unavailable, use that translation's project release instead. Always verify the resulting file.

### 3. Optional HQ Audio — verify the configuration, do not guess

If you still want HQ Audio, back up the recognized Standard output first. Follow the [HQ Audio project's instructions and patcher releases](https://github.com/MusicTheorist/MOTHER-3-HQ-Audio), selecting its **fan-translation** input mode when appropriate, or use Mother International's language-specific HQ option where available.

The HQ patcher can vary options such as sample rate. A language/version label or an HQ checkbox does **not** establish compatibility. There is no verified universal HQ preset documented for all sixteen identities: check that the final output matches the **HQ row for your language in our manifest**, including both CRC32 and SHA-256. Do not invent a preset, combine extra hacks, or assume the newest patcher produces the supported bytes. If the available patch/configuration cannot produce that identity, use Standard rather than bypassing validation. This is a compatibility check, not a recommendation to use HQ on Vita.

### 4. Verify, rename and copy

The final ROM must be an uncompressed **33,554,432-byte (32 MiB)** image. Compare its CRC32 with the table below and its SHA-256 with the matching `id`, `audio`, `crc32`, `sha256` and `size` fields in [the manifest](gpsp-native/rom_manifest.json). Standard and HQ have different checksums; for example, English 1.3a is `E73B0F7D` Standard or `789605CD` HQ.

Rom Patcher JS displays CRC32 for a selected file. On Windows, SHA-256 is also available through PowerShell:

```powershell
Get-FileHash .\mother3.gba -Algorithm SHA256
```

If Python 3 is installed, this single command checks all three values on Windows, Linux or macOS:

```sh
python -c "import pathlib,zlib,hashlib;d=pathlib.Path('mother3.gba').read_bytes();print('Bytes:',len(d));print('CRC32:',format(zlib.crc32(d),'08X'));print('SHA256:',hashlib.sha256(d).hexdigest())"
```

Rename only the **verified patched output** to `mother3.gba`. Enable filename extensions if needed to avoid `mother3.gba.gba`; renaming a ZIP archive does not extract or patch it. Copy the ROM and your own `gba_bios.bin` into:

```text
ux0:data/mother3/mother3.gba
ux0:data/mother3/gba_bios.bin
```

The BIOS must be 16 KiB with CRC32 `81977335`. Both Standard and HQ use the same `mother3.gba` filename. Keep your saves/settings in place and launch Mother 3.

### Unsupported ROM troubleshooting

- Recheck the exact translation revision, translator and Standard/HQ choice. Similar names and newer revisions can have different bytes.
- Check the final size, CRC32 and SHA-256; compare against one complete manifest entry, not a mixture of Standard and HQ values. Renaming alone never changes compatibility.
- Recreate the output from the patch's required clean input if its checksum differs. Avoid additional fixes, cheats or other patches unless the final identity still matches.
- Confirm the file is extracted and named correctly, then recopy it to the Vita if the PC file matches but the device does not. Verify the BIOS separately.
- If it still fails, provide the detected size/CRC32 and the `ROM id=` / `ROM validation=` lines from `ux0:data/mother3/gpsp-native.log`. Do not send a ROM, BIOS or save file. Supported identities and validation remain strict.

## Installation and upgrading

1. Install `Mother-3-v2.3.vpk` with VitaShell. The ARM dynarec requires unsafe homebrew permission.
2. Apply your chosen supported translation, and optionally its HQ Audio patch, to your own Japanese MOTHER 3 ROM. Rename the exact supported patched file `mother3.gba` (32 MiB). The English v1.3a Standard CRC32 remains `E73B0F7D`.
3. Copy it and your own `gba_bios.bin` (16 KiB, CRC32 `81977335`) into `ux0:data/mother3/`.
4. Launch **Mother 3**. No RetroArch installation or PC preparation is required.

ROM and BIOS files are not included. The application name remains Mother 3 and the title ID remains `M3VT00007` (APP_VER `02.30`). Install over the existing application to update; do not uninstall it first. Existing v2.0, v2.01, experimental v2.02, v2.2 and v2.2.1 test-build settings migrate without resetting your other preferences. Saves and checkpoint formats are unchanged. Back up `ux0:data/mother3/` before updating if you want a rollback copy.

## Supported translations and language

| Translation | Standard CRC32 | HQ Audio CRC32 |
| --- | --- | --- |
| English v1.3a | E73B0F7D | 789605CD |
| Spanish v1.21 | B0A357F3 | 2F0E5D43 |
| French v1.9 | 81429453 | 1EEF9EE3 |
| German v1.2 (Madokami) | C285B3A6 | 5D28B916 |
| Portuguese-BR v1.0 | 00508B53 | 9FFD81E3 |
| Italian v1.2 (snifit) | 0752CE36 | 98FFC486 |
| Polish v1.1 | B439DC34 | 2B94D684 |
| Russian v1.06 | AF92CA7B | 303FC0CB |

Both CRC32 and SHA-256 must match [the checked manifest](gpsp-native/rom_manifest.json); renamed or differently patched images are rejected. Revision labels come from the supplied patch identities, not the unchanged Japanese GBA header. The Italian `.zip.gba` file supplied for testing is a raw GBA image, not a ZIP archive. Obtain patches from the original projects linked in [Credits](CREDITS.md); no ROM download is provided.

**System > Language** defaults to Automatic (ROM), with persistent overrides for English, Español, Français, Deutsch, Português (Brasil), Italiano, Polski and Русский. The native menus use UTF-8, with a compact offline Unicode font supplement. Game text is provided by the ROM's translation and is never changed by this setting. Credits shows the detected revision, Standard/HQ Audio identity and selected Enhanced compatibility profile.

On first launch with each non-English ROM language, an animated dialog offers English or that language in its native spelling and shows the detected translation revision. Confirmation briefly explains **Quick Menu > System > Language** in the chosen language. Choices are remembered per language across Standard/HQ ROMs; Automatic (ROM) respects these remembered choices, while a manual Language override takes precedence. English ROMs do not prompt.

The original English Standard installation keeps its legacy battery save and states. Every other identity, including English HQ Audio, keeps all progress beneath `ux0:data/mother3/variants/<manifest-id>/`: `mother3-gpsp.sav`, its backups, and `states/`. Preferences remain shared in the root `settings.dat`. Changing ROMs does not import saves or checkpoints from another variant; manual battery-save portability is not promised. State containers check the detected ROM identity, BIOS, pinned core, format and checksum. Existing English state formats remain valid.

All sixteen variants passed host boot, sampled exploration, sunflower, pause, encounter/battle and state tests. See [the compatibility matrix](gpsp-native/MULTILINGUAL_COMPATIBILITY.md) for scope and outstanding physical Vita checks. HQ Audio is a ROM patch property, not an application switch. Its changes can affect game RNG, so identical Standard/HQ input streams need not produce identical battles. No frontend audio or guest timing changes were introduced.

**Standard ROMs are recommended for the smoothest Vita gameplay.** HQ Audio remains supported in all eight languages, but physical testing shows reduced performance, stuttering and audio interruptions. HQ ROMs display a localized warning once per launch, after any first-time language choice and before gameplay or auto-resume. Choose **Continue Anyway** to play, or **Exit Game** to close safely and replace your ROM yourself. Standard ROMs do not show this warning. This update uses the stable v2.2 gpSP runtime; the experimental HQ cache optimization is not included.

The warning defaults to **Exit Game — Recommended** and keeps **Continue Anyway** available through both controller and touch. It explains the limitations in my own words, uses lighter typography and hides the FPS overlay while open. Held startup inputs cannot accidentally confirm it. Exiting here does not create a checkpoint or overwrite battery-save progress.

## Menu sounds

**Quick Menu > Sound > Confirmation Sound** offers **Original** (`yes.mp3`, default) and **Alternate** (`confirm.mp3`). Switching previews the selected sound and saves the preference. Older settings migrate to Original; Restore Defaults also selects Original. Sound-effect enable/volume settings still apply to previews.

- Navigation and value adjustments: the existing `yes.mp3` sound, unchanged.
- Cross or touchscreen confirmation: Original or Alternate, according to the setting.
- Cancel/back: `no.mp3`.
- Opening the quick menu: `pause.mp3`.
- Background music: `menutheme.mp3`.

The alternate sound includes its latest supplied volume without normalization. Existing low-latency audio output and hardware-buffer ownership are preserved.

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

New installations and **Restore Defaults** use 100% Game Volume, Menu Music Volume and Sound Effects Volume, with Fast-forward Volume at 65%. Existing saved volume preferences are preserved.

**Sound > Fast-forward Audio** selects Accelerated or Muted. Accelerated is the default and plays faster, higher-pitched audio using filtered resampling adapted to achieved speed. Its separate volume defaults to 65% of normal game volume. Muted disables gameplay audio only during fast-forward. Ordinary gameplay audio and timing are unchanged. No mandatory overclocking is used.

## Auto-resume and saves

Numbered manual loads ask **“Load this save state? Your current unsaved progress will be lost.”**, with **Cancel** selected first. **Load State > Confirm Before Loading**, below the five slots, defaults to On and remembers your choice. Successful manual loads return to the main quick menu with gameplay still paused; choose Resume when ready. Quick-load keeps its own confirmation, and auto-resume behaviour is unchanged.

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

Normal and Enhanced modes, fullscreen and 3x scaling, Integrated and Overlay menus, animated cinematic/menu borders, battle widescreen and environmental rendering fixes are retained. Enhanced and fullscreen remain the defaults. Display offers Off, LCD3x, zFast LCD, Sharp Bilinear and Scale2x, combinable GBA color correction and shader intensity. Retained shader IDs are unchanged. Removed xBR 2x Fast, Bicubic and CRT Easymode preferences migrate to Off without changing other settings.

**Display > GPU Boost** offers Ask (default), Automatic and Off. Hardware-tested recommendations are 166 MHz for LCD3x and 222 MHz for Scale2x. Ask shows current/recommended frequencies and a battery-life warning; choose **Keep current clock** to use the shader without boosting. The same policy applies to touch shortcuts and saved shader preferences. Higher clocks can reduce battery life; CPU, BUS and XBAR clocks are never changed.

Only verified, application-owned GPU changes are restored when changing shaders/policy, suspending or exiting. Externally configured higher clocks are preserved. A different clock reported by a clock-management plugin causes the application to relinquish ownership, without repeatedly overriding it. Ownership is checked against the last verified frequency; VitaSDK does not identify the source of an equal-frequency external write. Ask prompts again after resume; Automatic re-applies on resume unless an external override was observed. GPU calls and return-value semantics follow the [VitaSDK Power API](https://docs.vitasdk.org/group__ScePowerUser.html).

## Known limitations

- HQ Audio can run well below full speed and stutter; use Standard ROMs for the best experience.
- 5x fast-forward is not guaranteed. Some scenes or heavier shaders can still stutter.
- Some scenes retain original framing, and widescreen margins may have scene-specific artifacts.
- Save states require the supported ROM, BIOS and pinned gpSP state format; compatibility with other gpSP versions is not assumed.
- Suspend checkpointing is best-effort. Keep normal in-game saves and backups.
- Automatic diagnostics are written to `ux0:data/mother3/gpsp-native.log`.

See the [v2.3 Christmas release notes](RELEASE_NOTES_v2.3.md), [build instructions](gpsp-native/README.md), [credits](CREDITS.md) and [GPL-2.0 license](COPYING). The release includes the matching corresponding-source archive. Included media and artwork retain their respective authors' rights; their inclusion does not relicense them under the GPL.
