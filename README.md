# Kivren Core

Kivren Core is an extensible native C++ foundation for mods and modding tools
for Dawn of War: Definitive Edition. Its first features focus on faster menu
loading and optional UI components. DoW: Rewired demonstrates those features.

## Current features

- **Skirmish:** preloads and caches the map catalogue so opening the menu does
  not have to rebuild the list each time.
- **Army Painter:** reads preview assets ahead of time and reuses cached
  commander appearances to reduce loading delays.
- **Optional UI:** the map search field and loading spinner are used only when
  the mod supplies the corresponding widgets.

## Compatibility and mod integration

Kivren uses the module the game actually mounted, including after selection
through **Mods**. It does not choose features by a mod's name. On the verified
game build, a compatible module that sets `DllName = Kivren` gets the offline
Skirmish catalogue cache. By default, the first visit builds the catalogue
and subsequent visits reuse it. Leaving the mod clears the snapshot.

For user-installed profiles under DoW's AppData Mods directory, add this to
the active module's own `.module` file to move catalogue work to activation:

```ini
[kivren]
PrewarmMaps = 1
```

Search requires the `editKivrenMapSearch`, `btnKivrenClearSearch` and
`artKivrenSearchHint` widgets for the full integration. Army Painter
preview read-ahead and appearance reuse are enabled when the active
user-installed profile has its own `PainterAssets.tsv` and `Mod/Data`
overlay. For the animated spinner, its screen also needs `artKivrenSpinner`,
`txtKivrenLoadingModel` and the stock `custPreviewDisplay`, and the mod must
supply `art/ui/textures/kivren_spinner_00.tga` through `kivren_spinner_11.tga`.
DoW: Rewired is a working example, not a dependency.

The separate native appearance experiment still requires its explicit test
profile. It does not enable Army Painter optimization for other profiles.

## Diagnostics

Logs are written directly to `.kivren/` beside the game executable. If that
location is not writable, Kivren tries `%LOCALAPPDATA%/Kivren/`. If neither
location is writable, features continue without file logging.

## Roadmap

- **Mod compatibility:** Let other mods opt in with `DllName = Kivren` without
  replacing their UI. Document which mods and game versions have been tested.
- **Configuration and examples:** Provide defaults that work without extra
  setup. Extend the optional `[kivren]` settings and document further UI examples.
- **Stability:** Disable only the affected feature when its requirements are
  not met, fall back to stock behavior, and limit cache memory usage.
- **Diagnostics and performance:** Record loading timings and cache hits.
  Compare startup, first-open, and repeat-open timings to reduce delays
  without just moving them to another screen.
- **Beyond the UI:** Investigate resource loading and performance in other
  parts of the game, and build reusable tools that mod authors can adopt
  independently of Rewired.

## Source layout

- `src/main.cpp`: DLL entry point; leaves the stock game interface in place.
- `src/core/`: launch configuration and feature startup order.
- `src/engine/dowde/`: game version checks, native layouts and UI export names,
  plus the game-facing bindings for preview and appearance.
- `src/modules/catalogue/`: map catalogue prewarm, cache and file watcher.
- `src/modules/search/`: text matching and the optional map search widget.
- `src/modules/preview/`: cancellable file read-ahead and model reveal.
- `src/modules/appearance/`: commander appearance cache, invalidation and
  scene lifetime tracking.
- `src/modules/loadingIndicator/`: spinner frames and preview widget visibility.

The background worker reads files only. Native models and widgets stay on the
game thread. Layouts and offsets are specific to the verified game binaries;
they are not tuning parameters.

## Build

With Zig 0.15.2 on PATH, run this from the repository root in PowerShell:

```powershell
.\build.ps1
```

If Zig is not on PATH, pass `-Zig` with the full path to `zig.exe`. The output is `build/Kivren.dll`. The script never deploys to the game.
`dist/Kivren.dll` is the previously shipped binary.
