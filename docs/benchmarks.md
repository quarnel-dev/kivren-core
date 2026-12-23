# Performance benchmarks

Dawn of War: Definitive Edition 2.11.1.1 • Kivren Core 0.3.0

**Test system:** Ryzen 5 7500F, GeForce RTX 4070, 16 GB RAM, Windows 11, SATA HDD (Toshiba HDWD110).

## Mod activation

Ultimate Apocalypse 1.89.55b, 0.3.0 RC. Same DLL, existing KMC2 cache, Windows standby list cleared before every run.

| Run | VFS OFF | VFS ON | Reduction |
| --- | ---: | ---: | ---: |
| OFF → ON | 24.79 s | 5.04 s | 79.68% |
| ON → OFF | 24.25 s | 5.31 s | 78.10% |
| **Mean** | **24.52 s** | **5.17 s** | **78.90%** |

Timing: restart to player-profile marker. Both pairs had identical data CRCs.

## Match loading: 4v4

Burial Grounds, existing Kivren resource cache, integrated 0.3.0 build.

| Mod | Preparation | Models | Team colours | Events | Total |
| --- | ---: | ---: | ---: | ---: | ---: |
| Ultimate Apocalypse 1.89.55b | 7.28 s | 16.74 s | 31.78 s | 35.66 s | **92.62 s** |
| Unification 7.3.8 | 5.49 s | 29.87 s | 21.21 s | 61.39 s | **121.22 s** |

Timing: Shutdown play to Local player finished loading. Total includes final initialization. Single runs; no matched stock baseline.

## Match loading: 1v1

Final build (`89c7870`), existing Windows and Kivren caches.

| Mod | Map | Activation | Map list | Match |
| --- | --- | ---: | ---: | ---: |
| Ultimate Apocalypse | Close Quarters | 12.11 s | 1.67 ms | 52.98 s |
| Unification | Ancient Jungle | 19.59 s | 1.62 ms | 54.28 s |
| DoW: Rewired | Close Quarters | 3.78 s | 0.81 ms | 19.68 s |
| DoW: Rewired, Play Again | Close Quarters | — | — | 6.89 s |

Offline smoke tests, not A/B comparisons.

See [benchmark methodology](diagnostics.md#compare-performance) to reproduce the measurements.
