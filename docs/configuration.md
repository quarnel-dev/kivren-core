# Module configuration

Settings belong to the active mod's `.module` descriptor, not to a global Kivren configuration file. The section is optional.

```ini
[kivren]
VFS = 1
PrewarmMaps = 1
```

| Key | Default | Description |
| --- | --- | --- |
| `VFS` | `1` | Enables supported activation and match resource optimizations. Use `0` to return to stock file reads for these features. |
| `PrewarmMaps` | `1` | Builds the offline Skirmish map catalogue during activation. Use `0` to build it when Skirmish first opens instead. |

Change settings while the game is closed. Neither setting changes the mod's original resources or gameplay rules. Disabling prewarming does not disable map caching; it changes when the catalogue is built.

## Optional integrations

Map controls and the Army Painter loading indicator are detected by widget names. The optional Army Painter integration uses the mod's own loading indicator textures and screen widgets. See [modding](modding.md).

## Legacy descriptors

The old `KMC2` setting is still recognized if `VFS` is absent; prefer `VFS` in new descriptors. `VFS` takes precedence when both are present. Legacy test layouts without stock DataFolder entries used `ActivationFolder` to locate a mounted data root. This is not required for normal stock-layout mods.

Do not add alternate data paths merely to enable Kivren. Preserve the existing mod descriptor and its loading order.
