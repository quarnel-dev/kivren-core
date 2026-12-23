# Mod integration

Use the ordinary mod descriptor to load Kivren. The core provides native behavior, while a mod controls its own screen layout, textures and styling. No Lua or C++ code is needed for the screen integrations below.

The offline map catalogue and the supported resource optimizations do not depend on these optional widgets.

For ready-to-copy settings and screen files, see [integration examples](examples.md).

## Skirmish map controls

Open the mod's `art/ui/screens/skirmishgamesetup.screen`. Add the controls under `grpMapList.Children`, alongside the existing map TextListBox. Do not replace the stock list.

| Widget name | Type | Purpose |
| --- | --- | --- |
| `editKivrenMapSearch` | `EditText` | Search input and required anchor for the map controls. |
| `btnKivrenClearSearch` | `Button` | Clears the search. |
| `artKivrenSearchHint` | `ArtLabel` | Placeholder when the search is empty and unfocused. |
| `artKivrenEmptyCaret` | `ArtLabel` | Optional visual caret for an empty focused input. |
| `cmbKivrenMapPlayers` | `ComboBox` | Native player-count selector populated by Kivren. |
| `btnKivrenRandomMap` | `Button` | Selects a random visible map. |

Only the search input is required to attach the optional controls. The others can be omitted. Keep their names and types unchanged; use your own layouts, textures and presentation states.

For the player-count selector, preserve the native ComboBox's ListBox, Label and ArrowButton structure. The dropdown is populated by the core, so no Lua table of player counts is needed. Avoid placing decorative ArtLabels over interactive hit areas. The placeholder and empty caret should be passive labels and should not receive input.

The controls are attached to a verified offline map-list path. Do not assume that copying these widgets into a multiplayer screen automatically enables them there.

## Army Painter integration

Army Painter integration is optional. For user-installed mods, place the loading indicator textures in the mod's existing loose data directory. Kivren can warm loose preview models and animations; assets it cannot warm are loaded normally by the engine.

### Animated loading indicator

In the relevant Army Painter screen, retain the stock `custPreviewDisplay` and add:

- `artKivrenSpinner` for the animation.
- `txtKivrenLoadingModel` for its loading message.

Supply twelve textures named `kivren_spinner_00.tga` through `kivren_spinner_11.tga` in `art/ui/textures/`. Use the mod's own styling and assets.

## Testing an integration

Check first opening Skirmish, changing maps, empty search and no matches, selecting a map after filtering, starting and leaving a battle, Play Again, and returning to the base game. Check different screen sizes and localized labels if the mod supports them.
