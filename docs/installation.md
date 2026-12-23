# Installation and compatibility

Kivren Core is a native Windows x64 module for Dawn of War: Definitive Edition (DoW DE). It is loaded through the game's existing mod interface, not by an external injector. It does not replace the game executable or the stock DXP3Mod.dll.

## Install

1. Close the game.
2. Place `Kivren.dll` in the game directory next to `W40k.exe`.
3. Back up the target mod's `.module` descriptor. In its existing `[global]` section, set `DllName = Kivren`:

   ```ini
   [global]
   DllName = Kivren
   ```

   Keep the other descriptor entries, including the mod's data paths and dependencies.
4. Launch the game normally and select the mod in the Mods menu.

This is an opt-in change to an individual mod. Do not edit the base game's module descriptor. If a mod already requires a custom native DLL, replacing its DllName may remove that DLL's functionality; compatibility must be established separately.

## Compatibility

Version 0.3.0 was tested on DoW DE 2.11.1.1 (Windows x64), including Ultimate Apocalypse, Unification and DoW: Rewired in offline Skirmish. Native bindings are specific to the game build; incompatible bindings are skipped rather than blindly installed.

Features depend on the mod layout. Archive compression, resource priority, unsupported mounts and custom screens can affect which optimizations are available. The map catalogue and slot switching are designed for offline Skirmish. Full online matches and campaigns have not been comprehensively tested.

## Disable or uninstall

- To disable only the VFS optimization, set `VFS = 0` under `[kivren]` in the mod descriptor. Other compatible features remain available.
- To remove Kivren from a mod, close the game and restore that mod's original `DllName` value (or restore its backed-up descriptor).
- Remove `Kivren.dll` only after no installed mod needs it. Generated cache files can be removed separately; see [caching](caching.md).

See [configuration](configuration.md) for all user-facing options, and [diagnostics](diagnostics.md) if a feature appears inactive.
