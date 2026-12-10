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

## Compatibility

DoW: Rewired demonstrates the full set of current features. On the verified
game build, the offline Skirmish cache can run without Rewired assets. It
checks which mod the game actually mounted, so selecting a mod that loads
Kivren through **Mods** does not require a separate launcher. The first
Skirmish visit builds the list; later visits can reuse it. Leaving the mod
clears the snapshot and the base game uses its normal catalogue path.
This in-game activation was checked on a separate War Unbound profile.
It does not enable the optional Rewired UI or Army Painter features.

Map search, the spinner, preview read-ahead, and the multi-race appearance
cache remain Rewired features. A separate Ultimate Apocalypse test profile
also reuses an unchanged appearance on Back with the mod's own UI and assets,
without a `PainterAssets.tsv` file. After a race change or when the appearance
cannot be matched, the game loads the model and colors as usual. This test
does not enable the Army Painter optimization for other mods by default.

The same test profile can opt into retaining one previous commander
appearance per scene with `KIVREN_TEST_RETAIN_LOOKS=1` for that launch.
Returning to a previously displayed race with the same model and scheme can
skip repainting. This does not preload a new model: the first visit to a
race still uses the stock model path. The opt-in is for testing only.

## Diagnostics

Logs are written directly to `.kivren/` beside the game executable. If that
location is not writable, Kivren tries `%LOCALAPPDATA%/Kivren/`. If neither
location is writable, features continue without file logging.

## Roadmap

- **Mod compatibility:** Let other mods opt in with `DllName = Kivren` without
  replacing their UI. Document which mods and game versions have been tested.
- **Configuration and examples:** Provide defaults that work without extra
  setup. Verify that DoW accepts an optional `[Kivren]` section in `.module`
  files, and document how to integrate a custom search field or spinner.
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
