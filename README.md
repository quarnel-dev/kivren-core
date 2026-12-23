# Kivren Core

Kivren Core is a native C++ module for Dawn of War: Definitive Edition. It adds performance improvements and integration points for mods without modifying the game executable.

See the [documentation](docs/README.md) for installation, configuration, mod integration and technical details.

## What it does

- **Mod activation:** VFS caches loose RGD data so compatible mods load faster on later activations.
- **Skirmish:** caches the offline map list, including mod maps. Mods can move the initial catalogue build to activation so the list is ready on first open. In an offline lobby, use **Move to this slot** in a computer player's dropdown to swap places without losing your faction or paint scheme.
- **[Match loading](src/modules/match/README.md):** Kivren groups reads from supported SGA archives, prepares effects and audio in memory, and automatically caches eligible loose resources for later matches.
- **Army Painter:** compatible mods can read preview files ahead of time and reuse commander appearances.
- **Optional UI:** mods can add map search and an animated loading indicator for model previews. Neither is required for the Skirmish cache.

## Quick start

1. Close the game and place `Kivren.dll` next to `W40k.exe`.
2. In your mod's `.module` file, set `DllName = Kivren` under `[global]`. If the mod depends on its own native DLL, don't replace that DLL entry without checking compatibility first.
3. Start DoW DE normally and activate the mod from **Mods**.

By default, Kivren builds the offline Skirmish map list during mod activation. Leaving the mod clears the in-memory map list. The resource cache persists across sessions.

## Compatibility

- The Windows x64 build of DoW DE **2.11.1.1** was used for testing. Native bindings are specific to the game build and are skipped if their version checks fail.
- The offline map cache does not require custom screens. Map search and the animated indicator require compatible widgets supplied by the active mod.
- Full online matches have not been verified.

## Optional integration

VFS is enabled by default for supported mods. Set `VFS = 0` under `[kivren]` in the mod’s `.module` file to use the stock file system for activation and match loading.

Kivren stores eligible loose match resources in `.kivren/Cache/Resources/v1/` next to the game executable. All mods share a 4 GiB disk budget for this cache. Maps and SGA payloads stay out of the disk cache. See [match loading](src/modules/match/README.md) for archive compatibility and fallback rules.

For large map packs, set `PrewarmMaps = 0` under `[kivren]` to build the map
list when Skirmish first opens instead of during mod activation.

- **Map controls:** add the optional search and clear widgets, the native player-count selector, or the random-map button to the Skirmish setup screen. See the [map controls integration example](examples/map-controls/README.md) for a ready-to-copy screen fragment and texture assets.
- **Army Painter:** optional integration for user-installed mods; place the loading indicator textures in the mod's `Mod/Data` overlay.
- **Animated loading indicator:** the screen needs `artKivrenSpinner`, `txtKivrenLoadingModel` and the stock `custPreviewDisplay`. Supply frames `kivren_spinner_00.tga` through `kivren_spinner_11.tga` under `art/ui/textures/`.

## Diagnostics

Logs live in `.kivren/Logs/` next to `W40k.exe`, with `%LOCALAPPDATA%/Kivren/Logs/` as a fallback. They are local files and are never uploaded automatically.

- `Performance.log`: readable catalogue, activation and match timings and resource counts.
- `Errors.log`: important feature failures and cache errors, created when such an event occurs.
- `Activation.log`, `Match.log`, `ModuleLifetime.log`, `Kivren-catalogue.csv`, `PainterPreview.log` and `PainterScene.log`: detailed module diagnostics, generated when the respective feature runs.

Activation timing starts at the resource mount and ends when Kivren observes the player-profile marker; it is not the full game startup time. Match stage durations come from the game log; missing markers are reported as incomplete rather than estimated.

## Roadmap

- Investigate simulation bottlenecks in large battles while preserving gameplay behavior and determinism.
- Improve Army Painter model loading and resource preparation through VFS.
- Extend VFS support to more resource types and archive layouts, including first-load performance.
- Improve diagnostics, compatibility checks and resource limits.

## Build

Install Zig 0.15.2 and Visual Studio Build Tools with MSVC x64 and a Windows SDK. Run from the repository root in PowerShell:

```powershell
.\build.ps1
```

If Zig is not on PATH, pass `-Zig` with the full path to `zig.exe`. The default output is `build/Kivren.dll`. Use `-OutputDirectory` to change it. Run `tests\run.cmd` after building, passing the same output directory if you chose a custom one.

Kivren links Zstandard 1.5.7 statically. Include the [Zstandard license](third_party/zstd/LICENSE) when distributing the DLL.

## License

Kivren Core's original source code and documentation are licensed under the [Mozilla Public License 2.0](LICENSE).

The corresponding source code is available in this repository. When distributing the DLL, include the license and provide access to the corresponding source.

Third-party components retain their own licenses. Zstandard is distributed under its [BSD license](third_party/zstd/LICENSE). No rights to Dawn of War or third-party game assets are granted by the Kivren Core license.

_Made with ❤️ by Quarnel_
