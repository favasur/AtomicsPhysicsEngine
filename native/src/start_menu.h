// The start menu: over pictures of the world the name of the game, the two games as cards, and a row of buttons. The settings,
// the shader packs and what is new open as a page in their place. Choosing a game opens its own screen: a surveyor's field desk
// for Survival, an orbital console for Sandbox. Included by main.cpp.
#pragma once
#include "graphics_api.h"
#include "title_sand.h"
#include "ui.h"
#include "menu_art.h"
#include "whats_new.h"
#include "../beach/settings.h"
#include "../beach/settings_rows.h"

struct StartMenu {
  enum Choice { NONE = -1, PLAY, SURVIVAL, SETTINGS_PAGE, PACKS_PAGE, NEWS_PAGE, QUIT, CHOICES };
  enum Screen { HOME, SANDBOX, SURVIVAL_MODE };

  // SETTINGS_PAGE, PACKS_PAGE, NEWS_PAGE, or NONE: the two games
  int page = NONE;
  Screen screen = HOME, returnScreen = HOME;
  std::string seedText;  // optional Survival world seed; empty is the original world
  bool seedFocus = false, startNow = false;
  // a key pressed since the last picture
  int key = 0;
  // the game must read the settings again
  bool changed = false;
  // empty in a test run: then nothing is read or written
  std::wstring settingsFile;
  int screenHz = 60;

  struct Box {
    int x, y, w, h;
  };

  Box startBox_{ 0, 0, 0, 0 };  // where the launch button of the current mode screen stands, for tests

  // where the parts stand, for a window of W x H units
  struct Layout {
    int W, H, left, title, cards, cardW, cardH, row, bw;
    bool two;  // the buttons stand in two rows

    Layout(int W, int H) : W(W), H(H) {
      left = std::clamp(W / 15, 28, 120);
      cardW = std::min(350, (W - 2 * left - GAP) / 2);
      cardH = std::clamp(H / 4, 100, 224);
      two = cardW < 280;
      const int all = TITLE + cardH + GAP + (two ? 2 : 1) * (TALL + 12) + 50;
      title = std::max(8, (H - all) * 2 / 5);
      cards = title + TITLE;
      row = cards + cardH + GAP;
      const int n = two ? 2 : 4;
      bw = (2 * cardW + GAP - (n - 1) * 12) / n;
    }

    Box button(int i) const {
      if (i <= SURVIVAL) return { left + i * (cardW + GAP), cards, cardW, cardH };
      const int k = i - SETTINGS_PAGE, n = two ? 2 : 4;
      return { left + k % n * (bw + 12), row + k / n * (TALL + 12), bw, TALL };
    }

    UI::Page open() const {
      const int edge = std::clamp(H / 22, 12, 44), x = std::min(left, 64);
      return { x, edge, std::min(W - 2 * x, 1060), std::min(H - 2 * edge, 860) };
    }
  };

  void open(int p) {
    page = p;
    scroll = 0;
    if (p == PACKS_PAGE) settingsPage = Settings::PACKPAGE;
    else if (settingsPage == Settings::PACKPAGE) settingsPage = Settings::PICTURE;
    read();
  }

  // the settings as they lie on the disk
  void read() {
    if (settingsFile.empty()) return;
    set_ = Settings();
    set_.v[Settings::TARGET] = (float)std::clamp(screenHz, 60, 165);
    set_.load(settingsFile);
    // a file from before the game chose by itself: those numbers are yours
    if (set_.old) set_.v[Settings::AUTOPICK] = 0;
  }

  uint32_t seedHash() const {
    if (seedText.empty()) return 0;
    uint32_t h = 2166136261u;
    for (unsigned char c : seedText) {
      h ^= c;
      h *= 16777619u;
    }
    return h ? h : 1;
  }

  std::string randomSeed() const {
    static uint32_t tick = 0;
    tick = tick * 1664525u + 1013904223u + (uint32_t)GetTickCount64();
    char b[16];
    snprintf(b, sizeof b, "%06x", (tick >> 8) & 0xFFFFFFu);
    return b;
  }

  bool typing() const { return (screen == SURVIVAL_MODE || screen == SANDBOX) && seedFocus; }

  void typeChar(wchar_t w) {
    if (w == 8 && !seedText.empty()) seedText.pop_back();
    else if (w == 27) seedFocus = false;
    else if (w == 13) seedFocus = false, startNow = true;
    else if (w >= 32 && w < 127 && (isalnum((unsigned char)w) || w == '-' || w == '_') && seedText.size() < 16)
      seedText.push_back((char)w);
    key = 0;
  }

  // draws everything; what was chosen: PLAY, SURVIVAL, QUIT or NONE. trouble: what went wrong, or null. place: what the
  // picture behind shows
  int draw(UI& ui, double now, bool started, const char* trouble, const char* place) {
    const int W = ui.wide(), H = ui.tall();
    const Layout l(W, H);
    int go = NONE;
    if (key == VK_ESCAPE) {
      if (screen != HOME) {
        screen = HOME;
        returnScreen = HOME;
        seedFocus = false;
        key = 0;
        return NONE;
      }
      page = NONE;
    }
    if (page == NONE) {
      if (screen == SANDBOX) go = sandboxScreen(ui, now, started);
      else if (screen == SURVIVAL_MODE) go = survivalScreen(ui, now, started);
      else go = home(ui, now, started, place);
    } else if (page == NEWS_PAGE) news(ui, l.open());
    else settings(ui, l.open());
    if (trouble) {
      const int w = std::min(620, W - 60), h = ui.paragraph(0, 0, w - 74, trouble, UI::WHITE, 1, false);
      const float x = (W - w) / 2.f, y = (float)H - h - 60;
      ui.glass(x, y, (float)w, h + 30.f, 1);
      ui.sign(UI::BLAST, x + 18, y + 14, UI::CORAL);
      ui.paragraph((int)x + 54, (int)y + 16, w - 74, trouble, UI::WHITE);
    }
    saveSettings();
    key = 0;
    if (go == NEWS_PAGE || go == SETTINGS_PAGE || go == PACKS_PAGE) {
      returnScreen = screen;
      open(go);
      return NONE;
    }
    if (go == PLAY || go == SURVIVAL) screen = HOME;
    return go;
  }

private:
  // the height of the name with the line under it, the room between the cards, and the height of a button
  static constexpr int TITLE = 158, GAP = 18, TALL = 50;
  TitleSand sand;
  int picked = PLAY, mouseX = -1, mouseY = -1, settingsPage = Settings::PICTURE, version = 0;
  bool keys = false;  // the arrows were used last, not the mouse
  int scroll = 0, sandboxTab = Settings::WORLDPAGE;
  using C = MenuArt::C;

  void saveSettings() {
    if (set_.dirty && !uiIdle) {
      if (!settingsFile.empty()) set_.save();
      set_.dirty = false;
      changed = true;
    }
  }
  bool uiIdle = false;  // set while a mouse button is held, as in settings()

  // a pressed plate: wood and canvas for Survival, steel for Sandbox
  bool plate(UI& ui, const Box& b, uintptr_t id, const char* label, bool on, bool steel = false, float big = 1) {
    const bool over = ui.over((float)b.x, (float)b.y, (float)b.w, (float)b.h) && !ui.wantsMouse;
    if (over && ui.mPressed) ui.active = id;
    const bool held = over && ui.mDown && ui.active == id;
    const bool hit = over && ui.mReleased && ui.active == id;
    const float y = (float)b.y + (held ? 1.5f : 0.f);
    if (steel) {
      ui.round((float)b.x, y, (float)b.w, (float)b.h, on ? MenuArt::STEEL_LIGHT : MenuArt::SPACE, 0.95f);
      ui.edge((float)b.x, y, (float)b.w, (float)b.h, on ? MenuArt::CYAN : MenuArt::STEEL_LIGHT, on ? 0.95f : 0.5f);
      ui.rect((float)b.x + 6, y + 4, 2, (float)b.h - 8, on ? MenuArt::CYAN : MenuArt::STEEL_LIGHT, on ? 0.9f : 0.4f);
      ui.text((float)b.x + 18, y + ((float)b.h - ui.lineH * big) / 2, label, on ? MenuArt::PALE : MenuArt::CYAN, 1, big);
    } else {
      MenuArt::scrap(ui, (float)b.x, y, (float)b.w, (float)b.h, (float)(id % 97));
      if (on) ui.rect((float)b.x + 2, y + 2, (float)b.w - 4, (float)b.h - 4, MenuArt::SAND, 0.22f);
      ui.round((float)b.x + 6, y + 5, (float)b.w - 12, (float)b.h - 10, MenuArt::CANVAS, on ? 0.95f : 0.82f);
      if (on) ui.edge((float)b.x + 2, y + 2, (float)b.w - 4, (float)b.h - 4, MenuArt::SAND, 0.9f);
      ui.text((float)b.x + 18, y + ((float)b.h - ui.lineH * big) / 2, label, MenuArt::INK, 1, big);
    }
    return hit && on;
  }

  int home(UI& ui, double now, bool started, const char* place) {
    const int W = ui.wide(), H = ui.tall();
    const Layout l(W, H);
    MenuArt::board(ui, l.left - 18, l.title - 26, 2 * l.cardW + GAP + 36, l.cardH + GAP + TALL + 50, 23);
    // a stitched strip behind the tagline, so the words sit on canvas
    MenuArt::canvas(ui, l.left - 4, l.title + 94, std::min((float)(2 * l.cardW + GAP + 8), 690.f), 34, 31);
    sand.draw(ui, "ATOMICS", l.left - 4.f, l.title - 14.f, now);
    ui.text((float)l.left + 10, l.title + 101.f, "A whole planet of sand, water and stone. Dig it, build on it, blow it up.", MenuArt::INK, 1, 1.1f);
    const int go = buttons(ui, l, started);
    MenuArt::canvas(ui, l.left - 10, (float)H - ui.lineH - 26, std::min((float)W - 2 * l.left + 20, 900.f), ui.lineH + 20.f, 47);
    footer(ui, l, place);
    return go;
  }

  int buttons(UI& ui, const Layout& l, bool started) {
    static constexpr const char* names[CHOICES] = { "Sandbox", "Survival", "Settings", "Shader packs", "What's new", "Quit" };
    static constexpr UI::Icon signs[CHOICES] = { UI::PLAY, UI::PLAY, UI::GEAR, UI::SPARK, UI::NEWS, UI::DOOR };
    const char* const about[] = { started ? "Back to where you were" : "Every power, every planet, no limits",
                                  "A small wild planet. Craft, hunt, build" };
    int go = NONE;
    if (const int step = key == VK_DOWN || key == VK_RIGHT || key == VK_TAB ? 1 : key == VK_UP || key == VK_LEFT ? CHOICES - 1 : 0) {
      picked = (picked + step) % CHOICES;
      keys = true;
    }
    if (key == VK_RETURN || key == VK_SPACE) go = picked;
    // the mouse takes over only when it moves
    const bool moved = ui.mx != mouseX || ui.my != mouseY;
    mouseX = ui.mx;
    mouseY = ui.my;
    if (moved) keys = false;
    for (int i = 0; i < CHOICES; i++) {
      const Box b = l.button(i);
      const float x = (float)b.x, w = (float)b.w, h = (float)b.h;
      const bool over = ui.over(x, (float)b.y, w, h);
      const uintptr_t id = 0x1530u + i;
      if (over && moved) picked = i;
      if (over && ui.mPressed) ui.active = id;
      const bool held = over && ui.mDown && ui.active == id;
      if (over && ui.mReleased && ui.active == id) go = i;
      const float g = ui.ease(id, over || keys && i == picked), y = b.y + (held ? 1.f : 0.f);
      if (i == PLAY) {
        MenuArt::sandboxCard(ui, x, y, w, h, 7, g);
        ui.roundPicture(x + 10, y + 10, w - 20, h - 90, 2 + i, 0, 0, 1, 1, 0.55f);
        MenuArt::canvas(ui, x + 10, y + h - 76, w - 20, 66, 13);
        ui.text(x + 20, y + h - 68, names[i], MenuArt::INK, 1, 1.9f);
        ui.text(x + 20, y + h - 34, about[i], MenuArt::INK, 0.95f);
        ui.ball(x + w - 34, y + h - 48, UI::PILL, MenuArt::STEEL_LIGHT);
        ui.sign(UI::RIGHT, x + w - 46, y + h - 60, MenuArt::INK);
      } else if (i == SURVIVAL) {
        // lashed from twigs, scrap and canvas
        MenuArt::survivalCard(ui, x, y, w, h, 19, g);
        ui.roundPicture(x + 14, y + 14, w - 28, h - 96, 2 + i, 0, 0, 1, 1, 0.45f);
        ui.text(x + 20, y + h - 70, names[i], MenuArt::INK, 1, 1.9f);
        ui.text(x + 20, y + h - 36, about[i], MenuArt::INK, 0.95f);
        ui.ball(x + w - 34, y + h - 48, UI::PILL, MenuArt::CORD);
        ui.sign(UI::RIGHT, x + w - 46, y + h - 60, MenuArt::INK);
      } else {
        MenuArt::scrap(ui, x, y, w, h, 41 + i);
        ui.round(x + 4, y + 4, w - 8, h - 8, MenuArt::CANVAS, 0.85f + 0.15f * g);
        if (g > 0.1f) ui.edge(x + 2, y + 2, w - 4, h - 4, MenuArt::SAND, 0.3f + 0.6f * g);
        const int tw = ui.textW(names[i]);
        const float from = x + std::max(12.f, (w - tw - 34) / 2);
        ui.sign(signs[i], from, y + (h - 24) / 2, MenuArt::INK);
        ui.text(from + 34, y + (h - ui.lineH + 3) / 2, names[i], MenuArt::INK);
      }
      if (keys && i == picked) ui.edge(x - 4, y - 4, w + 8, h + 8, MenuArt::SAND, 1, UI::LARGE);
    }
    // the two cards open their own screen; their launch buttons return PLAY or SURVIVAL
    if (go == PLAY || go == SURVIVAL) {
      screen = go == PLAY ? SANDBOX : SURVIVAL_MODE;
      seedFocus = false;
      startNow = false;
      return NONE;
    }
    return go;
  }

  // ---- the Survival field desk
  int survivalScreen(UI& ui, double now, bool started) {
    using S = Settings;
    const int W = ui.wide(), H = ui.tall();
    const float bw = std::min(W - 60.f, 1200.f), bh = std::min(H - 60.f, 760.f), bx = (W - bw) / 2, by = (H - bh) / 2;
    const float lx = bx + 34, ly = by + 124, lw = bw * 0.54f, lh = bh - 166;
    const float rx = lx + lw + 20, rw = bx + bw - 34 - rx;
    MenuArt::board(ui, bx, by, bw, bh, 61);
    MenuArt::scrap(ui, bx + 26, by + 26, bw - 52, 76, 67);
    MenuArt::canvas(ui, bx + 34, by + 32, std::min(bw - 260.f, 560.f), 64, 71);
    ui.text(bx + 48, by + 38, "SURVIVAL", MenuArt::INK, 1, 1.7f);
    ui.text(bx + 48, by + 68, "A small wild planet. Gather, craft, build, survive the night.", MenuArt::INK, 0.95f);
    ui.roundPicture(bx + bw - 126, by + 34, 88, 60, 1, 0, 0, 1, 1, 0.9f);

    MenuArt::canvas(ui, lx, ly, lw, lh, 73);
    const float pad = 16, rowW = lw - 2 * pad;
    float y = ly + 18;
    const auto row = [&](float h) {
      Box b{ int(lx + pad), int(y), int(rowW), int(h) };
      y += h + 12;
      return b;
    };
    if (plate(ui, row(48), 0x7001u, started ? "Continue Survival (Enter)" : "Begin Survival (Enter)", true))
      startNow = true;
    if (plate(ui, row(44), 0x7002u, "New world with a fresh seed", true)) {
      seedText = randomSeed();
      seedFocus = false;
      startNow = true;
    }

    // world seed
    ui.text(lx + pad, y + 2, "World seed", MenuArt::INK, 1, 1.05f);
    ui.text(lx + pad + 190, y + 2, "Empty: the original world", MenuArt::INK, 0.9f);
    y += 26;
    const Box field{ int(lx + pad), int(y), int(rowW - 136), 40 };
    ui.rect((float)field.x, (float)field.y, (float)field.w, (float)field.h, MenuArt::DARK, 0.9f);
    ui.edge((float)field.x, (float)field.y, (float)field.w, (float)field.h,
            seedFocus ? MenuArt::SAND : MenuArt::STITCH, seedFocus ? 1.f : 0.85f);
    const std::string shown = seedText.empty() ? "default world" : seedText;
    ui.text((float)field.x + 12, (float)field.y + 10, shown.c_str(), seedText.empty() ? MenuArt::PALE_DIM : MenuArt::PALE, 1, 1.05f);
    if (seedFocus && (int)(now * 2) % 2 == 0)
      ui.rect((float)field.x + 14 + ui.textW(shown.c_str(), 1.05f), (float)field.y + 10, 2, ui.lineH, MenuArt::SAND);
    if (ui.over((float)field.x, (float)field.y, (float)field.w, (float)field.h) && ui.mPressed) {
      seedFocus = true;
      ui.active = 0x7003u;
    }
    const Box roll{ field.x + field.w + 10, field.y, 58, 40 }, clear{ roll.x + 64, field.y, 54, 40 };
    if (plate(ui, roll, 0x7004u, "Roll", true)) seedText = randomSeed();
    if (plate(ui, clear, 0x7005u, "Clear", true)) seedText.clear();
    y += 52;

    // weather and creative mode, wired to real settings
    ui.text(lx + pad, y + 2, "Weather", MenuArt::INK, 1, 1.05f);
    y += 26;
    static constexpr const char* WNAME[4] = { "Clear", "Cloudy", "Rain", "Storm" };
    const int wChoice = std::clamp((int)std::lround(set_.v[S::WEATHER]), 0, 3);
    const float cw = (rowW - 3 * 8) / 4;
    for (int k = 0; k < 4; k++) {
      const Box b{ int(lx + pad + k * (cw + 8)), int(y), int(cw), 36 };
      if (plate(ui, b, 0x7010u + k, WNAME[k], k == wChoice)) {
        set_.v[S::WEATHER] = (float)k;
        set_.dirty = true;
      }
    }
    y += 48;
    if (plate(ui, row(42), 0x7020u, set_.on(S::CREATIVE) ? "Creative mode: on" : "Creative mode: off", true)) {
      set_.v[S::CREATIVE] = set_.on(S::CREATIVE) ? 0 : 1;
      set_.dirty = true;
    }
    if (plate(ui, row(42), 0x7021u, "All settings", true)) return SETTINGS_PAGE;
    if (plate(ui, row(42), 0x7022u, "Back (Esc)", true)) screen = HOME;

    // field notes on stitched canvas
    MenuArt::canvas(ui, rx, ly, rw, lh, 79);
    ui.text(rx + 22, ly + 20, "Survey crew notes", MenuArt::INK, 1, 1.35f);
    ui.rect(rx + 22, ly + 50, rw - 44, 2, MenuArt::STITCH, 0.8f);
    float ny = ly + 66;
    const char* notes[] = {
      "You land with empty hands. Take sticks, stone, flint and fibre from the woods, then carve a knife and a spear or a bow.",
      "Caves behind the outcrops hold copper, coal and iron. Smelt ore in a furnace, then hammer the bar at an anvil.",
      "Raise walls, a roof and a hearth before dark. Tab is your book of things, E uses what you look at, B puts up a piece.",
      "A seed changes the land, the rivers and where you begin. Leave it empty to return to the original world."
    };
    for (const char* t : notes) ny += ui.paragraph((int)(rx + 22), (int)ny, (int)(rw - 44), t, MenuArt::INK) + 18;
    char buf[160];
    snprintf(buf, sizeof buf, "Seed on this desk: %s", seedText.empty() ? "default" : seedText.c_str());
    ui.text(rx + 22, ly + lh - 44, buf, MenuArt::INK, 0.95f);
    startBox_ = { int(lx + pad), int(ly + 18), int(rowW), 48 };
    if (startNow || key == VK_RETURN && !seedFocus) {
      startNow = false;
      return SURVIVAL;
    }
    return NONE;
  }

  // ---- the Sandbox orbital console
  int sandboxScreen(UI& ui, double now, bool started) {
    using S = Settings;
    const int W = ui.wide(), H = ui.tall();
    const float bw = std::min(W - 60.f, 1200.f), bh = std::min(H - 60.f, 760.f), bx = (W - bw) / 2, by = (H - bh) / 2;
    const float lx = bx + 30, ly = by + 124, lw = bw * 0.54f, lh = bh - 166;
    const float rx = lx + lw + 20, rw = bx + bw - 30 - rx;
    ui.rect(bx - 6, by - 6, bw + 12, bh + 12, MenuArt::SPACE, 0.85f);
    MenuArt::starChart(ui, bx, by, bw, bh, 91);
    ui.edge(bx, by, bw, bh, MenuArt::CYAN, 0.75f);
    ui.rect(bx + 20, by + 22, bw - 40, 80, MenuArt::STEEL, 0.95f);
    ui.rect(bx + 20, by + 22, 3, 80, MenuArt::CYAN);
    ui.text(bx + 38, by + 30, "SANDBOX", MenuArt::PALE, 1, 1.7f);
    ui.text(bx + 38, by + 64, "Every power, every planet, no limits.", MenuArt::CYAN, 1);
    ui.roundPicture(bx + bw - 140, by + 28, 104, 68, 2, 0, 0, 1, 1, 0.9f);

    ui.rect(lx, ly, lw, lh, MenuArt::STEEL, 0.94f);
    ui.edge(lx, ly, lw, lh, MenuArt::CYAN, 0.45f);
    const float pad = 16, rowW = lw - 2 * pad;
    if (plate(ui, { int(lx + pad), int(ly + 16), int(rowW), 48 }, 0x8001u,
              started ? "Continue Sandbox (Enter)" : "Launch Sandbox (Enter)", true, true))
      return PLAY;

    // the world seed, shared with Survival
    float y = ly + 74;
    ui.text(lx + pad, y, "World seed", MenuArt::PALE, 1, 1.0f);
    ui.text(lx + pad + 170, y, "Empty: the original world", MenuArt::CYAN, 0.85f);
    y += 24;
    const Box field{ int(lx + pad), int(y), int(rowW - 136), 36 };
    ui.rect((float)field.x, (float)field.y, (float)field.w, (float)field.h, MenuArt::SPACE, 0.9f);
    ui.edge((float)field.x, (float)field.y, (float)field.w, (float)field.h,
            seedFocus ? MenuArt::CYAN : MenuArt::STEEL_LIGHT, seedFocus ? 1.f : 0.7f);
    const std::string shown = seedText.empty() ? "default world" : seedText;
    ui.text((float)field.x + 12, (float)field.y + 9, shown.c_str(), seedText.empty() ? MenuArt::PALE_DIM : MenuArt::PALE, 1, 1.0f);
    if (seedFocus && (int)(now * 2) % 2 == 0)
      ui.rect((float)field.x + 14 + ui.textW(shown.c_str()), (float)field.y + 9, 2, ui.lineH, MenuArt::CYAN);
    if (ui.over((float)field.x, (float)field.y, (float)field.w, (float)field.h) && ui.mPressed) {
      seedFocus = true;
      ui.active = 0x8003u;
    }
    const Box roll{ field.x + field.w + 10, field.y, 58, 36 }, clear{ roll.x + 64, field.y, 54, 36 };
    if (plate(ui, roll, 0x8004u, "Roll", true, true)) seedText = randomSeed();
    if (plate(ui, clear, 0x8005u, "Clear", true, true)) seedText.clear();
    y += 46;

    // real settings pages: the world, space, physics and weather
    static constexpr int TABS[4] = { S::WORLDPAGE, S::PHYSICS, S::DISTANCE, S::WEATHERPAGE };
    const float tw = (rowW - 3 * 8) / 4;
    for (int k = 0; k < 4; k++) {
      const Box b{ int(lx + pad + k * (tw + 8)), int(y), int(tw), 34 };
      if (plate(ui, b, 0x8010u + k, S::PAGE[TABS[k]], sandboxTab == TABS[k], true)) sandboxTab = TABS[k];
    }
    y += 44;
    const float listBottom = ly + lh - 96;
    ui.clipped = true;
    ui.clipX0 = lx + 6;
    ui.clipY0 = y - 4;
    ui.clipX1 = lx + lw - 6;
    ui.clipY1 = listBottom;
    ui.cx = (int)(lx + pad);
    ui.cy = (int)y;
    ui.cw = (int)(rowW - 10);
    if (ui.over(lx, y, lw, listBottom - y)) scroll -= ui.wheel;
    const float lwKeep = ui.labelW, rhKeep = ui.rowH;
    const bool now_ = settingsRows(ui, set_, sandboxTab, 0, "DLSS by NVIDIA. It needs an RTX card; on others the first kind is used.");
    ui.labelW = lwKeep;
    ui.rowH = rhKeep;
    ui.clipped = false;
    (void)now_;
    if (plate(ui, { int(lx + pad), int(ly + lh - 80), int(rowW / 2 - 4), 40 }, 0x8020u, "All settings", true, true)) {
      returnScreen = SANDBOX;
      page = SETTINGS_PAGE;
      settingsPage = S::PICTURE;
      scroll = 0;
      read();
    }
    if (plate(ui, { int(lx + pad + rowW / 2 + 4), int(ly + lh - 80), int(rowW / 2 - 4), 40 }, 0x8021u, "Back (Esc)", true, true))
      screen = HOME;

    // the right panel: a star chart and real numbers from the world
    ui.rect(rx, ly, rw, lh, MenuArt::SPACE, 0.92f);
    MenuArt::starChart(ui, rx + 14, ly + 14, rw - 28, lh * 0.44f, 97);
    ui.edge(rx + 14, ly + 14, rw - 28, lh * 0.44f, MenuArt::CYAN, 0.35f);
    float ny = ly + lh * 0.44f + 36;
    char rbuf[96];
    snprintf(rbuf, sizeof rbuf, "Planet radius: %.0f km. Fly up and watch the horizon curve.", set_.v[S::WORLD_RADIUS]);
    const char* facts[] = { rbuf,
                            "43 powers: black hole, tornado, volcano, flood, meteors, a nuke.",
                            "The moon is 2,100 km up. Land, dig, or blow it apart with J.",
                            "Rime and Ember are two voxel planets beyond the moon.",
                            "Space: twice to take off, F to land, Tab for the powers." };
    for (const char* t : facts) ny += ui.paragraph((int)(rx + 20), (int)ny, (int)(rw - 40), t, MenuArt::PALE) + 12;
    startBox_ = { int(lx + pad), int(ly + 16), int(rowW), 48 };
    if (startNow || key == VK_RETURN) {
      startNow = false;
      return PLAY;
    }
    return NONE;
  }

  static void footer(UI& ui, const Layout& l, const char* place) {
    const float y = float(l.H - ui.lineH - 16);
    // the credit NVIDIA's DLSS licence asks for
    const std::string credit = std::string(NEWS[0].title) + "     NVIDIA DLSS by NVIDIA";
    ui.text((float)l.left + 6, y, credit.c_str(), MenuArt::INK, 0.85f);
    if (*place) {
      const float x = (float)l.W - l.left - ui.textW(place);
      ui.sign(UI::PEAKS, x - 32, y - 3, MenuArt::INK);
      ui.text(x, y, place, MenuArt::INK, 0.95f);
    }
  }

  // the way back, in the lower corner of the rail
  void back(UI& ui, const UI::Page& p) {
    ui.cx = p.x + 14;
    ui.cy = p.y + p.h - 56;
    if (ui.button("Back (Esc)", false, p.rail - 28, 40, UI::BACK)) {
      page = NONE;
      screen = returnScreen;
      returnScreen = HOME;
    }
  }

  void news(UI& ui, const UI::Page& p) {
    // the versions are the tabs
    std::vector<int> from;
    for (int i = 0; i < (int)std::size(NEWS); i++)
      if (!NEWS[i].text) from.push_back(i);
    ui.pageBegin(p, NEWS[from[version]].title, scroll);
    ui.cy += 4;
    for (int i = from[version] + 1; i < (int)std::size(NEWS) && NEWS[i].text; i++) {
      ui.text((float)ui.cx, (float)ui.cy, NEWS[i].title, UI::ACCENT, 1, 1.1f);
      ui.cy += ui.high[UI::SUB] + 4;
      ui.words(NEWS[i].text, UI::mix(UI::SOFT, UI::WHITE, 0.6f));
      ui.cy += 16;
    }
    ui.pageEnd(p, scroll, "README.md, beside Play.bat, explains every key and power.");
    ui.cy = p.y + 24;
    for (int k = 0; k < (int)from.size(); k++) {
      ui.cx = p.x + 14;
      if (ui.tab(NEWS[from[k]].title, UI::NEWS, k == version, p.rail - 28, 40)) {
        version = k;
        scroll = 0;
      }
    }
    back(ui, p);
  }

  void settings(UI& ui, const UI::Page& p) {
    using S = Settings;
    S& s = set_;
    const S was = s;
    const auto& api = graphics::choice;
    const int runs = api.want ? api.want : api.now ? api.now : api.found;
    ui.pageBegin(p, S::PAGE[settingsPage], scroll);
    const bool now = settingsPage == S::PACKPAGE
                         ? (shaderpack::page(ui, runs == graphics::VULKAN), false)
                         : settingsRows(ui, s, settingsPage, 0, "DLSS by NVIDIA. It needs an RTX card; on others the first kind is used.");
    ui.pageEnd(p, scroll, "Point at a setting to read what it does. Changes are saved at once.");
    static constexpr int LIST[] = { S::PICTURE, S::PACKPAGE, S::DETAIL, S::DISTANCE, S::PHYSICS, S::LOOK, S::WEATHERPAGE, S::WORLDPAGE, S::CONTROLS, S::CHEATS };
    ui.cy = p.y + 24;
    const int tall = std::min(42, (p.h - 100) / (int)std::size(LIST) - 2);
    for (int k : LIST) {
      ui.cx = p.x + 14;
      if (ui.tab(S::PAGE[k], pageSign<UI>(k), k == settingsPage, p.rail - 28, tall)) {
        settingsPage = k;
        scroll = 0;
      }
    }
    uiIdle = ui.mDown;
    back(ui, p);
    if (now) {
      // your own choice stays
      if (s.graded(was) && s.on(S::AUTOPICK) == was.on(S::AUTOPICK)) s.v[S::AUTOPICK] = 0;
      s.dirty = true;
    }
  }
};
