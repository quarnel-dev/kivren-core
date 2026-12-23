# Map controls for mod authors

Kivren supplies the behavior; your mod supplies the screen. No Lua or C++ code is needed.

1. Make sure your mod loads Kivren as described in the core README.
2. Open your mod's `art/ui/screens/skirmishgamesetup.screen`. In `grpMapList.Children`, copy the entries from `MapControls.screen.inc`. Preserve the stock map list (`TextListBox`). Place the new entries alongside it, not inside it; if your screen already has an earlier Kivren search field, replace the earlier entries rather than duplicating them.
3. Copy the example's `art/ui/textures/rewired` files into your mod's data overlay. The example is positioned for the standard map panel size; adjust coordinates and presentation to fit your own screen.

## Widget contract

| Name | Type | Purpose |
| --- | --- | --- |
| `editKivrenMapSearch` | `EditText` | Required to attach the optional search controls. |
| `btnKivrenClearSearch` | `Button` | Optional clear button. |
| `artKivrenSearchHint` | `ArtLabel` | Optional placeholder, hidden on focus or when text exists. |
| `artKivrenEmptyCaret` | `ArtLabel` | Optional focus indicator for empty fields. |
| `cmbKivrenMapPlayers` | `ComboBox` | Optional native player-count selector, populated by the core. |
| `btnKivrenRandomMap` | `Button` | Optional random selection from visible maps. |

Use the same parent as the stock map list. Preserve the widget types, names, and the native ComboBox's ListBox/Label/ArrowButton structure. The supplied arrow decoration and plate are visual only and can be restyled or omitted. The dropdown scrollbar uses five stock UI textures from Engine.sga; they are not included in the example. A normal native ComboBox layout also works; the example uses one full-width label for unified hover/click behavior.

The filter uses actual Max Players values, not map names. Search and player count intersect. Random selects only a matching row, never starts a match and does nothing if there are no results. The controls are opt-in per mod; the ordinary map cache works without them.