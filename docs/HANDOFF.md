# Handoff: themed main menu and Survival world seed (2026-12-26)

## Where things stand
The working tree compiles cleanly (`native/build.bat` finished with no errors), but the menu feature is **not finished or runtime-tested yet**. It is safe to continue from here; no broken code is left.

Last verified commits (all 13 headless suites passed, 0 FAILED; Vulkan, DirectX 12, OpenGL and a shader pack all ran):
- `ea053be` Survival roofed house lighting in all shader paths, plus the crafting ledger UI
- `2d9c4d1` Faster survival gear rays (`gearwalk.glsl`), `bearing()` in `gear.glsl`, `/arch:AVX`, ledger contrast and responsive layout
- `bad87d5` Soft ink darkened to 4.7:1 contrast

Design doc: `docs/superpowers/specs/2026-12-26-menu-modes-design.md`.

## What is already in the working tree (uncommitted)
- `native/src/menu_art.h` (new): procedural `MenuArt` kit drawn with `UI` quads, no loaded assets. Planks, bark twigs, cord lashings, riveted scrap, stitched canvas, `survivalCard` (explicitly twigs, scrap and canvas), `sandboxCard` (steel and orbital), `board`, `starChart`. Palette constants are in `MenuArt`.
- `native/src/start_menu.h`: rewritten with `StartMenu::Screen { HOME, SANDBOX, SURVIVAL_MODE }`, `seedText`, `seedFocus`, `seedHash()`, `randomSeed()`, `typing()`, `typeChar(wchar_t)`, `startBox_` for test clicking, `plate()` helper, `home()`, `survivalScreen()` and `sandboxScreen()`. Choosing Sandbox or Survival on the home screen now opens its mode screen; Esc returns home. The mode screens' launch buttons return `PLAY` or `SURVIVAL` to `main.cpp`.
- World seed plumbing, compiled clean:
  - `native/beach/planet.h`: `planet::worldSeed` (default 0), `seedOf(k) = SEED[k] ^ worldSeed` used in the three noise lattice functions; `planet::Gpu` gained `int32_t seed[4]` at the end, set from `worldSeed`, static_assert updated by `+ 16`.
  - `native/beach/shaders/planet.glsl`: `ivec4 seed;` added at the end of `Planet`.
  - `native/beach/shaders/planetground.glsl`: `gseed(k) = OSEED[k] ^ uint(PL.seed.x)` used in `planetNoise`, `gully`, and the non-ball `craters` branch. Moon-only noise and sky keep the constant `OSEED`.
  - `native/beach/shaders/rock.glsl`: `gseed(o)` in `blocks`.
  - `native/beach/survival.inc`: `survivalStem()` returns `survival_1` for seed 0 (keeps existing saves) and `survival_%08x` otherwise; `Game::mode(bool)` forces a world rebuild when the survival seed changes; `survivalFile()` uses `survivalStem()`.
  - `native/beach/beachmap.h/.cpp`: `void setSeed(uint32_t)` and `uint32_t seed()`.

## Remaining work, in order
1. **Wire keyboard text entry** in `native/src/main.cpp` `WndProc`: on `WM_CHAR`, when `startMenu.typing()`, call `startMenu.typeChar((wchar_t)w)` and `return 0`. `typeChar` handles Backspace, Escape, Enter (sets `startNow`), and printable alphanumeric, `-`, `_`, up to 16 chars.
2. **Pass the seed when starting Survival** in `native/src/main.cpp::menu()` (around line 315): before `play(go == StartMenu::SURVIVAL)`, call `beachmap::setSeed(go == StartMenu::SURVIVAL ? startMenu.seedHash() : 0)`.
3. **Update test navigation in `main.cpp`**:
   - `runTests()` currently calls `click(StartMenu::PLAY)` to start the game; that now opens the Sandbox mode screen. Add a helper that clicks the mode screen's launch button at `startMenu.startBox()` (same mouse center logic as `click()`), and use it before starting each test. Check `click(...)` in `runTests` around lines 438-460 (`menu modes` also clicks SURVIVAL and PLAY).
   - `shootMenu()` (lines 354-400): add screenshots of the new screens, e.g. click `SURVIVAL` then `screenshot(L"native_menu_survival")`, Esc back, click `PLAY` then `screenshot(L"native_menu_sandbox")`, Esc back, then continue to settings/news pages. Also make sure `--shot` doesn't leave the game in a mode screen at the end.
   - Check `native/beach/menu_test.inc` for assumptions about the start menu navigation.
4. **Run `--shot`** and view `docs/native_menu.png`, `docs/native_menu_survival.png`, `docs/native_menu_sandbox.png`, plus the existing settings pages. Polish any overlap, clipping at 1280x720, or low contrast (ink on canvas, pale on steel). Note `MenuArt` uses only flat `UI` quads, so check that the twig/scrap/canvas framing reads clearly at the actual UI scale.
5. **Verify the seed actually changes the world**:
   - Add a check that sets `planet::worldSeed` to a non-zero value, rebuilds the survival world, compares `planet::height` with GPU ground heights (`heightMatch` style in `terrain_test.inc`), and checks that two different seeds give different heights and different screenshots. Confirm the default seed (0) still matches `survival_1.bin` saves.
   - Try typing a seed through the menu in an interactive run, or simulate `startMenu.typeChar(...)` in a test, then launch and confirm a `saves/survival_<hex>.bin` file is created.
6. **Regression and save**: run `--beach-shot menu modes`, `terrain survival play`, `terrain survival home`, `planet tools`, `powers`, `look`, `weather` and `--shot`; check for `FAILED` lines and `docs/error.txt`; commit with a clear message.

## Gotchas
- `StartMenu::page` still uses `StartMenu::Choice` values (`SETTINGS_PAGE`, `PACKS_PAGE`, `NEWS_PAGE`); `screen` is separate. `returnScreen` makes the settings "Back (Esc)" return to whichever mode screen opened it.
- `StartMenu::plate()` uses `ui.active` with ids `0x7000+` (Survival) and `0x8000+` (Sandbox), and requires `!ui.wantsMouse`. Mode screens do not currently set `ui.wantsMouse`.
- `saveSettings()` saves once when `set_.dirty && !uiIdle` and sets `changed = true`; `uiIdle` is only set in `settings()`. In mode screens, weather/creative edits apply immediately.
- `sandboxScreen()` draws `settingsRows` inside `ui.clipped` and restores `ui.labelW`/`ui.rowH` afterwards. `ui.cx/cy/cw` are set for that call.
- `startBox_` is refreshed on every frame of a mode screen, so test helpers can use it after one frame on that screen.
- The home screen keeps `TitleSand` for "ATOMICS", the existing `Layout`, and `buttons()` hot spots, so `StartMenu::Layout(...).button(...)` still works for the home cards and footer buttons.

## How to run headless and see screenshots
- `AtomicsVoxelEngine.exe --shot` writes `docs/native_menu*.png`.
- `AtomicsVoxelEngine.exe --beach-shot <name>` runs unattended on the RTX 3050 and writes `docs/<name>.txt` plus `docs/<name>_*.png`. Give words as separate arguments, not quoted.
- Optional: `--dx12`, `--opengl`, `--vulkan`; `ATOMICS_PACK=<zip>` for a shader pack.
- `docs/*.png` and `docs/*.txt` are gitignored; they are screenshots for the owner, not commits.
- `git config --local user.name` / `user.email` are already set to the repository's author identity.
