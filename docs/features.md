# Skirmish and Army Painter

## Map catalogue

Kivren reuses the map list produced by the engine for offline Skirmish. By default, the first build happens during mod activation rather than on the first visit to Skirmish. The cached catalogue is kept in memory and released when the mod is deactivated. It is not a cache of map files on disk.

A custom screen is not required for this optimization. To delay the initial catalogue build until Skirmish opens, use `PrewarmMaps = 0`.

## Map search, player count and random selection

Mods that supply the optional map controls can let players search by map name, filter by the actual number of player slots, and select a random map from the matching results.

Search and slot filters work together. Clearing the search does not reset the player-count filter. Random selects a map without starting a match and does nothing if there are no matching maps. The player-count filter uses the map metadata rather than numbers in the map's display name.

See [screen integration](modding.md) if these controls are not provided by a mod.

## Move to this slot

In a supported offline Skirmish lobby, open the target computer player's dropdown and select **Move to this slot**. The human player moves to that slot, retaining faction and paint scheme. The slot determines the new team according to the lobby's assignment. Rematch handling restores the human role when returning through **Play Again**.

This feature is scoped to the offline lobby. It is not a multiplayer slot-management feature.

## Army Painter

Compatible mods can read preview assets ahead of time and reuse commander appearances. The optional animated loading indicator presents feedback while the preview model is loading; it is not itself a loading optimization.

See [modding](modding.md) for the optional loading indicator integration.
