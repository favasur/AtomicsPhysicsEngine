# Handoff (2026-12-30)

Work goes on in `E:\AtomicsPhysicsEngine`, directly on `main`: no branches. Commit locally; push only when the owner says so. Do not run old builds. `F:\AtomicsPhysicsEngine-repo` is the backup.

The menu and the world seeds that this file used to list as unfinished are done (`bf7cfea` and later).

## Build and test
- `native\build.bat dev` makes `AtomicsDev.exe` (Vulkan only, about 2.5 minutes when `beachmap.cpp` changes). `next` makes `AtomicsNext.exe` with DirectX 12 and OpenGL too.
- `python tools/test.py --exe AtomicsDev look SECONDS terrain WORDS` runs one test. Its log is `docs/terrain.txt`, its pictures are `docs/*.png` and, at half size, `docs/small`.
- `python tools/test.py speed`, `menu`, and `switch` (makes `AtomicsNext.exe` the game that `Play.bat` starts).
- After a change to a shader that many others include, the first start takes minutes: the graphics driver translates all of them again. Give the first test 400 seconds.

## What is new in 1.12
| What | Where | Test |
|---|---|---|
| Stars you can jump to, and their planets | `universe.h` (what exists), `stars.inc` (going there), `jumping()` in `upscale.comp` | `terrain space stars` |
| Light, air and leaves of other worlds | `sunWhite`, `AIRS`, `LEAVES` in `planetground.glsl`; `gone.w` is the heat of the sun and the jump, `PL.seed.y` and `.z` the air and the leaves | `terrain space stars` |
| Tornado, black hole and earthquake break houses, planks fly | `fields.inc`, `wrecksOn` in `wreck.inc` | `terrain homestead wreck` |
| Cans that set each other off | `Game::chain` in `fields.inc` | `terrain homestead wreck` |
| Rings where you dig and aim | `Game::marks` in `powers.inc`, kind 29 in `fx.frag` | `terrain powers marks` |
| Air that bends the view | `bent()` in `upscale.comp` | `terrain powers fields`, `bombs` |
| Quartz as electron clouds (favasur) | `dive.frag` | `terrain dive` |
| Metals with real numbers (favasur) | `sandbox/material_physics`, `survival_forge.inc` | sandbox tests, `terrain survival` |

`fieldAt` in `fields.inc` repeats the formulas of `powers()` in `shaders/powers.glsl` for the processor. Change both together.

Dust is the dearest thing in the picture when much of it is in the air: `part.frag` draws every puff as gas with a depth. `devoured` in `powers.glsl` lets a black hole swallow it, which took a frame there from 96 to 35 ms. Find such things with `profile` and `only` of `Beach`, as in `terrain powers fields hole`.

## Known gaps

- On the beach on High a frame takes 36 to 37 ms on Vulkan (DirectX 12: 41, OpenGL: 43). Before 1.12 it was 35. The passes for land and for the last picture are the ones that grew. Reading the colours of the air without a table, and skipping `bent` when no power is at work, changed nothing that could be measured.
- At another star the moon, Rime, Ember and the belt are the ones of home.
- Every planet you can jump to is made by the formulas of the large planet. The heat, rain and share of sea that `universe.h` works out are not used yet; they need the same change in `planet.h` and `planetground.glsl`.
- You always start at home. Which star you were at is not saved, but what you changed there is (`saves\star_*.bin`).
- Pull requests 5 and 6 on GitHub are not merged. From 6 only the crystal and the metals were taken.
