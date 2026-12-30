// The start menu: over pictures of the world the name of the game, the two games as cards, and a row of buttons. The settings,
// the shader packs and what is new open as a page in their place. Choosing a game opens its own screen: a surveyor's field desk
// for Survival, an orbital console for Sandbox. Included by main.cpp.
#pragma once
#include "graphics_api.h"
#include "title_sand.h"
#include "ui.h"
#include "menu_art.h"
#include "whats_new.h"
#include "../engine/settings.h"
#include "../engine/settings_rows.h"
#include "../engine/shaders/planet_scale.glsl"
#include "../src/tickets.h"
#include <functional>

struct StartMenu {
  enum Choice { NONE = -1, PLAY, SURVIVAL, SETTINGS_PAGE, PACKS_PAGE, NEWS_PAGE, QUIT, CHOICES, TICKETS_PAGE = CHOICES };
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
  // headless world-creation radius for a future slider: in kilometres, read before the first sandbox world is made
  double worldRadiusKm = ATOMICS_PLANET_RADIUS / 1000.0;
  bool radiusChosen = false;

  struct Box {
    int x, y, w, h;
  };

  Box startBox_{ 0, 0, 0, 0 };  // where the launch button of the current mode screen stands, for tests
  Box sandboxPresetBox(UI& ui, int k) const {
    const int W = ui.wide(), H = ui.tall();
    const float bw = std::min((float)W - 60.f, 1200.f), bh = std::min((float)H - 60.f, 760.f);
    const float lx = (W - bw) / 2 + 30, ly = (H - bh) / 2 + 114;
    const float pad = 16, rowW = bw * 0.54f - 2 * pad, pw = (rowW - 16) / 3;
    return { int(lx + pad + k * (pw + 8)), int(ly + 66 + 24 + 46), int(pw), 34 };
  }
  Box sandboxTabBox(UI& ui, int k) const {
    const int W = ui.wide(), H = ui.tall();
    const float bw = std::min((float)W - 60.f, 1200.f), bh = std::min((float)H - 60.f, 760.f);
    const float lx = (W - bw) / 2 + 30, ly = (H - bh) / 2 + 114;
    const float pad = 16, rowW = bw * 0.54f - 2 * pad, tw = (rowW - 24) / 4;
    return { int(lx + pad + k * (tw + 8)), int(ly + 66 + 24 + 46 + 44), int(tw), 34 };
  }
  Box seedFieldBox(UI& ui) const {
    const int W = ui.wide(), H = ui.tall();
    const bool sandbox = screen == SANDBOX;
    const float bw = std::min((float)W - 60.f, 1200.f), bh = std::min((float)H - 60.f, 760.f);
    const float lx = (W - bw) / 2 + (sandbox ? 30.f : 34.f), ly = (H - bh) / 2 + (sandbox ? 114.f : 124.f);
    const float pad = 16, rowW = bw * (sandbox ? 0.54f : 0.54f) - 2 * pad;
    const float y = sandbox ? ly + 66 + 24 : ly + 18 + 48 + 12 + 44 + 12 + 26;
    return { int(lx + pad), int(y), int(rowW - 144), sandbox ? 36 : 40 };
  }
  Box ticketListBox_{ 0, 0, 0, 0 }, ticketReportBox_{ 0, 0, 0, 0 };  // the Tickets page controls, for tests
  tickets::Draft ticket;  // F1 issue report typed on the start menu
  int ticketScroll = 0;
  int ticketSelected = 0;
  std::function<void(const std::wstring&)> capture;  // main.cpp reads the OpenGL frame into a PNG path
  std::wstring thumbLoaded;
  int tab() const { return sandboxTab; }
  const Settings& options() const { return set_; }
  void ticketInput(wchar_t ch, bool submit = false) {
    if (!ticket.open) return;
    if (ch == 27) {
      ticketCancel();
      return;
    }
    if (ch == 13 && submit) {
      ticketSave();
      return;
    }
    ticket.typeChar(ch, false);
  }

  Box sandboxTicketsBox(UI& ui) const {
    const int W = ui.wide(), H = ui.tall();
    const float bw = std::min((float)W - 60.f, 1200.f), bh = std::min((float)H - 60.f, 760.f);
    const float lx = (W - bw) / 2 + 30, ly = (H - bh) / 2 + 114;
    const float pad = 16, rowW = bw * 0.54f - 2 * pad, b3 = (rowW - 16) / 3;
    return { int(lx + pad + b3 + 8), int(ly + (bh - 150) - 64), int(b3), 40 };
  }
  Box footerTicketsBox(UI& ui) const {
    const int W = ui.wide(), H = ui.tall();
    return { (W - 150) / 2, int(float(H) - ui.lineH - 21), 150, ui.lineH + 14 };
  }

  void reportNow() {
    const int id = tickets::nextId();
    const std::wstring p = tickets::shotPath(id);
    if (capture) capture(p);
    report(id, p);
  }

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
    tick = tick * 1664525u + 1013904223u + (uint32_t)platform::monotonicMilliseconds();
    char b[16];
    snprintf(b, sizeof b, "%06x", (tick >> 8) & 0xFFFFFFu);
    return b;
  }

  bool typing() const { return ticket.open || (screen == SURVIVAL_MODE || screen == SANDBOX) && seedFocus; }
  bool ticketOpen() const { return ticket.open; }

  // F1 on the start menu: the capture is already on disk, so open the box over this frame
  void report(int id, const std::wstring& shot) {
    ticket.id = id;
    ticket.shot = shot;
    ticket.open = true;
    ticket.body.clear();
    ticket.category = "Bug";
    ticketScroll = 0;
    key = 0;
  }

  void typeChar(wchar_t w) {
    if (ticket.open) {
      ticketInput(w, false);
      return;
    }
    if (w == 8 && !seedText.empty()) seedText.pop_back();
    else if (w == 27) seedFocus = false;
    else if (w == 13) seedFocus = false;  // leaving the seed field does not launch the world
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
      key = 0;
      if (ticket.open) {
        ticketCancel();
        return NONE;
      }
      if (page != NONE) {
        page = NONE;
        screen = returnScreen;
        returnScreen = HOME;
        return NONE;
      }
      if (screen != HOME) {
        screen = HOME;
        returnScreen = HOME;
        seedFocus = false;
        return NONE;
      }
      page = NONE;
    }
    if (page == NONE) {
      if (screen == SANDBOX) go = sandboxScreen(ui, now, started);
      else if (screen == SURVIVAL_MODE) go = survivalScreen(ui, now, started);
      else go = home(ui, now, started, place);
    } else if (page == NEWS_PAGE) news(ui, l.open());
    else if (page == TICKETS_PAGE) ticketsPage(ui, l.open());
    else settings(ui, l.open());
    if (ticket.open) ticketModal(ui, now);
    if (trouble) {
      const int w = std::min(620, W - 60), h = ui.paragraph(0, 0, w - 74, trouble, UI::WHITE, 1, false);
      const float x = (W - w) / 2.f, y = (float)H - h - 60;
      ui.glass(x, y, (float)w, h + 30.f, 1);
      ui.sign(UI::BLAST, x + 18, y + 14, UI::CORAL);
      ui.paragraph((int)x + 54, (int)y + 16, w - 74, trouble, UI::WHITE);
    }
    saveSettings();
    key = 0;
    if (go == NEWS_PAGE || go == SETTINGS_PAGE || go == PACKS_PAGE || go == TICKETS_PAGE) {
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
    if (steel) {  // slate, and sand for the one that is chosen
      const float g = ui.ease(id, over);
      ui.matter((float)b.x, y, (float)b.w, (float)b.h, on ? UI::SAND : UI::KEY, held ? 0.f : g, 1, UI::seedOf(id));
      ui.text((float)b.x + ((float)b.w - ui.textW(label, big)) / 2, y + ((float)b.h - ui.lineH * big + 3) / 2, label,
              on ? UI::INK : UI::mix(UI::SOFT, UI::WHITE, 0.6f + 0.4f * g), 1, big);
    } else {
      MenuArt::scrap(ui, (float)b.x, y, (float)b.w, (float)b.h, (float)(id % 97));
      if (on) ui.rect((float)b.x + 2, y + 2, (float)b.w - 4, (float)b.h - 4, MenuArt::SAND, 0.22f);
      ui.round((float)b.x + 6, y + 5, (float)b.w - 12, (float)b.h - 10, MenuArt::CANVAS, on ? 0.95f : 0.82f);
      if (on) ui.edge((float)b.x + 2, y + 2, (float)b.w - 4, (float)b.h - 4, MenuArt::SAND, 0.9f);
      ui.text((float)b.x + 18, y + ((float)b.h - ui.lineH * big) / 2, label, MenuArt::INK, 1, big);
    }
    return hit;  // on is only how the plate looks; an unselected choice must still be clickable
  }

  int home(UI& ui, double now, bool started, const char* place) {
    const int W = ui.wide(), H = ui.tall();
    const Layout l(W, H);
    MenuArt::board(ui, l.left - 18, l.title - 26, 2 * l.cardW + GAP + 36, l.cardH + GAP + TALL + 50, 23);
    // a stitched strip behind the tagline, so the words sit on canvas
    MenuArt::canvas(ui, l.left - 4, l.title + 94, 2.f * l.cardW + GAP + 20.f, 34, 31);
    sand.draw(ui, "ATOMICS", l.left - 4.f, l.title - 14.f, now);
    ui.text((float)l.left + 10, l.title + 101.f, "A whole planet of sand, water and stone. Dig, build, blow it up.", MenuArt::INK, 1, 1.0f);
    const int go = buttons(ui, l, started);
    MenuArt::canvas(ui, l.left - 10, (float)H - ui.lineH - 26, std::min((float)W - 2 * l.left + 20, 900.f), ui.lineH + 20.f, 47);
    if (const int t = footer(ui, l, place); t != NONE) return t;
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
      if (!shaderpack::available && picked == PACKS_PAGE) picked = (picked + (step == 1 ? 1 : CHOICES - 1)) % CHOICES;
      keys = true;
    }
    if (key == VK_RETURN || key == VK_SPACE) go = picked;
    // the mouse takes over only when it moves
    const bool moved = ui.mx != mouseX || ui.my != mouseY;
    mouseX = ui.mx;
    mouseY = ui.my;
    if (moved) keys = false;
    for (int i = 0; i < CHOICES; i++) {
      if (!shaderpack::available && i == PACKS_PAGE) continue;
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
        ui.sign(UI::RIGHT, x + w - 46, y + h - 60, UI::WHITE);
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
    const Box field{ int(lx + pad), int(y), int(rowW - 144), 40 };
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
    const Box roll{ field.x + field.w + 10, field.y, 58, 40 }, clear{ roll.x + 64, field.y, 64, 40 };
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
    if (plate(ui, row(42), 0x7023u, "Tickets (F1)", true)) return TICKETS_PAGE;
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
  void sandboxPreset(int k) {
    using S = Settings;
    if (k == 0) {  // Calm beach
      set_.v[S::WEATHER] = 0;
      set_.v[S::WAVES] = 0.2f;
      set_.v[S::WIND] = 0.2f;
      set_.v[S::CLOUDCOVER] = -0.6f;
      set_.v[S::GRAVITY] = S::D[S::GRAVITY].normal;
      seedText.clear();
      seedFocus = false;
    } else if (k == 1) {  // Low gravity
      set_.v[S::GRAVITY] = 1.62f;
    } else if (k == 2) {  // Storm world
      set_.v[S::WEATHER] = 3;
      set_.v[S::WAVES] = 2.6f;
      set_.v[S::WIND] = 2.5f;
      set_.v[S::CLOUDCOVER] = 0.7f;
    }
    set_.dirty = true;
    changed = true;
  }

  // a window into the night: the planet as large as you set it, and the worlds round it
  void sky_(UI& ui, float x, float y, float w, float h) {
    ui.matter(x, y, w, h, UI::WELL, 0, 1, 41);
    ui.rect(x + 6, y + 6, w - 12, h - 12, { 0.004f, 0.007f, 0.016f }, 0.92f);
    uint32_t r = 77;
    const auto any = [&] {
      r = r * 1664525u + 1013904223u;
      return float(r >> 8) / 16777216.f;
    };
    for (int i = 0; i < 90; i++) {
      const float a = any(), b = any(), c = any(), size = c > 0.9f ? 2.f : 1.f;
      ui.rect(x + 8 + a * (w - 18), y + 8 + b * (h - 18), size, size, c > 0.6f ? UI::WHITE : UI::SOFT, 0.25f + 0.6f * c * c);
    }
    const float m = std::min(w, h), big = m * (0.42f + 0.30f * std::clamp((set_.v[Settings::WORLD_RADIUS] - 60.f) / 180.f, 0.f, 1.f));
    const auto globe = [&](int which, float u, float v, float size) {
      ui.matter(x + u * w - size / 2, y + v * h - size / 2, size, size, UI::Matter(UI::GLOBE + which));
    };
    globe(3, 0.76f, 0.26f, m * 0.17f);
    globe(4, 0.14f, 0.24f, m * 0.13f);
    globe(5, 0.88f, 0.66f, m * 0.12f);
    globe(0, 0.13f, 0.74f, m * 0.15f);
    globe(2, 0.47f, 0.52f, big);
  }

  int sandboxScreen(UI& ui, double now, bool started) {
    using S = Settings;
    const int W = ui.wide(), H = ui.tall();
    const float bw = std::min(W - 60.f, 1200.f), bh = std::min(H - 60.f, 760.f), bx = (W - bw) / 2, by = (H - bh) / 2;
    const float lx = bx + 30, ly = by + 114, lw = bw * 0.54f, lh = bh - 150;
    const float rx = lx + lw + 20, rw = bx + bw - 30 - rx;
    // No ui.wantsMouse here: plate() needs the mouse for every button on this page.
    ui.matter(bx, by, bw, bh, UI::SLAB, 0, 1, 23);
    ui.text(bx + 34, by + 26, "Sandbox", UI::WHITE, 1, 1.9f);
    static constexpr const char* SKIES[4] = { "Clear", "Cloudy", "Rain", "Storm" };
    char head[220];
    snprintf(head, sizeof head, "Seed: %-10s   Radius: %.0f km   Weather: %s   Gravity: %.2f",
             seedText.empty() ? "default" : seedText.c_str(), set_.v[S::WORLD_RADIUS],
             SKIES[std::clamp((int)std::lround(set_.v[S::WEATHER]), 0, 3)], set_.v[S::GRAVITY]);
    ui.text(bx + 34, by + 68, head, UI::SOFT, 1);
    ui.matter(bx + 26, by + 96, bw - 52, 6, UI::RULE);

    ui.matter(lx, ly, lw, lh, UI::WELL, 0, 1, 31);
    const float pad = 16, rowW = lw - 2 * pad;
    if (plate(ui, { int(lx + pad), int(ly + 12), int(rowW), 44 }, 0x8001u,
              started ? "Continue Sandbox (Enter)" : "Launch Sandbox (Enter)", true, true))
      return PLAY;

    // the world seed, shared with Survival
    float y = ly + 66;
    ui.text(lx + pad, y, "World seed", UI::WHITE);
    ui.text(lx + pad + 170, y, "Empty: the original world", UI::SOFT, 0.9f);
    y += 24;
    const Box field{ int(lx + pad), int(y), int(rowW - 144), 36 };
    ui.matter((float)field.x, (float)field.y, (float)field.w, (float)field.h, UI::GROOVE, seedFocus ? 1.f : 0.f, 1, 7);
    if (seedFocus) ui.edge((float)field.x, (float)field.y, (float)field.w, (float)field.h, UI::ACCENT);
    const std::string shown = seedText.empty() ? "default world" : seedText;
    ui.text((float)field.x + 12, (float)field.y + 9, shown.c_str(), seedText.empty() ? UI::SOFT : UI::WHITE);
    if (seedFocus && (int)(now * 2) % 2 == 0)
      ui.rect((float)field.x + 14 + ui.textW(shown.c_str()), (float)field.y + 9, 2, ui.lineH, UI::ACCENT);
    if (ui.over((float)field.x, (float)field.y, (float)field.w, (float)field.h) && ui.mPressed) {
      seedFocus = true;
      ui.active = 0x8003u;
    }
    const Box roll{ field.x + field.w + 10, field.y, 58, 36 }, clear{ roll.x + 64, field.y, 64, 36 };
    if (plate(ui, roll, 0x8004u, "Roll", false, true)) seedText = randomSeed();
    if (plate(ui, clear, 0x8005u, "Clear", false, true)) seedText.clear();
    y += 46;

    // quick presets that write real settings
    static constexpr const char* PRESETS[3] = { "Calm beach", "Low gravity", "Storm world" };
    const float pw = (rowW - 2 * 8) / 3;
    for (int k = 0; k < 3; k++) {
      const Box b{ int(lx + pad + k * (pw + 8)), int(y), int(pw), 34 };
      if (plate(ui, b, 0x8008u + k, PRESETS[k], false, true)) sandboxPreset(k);
    }
    y += 44;

    // real settings pages: the world, space, physics and weather
    static constexpr int TABS[4] = { S::WORLDPAGE, S::PHYSICS, S::DISTANCE, S::WEATHERPAGE };
    const float tw = (rowW - 3 * 8) / 4;
    for (int k = 0; k < 4; k++) {
      const Box b{ int(lx + pad + k * (tw + 8)), int(y), int(tw), 34 };
      if (plate(ui, b, 0x8010u + k, S::PAGE[TABS[k]], sandboxTab == TABS[k], true)) sandboxTab = TABS[k];
    }
    y += 44;
    const float listBottom = ly + lh - 80;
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
    if (now_) set_.dirty = true;
    const float b3 = (rowW - 2 * 8) / 3;
    if (plate(ui, { int(lx + pad), int(ly + lh - 64), int(b3), 40 }, 0x8020u, "All settings", false, true)) {
      returnScreen = SANDBOX;
      page = SETTINGS_PAGE;
      settingsPage = S::PICTURE;
      scroll = 0;
      read();
    }
    if (plate(ui, { int(lx + pad + b3 + 8), int(ly + lh - 64), int(b3), 40 }, 0x8022u, "Tickets", false, true))
      return TICKETS_PAGE;
    if (plate(ui, { int(lx + pad + 2 * (b3 + 8)), int(ly + lh - 64), int(b3), 40 }, 0x8021u, "Back (Esc)", false, true))
      screen = HOME;

    // the right panel: the sky you will stand under, two gauges and a short guide to the keys
    const char* guide[] = {
      "Space twice: take off. F: land. Tab: powers.",
      "F2 / F3 / F4: sandbox tools. F1: report an issue.",
      "43 powers: black hole, tornado, volcano, flood, meteors, a nuke.",
      "The moon is 2,100 km up. Rime and Ember wait beyond it."
    };
    // in a low window the sky gives way to the words, and what still does not fit is left out
    float words = 0;
    for (const char* t : guide) words += ui.paragraph(0, 0, (int)(rw - 4), t, UI::SOFT, 1, false) + 10;
    const float chartH = std::clamp(lh - 130 - words, std::min(110.f, lh * 0.42f), lh * 0.42f);
    sky_(ui, rx, ly, rw, chartH);
    char rbuf[96], gbuf[64];
    snprintf(rbuf, sizeof rbuf, "%.0f km", set_.v[S::WORLD_RADIUS]);
    snprintf(gbuf, sizeof gbuf, "%.2f m/s2", set_.v[S::GRAVITY]);
    const float gy = ly + chartH + 14;
    const auto gauge = [&](float at, const char* label, const char* value, float full) {
      ui.text(rx + 2, at, label, UI::SOFT);
      ui.text(rx + rw - ui.textW(value) - 2, at, value, UI::ACCENT);
      ui.matter(rx, at + 28, rw, 12, UI::GROOVE, 0, 1, 3);
      ui.matter(rx + 2, at + 30, std::max(8.f, (rw - 4) * std::clamp(full, 0.f, 1.f)), 8, UI::SAND, 0, 1, 9);
    };
    gauge(gy, "Planet radius", rbuf, (set_.v[S::WORLD_RADIUS] - 60.f) / 180.f);
    gauge(gy + 52, "Gravity", gbuf, set_.v[S::GRAVITY] / 25.f);
    float ny = gy + 116;
    for (const char* t : guide) {
      if (ny + ui.paragraph(0, 0, (int)(rw - 4), t, UI::SOFT, 1, false) > ly + lh) break;
      ny += ui.paragraph((int)(rx + 2), (int)ny, (int)(rw - 4), t, UI::mix(UI::SOFT, UI::WHITE, 0.5f)) + 10;
    }
    if (ui.over(lx, y, lw, listBottom - y)) ui.wantsMouse = true;  // the wheel belongs to the clipped settings list
    startBox_ = { int(lx + pad), int(ly + 12), int(rowW), 44 };
    if (startNow || (key == VK_RETURN && !seedFocus)) {
      startNow = false;
      return PLAY;
    }
    return NONE;
  }

  // ---- F1 tickets on the start menu

  void ticketSave() {
    if (!ticket.open) return;
    char m[240];
    snprintf(m, sizeof m, "Start menu, seed=%s, radius=%.0f km", seedText.empty() ? "default" : seedText.c_str(),
             set_.v[Settings::WORLD_RADIUS]);
    tickets::save(ticket, m);
    ticket.open = false;
    ticketSelected = 0;
  }

  void ticketCancel() {
    if (!ticket.open) return;
    ticket.open = false;
    _wremove(ticket.shot.c_str());
  }

  static std::string ticketFile(const std::wstring& p) {
    const size_t cut = p.find_last_of(L"\\/");
    return tickets::narrow(cut == std::wstring::npos ? p : p.substr(cut + 1));
  }

  void ticketThumb(UI& ui, const std::wstring& path) {
    if (path == thumbLoaded) return;
    thumbLoaded = path;
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    if (!tickets::readPng(path, w, h, rgba) || w < 2 || h < 2) {
      ui.backTex[7] = 0;
      return;
    }
    if (!ui.backTex[7]) glGenTextures(1, &ui.backTex[7]);
    glBindTexture(GL_TEXTURE_2D, ui.backTex[7]);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  }

  void ticketModal(UI& ui, double now) {
    ui.wantsMouse = true;
    const int W = ui.wide(), H = ui.tall();
    const float bw = std::min((float)W - 40.f, 880.f), bh = std::min((float)H - 40.f, 560.f);
    const float bx = std::floor((W - bw) / 2), by = std::floor((H - bh) / 2), tx = bx + 24, tw = bw - 48;
    const UI::Col paper{ 0.78f, 0.70f, 0.56f }, deep{ 0.026f, 0.048f, 0.058f };
    ui.glass(bx, by, bw, bh, 0.98f);
    ui.text(bx + 24, by + 20, "Report an issue (F1)", UI::WHITE, 1, 1.7f);
    ui.text(bx + 24, by + 62, ("Picture saved with this ticket: " + ticketFile(ticket.shot)).c_str(), UI::SOFT);
    static const char* CAT[] = { "Bug", "Visual", "Performance", "Idea" };
    ui.cx = (int)tx;
    ui.cy = (int)by + 96;
    for (const char* c : CAT)
      if (ui.button(c, ticket.category == c, 130, 34)) ticket.category = c;
    const float ty = by + 146, th = bh - 240;
    ui.rect(tx, ty, tw, th, deep, 0.98f);
    ui.rect(tx, ty, tw, 1, MenuArt::CYAN);
    ui.text(tx + 12, ty + 10, "Description (Enter for a new line, Ctrl+Enter to save, Esc to cancel)", UI::SOFT, 0.9f);
    std::vector<std::string> lines;
    std::string line;
    for (const char* p = ticket.body.c_str(); *p; p++) {
      if (*p == '\n') {
        lines.push_back(line);
        line.clear();
      } else {
        const std::string next = line + *p;
        if (!line.empty() && ui.textW(next.c_str()) > (int)tw - 28) {
          lines.push_back(line);
          line = std::string(1, *p);
        } else line = next;
      }
    }
    lines.push_back(line);
    const float rowH = ui.lineH + 4.f;
    const int show = std::max(1, int((th - 46) / rowH));
    ticketScroll = std::clamp(ticketScroll, 0, std::max(0, (int)lines.size() - show));
    ui.clipped = true;
    ui.clipX0 = tx + 2;
    ui.clipY0 = ty + 34;
    ui.clipX1 = tx + tw - 2;
    ui.clipY1 = ty + th - 2;
    for (int i = ticketScroll; i < (int)lines.size() && i < ticketScroll + show; i++)
      ui.text(tx + 12, ty + 36 + (i - ticketScroll) * rowH, lines[i].c_str(), UI::WHITE);
    const int caretRow = (int)lines.size() - 1 - ticketScroll;
    if (caretRow >= 0 && caretRow < show && (int)(now * 2) % 2 == 0)
      ui.rect(tx + 12 + ui.textW(lines.back().c_str()), ty + 36 + caretRow * rowH, 2, (float)ui.lineH, UI::ACCENT);
    ui.clipped = false;
    ui.cx = (int)tx;
    ui.cy = (int)by + (int)bh - 56;
    const bool saved = ui.button("Save ticket", true, 150, 40);
    const bool cancel = ui.button("Cancel", false, 110, 40);
    const bool folder = ui.button("Open folder", false, 150, 40);
    ui.text(bx + bw - 260, by + bh - 43, "Ctrl+Enter saves", UI::SOFT);
    if (saved) ticketSave();
    else if (cancel) ticketCancel();
    else if (folder) ShellExecuteW(nullptr, L"open", tickets::dir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
  }

  void ticketsPage(UI& ui, const UI::Page& p) {
    ui.wantsMouse = true;
    ui.pageBegin(p, "Tickets", scroll);
    const auto all = tickets::list();
    const float x = (float)p.left(), y = (float)p.y + UI::Page::HEAD, w = (float)p.wide(), h = (float)p.h - UI::Page::HEAD - UI::Page::FOOT;
    const float lw = std::min(320.f, w * 0.38f), rx = x + lw + 18, rw = w - lw - 18;
    const float rowH = 66.f;
    const int show = std::max(1, int(h / rowH));
    scroll = std::clamp(scroll, 0, std::max(0, (int)all.size() - show));
    ui.matter(x, y, lw, h, UI::WELL, 0, 1, 13);
    ticketListBox_ = { int(x), int(y), int(lw), int(h) };
    if (ui.over(x, y, lw, h)) scroll -= ui.wheel;
    for (int i = scroll; i < (int)all.size() && i < scroll + show; i++) {
      const float ry = y + (i - scroll) * rowH;
      const bool on = i == ticketSelected;
      if (ui.over(x + 4, ry, lw - 8, rowH - 4) && ui.mPressed) {
        ticketSelected = i;
        ui.active = 0x9100u + i;
      }
      ui.matter(x + 6, ry + 4, lw - 12, rowH - 6, on ? UI::SAND : UI::KEY, 0, 1, i);
      char b[180];
      snprintf(b, sizeof b, "T-%04d  %s  %s", all[i].id, all[i].when.c_str(), all[i].category.c_str());
      ui.text(x + 14, ry + 8, b, on ? UI::INK : UI::WHITE);
      const size_t nl = all[i].body.find('\n');
      ui.text(x + 14, ry + 34, all[i].body.substr(0, nl).c_str(), on ? UI::INK : UI::SOFT, 0.9f);
    }
    if (all.empty()) ui.paragraph((int)x + 14, (int)y + 14, (int)lw - 28, "No tickets yet. Press F1 to report an issue.", UI::SOFT);
    ui.matter(rx, y, rw, h, UI::WELL, 0, 1, 17);
    ticketSelected = std::clamp(ticketSelected, 0, std::max(0, (int)all.size() - 1));
    if (!all.empty()) {
      const auto& t = all[ticketSelected];
      const float th = std::min(220.f, h * 0.46f);
      ticketThumb(ui, t.shot);
      if (ui.backTex[7]) ui.roundPicture(rx + 16, y + 16, rw - 32, th, 7, 0, 0, 1, 1, 1);
      float dy = y + th + 28;
      char b[240];
      snprintf(b, sizeof b, "T-%04d  %s  %s", t.id, t.when.c_str(), t.category.c_str());
      ui.text(rx + 16, dy, b, UI::WHITE, 1, 1.1f);
      dy += ui.lineH + 12;
      ui.text(rx + 16, dy, t.meta.c_str(), MenuArt::PALE, 0.9f);
      dy += ui.lineH + 14;
      ui.paragraph((int)(rx + 16), (int)dy, (int)(rw - 32), t.body.c_str(), MenuArt::PALE);
    } else ui.text(rx + 16, y + 16, "Every report keeps the picture you saw and what you wrote.", MenuArt::PALE);
    ui.pageEnd(p, scroll, "");
    ui.cx = p.left();
    ui.cy = p.y + p.h - 54;
    ticketReportBox_ = { p.left(), p.y + p.h - 54, 230, 40 };
    if (ui.button("Report an issue (F1)", true, 230, 40)) reportNow();
    if (ui.button("Open folder", false, 150, 40)) ShellExecuteW(nullptr, L"open", tickets::dir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    back(ui, p);
  }

  int footer(UI& ui, const Layout& l, const char* place) {
    const float y = float(l.H - ui.lineH - 16);
    // the credit NVIDIA's DLSS licence asks for
    const std::string credit = std::string(NEWS[0].title) + "     NVIDIA DLSS by NVIDIA";
    ui.text((float)l.left + 6, y, credit.c_str(), MenuArt::INK, 0.85f);
    const Box b{ (l.W - 150) / 2, int(y - 5), 150, ui.lineH + 14 };
    if (plate(ui, b, 0x6001u, "Tickets (F1)", true)) return TICKETS_PAGE;
    if (*place) {
      const float x = (float)l.W - l.left - ui.textW(place);
      ui.sign(UI::PEAKS, x - 32, y - 3, MenuArt::INK);
      ui.text(x, y, place, MenuArt::INK, 0.95f);
    }
    return NONE;
  }

  // the way back, in the lower corner of the rail
  void back(UI& ui, const UI::Page& p) {
    ui.cx = p.x + 20;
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
      ui.cx = p.x + 20;
      // the number alone: the rest is the heading of the page. Kept, for a tab is known by where its name lies
      static std::string names[32];
      std::string& name = names[k & 31];
      if (name.empty()) name = NEWS[from[k]].title, name.resize(std::min(name.size(), name.find(':')));
      if (ui.tab(name.c_str(), UI::NEWS, k == version, p.rail - 28, 40)) {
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
      if (!shaderpack::available && k == S::PACKPAGE) continue;
      ui.cx = p.x + 20;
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
