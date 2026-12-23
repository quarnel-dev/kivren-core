# Integration examples

These examples target Dawn of War: Definitive Edition 2.11.1.1 and Kivren Core 0.3.0. Keep the mod's existing resource paths, dependencies and screens.

## Enable the core

Place `Kivren.dll` next to `W40k.exe`. In your existing `.module` descriptor, set the following entry in the existing `[global]` section:

```ini
[global]
DllName = Kivren
```

This is a fragment, not a complete module descriptor. Do not replace the mod's other `[global]` keys or use it for the vanilla game.

The default configuration is:

```ini
[kivren]
VFS = 1
PrewarmMaps = 1
```

For example, to keep resource acceleration while deferring the catalogue build until Skirmish opens:

```ini
[kivren]
VFS = 1
PrewarmMaps = 0
```

To test stock resource reads with the other Kivren features still available:

```ini
[kivren]
VFS = 0
PrewarmMaps = 1
```

See [module configuration](configuration.md) for details.

## Map search, player filter and random map

The repository includes a ready-to-copy Skirmish screen fragment and matching textures. The example was tested with DoW: Rewired on the final 0.3.0 build.

- [Integration instructions](../examples/map-controls/README.md)
- [MapControls.screen.inc](../examples/map-controls/MapControls.screen.inc)
- [Example textures](../examples/map-controls/art/ui/textures/rewired/)

Open the mod's `art/ui/screens/skirmishgamesetup.screen`, then copy the supplied entries into `grpMapList.Children` alongside the existing map list. Copy the example texture files into the corresponding data overlay directory. If you already have Kivren search widgets, replace the earlier entries instead of duplicating them.

Kivren detects the search anchor and the optional controls by their widget names. The example uses its own styling; you can adjust coordinates, styles and textures for your own interface. Preserve the native ComboBox structure and stock map list.

The map cache itself requires no custom screen. See [mod integration](modding.md) for the full widget contract.

## Army Painter

For the optional Army Painter loading indicator, a user-installed mod uses the following layout:

```text
<mod>/
  <mod>.module
  Mod/
    Data/
      art/
        ui/
          textures/
            kivren_spinner_00.tga
            ...
            kivren_spinner_11.tga
```

For the optional animation, provide the named textures and `artKivrenSpinner` / `txtKivrenLoadingModel` screen widgets alongside the stock `custPreviewDisplay`. See [Army Painter integration](modding.md#army-painter-integration) for the detailed contract.

## Verify the example

Activate the mod through Mods. Open Skirmish, enter a search query, select a player count and click Random. Check that the selected map matches the filter. Start a match, return from it, and deactivate the mod. This exercises the supported offline path and confirms that the module releases its features on exit.
