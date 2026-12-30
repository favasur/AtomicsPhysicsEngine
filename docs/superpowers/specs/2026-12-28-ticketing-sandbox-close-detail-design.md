# Ticketing, Sandbox console, close-up surface detail, and tarp on posts (2026-12-28)

## Intent
The player wants to report problems from inside the game with one key: capture what is on screen, type the issue in a box, and keep the report with its picture. The menus around this must work reliably, the Sandbox start screen deserves real effort, and close to the ground the surface should look more photographic than the current smooth, soft shading while depth of field is already working. They also want the in-progress "tarp on posts" idea finished and working.

## Approaches
1. **In-engine F1 capture + modal issue box + saved tickets (chosen).** Uses `Game::shot` (already the Vulkan PNG readback) and `WM_CHAR` typing (already used for the world seed). No external tools or assets.
2. **Hand off PNG to mail/browser.** Less code, breaks the flow, no in-game ticket list.
3. **Start-menu-only form.** Cannot capture the live frame while playing.

For close-up detail:
1. **Procedural micro-surface detail plus focus-gated post detail (chosen).** Two small, reversible additions to shaders that already run on all three graphics APIs: sub-pixel normal/albedo micro-relief in `shade.glsl` and a sharp-region micro-contrast finish in `upscale.comp`, controlled by one setting so it can be dialled down or off.
2. **Raise global render scale / sharpen only.** Blurs less but does not add any new texture information, and costs far more frames.
3. **Load photo textures.** Rejected: the engine deliberately loads no texture assets.

## Design

### Ticketing (key: F1)
- `F1` works while playing (Sandbox or Survival) and on the start menu. While playing, `Game::control` sets `shot` to the next ticket PNG path in `saves/tickets/`; `Game::frame` writes it as PNG at the end of that frame.
- A modal ticket box opens over the game (drawn with the existing `UI`, steel styling for Sandbox and ledger styling for Survival) showing the captured filename, a category choice (Bug / Visual / Performance / Idea), and a multiline description field.
- Typing goes through `WM_CHAR` in `beach/window.h`: printable characters, Backspace, Enter for newline, `Ctrl+Enter` to submit, `Esc` to cancel. Mouse buttons work for category, Save, Cancel and Open folder.
- On save, write `saves/tickets/T-0001.txt` (UTF-8 summary: id, time, mode, seed, planet radius, quality level, fps, category, description, screenshot filename) beside `T-0001.png`. IDs count up from existing files.
- A **Tickets** page in the start menu (entry on Home and on the Sandbox/Survival screens) and a **Report an issue** button in the in-game Esc menu let the player review saved tickets, see the screenshot thumbnail in the start menu (tiny PNG reader for our own uncompressed PNGs into `backTex[7]`), and open the tickets folder.

### Sandbox start menu
- Rework `StartMenu::sandboxScreen()` and `MenuArt::starChart()` into a responsive orbital console that fits at 1280x720 and above: header with seed/radius/weather readout, launch button, seed field with Roll/Clear, working World / Physics / Distance / Weather setting tabs with wheel scroll, and a bottom bar with All settings, Tickets, and Back.
- **Calm beach** quick preset button (plus Low gravity and Storm world) that sets real settings (weather Clear, waves low, wind low, cloud cover, gravity, radius, and clears the seed to the original world) and shows what it set in the right-hand readout.
- Right panel: star chart over a horizon arc, live world numbers, a compact control reference (Space twice to take off, F to land, Tab powers, F2/F3/F4 sandbox tools, F1 report), and the last ticket summary.
- Fix interaction bugs: Enter in the seed field must not launch the world; tab scrolling stays clipped to the list; settings Back returns to the Sandbox screen; `ui.wantsMouse` set over panels; unique `ui.active` ids.

### Close-up "near real" surface detail
- New setting `close_detail` ("Close-up surface detail", LOOK page, slider 0..2, default 1, not graded so presets do not turn it off) and matching tooltip in `settings_about.inc`.
- `Game::options` passes it in the spare slot `g.opt[8][2]` (documented in `shaders/common.glsl`).
- `shade.glsl`: in `lookAt` and `sandLit`, when `pc.g.opt[8].z > 0` and `px` (metres per pixel) is small, add band-limited procedural micro-relief: fine sand grain / soil crumb / rock pore normals and subtle albedo and roughness variation, faded smoothly as `px` grows so it never shimmers at distance. Keep the existing grit, pebbles and depth of field intact.
- `upscale.comp` (k = 1): add a focus-gated micro-contrast and fine-grain finish, applied only to pixels inside the depth-of-field sharp region (`throughLens` blur radius) and scaled by `close_detail`, so out-of-focus areas stay soft and in-focus close-ups gain photographic texture. Uses the existing `fxAt` / `imageLoad` inputs; no new buffers.
- A `--beach-shot` close-up test renders a near-ground view at 0 and 2 detail and checks both that the picture changes and that no `FAILED` appears; `--shot` photographs the new Sandbox console, Tickets page, and ticket dialog.

### Tarp on posts (finish the in-progress work)
- Complete and verify the uncommitted `B_TARP_POSTS = 153` feature in `survival.h`, `survival_build.inc`, `work.glsl`, `build.glsl` and `survival_test.inc` (design: `docs/superpowers/specs/2026-12-27-survival-tarp-and-beyond.md`).
- It hangs a sagging, patched canvas sheet between two `B_POST` things or house-grid posts 1.6 to 4.4 m apart, costs `CANVAS 1 + ROPE 1`, gives shelter near 0.70, and comes down if either post is removed.
- Compile through `native/build.bat` (including DX12/OpenGL shader translation) and run the survival test to confirm the new "two posts stand where you put them", "a tarp hangs between the posts" and "the tarp keeps off the weather" checks pass; fix any placement, ghost, save or shader issues found.

### Menu verification
- Automated menu tests in `main.cpp` and `menu_test.inc` click through Home, Survival, Sandbox, settings pages, Tickets, and the ticket dialog (typing a sample issue, saving, cancelling), and report any broken control as `FAILED`.

## Constraints
- Keep WCAG AA contrast for new text, no em dashes in new copy, every drawn control must do something, and keep existing keyboard navigation and save compatibility (`saves/settings.txt`, `survival_1.bin`).
- Preserve the uncommitted tarp work in `native/beach/survival.h`, `survival_build.inc`, `survival_test.inc`, and shaders `build.glsl`/`work.glsl`; refine it only to make it compile and pass tests.
- No loaded assets; procedural drawing and shaders only. Changes to GLSL must compile through `native/build.bat` for Vulkan, DirectX 12 and OpenGL.

## Left to the builder
- Exact F1 capture timing and ticket filename format, layout measurements, and shader coefficients are implementation calls.
