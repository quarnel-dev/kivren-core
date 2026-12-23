# Diagnostics and performance measurements

Kivren writes logs locally. No logs are uploaded automatically.

## Logs

The primary location is `.kivren/Logs/` next to `W40k.exe`. If that directory is not writable, logs can go under `%LOCALAPPDATA%/Kivren/Logs/`.

| File | Purpose |
| --- | --- |
| `Performance.log` | Readable activation, catalogue and match timings and resource counts |
| `Errors.log` | Significant feature failures and cache errors (created when an event occurs) |
| `Activation.log` | Resource-source setup, activation-cache activity and fallback |
| `Match.log` | Match phase markers, read-ahead and resource counters |
| `ModuleLifetime.log` | Active-module setup, shutdown and teardown |
| `Kivren-catalogue.csv` | Detailed map catalogue timings |
| `PainterPreview.log` | Preview asset preparation |
| `PainterScene.log` | Appearance and scene diagnostics |

Individual logs are created when their features run. The absence of an Errors.log is not evidence that every mod path was optimized. The game's own warnings.log remains useful for crashes and script errors.

## Interpret timing results

Activation timing starts at the resource mount and ends at the observed player-profile marker; it is not total time from clicking Play in Steam. Match loading stages are taken from the game log. Missing phase markers are reported as incomplete, rather than producing estimated stage times.

Match.log counters describe resource activity, not elapsed loading time. For example, `ahead` and `used` count prepared and consumed resources, while `arc_us` is accumulated foreground archive read time. See the [match implementation notes](../src/modules/match/README.md).

## Compare performance

See [performance benchmarks](benchmarks.md) for reference results.

For a reproducible A/B comparison, use the same game and mod versions, hardware, map, factions, player slots, paint schemes and game rules. Define which cache state is being measured:

- First activation or first match with no generated Kivren cache.
- New game process with an existing Kivren cache.
- Repeat match in the same game process (Play Again).

Windows also caches file data independently, so record whether its filesystem cache was cold or warm. Keep the condition identical on both sides. A repeat match in the same process is not comparable to a cold launch. Repeat runs and report the median and individual outliers.

Use the same start/end markers on both sides. Report the descriptor's VFS and PrewarmMaps values, the game build and exact Kivren version with the results. VFS = 0 disables the resource optimization, not every Kivren feature; for a stock comparison, use the original mod descriptor without Kivren.

### Match benchmark scenario

Burial Grounds (8 players), one human and seven AI players, Easy AI, automatic teams (2).

- Ultimate Apocalypse 1.89.55b: fixed starting locations; Space Marines (Black Templars, Amber Foxes), Chaos Space Marines (Black Legion, Alpha Legion), Orks (Evil Sunz, Bad Bonez), Imperial Guard (Cadian 101st Armoured, Cadian 110th Shadow).
- Unification 7.3.8: random starting locations; Space Marines (Black Templars), Harlequins (Black Humour), Salamanders (default), Eldar (Ulthwe), Death Guard (Death Guard Legion), Fallen Angels (default), Raven Guard (default), Tyranids (Behemoth).

Use the timestamps in `warnings.log`: restart to player-profile marker for activation; `GAME -- Shutdown play` to `GAME -- Local player (...) finished loading` for matches. Report at least three runs per condition and their median. Calculate time reduction as `(1 - optimized / baseline) × 100%`.

## Report a problem

Include the game and Kivren versions, mod version, reproduction steps and relevant entries from Performance.log, Errors.log and the corresponding detailed log. For a match issue, include the map, factions and rules. Review files for personal paths or other private information before sharing them.
