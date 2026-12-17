# OpenMW NextGen

OpenMW RTX ([xorza/openmw-rtx](https://github.com/xorza/openmw-rtx)) with Modern Morrow's work
([DurhamG/modern-morrow](https://github.com/DurhamG/modern-morrow)) merged onto it. Both are GPLv3, like upstream
OpenMW.

- `master` is OpenMW RTX as it stands, the baseline every change is measured against.
- `nextgen` holds the gameplay tweaks, `nextgen-ui` the menus and controller input on top, and `nextgen-map` the map
  on top of that.

## Status

| Milestone | State |
|---|---|
| 1. Source investigation | Done |
| 2. OpenMW RTX baseline builds | Done: every CI job passes on Linux and Windows |
| 3a. Modern Morrow gameplay tweaks | Done |
| 3b. Controller input on SDL3 | Done |
| 3c. Controller-first menus | Done |
| 4. 3D map and world-map tiles on the ray tracer | First pass on `nextgen-map`, untested in play |

## Gameplay settings from Modern Morrow

All are off by default and live in `settings.cfg` until the settings window is merged:
run fatigue (1 is Morrowind's rule), retroactive health, keeping unused skill increases, glancing blows, minimum run
speed, and NPCs making way for the player.

## Not merged on purpose

- Modern Morrow's Android port.
- No fallback renderer: like OpenMW RTX, the game needs a GPU with Vulkan ray tracing.
