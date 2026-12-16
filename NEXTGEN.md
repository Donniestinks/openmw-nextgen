# OpenMW NextGen

OpenMW RTX ([xorza/openmw-rtx](https://github.com/xorza/openmw-rtx)) with Modern Morrow's work
([DurhamG/modern-morrow](https://github.com/DurhamG/modern-morrow)) merged onto it. Both are GPLv3, like upstream
OpenMW.

- `master` is OpenMW RTX as it stands, the baseline every change is measured against.
- `nextgen` is the merge, built milestone by milestone.

## Status

| Milestone | State |
|---|---|
| 1. Source investigation | Done |
| 2. OpenMW RTX baseline builds | Waiting on CI |
| 3a. Modern Morrow gameplay tweaks | Merged, not yet compiled |
| 3b. Controller input on SDL3 | Not started |
| 3c. Controller-first menus | Not started |
| 4. 3D map and previews on the ray tracer | Not started |

## Gameplay settings from Modern Morrow

All are off by default and live in `settings.cfg` until the settings window is merged:
run fatigue, retroactive health, keeping unused skill increases, glancing blows, minimum run speed, and NPCs making
way for the player.

## Not merged on purpose

- Modern Morrow's Android port.
- No fallback renderer: like OpenMW RTX, the game needs a GPU with Vulkan ray tracing.
