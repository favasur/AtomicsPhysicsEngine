Inspect the current state of `main` (`v1.9.0f`, commit `cdcd49f`) across `native/sandbox/`, `native/beach/`, `native/build.bat`, and `.github/workflows/build.yml`. Cite only real file paths, structs, and functions you actually read.

Add underground horizontal digging (drift tunnels and caves) to the plan as a hybrid system on top of our existing `ExcavationRecord` nodes—do NOT replace the `768 × 768` (`DX = 0.05` m) surface heightfield with a global 3D column grid:

1. Portal opening through the surface shell:
   - When a horizontal excavation meets the surface or a vertical pit wall, mark only the doorway cells with a portal mask so heightfield rendering skips triangles inside the entrance.
   - Outside tunnel mouths, leave the surface heightfield, water, and craters completely unchanged.

2. Local tunnel volume anchored to the round planet:
   - Represent sideways shafts as connected planet-anchored `ExcavationRecord` nodes (`D3 n`, `depth` over sea, `radius`, stored in `double` precision and parameterized by `WorldAdapter::radius()`).
   - Generate tunnel floor, wall, and ceiling geometry only around active/modified excavation nodes (never planet-wide), sampling `geology.h`'s `sampleAt(D3 n, depth)` so tunnel walls reflect the true rock stratum and copper/tin/iron ore discs.
   - Reuse our `v1.9.0f` volume rules (`0.35` m dig step and `0.0625 m³` cobblestone/ore shards) and save all tunnel nodes in PR A's dedicated sandbox binary file alongside `saves/planet_7_5f3759df.bin`.

3. Collision handoff at portals:
   - While the player is inside a portal or connected excavation volume, bypass the upward surface heightfield push and collide against the tunnel floor, walls, and roof instead so the player never rubber-bands back up to the surface.

4. Normals, lighting, and i5-6500 performance:
   - Orient tunnel mesh normals strictly inward toward the hollow shaft (checking against the segment centerline) so ceilings and walls are visible from inside.
   - Attach one simple local player light when underground so rock strata and ore veins are readable without full global illumination.
   - Rebuild a tunnel segment's mesh only when an excavation node is added or modified—never every frame—so a 4-core CPU (Intel Core i5-6500) stays smooth.

Include this as its own isolated PR (PR E, after PR A–D), list exact files to add/modify, keep existing CI checks green, and wait for my approval before editing any files.


## PR E design (hybrid on `ExcavationRecord`, no global 3D grid)

**1. Tunnel nodes (double, planet anchored)**
- `ExcavationRecord` gets a full planet anchor: `n` (unit direction) + `height` over sea (metres, double) + `radius` (double). It keeps `depth` = depth below the local surface at `n`, computed from `WorldAdapter::groundHeight`, so current code and tests stay valid.
- One horizontal dig:
  - Needs a level aim (`|heading · up| <= 0.6`). A look down still digs vertically.
  - Projects the heading onto the level plane at the hit anchor.
  - Places the next node one dig away along that heading at the same height over sea. One dig = 0.25 m³ at radius 0.35 m, so the step is `0.25 / (π · 0.35²) ≈ 0.6495` m. This is under `2 · radius = 0.70` m, so nodes touch and form a connected tube.
  - Connects to any existing node within `2 · radius`; starts a new tunnel when none is near.
  - Reads `sampleAt(n, depth)` for rock material, ore type, and richness.
- Volume rules stay as in v1.9.0f: 0.35 m radius, 0.25 m³ per dig. When the face is in deeper stone or in an ore disc, the dig gives 4 loose shards of 0.0625 m³ (0.25 m³ in total). Cobblestone shards use `StoneShard`. Ore shards use new bulk materials `CopperOre`, `TinOre`, `IronOre`, each 0.0625 m³.

**2. Portal opening at the surface shell**
- A portal cell is a heightfield cell (768 × 768, `DX = 0.05` m, within the simulated window) where a tunnel node is within one radius of the surface, or meets the wall of a vertical pit.
- Portal cells go into a new one-bit-per-cell mask buffer beside the heightfield buffers. The mask is derived from tunnel nodes, not saved.
- Rendering: `surface_vert.glsl` collapses the vertices of triangles in portal cells, and `surface.frag` discards fragments and water/refraction samples in those cells. When the mask is all zero (everywhere outside a mouth), the shaders do the same work as now.
- The far analytic ground, water, and craters are not changed. The opening shows only through the near simulated heightfield.
- When a tunnel node is removed or changes, only the affected portal cells are recomputed.

**3. Collision handoff at portals**
- A player state `sandboxInTunnel` turns on when the player is in a portal cell or within `radius + 0.35` m of a tunnel node's axis (horizontal distance to the segment, and height within the tube).
- While it is on, `moving.inc` skips the heightfield floor target and the `planetGround` / live-window branch, and uses tunnel collision instead: floor = tunnel floor under the player, walls and roof push the player inward. This stops the rubber-band back to the surface.
- It turns off when the player leaves all nodes and portal cells plus a small margin, then normal heightfield movement takes over.

**4. Rendering, normals, light, and speed**
- Mesh is built on the CPU in the sandbox module (headless, testable) for one tunnel group at a time: rings of 10 sides around the axis, one ring per node, floor/wall/ceiling colours from `sampleAt`. Vertices go to the engine as local chart coordinates.
- Normals are checked against the segment centreline: each normal must point from the vertex toward the centreline (`dot(normal, vertex - centre) < 0`); a wrong one is flipped. Walls, floor, and ceiling are then visible from inside.
- One local player light (position at the player's eye, small range, ambient) is added in the tunnel shader. No global lighting pass.
- Mesh rebuilds only when a node is added or modified: the store's `revision` marks that tunnel group dirty, the mesh rebuilds once on the next frame, and the vertex buffer is uploaded once. No per-frame rebuild. The draw is skipped when no tunnel node is within about 80 m of the camera.

**5. Save**
- Saving and loading go into PR A's dedicated sandbox binary file next to `saves/planet_7_5f3759df.bin`. A new `TUNN` section stores node id, body, `n` (3 doubles), `height` over sea (double), `radius` (double), ore and material. A version bump keeps older files readable (no `TUNN` section = no tunnels). `planet_7_5f3759df.bin` is not changed.

## Files

**Add**
| File | Purpose |
|---|---|
| `native/sandbox/tunnel.h/.cpp` | Tunnel node rules, horizontal dig step, portal cell list, tunnel collision and floor queries |
| `native/sandbox/tunnel_mesh.h/.cpp` | Dirty-group mesh build, inward normals, strata/ore colours, vertex budget |
| `native/beach/tunnel.inc` | Bridge: dirty list, mesh upload, portal mask upload, player light, input for level digging, save hook |
| `native/beach/shaders/tunnel.vert`, `tunnel.frag` | Draw tunnel mesh with inward normals and one local player light |

**Modify**
| File | Change |
|---|---|
| `native/sandbox/edit_store.h/.cpp` | `ExcavationRecord` gets `height` over sea, `ore`, and anchor-based lookups for tunnel nodes; old lookups unchanged |
| `native/sandbox/interaction.h/.cpp` | Route a level-aim dig to the tunnel step; vertical dig path unchanged |
| `native/sandbox/material.h`, `recipes.cpp` | Ore shard bulk materials (0.0625 m³) and their names in the recipe parser |
| `native/sandbox/CMakeLists.txt`, `native/build.bat` | Compile and link `tunnel.cpp`, `tunnel_mesh.cpp` |
| PR A's sandbox save module | Add the `TUNN` section and format version (depends on PR A's file name) |
| `native/sandbox/tests/sandbox_tests.cpp` | New checks listed below |
| `native/beach/game.h`, `sandbox.inc` | Tunnel state, dirty list, members, method declarations, horizontal dig input |
| `native/beach/beach.h`, `beach_globals.h` | Tunnel vertex buffer and pipeline; portal mask buffer and its address |
| `native/beach/beach_frame.h`, `frame.inc` | Update and draw tunnels and player light; upload mask; save on change |
| `native/beach/moving.inc` | Portal/tunnel collision handoff, bypass the heightfield push inside |
| `native/beach/beachmap.cpp` | Load tunnel nodes from the sandbox file at start |
| `native/beach/shaders/common.glsl` | Portal mask address and light fields in `Globals` (must match `beach_globals.h` byte for byte) |
| `native/beach/shaders/surface_vert.glsl`, `surface.frag`, `surfcoarse` source | Skip portal-cell triangles and fragments only when the mask bit is set |
| `README.md` | Short controls note (level aim + LMB digs horizontally) |

## Tests (headless, in the existing sandbox test program)

- Tunnel node anchor is double and gives the same step at 120 km, 600 km, and moon 31.7 km.
- One dig removes 0.25 m³, step ≈ 0.6495 m, nodes connect, the next dig continues from the face.
- Rock and ore at the face come from `sampleAt`; an ore dig gives 4 × 0.0625 m³ ore shards; a stone dig gives 4 cobblestone shards.
- Portal mask sets only the doorway cells, leaves all other cells zero, and clears when the node is removed.
- Collision: inside the tunnel the floor is the tunnel floor, walls and roof push inward, the player is not sent back to the surface, and leaving the portal returns to heightfield movement.
- Mesh: every normal points toward the centreline, colours match rock/ore, and an unchanged group does not rebuild.
- Save round-trip with the `TUNN` section; a file without it loads with zero tunnels.
- The 429 current checks stay green.

## CI

- `Headless sandbox tests` covers all new logic through CTest.
- `build` compiles the new sandbox files and the two new shaders (through the existing glslc step and the DX12/OpenGL translators). I cannot compile locally here, so CI is the compile check.
- No workflow file changes are needed.

## Please confirm before I start

1. **Tunnel anchor:** add `height` over sea to `ExcavationRecord` and keep `depth` as the derived depth below the local surface. Alternatively I can change `depth` itself to height over sea, which touches current shaft tests. I recommend the first.
2. **Ore shards:** add `CopperOre`, `TinOre`, `IronOre` as new 0.0625 m³ bulk materials. No new recipes.
3. **PR A save file:** PR E extends the sandbox file that PR A defines. Tell me its name if PR A is already fixed.
4. **Tunnel view:** the tunnel is drawn as its own mesh through the masked surface opening; no change to the far terrain formula.


Your plan that you designed is approved for PR E with your recommended choices on questions 1–4 (keep `height` over sea alongside derived `depth`; add `CopperOre`, `TinOre`, and `IronOre` at `0.0625 m³` with no new recipes; extend PR A's sandbox binary save file with the `TUNN` section; draw tunnels through the masked surface opening without altering far terrain), plus two small adjustments:
1. Keep each single dig removing `0.25 m³` (`4 × 0.0625 m³` shards), but allow a walkable drift bore of at least `1.0 m` radius (`2.0 m` tall, advancing proportionally per `0.25 m³` dig) so a player with a `1.6 m` eye height fits upright inside without clipping the ceiling.
2. Add `static_assert` size/offset checks in `native/beach/beach_globals.h` matching the new portal-mask and player-light fields added to `native/beach/shaders/common.glsl`, and keep all 429 existing tests green.


Important: Adjust PR E part 1 before finalizing: do NOT hardcode `1.0 m` as the only tunnel radius.

1. Variable hallway widths:
   - Keep `1.0 m` as the default starting drift radius (minimum walkable bore), and allow digging into a side wall or widening an existing node to grow that individual node's `double radius` up to `2.5 m` (clamped to `[1.0, 2.5]` m, in `0.25 m` increments).
   - Build tunnel mesh rings using each node's own `radius` so narrow drifts smoothly open into wider halls and chambers.
   - Use each node's actual `radius` in portal masking, tunnel collision, and the `TUNN` save section.

2. Roof instability and timber supports (Vintage Story-style):
   - Add lightweight support-beam records (`id`, `body`, planet-anchored `double` endpoints `a` and `b`, `radius`) in `native/sandbox/`, saved alongside `TUNN` in PR A's sandbox binary file.
   - Define `isNodeSupported(nodeId)`: nodes with `radius <= 1.25 m` are self-supporting in solid rock; wider nodes (`radius > 1.25 m`) require either a support beam endpoint/segment within `2.0 m` or intact rock separation.
   - Widening or advancing an unsupported node with `radius > 1.25 m` triggers a cave-in event that spawns loose `0.0625 m³` `StoneShard` rubble on the tunnel floor (conserving volume) and slightly raises local ceiling height.

3. Add unit tests in `native/sandbox/tests/sandbox_tests.cpp` verifying variable radii (`1.0 m` vs `2.0 m` halls), unsupported wide-hall cave-in rubble conservation, and stabilization once a timber support beam is placed.

Split PR E in two: first the headless sandbox tunnel nodes, portal mask, collision and tests; then the engine bridge, tunnel shaders and player light in a second PR. Start with the sandbox part.


Next phase:

Design the next 4 sequential PRs on top of `v1.9.0f`, keeping the no-cube bulk design (`0.25 m³` normal unit, `0.0625 m³` cobblestone shard), parameterized planet radius (`planet_scale.glsl` / `WorldAdapter`, never hardcoding `120000` or `600000`), and full `double` planet-anchored coordinates (`D3 n` + height/depth over sea):

1. PR A — Dedicated sandbox save/load persistence:
   - Serialize and deserialize all `native/sandbox/` records (removed-ground depth records, bulk/shard piles, placed static logs, and excavation/shaft nodes) to a separate versioned binary file alongside `saves/planet_7_5f3759df.bin` without modifying `planet_7_5f3759df.bin`.
   - Hook load on startup and save on exit/manual save inside `native/beach/`, handling missing, truncated, or mismatched-version files safely.
   - Add round-trip, version-mismatch, and corruption tests in `native/sandbox/tests/sandbox_tests.cpp`.

2. PR B — Minimal HUD, live prospecting trigger, and placement preview:
   - Keep existing `v1.9.0f` sandbox controls working (`F2` toggle, `LMB` harvest/dig, `RMB` place, `F3` hotbar slot, `F4` craft).
   - Wire `densitySearch(D3 n)` and `nodeSearch(D3 n, depth, searchRadiusMeters)` (validating `6..12` m) to an unused key (e.g., `F5` for mode/trigger, verified against `moving.inc` and `window.h` for zero collisions).
   - Draw a lightweight on-screen strip showing the 9-slot hotbar (item name, count, and volume in `m³`), active recipe name, and latest prospecting output (`None`, `Trace`, `Small`, `Medium`, `Large` + regional probabilities), plus a simple surface preview marker at the target hit point.

3. PR C — Tree felling and stackable static logs (The Forest-style):
   - Allow chopping trees to yield carryable log segments storing planet-anchored `double` endpoints, length, and radius.
   - Use the engine's existing 224 live physics body slots only while a log is loose or falling; convert snapped/placed logs (aligned to local radial up and neighboring log ends) into static records rendered via a single lightweight instanced draw pass so building a shelter never hits the 224-body limit.
   - Conserve volume/count when harvesting a placed log back into a carryable segment.

4. PR D — Harvestable ore nuggets, knapping, clay pit kilns, and smelting (Vintage Story-style):
   - Extend deep-strata digging/rubble rules so breaking ore-bearing rock (`Copper`, `Tin`, `Iron` from `geology.h`) drops counted ore nuggets matching `sampleAt(n, depth)` host-rock rules.
   - Add headless data structures and recipes in `native/sandbox/` for stone-shard knapping (`axe`, `knife`, `shovel`, `prospecting pick`), clay forming (`bowl`, `crucible`, `tool/ingot molds`), pit-kiln firing, and crucible/bloomery smelting, all covered by unit tests in `sandbox_tests.cpp`.

Also audit two small documentation details in the repo and release notes:
- Confirm whether `native/beach/` uses Vulkan, DirectX 12, or OpenGL so the `To play:` requirements match the actual build.
- List the exact keybind table including the prospecting key.

Output exact files to add/modify for each PR, keep performance light for a 4-core CPU (Intel Core i5-6500), and wait for my approval before editing any files (implement only PR A once approved).




1. **PR D — ore nugget drops on deep-strata digs.** `sampleAt` host rules, `materialForOre`, `CopperOre`/`TinOre`/`IronOre` shards, loose piles and `BULK` save already exist. `harvestBulk` still drops only stone shards. This is the smallest step that adds a real resource loop. Do it first.
2. **PR B — wire prospecting to `F5` and show the HUD strip.** `densitySearch` and `nodeSearch` are ready and tested. `F5` is free (`F2`, `F3`, `F4` are sandbox; `F9` is film). Show the 9-slot hotbar with volume, active recipe name, and regional probabilities plus node readings. Check `moving.inc` and `window.h` for key collisions before wiring.
3. **PR C — headless tree cut to log segments.** Tree felling does not exist in the sandbox. Add a headless cut that makes `LogRecord` segments with `double` endpoints, length, radius and volume conservation, and saves them in `LOGS`. The save format is already done.
4. **PR D — headless tool and process data.** `RecipeBook` handles only bulk materials. Add headless knapping tools (`axe`, `knife`, `shovel`, prospecting pick), clay forming, pit kiln and smelting data and rules with tests. Do this before any engine UI for those tools.
5. **PR C — static log render pass.** Draw all static `LogRecord`s with one instanced pass, with no live physics body slots. Keep the 224 slots only for loose or falling logs. This is the largest PR C engine cost, so do it after the headless log model.
6. **PR B — placement preview marker.** Show a simple marker at the valid target hit point before `RMB` places bulk. Reuse the existing target check so a red marker means the place call would fail. Lower value than the HUD, because players can already place.
7. **PR C — tree chopping bridge.** Connect sandbox `LMB` to tree picking, log yield and loose-log physics handoff. Current sandbox has no tree data path. Find how `planet::Wood` and the tree table pick trees first; this is the main open design question for PR C.
8. **PR D — tool use bridge and keybind docs.** Add engine hooks for knapping, pit kiln and smelting stages, then update the keybind table and confirm the renderer in the docs (current beach engine uses Vulkan). Do this last, after the headless data rules are fixed.

Why this order: steps 1–3 use existing tested sandbox code and add playable value with little engine risk. Steps 4–7 need new data models or GPU work. The i5-6500 target fits best if the PR C instanced pass and PR B HUD avoid per-frame rebuilds.