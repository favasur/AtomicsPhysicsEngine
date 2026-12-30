# Menu modes and art direction (2026-12-26)

## Intent
The main menu should feel made from the same materials as the crafting ledger, with the Survival card visibly lashed together from twigs, scrap tin and stitched canvas. Choosing a game opens a screen belonging to that game: a surveyor's field desk for Survival, and a cold orbital physics console for Sandbox.

## Approaches
1. **Procedural OpenGL art kit in `native/src/menu_art.h`** (chosen). Draws planks, bark twigs, cord lashings, riveted scrap, stitched canvas and a star chart with `UI` quad primitives. No files are loaded, matching the engine rule, and it works before Vulkan starts.
2. **Reuse `shaders/board.comp`**. Not possible on the start menu, which runs on OpenGL before the Vulkan context exists.
3. **Load baked images**. Rejected: the project deliberately loads no assets.

## Design
- `StartMenu` gains a `screen` state (`HOME`, `SANDBOX`, `SURVIVAL`). `HOME` keeps the existing `Layout` and `Choice` enum so the keyboard and test helpers still work; clicking Sandbox or Survival enters the matching screen, and Esc or Back returns home. Starting from a mode screen returns `PLAY` or `SURVIVAL` to `main.cpp`.
- **Survival screen**: weathered plank board framed with lashed sticks, a stitched canvas field-notes panel, and a ledger of real options: Begin or Continue, World seed field with Roll and Clear, Creative mode, Weather, full settings, Back. The seed field takes typed characters through `WM_CHAR` while focused.
- **Sandbox screen**: dark steel console over a deterministic star field and orbital range rings, with real Physics, Distance, Weather and Cheats setting pages, Launch or Continue, full settings, Back.
- **World seed**: `planet::worldSeed` (default 0) XORs the octave seeds on both CPU (`planet.h`) and GPU (`planet.glsl` `PL.seed`, `planetground.glsl`, `rock.glsl`). Survival saves use `survival_1` for seed 0, and `survival_<hex>` for other seeds. Changing the seed forces `Game::mode` to rebuild the world. Sandbox stays on seed 0.
- **Tests**: `--shot` photographs the home, Survival and Sandbox screens, and the mode tests click through them. A seed check verifies two seeds give different ground heights and pictures.

## Constraints
- Keep WCAG AA contrast for all new text, no em dashes in new copy, every drawn control must work, and keep the existing keyboard navigation.
- Keep `survival_1.bin` and `survival_1.txt` compatible with the default seed.
