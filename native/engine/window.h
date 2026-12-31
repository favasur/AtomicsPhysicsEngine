// The window the planet is played in: the keys and the mouse, taking the mouse in and letting it go, and what the whole game
// shares about it.

static double filmClock = -1;  // the time in a film that is being recorded, for what shakes by the clock

static double now() {
  using C = std::chrono::steady_clock;
  static const auto t0 = C::now();
  return std::chrono::duration<double>(C::now() - t0).count();
}

struct Input {
  bool key[256] = {}, hit[256] = {}, left = false, right = false, look = false, turn = false, loose = false, use = false;
  float dx = 0, dy = 0, wheel = 0;
} in;

// menuOpen: the Esc menu (settings.h). editing: Delete frees the mouse and opens the panels, as in the room
static bool testing = false, wantMenu = false, ready = false;
static vk::Context ctx;
#ifdef _WIN32
static HWND hwnd, parent;
#else
static platform::NativeWindow hwnd, parent;
#endif
static std::wstring docs;
static UI ui;
static bool editing = false, menuOpen = false;
static int menuPage = 0, menuScroll = 0;
// While an F1 ticket box is open, every key belongs to the box, not to the world
static void (*ticketChar)(unsigned) = nullptr;
static bool (*ticketKey)(unsigned) = nullptr;  // true when the ticket box took the key

static void capture(bool on) {
  if (in.look == on) return;
  in.look = on;
#ifdef _WIN32
  ShowCursor(!on);
  if (on) {
    RECT r;
    GetClientRect(hwnd, &r);
    MapWindowPoints(hwnd, nullptr, (POINT*)&r, 2);
    ClipCursor(&r);
  } else {
    ClipCursor(nullptr);
    in.left = in.right = in.use = false;
  }
#else
  platform::captureMouse(hwnd, on);
  if (!on) in.left = in.right = in.use = false;
#endif
}

#ifdef _WIN32
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_SIZE) {
    ctx.resized = true;
    return 0;
  }
  if (m == WM_ERASEBKGND) return 1;
  if (testing) return DefWindowProcW(h, m, w, l);  // a test run ignores the mouse and keyboard
  switch (m) {
    case WM_KILLFOCUS:
      capture(false);
      in.turn = false;
      if (ui.mDown) {
        ui.mDown = false;
        ui.mReleased = true;
      }
      memset(in.key, 0, sizeof in.key);
      return 0;
    case WM_KEYDOWN:
      if (ticketKey && ticketKey((unsigned)w)) return 0;
      if (w < 256) {
        if (!in.key[w]) in.hit[w] = true;
        in.key[w] = true;
      }
      return 0;
    case WM_CHAR:
      if (ticketChar) ticketChar((unsigned)w);
      return 0;
    case WM_KEYUP:
      if (w < 256) in.key[w] = false;
      return 0;
    // Alt is a key of the game
    case WM_SYSKEYDOWN:
      if (w == VK_MENU) {
        if (!in.key[w]) in.hit[w] = true;
        in.key[w] = true;
        return 0;
      }
      break;
    case WM_SYSKEYUP:
      if (w == VK_MENU) {
        in.key[w] = false;
        return 0;
      }
      break;
    case WM_MOUSEMOVE:
      ui.px = GET_X_LPARAM(l) - ctx.boxX;
      ui.py = GET_Y_LPARAM(l) - ctx.boxY;
      return 0;
    case WM_LBUTTONDOWN:
      SetFocus(h);
      if (editing || menuOpen || in.loose) {
        ui.px = GET_X_LPARAM(l) - ctx.boxX;
        ui.py = GET_Y_LPARAM(l) - ctx.boxY;
        ui.mDown = ui.mPressed = true;
        SetCapture(h);
        return 0;
      }
      if (in.look) in.left = true;
      else capture(true);
      return 0;
    case WM_RBUTTONDOWN:
      if (menuOpen) return 0;
      if (editing) {
        in.turn = true;
        SetCapture(h);
        return 0;
      }
      if (in.look) in.right = true;
      return 0;
    case WM_MBUTTONDOWN:
      if (in.look && !editing && !menuOpen) in.use = true;
      return 0;
    case WM_MBUTTONUP: in.use = false; return 0;
    case WM_LBUTTONUP:
      in.left = false;
      if (ui.mDown) {
        ui.mDown = false;
        ui.mReleased = true;
        if (!in.turn) ReleaseCapture();
      }
      return 0;
    case WM_RBUTTONUP:
      in.right = false;
      if (in.turn) {
        in.turn = false;
        if (!ui.mDown) ReleaseCapture();
      }
      return 0;
    case WM_MOUSEWHEEL: in.wheel += GET_WHEEL_DELTA_WPARAM(w) / 120.0f; return 0;
    case WM_INPUT: {
      RAWINPUT r;
      UINT n = sizeof r;
      if ((in.look || in.turn) && GetRawInputData((HRAWINPUT)l, RID_INPUT, &r, &n, sizeof(RAWINPUTHEADER)) != (UINT)-1 &&
          r.header.dwType == RIM_TYPEMOUSE) {
        in.dx += r.data.mouse.lLastX;
        in.dy += r.data.mouse.lLastY;
      }
      break;
    }
  }
  return DefWindowProcW(h, m, w, l);
}
#else
// SDL2 events for the planet: keys, mouse, relative motion and focus loss.
static void handleEngineEvent(const SDL_Event& e) {
  if (!ready) return;
  if (e.type == SDL_WINDOWEVENT) {
    if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
      capture(false);
      in.turn = false;
      if (ui.mDown) {
        ui.mDown = false;
        ui.mReleased = true;
      }
      memset(in.key, 0, sizeof in.key);
    } else if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || e.window.event == SDL_WINDOWEVENT_RESIZED) {
      ctx.resized = true;
    }
    return;
  }
  if (testing) return;
  switch (e.type) {
    // what is typed into the ticket box
    case SDL_TEXTINPUT:
      if (ticketChar)
        for (wchar_t c : platform::widen(e.text.text)) ticketChar((unsigned)c);
      return;
    case SDL_KEYDOWN: {
      if (const int k = platform::sdl::vkKey(e.key.keysym.sym); ticketKey && ticketKey((unsigned)k)) {
        if (ticketChar && (k == VK_BACK || k == VK_RETURN)) ticketChar((unsigned)k);  // these two are no text to SDL
        return;
      }
      if (e.key.repeat) return;
      const int k = platform::sdl::vkKey(e.key.keysym.sym);
      if (k >= 0 && k < 256) {
        if (!in.key[k]) in.hit[k] = true;
        in.key[k] = true;
      }
      return;
    }
    case SDL_KEYUP: {
      const int k = platform::sdl::vkKey(e.key.keysym.sym);
      if (k >= 0 && k < 256) in.key[k] = false;
      return;
    }
    case SDL_MOUSEMOTION: {
      if (in.look || in.turn) {
        in.dx += (float)e.motion.xrel;
        in.dy += (float)e.motion.yrel;
      }
      if (!in.look) {
        const float x = (float)e.motion.x - (float)ctx.boxX, y = (float)e.motion.y - (float)ctx.boxY;
        if (ui.px != x || ui.py != y) {
          ui.px = x;
          ui.py = y;
        }
      }
      return;
    }
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP: {
      const bool down = e.type == SDL_MOUSEBUTTONDOWN;
      const bool inUi = editing || menuOpen || in.loose;
      if (e.button.button == SDL_BUTTON_LEFT) {
        if (down) {
          ui.px = (float)e.button.x - (float)ctx.boxX;
          ui.py = (float)e.button.y - (float)ctx.boxY;
          if (inUi) {
            ui.mDown = ui.mPressed = true;
            return;
          }
          if (in.look) in.left = true;
          else capture(true);
        } else {
          in.left = false;
          if (ui.mDown) {
            ui.mDown = false;
            ui.mReleased = true;
          }
        }
      } else if (e.button.button == SDL_BUTTON_RIGHT) {
        if (down) {
          if (menuOpen) return;
          if (editing) {
            in.turn = true;
            return;
          }
          if (in.look) in.right = true;
        } else {
          in.right = false;
          in.turn = false;
        }
      } else if (e.button.button == SDL_BUTTON_MIDDLE) {
        in.use = down && in.look && !editing && !menuOpen;
      }
      return;
    }
    case SDL_MOUSEWHEEL: in.wheel += (float)e.wheel.y; return;
    default: break;
  }
}
#endif
