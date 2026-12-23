# Kivren Core

Kivren Core is a native C++ module for Dawn of War: Definitive Edition. It improves mod activation, match loading and offline Skirmish, and provides optional interface integration points for mods.

This documentation covers version 0.3.0.

## Getting started

- [Installation and compatibility](installation.md): load Kivren alongside an existing mod.
- [Module configuration](configuration.md): select which optimizations are enabled.
- [Skirmish and Army Painter](features.md): use the new in-game features.

## Mod development

- [Screen and asset integration](modding.md): add the supported controls to your own screens.
- [Integration examples](examples.md): copy configuration and example screens into a mod.
- [VFS and resource caches](caching.md): understand persistent caches, read-ahead and fallback.
- [Architecture](architecture.md): see the module layout and lifecycle.
- [Match loader](../src/modules/match/README.md): read the implementation notes on match loading.

## Maintenance

- [Diagnostics and performance measurements](diagnostics.md): interpret logs and compare loading times.
- [Performance benchmarks](benchmarks.md): recorded timings and A/B test procedure.
- [Building and testing](development.md): compile and verify the core.

The [project README](../README.md) provides the feature overview. The [HTML edition](index.html) can be opened locally without a server; see [building the documentation](development.md#documentation) to regenerate it.
