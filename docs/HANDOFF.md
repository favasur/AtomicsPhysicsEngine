# Handoff (2026-12-30)

Work goes on in `E:\AtomicsPhysicsEngine`, directly on `main`: no branches. Commit locally; push only when the owner says so. Do not run old builds. `F:\AtomicsPhysicsEngine-repo` is the backup.

The menu and the world seeds that this file used to list as unfinished are done (`bf7cfea` and later).

## Build and test
- `native\build_fast.bat dev` makes `AtomicsDev.exe` (Vulkan only, about 2.5 minutes when `app.cpp` changes). `next` makes `AtomicsNext.exe` with DirectX 12 and OpenGL too.
- `python tools/test.py --exe AtomicsDev look SECONDS terrain WORDS` runs one test. Its log is `docs/terrain.txt`, its pictures are `docs/*.png` and, at half size, `docs/small`.
- `python tools/test.py speed`, `menu`, and `switch` (makes `AtomicsNext.exe` the game that `Play.bat` starts).
- After a change to a shader that many others include, the first start takes minutes: the graphics driver translates all of them again. Give the first test 400 seconds.

## favasur's code (1.15)
From 1.15 on the engine is favasur's 26.26 (`b49129c9b` of their fork) as they wrote it, with our work on top. **Do not rewrite their code. Ask the owner first.** Folder and file names are theirs too: `native/engine`, `app.cpp`, `block...`.

Where a line of theirs had to change, and why:
- `surv` meant "this is the Survival game". The Sandbox now has a `Survival` of its own for the houses that stand in it, so those questions ask `plays()` (`moving.inc`, `menu.inc`, `panels.inc`, `sandbox.inc`) or `planet::wild` (`tunnel.inc`).
- The plates of Survival start only when `planet::restless` is on. The quiet planet keeps the land of the old saves.
- `moonPosition` asks `starMoon` when you are at another star. `Game::toLand` gives every world its own file of tunnels.
- Breath and stamina are drawn as the other bars (`UI::meter`).
- `native/build.bat` has one step more, which writes `obj/uimatter.inc` (`tools/uimatter.py`); `compile_shaders.py` does the same for Linux and macOS.

DirectX 12 and OpenGL answer what the start of the engine asks a card (`offers.h`); without it neither starts. When `vk_device.h` asks for one feature more, add it there.

The moon goes round in 15 minutes, at 15 km/s. Near it you are carried along (`spaceMove`), or you could not catch a piece of it.

The Sandbox planet is 600 km now and is saved in `planet_6_600_5f3759df.bin`. Files of the 120 km planet are left alone.

## What is new in 1.13
| What | Where | Test |
|---|---|---|
| Moon, belt and small worlds of every star | `System` and `systemOf` in `planet.h`; `moonBig`, `moonTint`, `lookTurned` in `planetground.glsl`; `beltGlow` in `deep.glsl`; `blockSalt` in `blockland.glsl` | `terrain space around` |
| Heat, rain and sea of the planet | `sys.raise`, `.heat`, `.rain`, set in `Game::land` (`stars.inc`); `landRaise`, `landHeat`, `landRain` in `planetground.glsl` | `terrain space around`, `stars` |
| The sandbox goes on at the star you left | `keepStar`, `backToStar` in `stars.inc`; `saves\star.txt` | `terrain space around` |

`shaders/planet.glsl` says how `PL.seed.y`, `.z` and `.w` are packed. All of them are 0 at home, and so is `PL.blockOn.w`, so nothing at home changes. `systemOf` decides everything from the number of the star's planet: changing it changes the land under what people have built there.

Under another sky the clouds are made anew (`cloudNew` in `clouds.inc`): `sky.comp` blends them with those of the place you came from.

NVIDIA's OpenGL compiler refuses a shader of more than 65536 instructions, and `body.comp` had come to 65582. Each place that calls `earthAt` adds about 16000, so ask for the land in one place. Vulkan and DirectX 12 say nothing: always start the game on OpenGL too.

## What is new in 1.14
All of it is by favasur, from pull request 6 (its folder `native/engine` is `native/beach` here, `app.cpp` is `app.cpp`).

| What | Where | Test |
|---|---|---|
| Swimming, breath, stamina | `sandbox/swimming`, `deepWater` in `moving.inc`, `survive` in `survival_play.inc` | `terrain survival hazards` |
| Seasons and the calendar | `sandbox/seasons.h`, `updateClock` in `weather.inc`, `PL.build[16..23]`, `seasonAirTemp` in `planetground.glsl` | `terrain survival hazards` |
| Generator and power | `sandbox/power_grid`, `sandbox/interior`, `survival_power.inc` | `terrain survival hazards` |
| Lava, crust and steam | `isLavaPaint` in `common.glsl`, `sand.comp`, `fire.comp`, `lavaGlow` in `shade.glsl` | `terrain worlds ember` |
| Sand and water with real numbers | `Globals::sandA..C`, `waterA..D`, filled in `menu.inc` | `terrain` |
| The restless planet | `sandbox/tectonics`, `volcanoes`, `vortex_rings`, `landslides`, `liquefaction`, `survival_tectonics.inc`, `tectonicLift` in `planet.h` and `planetground.glsl` | `terrain survival hazards` |

`planet::restless` is only true in Survival with "Restless planet" switched on; it has saves of its own (`survival_1_restless`). Elsewhere there are no arcs and no volcanoes, and `tectonicLift` gives 0.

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

Two in favasur's code, left as they are until favasur or the owner decides:
- Swimming in Survival never starts. `groundAt` (`game.h`) gives at least the height of the sea (`std::max(height, 0)`), so its test for deep water, `groundAt < -1.8f`, is never true. The four swimming checks of `terrain survival hazards` fail for this reason, in the unchanged 26.26 as well.
- On the restless planet (off unless you switch it on) an earthquake raises walls of kilometres. `out.scarp = in.scarpOffsetM` in `survival_tectonics.inc` is in metres, but `tectonicLift` counts in radii of the planet; it wants `/ planet::R`. `terrain survival restless` fails at "the planet lives".

- On the beach on High a frame takes 36 to 37 ms on Vulkan (DirectX 12: 41, OpenGL: 43). Before 1.12 it was 35. The passes for land and for the last picture are the ones that grew. Reading the colours of the air without a table, and skipping `bent` when no power is at work, changed nothing that could be measured.
- Every planet you can jump to is made by the formulas of the large planet, and each has one moon, though `universe.h` gives some of them several.
- `saves\star.txt` keeps where you stood on the planet of a star. If you were in space, on its moon or on a small world, you come back above the planet.
- Pull requests 5 and 6 on GitHub are not merged. From 6 the crystal, the metals and what is listed under 1.14 were taken; the 600 km planet, tunnels, eclipses, cave stream, the folder name and the platform layer were not.
