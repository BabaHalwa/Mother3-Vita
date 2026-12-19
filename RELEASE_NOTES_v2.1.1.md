# Mother 3 v2.1.1 ? Widescreen Stability Update

- Corrected the Chapter 6 sunflower sky: only its sky layer expands horizontally, preserving the proportions of flowers, scenery and characters.
- Improved scenery continuity during scrolling, including sparse foreground updates across tile boundaries.
- Fixed repeated narrow/wide border oscillation during normal exploration. Temporary renderer readiness changes no longer trigger cinematic framing; genuine cutscenes and menus retain their animated borders.
- Improved automatic, asynchronous widescreen transition diagnostics.

This release includes the hardware-tested fixes. All v2.1 features, approved media, artwork and shaders are preserved. The title ID remains `M3VT00007`; install over the existing application to retain saves, save states and settings. Vita APP_VER is `02.11`.

Bring your own English v1.3a MOTHER 3 ROM and GBA BIOS in `ux0:data/mother3/`. Neither is included. Occasional stuttering and existing experimental widescreen limitations may still occur.

The VPK is accompanied by its GPL corresponding-source archive, pinned dependencies, modifications, build scripts and required notices.
