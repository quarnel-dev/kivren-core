# Kivren Core

Kivren Core is a native C++ module for Dawn of War: Definitive Edition. It adds performance improvements and integration points for mods without modifying the game executable.

## What it does

- **Skirmish:** caches the offline map list, including mod maps. Mods can move the initial catalogue build to activation so the list is ready on first open.
- **Army Painter:** compatible mods can read preview files ahead of time and reuse commander appearances.
- **Optional UI:** mods can add map search and an animated loading indicator for model previews. Neither is required for the Skirmish cache.

## Quick start

1. Close the game and place `Kivren.dll` next to `W40k.exe`.
2. In your mod's `.module` file, set `DllName = Kivren` under `[global]`. If the mod depends on its own native DLL, don't replace that DLL entry without checking compatibility first.
3. Start DoW DE normally and activate the mod from **Mods**.

By default, the first visit to offline Skirmish builds the map list and later visits can reuse it. Leaving the mod clears the cache.

## Compatibility

- The Windows x64 build of DoW DE **2.11.1.1** was used for testing. Native bindings are specific to the game build and are skipped if their version checks fail.
- The offline map cache does not require custom screens. Map search and the animated indicator require compatible widgets supplied by the active mod.
- Full online matches have not been verified.

## Optional integration

For a mod installed at `%APPDATA%\Relic Entertainment\Dawn of War\Mods\<mod>`, add this section to `<mod>.module` in that folder:

```ini
[kivren]
PrewarmMaps = 1
```

This moves the map list build to mod activation. Set it to `0` or omit it to keep the default behavior. Larger map packs may take longer to activate with prewarm enabled.

- **Map search:** add `editKivrenMapSearch`, `btnKivrenClearSearch` and `artKivrenSearchHint` to the Skirmish setup screen.
- **Army Painter:** provide `PainterAssets.tsv` next to the `.module` file and a `Mod/Data` overlay in the same mod folder.
- **Animated loading indicator:** in addition to the Army Painter assets, the screen needs `artKivrenSpinner`, `txtKivrenLoadingModel` and the stock `custPreviewDisplay`. Supply frames `kivren_spinner_00.tga` through `kivren_spinner_11.tga` under `art/ui/textures/`.

## Diagnostics

Logs live in `.kivren/` next to `W40k.exe`, with `%LOCALAPPDATA%/Kivren/` as a fallback.

## Roadmap

- Profile heavy mods from activation to a ready main menu, then optimize the stages that take the most time.
- Improve timing logs and show why an individual feature was skipped.
- Expand testing across mod layouts, campaigns and multiplayer; tighten resource limits and fallback behavior.
- Investigate resource loading beyond menus, including loading into large matches.

## Build

With Zig 0.15.2 on PATH, run from the repository root in PowerShell:

```powershell
.\build.ps1
```

If Zig is not on PATH, pass `-Zig` with the full path to `zig.exe`. The script writes `build/Kivren.dll` and does not install it.

_Made with ❤️ by Quarnel_
