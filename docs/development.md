# Building and testing

## Requirements

- Windows x64
- Zig 0.15.2
- Visual Studio Build Tools with MSVC x64 and a Windows SDK

From the repository root in PowerShell:

```powershell
.\build.ps1
```

The default output is `build/Kivren.dll`. If Zig is not on PATH, provide its full path:

```powershell
.\build.ps1 -Zig "C:\path\to\zig.exe" -OutputDirectory "build\release"
```

The returned file hash identifies the resulting DLL. Use the same DLL for all tests.

## Tests

After building:

```powershell
.\tests\run.cmd
```

If using a custom build output directory, pass it to the test command:

```powershell
.\tests\run.cmd build\release
```

The tests use temporary fixtures under the build output directory and do not require the game. They cover match phase markers, path and archive checks, cache identity, invalidation and damaged-cache repair, as well as map-filter logic. These tests complement rather than replace in-game validation.

For an in-game smoke test, activate a mod, open Skirmish, start a match, return from the match and deactivate the mod. Repeat with representative loose-data and archive-backed mods and check for errors in the diagnostics.

## Distribution

Kivren Core is licensed under [MPL-2.0](../LICENSE). Include the license in the release and provide access to the corresponding source code.

Kivren links Zstandard 1.5.7 statically. Include the [Zstandard license](../third_party/zstd/LICENSE) when distributing the DLL. The game's zlib-ng library is used for KMC2 and supported SGA reads; no separate codec DLL needs to be packaged.

Do not ship generated caches, build intermediates, private diagnostic histories or the game's original binaries as part of the Kivren Core distribution.


## Documentation

Edit Markdown under `docs/`, the layout in `tools/docs-template.html`, and the interaction code in `tools/docs-script.js`. Use PowerShell 7 from the repository root to regenerate the standalone HTML edition:

```powershell
.\tools\build-docs.ps1
```

Open `docs/index.html` directly in a browser. No HTTP server or internet connection is required.
