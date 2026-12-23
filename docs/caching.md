# VFS and resource caches

Kivren's virtual file system (VFS) accelerates resource access for supported mod layouts. It is integrated into the active mod's resource path, not a replacement for Windows' filesystem. The game still owns its resource streams, gameplay state and rendering.

## Cache locations

Paths below are relative to the game directory.

| Location | Content | Lifetime |
| --- | --- | --- |
| `.kivren/Cache/Mods/v2/` | KMC2 mod-activation cache (`.kmc` files) | Persistent |
| `.kivren/Cache/Resources/v1/` | Match resource cache (`.krc` segments) | Persistent |
| In memory | Offline map catalogue, match read-ahead and transient prepared data | Active mod or loading session |

Activation cache files may use `%LOCALAPPDATA%/Kivren/Cache/Mods/v2/` when the game directory is not writable. The match resource cache uses the game directory. Diagnostic logs are separate from caches.

## Mod activation: KMC2

On supported layouts with loose attribute RGD files, Kivren indexes the data and builds a compressed cache automatically. KMC2 is the on-disk format signature; the file extension is `.kmc`. Blocks are 1 MiB before compression and use the game's zlib-ng codec. Inventory, index and block digests are used to detect outdated or damaged data.

On later activations, the cache supplies eligible RGD bytes without opening every individual file for its contents. Unsupported data continues through the normal game filesystem. Mods with archived RGD data do not necessarily receive the same activation speedup as loose-RGD mods.

An existing valid cache is not required to activate the mod. Cache creation can make the first run slower than repeat runs. Do not distribute generated KMC2 files as a required part of your mod.

## Match loading

The match loader can work on a supported archive-backed Data layout even when there is no loose attrib volume. It groups nearby SGA reads and prepares eligible effects, audio, textures and icons during loading. It also learns eligible loose resources and writes compressed persistent segments after a successful match loading session.

The resource cache:

- Uses Zstandard level 3 for loose resource payloads.
- Validates source identity and metadata, and checks cached payload integrity.
- Excludes maps, team paint data and SGA payloads from persistent storage.
- Shares a 4 GiB disk budget across mod profiles. Cold recognized segments may be evicted to make room; unrelated files are not managed by the eviction policy.

Supported SGA data is read from existing archives, not copied wholesale to a new persistent package. Read-ahead is bounded in memory and prepared data is used only when selection and integrity checks succeed. Conflicts, unsupported layouts and unavailable data fall back to the game. This preserves resource priority for the validated layouts; arbitrary third-party mounts have not been verified.

For the phase sequence, ownership rules and source compatibility checks, see [match implementation notes](../src/modules/match/README.md).

## Clear the caches

Close the game first. Delete generated cache files from the relevant versioned cache directory (including the activation fallback directory if used). Do not remove the mod's original RGD files, SGA archives or save/profile data. Preserve any logs you want to use for troubleshooting.

The caches are rebuilt when eligible data is encountered again. Removing them does not uninstall the mod. Restarting the process, clearing Kivren's persistent cache, and clearing the Windows filesystem cache are three different operations.

Set `VFS = 0` in the active mod's `[kivren]` section to disable both activation and match VFS optimizations without deleting caches.
