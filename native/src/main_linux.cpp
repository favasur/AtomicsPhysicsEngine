// Atomics Physics Engine on Linux and macOS: the SDL2 window, the OpenGL start menu and the test runs. The planet itself is
// engine/app.cpp, which draws with Vulkan in the same window (a Metal subview on macOS); this file draws the menu with OpenGL.
#include "glload.h"
#include "../platform/platform_sdl.h"
#include "data_dir.h"
#include "ui.h"
#include "../menu/places.h"
#include "menu_shots.h"
#include "start_menu.h"
#include "../engine/app.h"
#include "graphics_api.h"
#include "shader_pack.h"
#include <SDL.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static double now() {
  using namespace std::chrono;
  return duration<double>(steady_clock::now().time_since_epoch()).count();
}

static SDL_Window* window = nullptr;
static SDL_GLContext menuContext = nullptr;
static int winW = 1600, winH = 900;
static UI ui;
static MenuShots shots;
static StartMenu startMenu;
// testRun: your mouse and keys must not disturb it. playing: the planet covers this window
static bool running = true, testRun = false, playing = false;
// what went wrong, at the foot of the menu
static std::string msg;
static double msgTill = 0;
static const char* TITLE = "Atomics Physics Engine";

// ---- screenshots: PNG, stored without packing
static uint32_t crc32b(const uint8_t* d, size_t n, uint32_t c = 0xFFFFFFFF) {
  static uint32_t T[256];
  static bool init = false;
  if (!init) {
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t k = i;
      for (int j = 0; j < 8; j++) k = k & 1 ? 0xEDB88320 ^ (k >> 1) : k >> 1;
      T[i] = k;
    }
    init = true;
  }
  for (size_t i = 0; i < n; i++) c = T[(c ^ d[i]) & 255] ^ (c >> 8);
  return c;
}

static void writePNG(const platform::Path& path, int W, int H, const std::vector<uint8_t>& rgba) {
  std::vector<uint8_t> raw;
  for (int y = H - 1; y >= 0; y--) {
    raw.push_back(0);
    for (int x = 0; x < W; x++) {
      const uint8_t* p = &rgba[((size_t)y * W + x) * 4];
      raw.insert(raw.end(), p, p + 3);
    }
  }
  std::vector<uint8_t> z = { 0x78, 0x01 };
  size_t pos = 0;
  uint32_t a = 1, b = 0;
  for (uint8_t c : raw) {
    a = (a + c) % 65521;
    b = (b + a) % 65521;
  }
  while (pos < raw.size()) {
    size_t n = std::min<size_t>(65535, raw.size() - pos);
    z.push_back(pos + n == raw.size() ? 1 : 0);
    z.push_back(n & 255);
    z.push_back(n >> 8);
    z.push_back(~n & 255);
    z.push_back((~n >> 8) & 255);
    z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
    pos += n;
  }
  uint32_t ad = (b << 16) | a;
  for (int i = 3; i >= 0; i--) z.push_back((ad >> (i * 8)) & 255);
  FILE* f = platform::fopen(path, "wb");
  if (!f) return;
  auto be = [&](uint32_t v) {
    uint8_t q[4] = { uint8_t(v >> 24), uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v) };
    fwrite(q, 1, 4, f);
  };
  auto chunk = [&](const char* t, const std::vector<uint8_t>& d) {
    be((uint32_t)d.size());
    std::vector<uint8_t> td(t, t + 4);
    td.insert(td.end(), d.begin(), d.end());
    fwrite(td.data(), 1, td.size(), f);
    be(crc32b(td.data(), td.size()) ^ 0xFFFFFFFF);
  };
  const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
  fwrite(sig, 1, 8, f);
  std::vector<uint8_t> ih = { uint8_t(W >> 24), uint8_t(W >> 16), uint8_t(W >> 8), uint8_t(W),
                              uint8_t(H >> 24), uint8_t(H >> 16), uint8_t(H >> 8), uint8_t(H),
                              8,               2,               0,               0,
                              0 };
  chunk("IHDR", ih);
  chunk("IDAT", z);
  chunk("IEND", {});
  fclose(f);
}

static platform::Path docsDir() {
  const platform::Path d = DataDir::get().root / "docs";
  platform::createDirectory(d);
  return d;
}

static void screenshot(const char* name) {
  std::vector<uint8_t> px((size_t)winW * winH * 4);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
  glReadPixels(0, 0, winW, winH, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
  writePNG(docsDir() / (std::string(name) + ".png"), winW, winH, px);
}

static void report(const char* name, const std::string& log) {
  if (FILE* f = platform::fopen(docsDir() / (std::string(name) + ".txt"), "wb")) {
    fwrite(log.data(), 1, log.size(), f);
    fclose(f);
  }
}

// something is broken at the start: say so; a test run writes it down instead of waiting for a click
static void complain(const char* text) {
  if (testRun) report("error", std::string(text) + " FAILED\n");
  fprintf(stderr, "%s\n", text);
  if (!testRun) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, TITLE, text, window);
}

static void play(bool survival) {
  std::string e;
  // before, because the planet looks how much memory is free
  shots.release();
  if (!survival && !app::loaded() && startMenu.radiusChosen) app::setWorldRadiusKm(startMenu.worldRadiusKm);
  if (app::enter(platform::sdl::nativeWindow(), docsDir(), testRun, startMenu.changed, survival, e)) {
    playing = true;
    startMenu.changed = false;
  } else {
    msg = e;
    msgTill = now() + 8;
  }
}

static void stopPlaying() {
  app::leave();
  playing = false;
  startMenu.read();  // the Esc menu may have changed them
  SDL_SetWindowTitle(window, TITLE);
}

static void menu() {
  if (SDL_GL_GetCurrentContext() != menuContext) SDL_GL_MakeCurrent(window, menuContext);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, winW, winH);
  glClearColor(0.04f, 0.05f, 0.07f, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  if (const float s = UI::scaleFor(winW, winH, set_[Settings::UISIZE]); s != ui.scale && !ui.mDown) {
    ui.scale = s;
    ui.letters(nullptr);
  }
  ui.begin(winW, winH);
  shots.draw(ui, now());
  const int go = startMenu.draw(ui, now(), app::loaded(), now() < msgTill ? msg.c_str() : nullptr, shots.place());
  ui.end();
  SDL_GL_SwapWindow(window);
  if (go == StartMenu::QUIT) running = false;
  if (go == StartMenu::PLAY || go == StartMenu::SURVIVAL) app::setSeed(startMenu.seedHash());
  if (go == StartMenu::PLAY || go == StartMenu::SURVIVAL) play(go == StartMenu::SURVIVAL);
}

// SDL events while the menu is shown
static void menuEvent(const SDL_Event& e) {
  if (e.type == SDL_MOUSEMOTION) {
    ui.px = e.motion.x;
    ui.py = e.motion.y;
  } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
    ui.px = e.button.x;
    ui.py = e.button.y;
    ui.mDown = ui.mPressed = true;
  } else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
    ui.px = e.button.x;
    ui.py = e.button.y;
    ui.mDown = false;
    ui.mReleased = true;
  } else if (e.type == SDL_MOUSEWHEEL) {
    ui.wheel += e.wheel.y;
  } else if (e.type == SDL_KEYDOWN && !e.key.repeat) {
    startMenu.key = platform::sdl::vkKey(e.key.keysym.sym);
  }
}

// one round of events; during a test run your input must not disturb it
static void pump() {
  SDL_Event e;
  while (SDL_PollEvent(&e)) {
    if (e.type == SDL_QUIT) {
      running = false;
      app::closing();
      return;
    }
    if (playing) {
      if (platform::sdl::engineEvent) platform::sdl::engineEvent(e);
    }
  }
}

static void frames(int n) {
  for (int i = 0; i < n && running; i++) {
    pump();
    menu();
  }
}

static void click(int button) {
  const StartMenu::Box b = StartMenu::Layout(ui.wide(), ui.tall()).button(button);
  ui.px = int((b.x + b.w / 2) * ui.scale);
  ui.py = int((b.y + b.h / 2) * ui.scale);
  ui.mDown = ui.mPressed = true;
  frames(1);
  ui.mDown = false;
  ui.mReleased = true;
  frames(1);
}

// --shot: the start menu and its pages, docs/native_menu*.png
static void shootMenu() {
  auto wait = [](double seconds) {
    for (const double till = now() + seconds; now() < till;) frames(1);
  };
  auto at = [](float x, float y) {
    ui.px = int(x * ui.scale);
    ui.py = int(y * ui.scale);
  };
  wait(0.7);
  screenshot("native_menu_falling");
  wait(2);
  screenshot("native_menu");
  const StartMenu::Layout l(ui.wide(), ui.tall());
  at(l.left + 150.f, l.title + 40.f);
  wait(0.6);
  screenshot("native_menu_title");
  at(l.button(StartMenu::SURVIVAL).x + 60.f, l.cards + 60.f);
  wait(0.4);
  screenshot("native_menu_card");
  const struct {
    int page;
    const char* name;
  } P[] = { { StartMenu::NEWS_PAGE, "native_menu_news" },
            { StartMenu::PACKS_PAGE, "native_menu_packs" },
            { StartMenu::SETTINGS_PAGE, "native_menu_settings" } };
  for (auto& p : P) {
    click(p.page);
    const UI::Page o = l.open();
    at(o.left() + 120.f, o.y + 300.f);
    wait(0.4);
    screenshot(p.name);
    if (p.page == StartMenu::SETTINGS_PAGE)
      for (int k = 2; k < 8; k++) {  // the other pages of the rail
        at(o.x + 60.f, o.y + 24.f + 44 * k + 20);
        ui.mDown = ui.mPressed = true;
        frames(1);
        ui.mDown = false;
        ui.mReleased = true;
        frames(1);
        at(o.left() + 120.f, o.y + 190.f);
        wait(0.4);
        screenshot((std::string(p.name) + std::to_string(k)).c_str());
      }
    startMenu.key = VK_ESCAPE;
    frames(1);
  }
  wait(MenuShots::STANDS);
  screenshot("native_menu_next");
}

static void runTests(const wchar_t* line) {
  using namespace app;

  // the first word found in the command line decides
  struct Test {
    const wchar_t *word, *file;
    std::string (*run)(const wchar_t* rest);
  };

  static const Test TESTS[] = {
    { L" trailer", L"trailer",
      [](const wchar_t* r) {
        const std::wstring only = std::wstring(r) + L" ";
        return filmTrailer(pump, only.find_first_of(L"0123456789") == std::wstring::npos ? L"" : only.c_str());
      } },
    { L" tour", L"tour", [](const wchar_t*) { return filmTour(pump); } },
    { L" loop", L"loop", [](const wchar_t*) { return testLoop(pump, 12); } },
    { L" picture", L"picture", [](const wchar_t*) { return testPicture(pump); } },
    { L" screens", L"screens", [](const wchar_t*) { return testWeather(pump, L" art"); } },
    { L" weather", L"weather", [](const wchar_t* r) { return testWeather(pump, r); } },
    { L" powers", L"powers", [](const wchar_t* r) { return testPowers(pump, r); } },
    { L" rocks", L"rocks", [](const wchar_t*) { return testRocks(pump); } },
    { L" falls", L"falls", [](const wchar_t*) { return testFalls(pump); } },
    { L" look", L"look", [](const wchar_t*) { return testLook(pump); } },
    { L" peaks", L"peaks", [](const wchar_t*) { return testPeaks(pump); } },
    { L" force", L"force", [](const wchar_t*) { return testForce(pump); } },
    { L" terrain", L"terrain", [](const wchar_t*) { return testTerrain(pump); } },
    { L" speed", L"speed", [](const wchar_t*) { return testSpeed(pump); } },
    { L" menu", L"menu", [](const wchar_t*) { return testMenu(pump); } },
    { L" scenery", L"scenery", [](const wchar_t*) { return testScenery(pump); } },
    { L" planet", L"planet", [](const wchar_t* r) { return testPlanet(pump, !wcsstr(r, L" tools")); } }
  };
  for (const Test& t : TESTS)
    if (const wchar_t* at = wcsstr(line, t.word)) {
      frames(3);
      screenshot("screen_main");
      click(StartMenu::PLAY);
      std::string log = playing ? wcsstr(line, L" modes") ? "" : t.run(at + wcslen(t.word)) : "The planet FAILED: " + msg;
      if (playing) stopPlaying();
      frames(3);
      screenshot("screen_back");
      report(platform::narrow(std::wstring(t.file)).c_str(), log);
      return;
    }
  report("error", "No such test FAILED\n");
}

// --smoke: start the Vulkan 1.3 engine, draw a few frames, stop. Exit code 0 when it worked
static int smoke() {
  std::string err;
  if (!app::enter(platform::sdl::nativeWindow(), docsDir(), true, false, false, err)) {
    fprintf(stderr, "smoke: %s\n", err.c_str());
    return 1;
  }
  for (int i = 0; i < 3; i++) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
    }
    if (!app::frame()) break;
  }
  if (!app::loaded()) {
    fprintf(stderr, "smoke: the engine did not load\n");
    return 1;
  }
  app::leave();
  printf("smoke: Vulkan 1.3 engine started and drew frames\n");
  fflush(stdout);
  app::end();
  return 0;
}

int main(int argc, char** argv) {
  platform::setCommandLine(argc, argv);
  const std::wstring cmd = platform::commandLine();
  const bool isSmoke = cmd.find(L"--smoke") != std::wstring::npos;
  testRun = !isSmoke && cmd.find(L"-shot") != std::wstring::npos;

  if (SDL_Init(SDL_INIT_VIDEO) != 0) {
    complain("SDL could not start the window.");
    return 1;
  }
  if (!isSmoke) SDL_InitSubSystem(SDL_INIT_AUDIO);

  if (isSmoke) {
    window = SDL_CreateWindow(TITLE, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, winW, winH, SDL_WINDOW_SHOWN);
    if (!window) {
      complain("Could not create the game window.");
      return 1;
    }
    platform::sdl::window = window;
    return smoke();
  }

#ifdef __APPLE__
  // macOS has OpenGL 4.1 core (the menu shaders are GLSL 4.10).
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#else
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 5);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#endif
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
  window = SDL_CreateWindow(TITLE, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, winW, winH,
                            SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_SHOWN);
  if (!window) {
    complain("Could not create the game window.");
    return 1;
  }
  menuContext = SDL_GL_CreateContext(window);
  if (!menuContext) {
#ifdef __APPLE__
    complain("OpenGL 4.1 is not available. Please update macOS.");
#else
    complain("OpenGL 4.5 is not available. Please install a current graphics driver (Mesa).");
#endif
    return 1;
  }
  SDL_GL_MakeCurrent(window, menuContext);
  platform::sdl::window = window;
  platform::sdl::gl = menuContext;
  if (!glLoadAll()) {
#ifdef __APPLE__
    complain("OpenGL 4.1 is not available. Please update macOS.");
#else
    complain("OpenGL 4.5 is not available. Please install a current graphics driver (Mesa).");
#endif
    return 1;
  }
  SDL_GL_SetSwapInterval(testRun ? 0 : 1);
  if (SDL_DisplayMode mode; SDL_GetWindowDisplayMode(window, &mode) == 0 && mode.refresh_rate > 0)
    platform::systemRefreshRate = mode.refresh_rate;

  if (!ui.init(nullptr)) {
    complain("The menu could not be drawn.");
    return 1;
  }
  shots.start(testRun ? 0 : (int)(platform::monotonicMilliseconds() / 1000));
  startMenu.screenHz = platform::refreshRate();
  if (!testRun) {
    const platform::Path saves = docsDir() / ".." / "saves";
    platform::createDirectory(saves);
    startMenu.settingsFile = platform::toWide(saves / "settings.txt");
    startMenu.read();
    graphics::choice.load(saves);
    shaderpack::choice.load(saves);
  }
  try {
    if (cmd.find(L"--beach-shot") != std::wstring::npos) {
      const size_t at = cmd.find(L"--beach-shot");
      runTests(cmd.c_str() + at + 12);
      app::end();
    }
    if (testRun) {
      shootMenu();
      return 0;
    }
    while (running) {
      SDL_Event e;
      while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) {
          running = false;
          app::closing();
        } else if (e.type == SDL_WINDOWEVENT &&
                   (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || e.window.event == SDL_WINDOWEVENT_RESIZED)) {
          SDL_GL_GetDrawableSize(window, &winW, &winH);
          winW = std::max(1, winW);
          winH = std::max(1, winH);
          app::resize();
        } else if (playing) {
          if (platform::sdl::engineEvent) platform::sdl::engineEvent(e);
        } else {
          menuEvent(e);
        }
      }
      if (!running) break;
      if (!playing) menu();
      else if (!app::frame()) stopPlaying();
    }
    if (playing) stopPlaying();
    app::end();
  } catch (const std::exception& e) {
    std::string s = std::string("The game had to stop: ") + e.what();
    complain(s.c_str());
    return 1;
  }
  return 0;
}
