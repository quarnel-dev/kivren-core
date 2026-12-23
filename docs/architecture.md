# Architecture

Kivren is a native C++ module loaded through DoW DE's existing DLLName mod mechanism. Its exported interface forwards the stock DXP3Mod interface and version information. Native features apply only when the module is selected and its game-build checks pass.

## Source layout

| Directory | Responsibility |
| --- | --- |
| `src/core/` | Active mod lifecycle, configuration and diagnostic logs |
| `src/engine/dowde/` | Game-build checks, native bindings and engine-specific layouts |
| `src/modules/activation/` | Resource source wrapping and activation timing |
| `src/modules/catalogue/` | Offline map-list caching and invalidation |
| `src/modules/search/` | Map search, player-count filtering and random selection |
| `src/modules/skirmish/` | Slot switching and rematch role handling |
| `src/modules/match/` | Match demand loading, resource prediction, caching and telemetry |
| `src/modules/preview/` | Army Painter preview read-ahead and presentation |
| `src/modules/appearance/` | Appearance reuse and asset invalidation |
| `src/modules/loadingIndicator/` | Optional preview animation |
| `src/vfs/` | VFS inventory, KMC2, SGA index and resource reads |

## Lifecycle and ownership

The stock game creates and mounts its data source. Kivren can wrap the applicable source, delegating operations outside supported read paths back to the stock reader. It does not alter original files or replace the engine's responsibility for registering resources.

The game owner thread keeps ownership of native UI and streams. Background workers operate on file data, not game Lua state or render objects. The match service publishes prepared data only under bounded memory policies and source/integrity checks.

On mod shutdown, Kivren releases its UI bindings, restores owned callbacks, stops resource workers and lets the game follow its stock shutdown path. A safety reference prevents unloading the DLL while its code may still be reachable.

Game addresses and native exports are version-specific implementation details, not a stable modder API. The supported integration points are the [module settings](configuration.md) and [screen/asset contract](modding.md).

For deeper match-loader internals and its compatibility limitations, see [match implementation notes](../src/modules/match/README.md).
