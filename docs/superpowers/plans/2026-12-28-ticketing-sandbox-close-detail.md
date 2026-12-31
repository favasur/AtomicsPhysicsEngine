# Ticketing, Sandbox console, close-up detail, and tarp on posts Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add F1 screenshot-and-issue ticketing across play and menus, rework the Sandbox start menu with working presets including Calm beach, add an adjustable close-up surface-detail effect, and finish the in-progress "tarp on posts" feature.

**Architecture:** Header-only shared ticket storage/draft logic in `native/src/tickets.h` used by both the OpenGL start menu (`main.cpp`, `start_menu.h`) and the Vulkan game (`beachmap.cpp`, `menu.inc`), with `G.shot` as the in-game PNG capture path and `glReadPixels` as the menu capture path. Close-up detail is one setting feeding the spare `Globals::opt[8][2]` slot, consumed by `shade.glsl` (surface micro-relief) and `upscale.comp` (focus-gated finish), so Vulkan, DX12 and OpenGL all get it through the existing translators.

**Tech Stack:** C++20, Win32 (`WM_CHAR`, GDI font atlas), OpenGL 4.5 start-menu UI, Vulkan 1.3/DX12/OpenGL planet shaders, `native/build.bat`.

**Spec:** `docs/superpowers/specs/2026-12-28-ticketing-sandbox-close-detail-design.md` and `docs/superpowers/specs/2026-12-27-survival-tarp-and-beyond.md`.

## Global Constraints
- No loaded assets; procedural drawing and shaders only.
- Keep WCAG AA contrast for all new text, no em dashes in new copy, every drawn control must work, keep existing keyboard navigation.
- Keep save compatibility: `saves/settings.txt`, `survival_1.bin`, existing quality presets.
- Preserve the uncommitted tarp work in `survival.h`, `survival_build.inc`, `survival_test.inc`, `shaders/build.glsl`, `shaders/work.glsl`; refine only to compile and pass tests.
- Build with `native/build.bat`; shaders must translate to Vulkan, DirectX 12 and OpenGL.
- All headless checks write `docs/<name>.txt`; `FAILED` or `docs/error.txt` means broken. `docs/*.png` and `docs/*.txt` are gitignored.

## Review Focus
- **Typing while a ticket box is open:** F1 while flying, in the Esc menu, or in a seed field must open the box and route every character (including spaces, punctuation, Backspace, Enter, Ctrl+Enter, Esc) to the box, never to the world or seed field. Pinned by Task 2 and Task 3 dialog tests.
- **F1 capture timing:** the PNG must be written from the frame at the moment F1 was pressed, before the dialog covers the screen, and be present when the ticket is saved. Pinned by Task 2 file-existence check.
- **Enter in a seed field:** pressing Enter while typing a seed must only leave the field, not launch the world; pressing Enter again with no field focused launches. Pinned by Task 3 menu test.
- **Close-up detail at distance:** micro-relief must fade out as `px` grows so distant terrain and films do not shimmer, and setting it to 0 must reproduce the previous image. Pinned by Task 4 close-up test.
- **Tarp on posts placement and persistence:** two posts 1.6 to 4.4 m apart must hang the tarp, shelter the player, and drop the tarp when a post is removed; saves must still load. Pinned by Task 5 survival test.

---

### Task 1: Shared ticket storage, draft, and input routing

**Files:**
- Create: `native/src/tickets.h`
- Modify: `native/src/main.cpp:201-216`
- Modify: `native/beach/window.h:41-80`
- Modify: `native/beach/beachmap.cpp:108-120`

**Interfaces:**
- Produces in `namespace tickets`:
  - `std::wstring dir()` (creates `<root>\saves\tickets`), `int nextId()`, `std::wstring shotPath(int id)`, `std::wstring textPath(int id)`
  - `struct Draft { bool open = false; int id = 0; std::string category = "Bug"; std::string body; std::wstring shot; bool typeChar(wchar_t w); }` where `typeChar` handles Backspace (8), Enter/newline (13), Esc (27), printable ASCII, caps body at 600 chars, returns true on Ctrl+Enter submit (pass `bool submit = false` parameter for Ctrl+Enter)
  - `bool save(const Draft& d, const std::string& meta)` writes `<id>.txt` with `id`, `time`, `meta`, `category`, `shot`, `body`
  - `struct Entry { int id; std::string when, meta, category, body; std::wstring shot; }; std::vector<Entry> list();`
  - `bool readPng(const std::wstring& path, int& w, int& h, std::vector<uint8_t>& rgba)` decodes our own uncompressed RGB8 PNGs for menu thumbnails
- Produces in `beach/window.h`: `static void (*ticketChar)(WPARAM) = nullptr;` and `static void (*ticketKey)(WPARAM) = nullptr;`, called from `WM_CHAR` and `WM_KEYDOWN` before normal handling; `main.cpp` calls `startMenu.typeChar((wchar_t)w)` when the start menu owns focus.

- [ ] **Step 1: Write `native/src/tickets.h`** with the signatures above, UTF-8 conversion via `WideCharToMultiByte` for wide paths, and a stored-block zlib PNG reader for `writePng`/`writePNG` output only (returns false for any other PNG so it never crashes on a foreign file).
- [ ] **Step 2: Wire `WM_CHAR`/`WM_KEYDOWN` in `beach/window.h` and `native/src/main.cpp`** so `ticketChar`/`ticketKey` take precedence when set, and `startMenu.typing()` routes `WM_CHAR` to `StartMenu::typeChar`.
- [ ] **Step 3: Compile with `native/build.bat`** and check 0 errors.
- [ ] **Step 4: Commit** `native/src/tickets.h` and the input hooks.

### Task 2: In-game F1 capture and ticket dialog

**Files:**
- Modify: `native/beach/game.h` (add `tickets::Draft ticket` field to `Game`)
- Modify: `native/beach/moving.inc:4-13` (F1 capture, ticket input lock)
- Modify: `native/beach/panels.inc:11-27` (draw `ticketDialog`)
- Modify: `native/beach/menu.inc:182-197` (Esc menu "Report an issue (F1)" button)
- Modify: `native/beach/menu_test.inc:223-245` (ticket test block)
- Modify: `native/beach/beachmap.cpp` (install `ticketChar`/`ticketKey` callbacks on `game` creation)

**Interfaces:**
- Consumes: `tickets::Draft`, `tickets::nextId`, `tickets::shotPath`, `tickets::save`, `tickets::dir`, `ticketChar`/`ticketKey`.
- Produces: `void Game::ticketDialog(UI& ui, int W, int H)`; `void Game::ticketInput(wchar_t ch, bool submit)`.

- [ ] **Step 1: Add `tickets::Draft ticket` to `Game`**, plus `ticketDialog` and `ticketInput` declarations.
- [ ] **Step 2: Implement F1 in `Game::control`**: before `menuOpen` clears `in.hit`, if `in.hit[VK_F1]` and `!ticket.open`, set `ticket.id = tickets::nextId()`, `ticket.shot = tickets::shotPath(ticket.id)`, `this->shot = ticket.shot`, `ticket.open = true`, `ticket.body.clear()`, `ticket.category = "Bug"`, and call `setMenu(false)`/`capture(false)` so the mouse is free. While `ticket.open`, skip world control and `in.hit` clearing after `panels()` so the dialog owns input.
- [ ] **Step 3: Implement `Game::ticketDialog`**: modal sized to fit 1280x720+, steel/ledger styling matching `surv`, title "Report an issue (F1)", screenshot filename and "Picture saved with this ticket", category segments (Bug, Visual, Performance, Idea), scrollable multiline description box showing a typed caret, Save ticket / Cancel / Open folder buttons. `ticketInput` routes characters and Ctrl+Enter submit; Save calls `tickets::save` with mode (`Sandbox` or `Survival`), seed, radius, quality level and fps, then closes; Cancel leaves the PNG on disk only if the player saved (delete the unfiled PNG on cancel).
- [ ] **Step 4: Add a "Report an issue (F1)" button in the Esc menu rail above Resume** that closes the menu and opens the ticket dialog with a fresh capture.
- [ ] **Step 5: Add a headless test in `menu_test.inc`** that presses F1, checks `ticket.open` and the PNG exists, sends characters and Backspace, checks the body, saves, checks `<id>.txt` and `<id>.png`, and checks Esc cancels a second box. Report `ok` / `FAILED` lines in `docs/menu.txt`.
- [ ] **Step 6: Run `AtomicsVoxelEngine.exe --beach-shot menu`** and confirm 0 `FAILED` lines and that `saves/tickets/T-*.txt` and `.png` exist; commit.

### Task 3: Start menu Tickets page, F1 dialog, and Sandbox console overhaul

**Files:**
- Modify: `native/src/start_menu.h` (Screens, `ticket` draft, `ticketsOpen`/`ticketsPage`, `sandboxScreen`, `survivalScreen`, `draw`, `typeChar`, `typing`)
- Modify: `native/src/menu_art.h` (`starChart` polish + orbital gauge helper)
- Modify: `native/src/main.cpp` (`shootMenu`, `runTests` menu navigation test)
- Modify: `native/beach/settings.h` (add `CLOSE_DETAIL` used by Task 4 presets if desired; safe append before `COUNT`)

**Interfaces:**
- Consumes: `tickets::Draft`, `tickets::list`, `tickets::save`, `tickets::readPng`, `tickets::nextId`, `tickets::shotPath`, `UI::backTex[7]`.
- Produces: `StartMenu::TICKETS_PAGE` screen with `ticketListBox_` and `ticketReportBox_` for test clicking; `sandboxPreset(int)`.

- [ ] **Step 1: Fix known menu interaction bugs** in `start_menu.h`: `typeChar(13)` leaves the seed field without setting `startNow`; `sandboxScreen` Enter launch checks `!seedFocus`; Esc closes an open ticket dialog before leaving a mode screen; `ui.wantsMouse` set over panels; unique `ui.active` ids.
- [ ] **Step 2: Add Tickets page and F1 modal to `StartMenu`**: entry on Home footer, Sandbox and Survival screens; F1 in `main.cpp` `WndProc` calls `startMenu.report()` which captures the OpenGL frame via `screenshot(tickets::shotPath(id))` and opens the ticket modal; list shows saved tickets with a decoded PNG thumbnail in `backTex[7]`, description, and "Open folder" button.
- [ ] **Step 3: Rework `sandboxScreen` and `MenuArt::starChart`**: responsive layout (usable at 1280x720+), header with live seed/radius/weather readout, seed field with Roll/Clear, World/Physics/Distance/Weather tabs with clipped wheel scroll, Calm beach / Low gravity / Storm world quick presets that write real settings and clear or roll the seed as appropriate, bottom row All settings / Tickets / Back, right panel with orbital chart, world numbers and a compact control guide (including F1). Calm beach sets weather Clear, low waves and wind, low cloud cover, normal gravity, and clears the seed to the original world; Low gravity sets `GRAVITY` 1.62; Storm world sets weather Storm, high waves/wind.
- [ ] **Step 4: Extend `--shot`** with `native_menu_tickets`, `native_menu_ticket_box`, and `native_menu_sandbox` after clicking Calm beach; add a `--shot`-driven menu check in `main.cpp` that clicks every Sandbox tab and preset, enters and leaves the seed field with Enter (confirming it does not launch), opens Tickets, types an issue, saves and cancels, and writes `docs/menu_nav.txt` with `FAILED` only on a broken control.
- [ ] **Step 5: Run `--shot`**, inspect the new screenshots for overlap and contrast, fix any issues; commit.

### Task 4: Close-up surface detail setting and shaders

**Files:**
- Modify: `native/beach/settings.h` (append `CLOSE_DETAIL` before `COUNT` and `D[]` with `"close_detail"`, `"Close-up surface detail"`, `LOOK`, `SLIDER`, `0..2`, normal `1`, `graded = false`)
- Modify: `native/beach/settings_about.inc` (matching tooltip line)
- Modify: `native/beach/menu.inc:49-96` (`g.opt[8][2] = s[Settings::CLOSE_DETAIL]`)
- Modify: `native/beach/shaders/common.glsl:145-147` (document `opt[8].z` as close-up surface detail)
- Modify: `native/beach/shaders/shade.glsl:621-724` (`lookAt` and `sandLit` micro-relief)
- Modify: `native/beach/shaders/upscale.comp:607-640` (focus-gated micro-contrast finish)
- Modify: `native/beach/terrain_test.inc` or `native/beach/survival_test.inc` (close-up detail check)

**Interfaces:**
- Consumes: `Settings::CLOSE_DETAIL`, `Globals::opt[8][2]`, `px` (metres per pixel), `throughLens` spread.
- Produces: shader detail active when `opt[8].z > 0` and `px < 0.012`, faded by `smoothstep(0.012, 0.003, px)`; zero setting reproduces existing shading.

- [ ] **Step 1: Add the setting and pass it to `opt[8][2]`**; document in `common.glsl` and `settings_about.inc`.
- [ ] **Step 2: Add band-limited micro-detail in `shade.glsl`**: sub-centimetre grain, soil crumb and rock pore normal perturbation plus slight albedo/roughness variation in `lookAt` and `sandLit`, scaled by `opt[8].z` and a pixel-size fade so it never aliases when walking away; keep `grit.glsl` and existing DoF untouched.
- [ ] **Step 3: Add a focus-gated micro-contrast finish in `upscale.comp` k = 1**: computed from the existing 3x3 neighbourhood and `throughLens` sharpness, applied only where the depth-of-field blur radius is below 0.6 px and `opt[8].z > 0`, with a tiny blue-noise-like dither to avoid banding; no new buffers.
- [ ] **Step 4: Add a headless close-up test** that renders the same near-ground view at `CLOSE_DETAIL = 0`, `1` and `2`, compares the screenshots pixel-by-pixel (using the PNG reader or `ctx.read`) and checks that 0 vs 2 differ and 0 equals the baseline appearance, writing `docs/close_detail.txt`.
- [ ] **Step 5: Run `native/build.bat`** (verifies Vulkan, DX12 and OpenGL shader translation) and the close-up test; confirm 0 errors and 0 `FAILED`; commit.

### Task 5: Finish and verify tarp on posts

**Files (existing uncommitted work):**
- Modify: `native/beach/shaders/work.glsl`, `native/beach/shaders/build.glsl`, `native/beach/survival.h`, `native/beach/survival_build.inc`, `native/beach/survival_test.inc`

**Interfaces:**
- Consumes: `Survival::B_POST`, `Survival::CANVAS`, `Survival::ROPE`, `Game::thingAt`, `Game::pieceAt`, `Game::shelterHere`.
- Produces: `B_TARP_POSTS = 153` build plan and `tarpBetween(p, seed, span)` shader SDF.

- [ ] **Step 1: Run `native/build.bat`** to verify the current tarp work compiles on all shader backends; fix any compile errors in the tarp files only.
- [ ] **Step 2: Run `AtomicsVoxelEngine.exe --beach-shot terrain survival`** (or the targeted `--beach-shot` survival test that includes `docs/survival_test.inc`) and check `docs/survival.txt` for the three tarp checks: "two posts stand where you put them", "a tarp hangs between the posts", "the tarp keeps off the weather". Fix any failure in placement, `thingHolds`, `buildShown`, `shelterHere` or `tarpBetween`.
- [ ] **Step 3: Inspect `docs/survival_b_tarp_posts.png`** for a sagging canvas between two posts and correct any visual clipping or misplaced guy lines; commit the tarp files together.

### Task 6: Full regression and menu polish

**Files:** `docs/HANDOFF.md` (update if needed)

- [ ] **Step 1: Run `native/build.bat`** end to end.
- [ ] **Step 2: Run `--shot`** plus headless suites `--beach-shot menu`, `--beach-shot look`, `--beach-shot terrain survival`, `--beach-shot planet tools`, `--beach-shot powers`, `--beach-shot weather`; check every `docs/*.txt` for `FAILED` and `docs/error.txt`.
- [ ] **Step 3: Check menu screenshots at 1280x720 and 1600x900** for clipped labels, overlapping controls, and low-contrast text; fix and rebuild.
- [ ] **Step 4: Commit** with a clear message describing ticketing, Sandbox console, close-up detail and tarp on posts.
