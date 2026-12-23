# Match resource loading

The match loader belongs to the active mod. It runs inside the existing module loaded through `DllName`. It reuses the activation volume and keeps the game responsible for stream ownership, team colours, Lua execution and resource registration.

## Configuration and cache

Set `VFS = 0` under `[kivren]` to use the normal disk path. No external pack builder or codec DLL is required. Zstandard 1.5.7 is linked into Kivren. SGA decompression uses the game's loaded zlib-ng2 library.

The default persistent location is `.kivren/Cache/Resources/v1/` in the game directory. The loader stages eligible loose assets in RAM and commits immutable `K81-*.krc` segments after successful loading. The shared disk budget is 4 GiB across profiles. An existing legacy package still counts against that budget. Eviction targets cold, recognized segments whose contents match their filename. A directory containing unrelated files can exceed the budget.

A cache key includes the profile, source position, normalized path, file ID, size, change time and last write time. Entries use Zstd level 3 and a digest over the key and content hash. Corrupt or outdated entries fall back to source data. Archive payloads, maps and team paint files are excluded from persistent storage. The existing UA8 legacy profile and segment naming are preserved for compatibility.

## Ownership and phases

1. The activation layer passes the mod descriptor, game directory and data root directly to `Loader`. A mod with an archive-backed Data folder can use the match path without an attrib volume.
2. The owner thread polls phase markers in warnings.log. The service thread resolves the profile, constructs the session and publishes it only after indexing. A lobby worker may collect icon resources while input is idle. Match start stops that worker.
3. During Models, the owner reads requested files, groups nearby model and texture spans when I/O is slow and retains unique WHE inputs up to 32 MiB.
4. Applying Team Colours freezes the WHE list. The service thread parses references using its own archive handle. It groups at least two records in one archive with gaps up to 64 KiB and a maximum span of 1 MiB. The first pass collects effects and sounds. Literal texture references from Lua form the second pass. Input and output of the archive prefetch each have a 96 MiB limit.
5. Precaching Events stops new speculative work. A ready payload can be consumed once. If the lock is busy or the resource is missing, the owner continues through normal demand loading. Icon groups have their own memory limit. WTP requests stay with the game.
6. Sim-Vis or the loading completion marker closes the session. The service saves eligible loose entries only for a valid, successful session. Shutdown joins the workers. No game stream or Lua state is passed to a worker.

## Code map

| Concern | Files |
|---|---|
| Volume integration | `../activation/volume.cpp`, `../activation/moduleConfig.hpp` |
| Phase markers and owner thread | `demandLoader.hpp/.cpp` |
| Worker lifetime and source selection | `runtime.hpp/.cpp`, `session.hpp/.cpp` |
| Mod paths, archive index and loose data | `profile.hpp/.cpp`, `source.hpp/.cpp` |
| SGA v2 and file metadata | `../../vfs/sgaArchive.hpp/.cpp`, `../../vfs/demand.hpp/.cpp` |
| Cache format and eviction | `resourceCache.hpp/.cpp` |
| Read grouping and prediction | `modelBlocks`, `iconBlocks`, `eventPreloader`, `links.hpp`, `icons.hpp` |
| Counters | `telemetry.hpp/.cpp` |

SGA support is limited to the validated mount layout in `profile.cpp`. Conflicts within the mod always fall back to the game. For a dependency overlap, the owner compares the engine's read-mode source ID with three paths exclusive to the candidate archive in the indexed profile. Any missing ID, disagreement or loose override rejects the candidate. Event preparation may read candidates speculatively. The owner checks selection before consuming them. The check assumes a complete mount inventory and stable archive contents. Third-party mounts outside the profile are unverified. Dependency archives are used for overlap checks only; Kivren never serves their payloads. The CRC check runs before publishing an archive payload.

## Diagnostics and tests

Read `Match.log` in `.kivren/Logs/` (or `%LOCALAPPDATA%/Kivren/Logs/`). `Performance.log` contains the human-readable stage durations and resource counts; `Errors.log` records significant failures. The `summary` line reports cumulative counters. Compare `ahead` with `used` to see how many prepared resources the game consumed. `whe_bytes` counts unique WHE input. `fetch_bytes` includes the gaps read between entries. `arc_us` is accumulated foreground archive time. It does not measure total phase duration.

Build in the default output directory, then run `tests\run.cmd` from the project root. The test uses a temporary fixture under `build/tests` and does not require the game. It exercises phase markers, deduplication, path filtering, SGA checksums and overlap fallback, cache isolation, invalidation, and repair of a damaged segment header. The cache test requires enough free memory for the production staging policy.
