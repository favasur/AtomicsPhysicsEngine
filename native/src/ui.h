// Atomics Physics Engine native — immediate-mode UI. Font glyphs are rasterised once with GDI into an atlas;
// everything else (panels, buttons, sliders, checkboxes, text) is batched quads in one draw call.
#pragma once
#ifndef UI_NO_GL  // the beach draws the same widgets with Vulkan: it takes the glyphs from raster() and the corners from verts
#include "glload.h"
#else
typedef unsigned GLuint;
#endif
#include "../platform/platform.h"
#ifndef _WIN32
#include <ft2build.h>
#include FT_FREETYPE_H
#endif
#include <cstring>
#include <string>
#include <vector>
#include <cstdio>
#include <cstdarg>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <initializer_list>
#include <unordered_map>

#ifndef UI_NO_GL
inline GLuint compileProgram(const char* vs, const char* fs, std::string& err) {
  auto sh = [&](GLenum t, const char* s) -> GLuint {
    GLuint o = glCreateShader(t);
    glShaderSource(o, 1, &s, nullptr);
    glCompileShader(o);
    GLint ok;
    glGetShaderiv(o, GL_COMPILE_STATUS, &ok);
    if (!ok) {
      char log[4096];
      glGetShaderInfoLog(o, 4096, nullptr, log);
      err += log;
    }
    return o;
  };
  GLuint p = glCreateProgram(), a = sh(GL_VERTEX_SHADER, vs), b = sh(GL_FRAGMENT_SHADER, fs);
  glAttachShader(p, a);
  glAttachShader(p, b);
  glLinkProgram(p);
  glDeleteShader(a);
  glDeleteShader(b);
  GLint ok;
  glGetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[4096];
    glGetProgramInfoLog(p, 4096, nullptr, log);
    err += log;
    glDeleteProgram(p);
    return 0;
  }
  return p;
}
#endif

// what the menus are made of (engine/shaders/uimatter.glsl), as words for the start menu's shader
inline const char* const UI_MATTER =
#if __has_include("uimatter.inc")
#include "uimatter.inc"
#else
#include "../obj/uimatter.inc"
#endif
    ;

struct UI {
  GLuint prog = 0, vao = 0, vbo = 0, fontTex = 0;
  // ui.vert and ui.frag know this size too
  int atlasW = 2048, atlasH = 1024, lineH = 16;

  // w: how wide in dots of the screen
  struct Glyph {
    float u0, v0, u1, v1;
    int w;
  };

  std::vector<float> verts;  // x, y in dots of the screen, u, v, r, g, b, a
  int screenW = 1, screenH = 1;

  // dots of the screen for one unit of everything below: the whole UI grows with the window, and the letters are drawn anew for
  // it
  float scale = 1;

  // person: the setting "Interface size"
  static float scaleFor(int W, int H, float person) {
    // what the desktop is set to, on a screen of small dots
    static const float dots = platform::displayDpi();
    const float fits = std::min(H / 900.f, W / 1500.f), screen = std::min({ dots, W / 1100.f, H / 680.f }),
                s = std::clamp(std::clamp(std::max(fits, screen), 1.f, 2.4f) * person, 0.7f, 2.4f);
    return std::max(0.7f, std::round(std::min(s, W / 820.f) * 20) / 20);
  }

  int wide() const { return int(screenW / scale); }

  int tall() const { return int(screenH / scale); }

  struct Workbench {
    static constexpr int top = 50, bottom = 32, rail = 112;
    int w, h;

    int dockW() const { return std::clamp(w / 3, 270, 370); }

    int dockX() const { return w - dockW(); }

    int viewH() const { return std::max(64, h - top - bottom); }
  };

  bool clipped = false;
  float clipX0 = 0, clipY0 = 0, clipX1 = 0, clipY1 = 0;
  // input state (fed by the window). px, py: the mouse in dots; mx, my: the same in units, from begin() on
  int px = 0, py = 0, mx = 0, my = 0;
  bool mDown = false, mPressed = false, mReleased = false;
  int wheel = 0;
  uintptr_t active = 0;
  bool wantsMouse = false;
  // layout
  int cx = 0, cy = 0, cw = 0;
  // what the thing under the mouse does; empty when nothing says so
  std::string tip;

  // ---- the look: deep water behind everything, foam for the letters, and one accent, sand in the sun, for what is chosen
  struct Col {
    float r, g, b;
  };

  static constexpr Col ACCENT{ 0.957f, 0.757f, 0.404f }, WHITE{ 0.953f, 0.961f, 0.933f }, SOFT{ 0.718f, 0.796f, 0.796f },
      GLASS{ 0.035f, 0.094f, 0.118f }, SHELF{ 0.086f, 0.192f, 0.227f }, RAISED{ 0.133f, 0.267f, 0.310f },
      LINE{ 0.200f, 0.337f, 0.373f }, INK{ 0.035f, 0.040f, 0.036f }, FERN{ 0.612f, 0.796f, 0.420f },
      CORAL{ 1.0f, 0.612f, 0.561f };

  enum Font { BODY, SUB, HEAD, TITLE, FONTS };

  Glyph face[FONTS][96];
  int high[FONTS] = {};

  enum Icon {
    PLAY,
    BACK,
    CLOSE,
    LEFT,
    RIGHT,
    DOWN,
    RESET,
    FOLDER,
    LINK,
    MONITOR,
    SPARK,
    LAYERS,
    PEAKS,
    DROP,
    CLOUD,
    ATOM,
    SPEAKER,
    BOLT,
    BLAST,
    PLANET,
    FILM,
    HAMMER,
    GEAR,
    NEWS,
    DOOR,
    TICK,
    GLOW,
    ICONS
  };

  // a quarter of a round corner, filled and as a line: small, large, the knob of a slider, half a switch
  enum Corner { SMALL, LARGE, KNOB, PILL, CORNERS };

  static constexpr int RADIUS[CORNERS] = { 9, 14, 8, 11 };

  struct Tile {
    int x, y, n;
  } icon[ICONS], disc[CORNERS], ring[CORNERS], power[64];  // power: a sign for every power of the sandbox (power_signs.h)

  int dots(float v) const { return std::max(1, (int)std::lround(v * scale)); }

  // ---- everything that is drawn comes from one sheet: letters, corners and signs, made for the size the UI has now
  std::vector<uint8_t> raster(platform::DeviceContext refDC) {
#ifdef _WIN32
    // every size of letter is drawn once with GDI, so a title is as sharp as small print
    HDC dc = CreateCompatibleDC(refDC);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = atlasW;
    bi.bmiHeader.biHeight = -atlasH;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ was = SelectObject(dc, bmp);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    memset(bits, 0, (size_t)atlasW * atlasH * 4);
    const int size[FONTS] = { 16, 20, 30, 104 }, weight[FONTS] = { FW_NORMAL, FW_SEMIBOLD, FW_SEMIBOLD, FW_BOLD };
    int x = 2, y = 2, besideX = 2, besideY = 2;
    for (int f = 0; f < FONTS; f++) {
      auto make = [&](const char* name) {
        return CreateFontA(-dots((float)size[f]), 0, 0, 0, weight[f], 0, 0, 0, ANSI_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                           ANTIALIASED_QUALITY, VARIABLE_PITCH, name);
      };
      HFONT font = make("Bahnschrift");
      HGDIOBJ old = SelectObject(dc, font);
      char name[64] = "";
      // older Windows does not have it
      GetTextFaceA(dc, 64, name);
      if (_stricmp(name, "Bahnschrift")) {
        SelectObject(dc, old);
        DeleteObject(font);
        font = make("Segoe UI");
        old = SelectObject(dc, font);
      }
      TEXTMETRICA tm;
      GetTextMetricsA(dc, &tm);
      high[f] = (int)std::ceil(tm.tmHeight / scale) + (f == BODY ? 3 : 0);
      if (f == BODY) lineH = high[f];
      for (int c = 32; c < 128; c++) {
        // the largest is there for the name of the game only
        if (f == TITLE && !strchr("ATOMICS", c)) {
          face[f][c - 32] = face[HEAD][c - 32];
          continue;
        }
        char ch = (char)c;
        SIZE sz;
        GetTextExtentPoint32A(dc, &ch, 1, &sz);
        if (x + sz.cx + 3 >= atlasW) {
          x = 2;
          y += tm.tmHeight + 2;
        }
        TextOutA(dc, x, y, &ch, 1);
        face[f][c - 32] = { (float)x / atlasW, (float)y / atlasH, (float)(x + sz.cx) / atlasW, (float)(y + tm.tmHeight) / atlasH,
                            (int)sz.cx };
        x += sz.cx + 3;
      }
      if (f == TITLE) besideX = x + 4, besideY = y;
      x = 2;
      y += tm.tmHeight + 2;
      SelectObject(dc, old);
      DeleteObject(font);
    }
    GdiFlush();
    std::vector<uint8_t> a((size_t)atlasW * atlasH);
    const uint8_t* p = (const uint8_t*)bits;
    for (size_t i = 0; i < a.size(); i++) a[i] = std::max({ p[i * 4], p[i * 4 + 1], p[i * 4 + 2] });
    SelectObject(dc, was);
    DeleteObject(bmp);
    DeleteDC(dc);
    corners(a, x, y);
    // beside the seven letters of the title there is room for them
    powerSigns(a, besideX, besideY, y);
    a[0] = 255;  // solid texel at (0,0) for untextured quads
    return a;
#else
    // FreeType draws the letters once into the same atlas on Linux and macOS
    (void)refDC;
    std::vector<uint8_t> a((size_t)atlasW * atlasH, 0);
    static FT_Library lib = nullptr;
    if (!lib && FT_Init_FreeType(&lib) != 0) return a;
    const int size[FONTS] = { 16, 20, 30, 104 };
    const bool bold[FONTS] = { false, true, true, true };
    static const char* const REG[] = { "/System/Library/Fonts/Helvetica.ttc",
                                       "/System/Library/Fonts/Supplemental/Arial.ttf",
                                       "/Library/Fonts/Arial.ttf",
                                       "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                                       "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
                                       "/usr/share/fonts/TTF/DejaVuSans.ttf",
                                       "/usr/share/fonts/liberation-sans/LiberationSans-Regular.ttf", nullptr };
    static const char* const BLD[] = { "/System/Library/Fonts/Helvetica.ttc",
                                       "/System/Library/Fonts/Supplemental/Arial Bold.ttf",
                                       "/Library/Fonts/Arial Bold.ttf",
                                       "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
                                       "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
                                       "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
                                       "/usr/share/fonts/liberation-sans/LiberationSans-Bold.ttf", nullptr };
    int x = 2, y = 2;
    for (int f = 0; f < FONTS; f++) {
      FT_Face ft = nullptr;
      const char* const* fonts = bold[f] ? BLD : REG;
      for (int k = 0; fonts[k]; k++)
        if (FT_New_Face(lib, fonts[k], 0, &ft) == 0) break;
        else ft = nullptr;
      if (!ft) {
        high[f] = size[f];
        if (f == BODY) lineH = high[f];
        continue;
      }
      const int px = std::max(6, (int)std::lround(dots((float)size[f])));
      FT_Set_Pixel_Sizes(ft, 0, (FT_UInt)px);
      const int cellH = std::max(1, (int)std::ceil(ft->size->metrics.height / 64.0));
      const int ascent = (int)std::ceil(ft->size->metrics.ascender / 64.0);
      high[f] = (int)std::ceil(cellH / scale) + (f == BODY ? 3 : 0);
      if (f == BODY) lineH = high[f];
      for (int c = 32; c < 128; c++) {
        if (f == TITLE && !strchr("ATOMICS", c)) {
          face[f][c - 32] = face[HEAD][c - 32];
          continue;
        }
        if (FT_Load_Char(ft, (FT_ULong)c, FT_LOAD_RENDER)) {
          face[f][c - 32] = { 0, 0, 0, 0, 0 };
          continue;
        }
        const FT_GlyphSlot g = ft->glyph;
        const int adv = (int)std::lround(g->advance.x / 64.0);
        const int bw = (int)g->bitmap.width, bh = (int)g->bitmap.rows;
        if (x + std::max(bw, adv) + 3 >= atlasW) {
          x = 2;
          y += cellH + 2;
        }
        const int base = y + ascent;
        const int left = x + (int)g->bitmap_left, top = base - (int)g->bitmap_top;
        for (int j = 0; j < bh; j++)
          for (int i = 0; i < bw; i++) {
            const int tx = left + i, ty = top + j;
            if (tx >= 0 && tx < atlasW && ty >= 0 && ty < atlasH && g->bitmap.buffer)
              a[(size_t)ty * atlasW + tx] = std::max(a[(size_t)ty * atlasW + tx], g->bitmap.buffer[(size_t)j * g->bitmap.pitch + i]);
          }
        face[f][c - 32] = { (float)x / atlasW, (float)y / atlasH, (float)(x + std::max(adv, 1)) / atlasW,
                            (float)(y + cellH) / atlasH, adv };
        x += adv + 3;
      }
      x = 2;
      y += cellH + 2;
      FT_Done_Face(ft);
    }
    corners(a, x, y);
    a[0] = 255;  // solid texel at (0,0) for untextured quads
    return a;
#endif
  }

#include "../engine/power_signs.h"

  // corners and signs, worked out from distances
  void corners(std::vector<uint8_t>& a, int x, int y) {
    int row = 0;
    auto tile = [&](int n, auto&& f) {
      if (x + n + 2 >= atlasW) {
        x = 2;
        y += row + 2;
        row = 0;
      }
      row = std::max(row, n);
      const Tile t{ x, y, n };
      for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++)
          if (y + j < atlasH) a[size_t(y + j) * atlasW + x + i] = (uint8_t)(255 * std::clamp(f(i + 0.5f, j + 0.5f), 0.f, 1.f));
      x += n + 2;
      return t;
    };
    const float thick = (float)dots(1);
    for (int k = 0; k < CORNERS; k++) {
      const int n = dots((float)RADIUS[k]);
      auto from = [n](float i, float j) { return std::hypot(n - i, n - j); };
      disc[k] = tile(n, [&](float i, float j) { return n - from(i, j) + 0.5f; });
      ring[k] = tile(n, [&](float i, float j) { return thick * 0.5f + 0.5f - std::fabs(n - thick * 0.5f - from(i, j)); });
    }

    // signs are lines on a field of 24 x 24
    using Line = std::array<float, 4>;
    std::vector<Line> l;
    auto path = [&](std::initializer_list<float> p, bool closed = false) {
      const float* q = p.begin();
      const size_t n = p.size() / 2;
      for (size_t i = 0; i + 1 < n; i++) l.push_back({ q[2 * i], q[2 * i + 1], q[2 * i + 2], q[2 * i + 3] });
      if (closed) l.push_back({ q[2 * n - 2], q[2 * n - 1], q[0], q[1] });
    };
    // part of an ellipse, turned by t; angles in turns
    auto arc = [&](float X, float Y, float rx, float ry, float from = 0, float to = 1, float t = 0) {
      const int n = 20;
      float ox = 0, oy = 0;
      for (int i = 0; i <= n; i++) {
        const float w = 6.28318f * (from + (to - from) * i / n), u = rx * std::cos(w), v = ry * std::sin(w), c = std::cos(t),
                    s = std::sin(t), qx = X + u * c - v * s, qy = Y + u * s + v * c;
        if (i) l.push_back({ ox, oy, qx, qy });
        ox = qx;
        oy = qy;
      }
    };
    auto done = [&](Icon which, float width = 1.7f) {
      const int n = dots(24);
      icon[which] = tile(n, [&](float i, float j) {
        const float u = i * 24 / n, v = j * 24 / n;
        float best = 99;
        for (const Line& s : l) {
          const float dx = s[2] - s[0], dy = s[3] - s[1],
                      t = std::clamp(((u - s[0]) * dx + (v - s[1]) * dy) / std::max(1e-6f, dx * dx + dy * dy), 0.f, 1.f);
          best = std::min(best, std::hypot(u - s[0] - dx * t, v - s[1] - dy * t));
        }
        return (width * 0.5f - best) * n / 24 + 0.5f;
      });
      l.clear();
    };
    path({ 8, 5, 19, 12, 8, 19 }, true);
    path({ 10, 8.5f, 10, 15.5f, 15, 12 }, true);
    done(PLAY, 3);
    path({ 11, 5, 4, 12, 11, 19 });
    path({ 4, 12, 20, 12 });
    done(BACK);
    path({ 6, 6, 18, 18 });
    path({ 18, 6, 6, 18 });
    done(CLOSE);
    path({ 14, 6, 8, 12, 14, 18 });
    done(LEFT, 2);
    path({ 10, 6, 16, 12, 10, 18 });
    done(RIGHT, 2);
    path({ 6, 10, 12, 16, 18, 10 });
    done(DOWN, 2);
    arc(12, 12.5f, 7, 7, -0.62f, 0.25f);
    path({ 3.4f, 3.8f, 4.6f, 9.4f, 10.2f, 8.2f });
    done(RESET);
    path({ 3, 19, 3, 5, 9, 5, 11, 8, 21, 8, 21, 19 }, true);
    done(FOLDER);
    path({ 11, 5, 5, 5, 5, 19, 19, 19, 19, 13 });
    path({ 14, 4, 20, 4, 20, 10 });
    path({ 20, 4, 11, 13 });
    done(LINK);
    path({ 3, 5, 21, 5, 21, 16, 3, 16 }, true);
    path({ 12, 16, 12, 20 });
    path({ 8, 20, 16, 20 });
    done(MONITOR);
    arc(12, 12, 3.8f, 3.8f);
    for (int k = 0; k < 8; k++) {
      const float c = std::cos(k * 0.785398f), s = std::sin(k * 0.785398f);
      path({ 12 + 6.6f * c, 12 + 6.6f * s, 12 + 9.4f * c, 12 + 9.4f * s });
    }
    done(SPARK);
    path({ 12, 3, 21, 8, 12, 13, 3, 8 }, true);
    path({ 3, 12, 12, 17, 21, 12 });
    path({ 3, 16, 12, 21, 21, 16 });
    done(LAYERS, 1.5f);
    path({ 2, 19, 9, 6, 13, 13, 15.5f, 9.5f, 22, 19 }, true);
    done(PEAKS);
    path({ 6.3f, 11.6f, 12, 3, 17.7f, 11.6f });
    arc(12, 14.5f, 6.4f, 6.4f, -0.07f, 0.57f);
    done(DROP);
    arc(8, 14, 4.4f, 4.4f, 0.25f, 0.78f);
    arc(13.2f, 10.8f, 5, 5, 0.56f, 0.98f);
    arc(17.2f, 14.6f, 3.8f, 3.8f, -0.2f, 0.25f);
    path({ 8, 18.4f, 17.2f, 18.4f });
    done(CLOUD);
    for (int k = 0; k < 3; k++) arc(12, 12, 9.6f, 3.8f, 0, 1, k * 1.0472f);
    path({ 11.6f, 12, 12.4f, 12 });
    done(ATOM, 1.4f);
    path({ 3, 9, 7, 9, 12, 5, 12, 19, 7, 15, 3, 15 }, true);
    arc(12, 12, 4.5f, 4.5f, -0.14f, 0.14f);
    arc(12, 12, 8.5f, 8.5f, -0.14f, 0.14f);
    done(SPEAKER);
    path({ 13, 2.5f, 5, 13.5f, 11.5f, 13.5f, 10.5f, 21.5f, 19, 10, 12.5f, 10 }, true);
    done(BOLT);
    for (int k = 0; k < 16; k++) {
      const float w0 = k * 0.392699f, w1 = w0 + 0.392699f, r0 = k & 1 ? 5.f : 10.f, r1 = k & 1 ? 10.f : 5.f;
      path({ 12 + r0 * std::cos(w0), 12 + r0 * std::sin(w0), 12 + r1 * std::cos(w1), 12 + r1 * std::sin(w1) });
    }
    done(BLAST);
    arc(12, 12, 5.6f, 5.6f);
    arc(12, 12, 10.6f, 3.2f, -0.12f, 0.62f, -0.4f);
    done(PLANET);
    arc(12, 12, 8.6f, 8.6f);
    arc(12, 12, 2.2f, 2.2f);
    path({ 11, 12, 13, 12 });
    done(FILM, 2);
    path({ 5, 21, 13.4f, 10.4f });
    path({ 8.6f, 6.6f, 12.4f, 3, 20.6f, 9.6f, 17, 13.6f }, true);
    done(HAMMER, 2);
    arc(12, 12, 3, 3);
    arc(12, 12, 6.8f, 6.8f);
    for (int k = 0; k < 8; k++) {
      const float c = std::cos(k * 0.785398f), s = std::sin(k * 0.785398f);
      path({ 12 + 7.2f * c, 12 + 7.2f * s, 12 + 9.6f * c, 12 + 9.6f * s });
    }
    done(GEAR, 2);
    path({ 4, 4, 20, 4, 20, 20, 4, 20 }, true);
    path({ 8, 9, 16, 9 });
    path({ 8, 12.5f, 16, 12.5f });
    path({ 8, 16, 13, 16 });
    done(NEWS, 1.6f);
    path({ 13, 4, 5, 4, 5, 20, 13, 20 });
    path({ 10, 12, 21, 12 });
    path({ 17, 8, 21, 12, 17, 16 });
    done(DOOR);
    path({ 5, 12.5f, 10, 17.5f, 19.5f, 7 });
    done(TICK, 2.4f);
    icon[GLOW] = tile(dots(40), [&](float i, float j) {
      const float r = dots(40) * 0.5f, d = std::hypot(i - r, j - r) / r;
      return d >= 1 ? 0.f : 0.5f * (1 - d) * (1 - d);
    });
  }

#ifndef UI_NO_GL
  // the two pictures behind the menu, one fading into the other (menu_shots.h), and those of the two games, and the materials
  // baked from the crafting board (board.comp) that the menu cannot run itself
  GLuint backTex[8] = {};
  // which part of the first two fills the window, and how far the second has come in: what the glass shows blurred
  float behind[2][4] = {}, comesIn = 0;
  // the sheet itself, for whoever builds something from the shape of a letter
  std::vector<uint8_t> sheetNow;

  // a corner of a triangle in dots, with a picture (u from 2 on: the first of backTex, from 4 on the second, ...)
  void corner(float x, float y, float u, float v, Col c, float a) { verts.insert(verts.end(), { x, y, u, v, c.r, c.g, c.b, a }); }

  // one of them over the whole window, or the part of it from u0, v0 to u1, v1
  void backdrop(int k, float u0, float v0, float u1, float v1, float a) {
    const float c[4] = { 1, 1, 1, a }, k0 = 2.f + 2 * k;
    quad(0, 0, (float)screenW, (float)screenH, k0 + u0, v0, k0 + u1, v1, c);
  }

  // a shape with round corners: a picture (k >= 0), or darkness that gathers towards the bottom, up to a
  void roundPicture(float x, float y, float w, float h, int k, float u0, float v0, float u1, float v1, float a = 1,
                    float grow = 0) {
    grow *= scale;
    x = std::round(x * scale) - grow, y = std::round(y * scale) - grow, w = std::round(w * scale) + 2 * grow, h = std::round(h * scale) + 2 * grow;
    const float r = (float)disc[LARGE].n, t = 0.5f / atlasW;
    const Col c = k < 0 ? GLASS : Col{ 1, 1, 1 };
    auto put = [&](float X, float Y) {
      const float s = (X - x) / w, q = (Y - y) / h, d = std::clamp((q - 0.36f) / 0.46f, 0.f, 1.f);
      if (k < 0) corner(X, Y, t, t, c, a * d * d * (3 - 2 * d));
      else corner(X, Y, 2.f + 2 * k + u0 + (u1 - u0) * s, v0 + (v1 - v0) * q, c, a);
    };
    // in bands; how far a band is drawn in at the height q
    auto in = [&](float q) {
      const float d = std::max(0.f, r - std::min(q, h - q));
      return r - std::sqrt(std::max(0.f, r * r - d * d));
    };
    const int round_ = 10, flat = 24;
    float before_ = 0;
    for (int i = 1; i <= 2 * round_ + flat; i++) {
      // close together at the corners
      const float q = i <= round_         ? r * (1 - std::cos(1.570796f * i / round_))
                      : i < round_ + flat ? r + (h - 2 * r) * (i - round_) / flat
                                          : h - r * (1 - std::cos(1.570796f * (2 * round_ + flat - i) / round_)),
                  p0 = in(before_), p1 = in(q);
      put(x + p0, y + before_);
      put(x + w - p0, y + before_);
      put(x + w - p1, y + q);
      put(x + p0, y + before_);
      put(x + w - p1, y + q);
      put(x + p1, y + q);
      before_ = q;
    }
  }

  // a picture stretched over a rectangle in units, the part of it from u0, v0 to u1, v1 (pictures from 4 on carry an alpha)
  void picture(float x, float y, float w, float h, int k, float u0, float v0, float u1, float v1, float a = 1) {
    const float k0 = 2.f + 2 * k, c[4] = { 1, 1, 1, a };
    quad(std::round(x * scale), std::round(y * scale), std::round((x + w) * scale), std::round((y + h) * scale), k0 + u0, v0,
         k0 + u1, v1, c);
  }

  // darkness that fades from a on the left to b on the right
  void shade(float x, float y, float w, float h, float a, float b) {
    const float t = 0.5f / atlasW, X0 = x * scale, Y0 = y * scale, X1 = (x + w) * scale, Y1 = (y + h) * scale;
    const float q[6][3] = { { X0, Y0, a }, { X1, Y0, b }, { X1, Y1, b }, { X0, Y0, a }, { X1, Y1, b }, { X0, Y1, a } };
    for (auto& v : q) corner(v[0], v[1], t, t, { 0.012f, 0.040f, 0.055f }, v[2]);
  }

  // the same from top to bottom
  void shadeDown(float x, float y, float w, float h, float a, float b) {
    const float t = 0.5f / atlasW, X0 = x * scale, Y0 = y * scale, X1 = (x + w) * scale, Y1 = (y + h) * scale;
    const float q[6][3] = { { X0, Y0, a }, { X1, Y0, a }, { X1, Y1, b }, { X0, Y0, a }, { X1, Y1, b }, { X0, Y1, b } };
    for (auto& v : q) corner(v[0], v[1], t, t, { 0.012f, 0.040f, 0.055f }, v[2]);
  }

  // the letters for the size there is now
  void letters(platform::DeviceContext refDC) {
    sheetNow = raster(refDC);
    if (!fontTex) glGenTextures(1, &fontTex);
    glBindTexture(GL_TEXTURE_2D, fontTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, atlasW, atlasH, 0, GL_RED, GL_UNSIGNED_BYTE, sheetNow.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  }

  bool init(platform::DeviceContext refDC) {
    letters(refDC);
    const char* vs = R"(#version 410
layout(location=0) in vec2 aP; layout(location=1) in vec2 aUV; layout(location=2) in vec4 aC; uniform vec2 uScreen; out vec2 vUV; out vec4 vC;
void main(){ vUV = aUV; vC = aC; gl_Position = vec4(aP.x/uScreen.x*2.0-1.0, 1.0-aP.y/uScreen.y*2.0, 0.0, 1.0); })";
    const std::string all = std::string("#version 410\n") + UI_MATTER + R"(
in vec2 vUV; in vec4 vC; uniform sampler2D uTex, uBack[8]; uniform vec4 uBehind[2]; uniform vec2 uScreen; uniform float uIn; out vec4 o;
// the picture behind the menu as through frosted glass: few looks into a small copy of it
vec3 frosted() {
  vec2 s = vec2(gl_FragCoord.x / uScreen.x, 1.0 - gl_FragCoord.y / uScreen.y);
  vec3 a = vec3(0.0);
  for (int i = 0; i < 12; i++) {
    float r = 0.040 * sqrt((float(i) + 0.5) / 12.0), w = 2.399963 * float(i);
    vec2 t = s + r * vec2(cos(w) * uScreen.y / uScreen.x, sin(w));
    a += mix(textureLod(uBack[0], mix(uBehind[0].xy, uBehind[0].zw, t), 4.0).rgb,
             textureLod(uBack[1], mix(uBehind[1].xy, uBehind[1].zw, t), 4.0).rgb, uIn);
  }
  return a / 12.0;
}
void main(){
  vec2 dx = dFdx(vUV), dy = dFdy(vUV);
  if (vUV.y < -4.0) {
    o = uiMatter(int(vC.r), min(fract(vC.r) * 1.02, 1.0), vec2(vUV.x * 2048.0, vUV.y * 1024.0 + 16384.0), vec2(mod(vC.g, 4096.0), vC.b),
                 floor(vC.g / 4096.0), max(abs(dx.x) * 2048.0, 1e-3));
    if (mGlass > 0.0) o.rgb = mix(o.rgb, frosted() * vec3(0.46, 0.56, 0.60), 0.36 * mGlass);
    o.a *= vC.a;
    return;
  }
  if (vUV.x >= 2.0) {
    int k = min(int(vUV.x * 0.5) - 1, 7);
    vec2 t = vUV - vec2(2 + 2 * k, 0);
    vec4 c;
    if (k == 0) c = textureGrad(uBack[0], t, dx, dy);
    else if (k == 1) c = textureGrad(uBack[1], t, dx, dy);
    else if (k == 2) c = textureGrad(uBack[2], t, dx, dy);
    else if (k == 3) c = textureGrad(uBack[3], t, dx, dy);
    else if (k == 4) c = textureGrad(uBack[4], t, dx, dy);
    else if (k == 5) c = textureGrad(uBack[5], t, dx, dy);
    else if (k == 6) c = textureGrad(uBack[6], t, dx, dy);
    else c = textureGrad(uBack[7], t, dx, dy);
    o = vec4(c.rgb, vC.a * (k >= 4 ? c.a : 1.0));
  } else o = vec4(vC.rgb, vC.a*textureLod(uTex, vUV, 0.0).r);
})";
    std::string err;
    const char* fs = all.c_str();
    prog = compileProgram(vs, fs, err);
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 32, nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 32, (void*)8);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 32, (void*)16);
    glBindVertexArray(0);
    return err.empty();
  }
#endif
  // W, H: the window in dots
  void begin(int W, int H) {
    screenW = W;
    screenH = H;
    mx = (int)std::floor(px / scale);
    my = (int)std::floor(py / scale);
    verts.clear();
    tip.clear();
    wantsMouse = false;
    clipped = false;
    const auto t = std::chrono::steady_clock::now();
    dt = std::clamp(std::chrono::duration<float>(t - before).count(), 0.f, 0.1f);
    before = t;
    if (warm.size() > 3000) warm.clear();
    picture_++;
  }

  void end() {
    if (!mDown) active = 0;
    mPressed = mReleased = false;
    wheel = 0;
#ifndef UI_NO_GL
    if (verts.empty()) return;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, screenW, screenH);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(prog);
    glUniform2f(glGetUniformLocation(prog, "uScreen"), (float)screenW, (float)screenH);
    glUniform4fv(glGetUniformLocation(prog, "uBehind"), 2, &behind[0][0]);
    glUniform1f(glGetUniformLocation(prog, "uIn"), comesIn);
    for (int k = 0; k < 8; k++) {
      const char name[] = { 'u', 'B', 'a', 'c', 'k', '[', char('0' + k), ']', 0 };
      glActiveTexture(GL_TEXTURE0 + 1 + k);
      glBindTexture(GL_TEXTURE_2D, backTex[k]);
      glUniform1i(glGetUniformLocation(prog, name), 1 + k);
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fontTex);
    glUniform1i(glGetUniformLocation(prog, "uTex"), 0);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * 4, verts.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)verts.size() / 8);
    glDisable(GL_BLEND);
    glBindVertexArray(0);
#endif
  }

  // ---- drawing. quad() takes dots of the screen, everything else units
  void quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, const float* c) {
    if (clipped) {
      const float X0 = clipX0 * scale, Y0 = clipY0 * scale, X1 = clipX1 * scale, Y1 = clipY1 * scale;
      if (x1 <= X0 || x0 >= X1 || y1 <= Y0 || y0 >= Y1 || x1 <= x0 || y1 <= y0) return;
      float a = std::max(x0, X0), b = std::max(y0, Y0), z = std::min(x1, X1), w = std::min(y1, Y1);
      float du = (u1 - u0) / (x1 - x0), dv = (v1 - v0) / (y1 - y0);
      u1 -= (x1 - z) * du;
      v1 -= (y1 - w) * dv;
      u0 += (a - x0) * du;
      v0 += (b - y0) * dv;
      x0 = a;
      y0 = b;
      x1 = z;
      y1 = w;
    }
    float q[6][4] = { { x0, y0, u0, v0 }, { x1, y0, u1, v0 }, { x1, y1, u1, v1 },
                      { x0, y0, u0, v0 }, { x1, y1, u1, v1 }, { x0, y1, u0, v1 } };
    for (auto& v : q) {
      verts.insert(verts.end(), v, v + 4);
      verts.insert(verts.end(), c, c + 4);
    }
  }

  void solid(float x0, float y0, float x1, float y1, const float* c) {
    const float t = 0.5f / atlasW;
    quad(x0, y0, x1, y1, t, t, t, t, c);
  }

  void rect(float x, float y, float w, float h, float r, float gg, float b, float a = 1) {
    if (w <= 0 || h <= 0) return;
    const float c[4] = { r, gg, b, a }, x0 = std::round(x * scale), y0 = std::round(y * scale);
    solid(x0, y0, std::max(x0 + 1, std::round((x + w) * scale)), std::max(y0 + 1, std::round((y + h) * scale)), c);
  }

  void rect(float x, float y, float w, float h, Col k, float a = 1) { rect(x, y, w, h, k.r, k.g, k.b, a); }

  void sheet(const Tile& t, float x, float y, bool fx, bool fy, const float* c) {
    float u0 = (float)t.x / atlasW, u1 = (float)(t.x + t.n) / atlasW, v0 = (float)t.y / atlasH, v1 = (float)(t.y + t.n) / atlasH;
    if (fx) std::swap(u0, u1);
    if (fy) std::swap(v0, v1);
    quad(x, y, x + t.n, y + t.n, u0, v0, u1, v1, c);
  }

  // signs are 24 units wide and high
  void powerSign(int k, float x, float y, Col c, float a = 1) {
    if (k < 0 || k >= 64 || !power[k].n) return;
    const float q[4] = { c.r, c.g, c.b, a };
    sheet(power[k], std::round(x * scale), std::round(y * scale), false, false, q);
  }

  void sign(Icon i, float x, float y, Col c, float a = 1) {
    const float q[4] = { c.r, c.g, c.b, a };
    sheet(icon[i], std::round(x * scale), std::round(y * scale), false, false, q);
  }

  // a filled shape with round corners, and the same as a line
  void round(float x, float y, float w, float h, Col k, float a = 1, int big = SMALL) {
    const float c[4] = { k.r, k.g, k.b, a }, n = (float)disc[big].n, x0 = std::round(x * scale), y0 = std::round(y * scale),
                x1 = std::round((x + w) * scale), y1 = std::round((y + h) * scale);
    if (x1 - x0 < 2 * n || y1 - y0 < 2 * n) {
      solid(x0, y0, x1, y1, c);
      return;
    }
    for (int i = 0; i < 4; i++) sheet(disc[big], i & 1 ? x1 - n : x0, i & 2 ? y1 - n : y0, i & 1, i & 2, c);
    if (x1 - x0 > 2 * n) {
      solid(x0 + n, y0, x1 - n, y0 + n, c);
      solid(x0 + n, y1 - n, x1 - n, y1, c);
    }
    if (y1 - y0 > 2 * n) solid(x0, y0 + n, x1, y1 - n, c);
  }

  void edge(float x, float y, float w, float h, Col k, float a = 1, int big = SMALL) {
    const float c[4] = { k.r, k.g, k.b, a }, n = (float)ring[big].n, t = (float)dots(1), x0 = std::round(x * scale),
                y0 = std::round(y * scale), x1 = std::round((x + w) * scale), y1 = std::round((y + h) * scale);
    if (x1 - x0 < 2 * n || y1 - y0 < 2 * n) return;
    for (int i = 0; i < 4; i++) sheet(ring[big], i & 1 ? x1 - n : x0, i & 2 ? y1 - n : y0, i & 1, i & 2, c);
    if (x1 - x0 > 2 * n) {
      solid(x0 + n, y0, x1 - n, y0 + t, c);
      solid(x0 + n, y1 - t, x1 - n, y1, c);
    }
    if (y1 - y0 > 2 * n) {
      solid(x0, y0 + n, x0 + t, y1 - n, c);
      solid(x1 - t, y0 + n, x1, y1 - n, c);
    }
  }

  // a disc round x, y, as large as a corner is
  void ball(float x, float y, Corner k, Col c, float a = 1) {
    const float n = (float)disc[k].n, X = std::round(x * scale), Y = std::round(y * scale), q[4] = { c.r, c.g, c.b, a };
    for (int i = 0; i < 4; i++) sheet(disc[k], i & 1 ? X : X - n, i & 2 ? Y : Y - n, i & 1, i & 2, q);
  }

  // SLAB: a page, PLATE: a smaller one, WELL: a part that lies deeper, KEY: to be pressed, SAND: chosen, GROOVE: what something
  // slides or stands in, RULE: a line, BEAD: the knob of a slider. GLOBE and on: the worlds. RING: light round a shape, BAR: a
  // filled bar whose seed is one of Fill. See uimatter.glsl
  enum Matter { SLAB, PLATE, WELL, KEY, SAND, GROOVE, RULE, BEAD, GLOBE, RING = 40, BAR };
  enum Fill { HEALTH, FOOD, WATER, BREATH, STAMINA, GOLD };

  // one shape of glass or sand. heat: 0 to 1, lit by the mouse. seed: 0 to 63, so that no two keys look the same. grow: units it
  // stands out beyond its place on every side, for shapes that move
  void matter(float x, float y, float w, float h, Matter k, float heat = 0, float a = 1, int seed = -1, float grow = 0) {
    if (w <= 0 || h <= 0 || a <= 0) return;
    // for its shadow
    const float room = k == SLAB ? 60.f : k == PLATE ? 36.f : k == KEY || k == SAND ? 21.f : k == RING ? 16.f : k == BEAD ? 11.f : 0.f;
    if (seed < 0) seed = int(w * 7 + h * 13);
    // on whole dots while it rests, or its edges blur
    const float g = grow * scale, X = std::round(x * scale) - g, Y = std::round(y * scale) - g, R = std::ceil(room * scale), q = 1 / scale,
                W = std::max(1.f, std::round((x + w) * scale) + g - X), H = std::max(1.f, std::round((y + h) * scale) + g - Y),
                c[4] = { (float)k + std::clamp(heat, 0.f, 0.98f), W * q + 4096.f * (seed & 63), H * q, std::min(a, 1.f) };
    quad(X - R, Y - R, X + W + R, Y + H + R, -R * q / 2048, (-R * q - 16384) / 1024, (W + R) * q / 2048, ((H + R) * q - 16384) / 1024, c);
  }

  // how full something is, v from 0 to 1. The bar follows a change softly
  void meter(float x, float y, float w, float h, float v, Fill what, float a = 1) {
    matter(x, y, w, h, GROOVE, 0, a, 3);
    const float t = glide(0xba40u + what, std::clamp(v, 0.f, 1.f), 90, 1), full = w * std::clamp(t, 0.f, 1.f);
    if (full > 0.5f) matter(x, y, std::max(full, h), h, BAR, 0, a, what);
  }

  static int seedOf(uintptr_t id) { return int((id * 2654435761u >> 7) & 63); }

  // whatever lies over the picture
  void glass(float x, float y, float w, float h, float a = 0.93f) { matter(x, y, w, h, PLATE, 0, std::min(1.f, a + 0.05f), 11); }

  // a line of news over the game
  void chip(float x, float y, float w, float h, float a = 0.6f) { matter(x, y, w, h, PLATE, 0, std::min(1.f, a + 0.20f), 11); }

  static Font faceFor(float big) { return big > 2.6f ? TITLE : big > 1.5f ? HEAD : big > 1.02f ? SUB : BODY; }

  int textW(const char* s, float big = 1, int track = 0) const {
    const Glyph* G = face[faceFor(big)];
    int w = 0;
    for (; *s; s++) {
      int c = (unsigned char)*s;
      if (c >= 32 && c < 128) w += G[c - 32].w + (int)std::lround(track * scale);
    }
    return (int)std::ceil(w / scale);
  }

  // big picks the size of letter: over 1 subtitles, over 1.5 headings, over 2.6 the title. track: units added between letters
  void text(float x, float y, const char* s, float r = 0.953f, float gg = 0.961f, float b = 0.933f, float a = 1, float big = 1,
            int track = 0) {
    // on whole dots, or the letters blur
    const float c[4] = { r, gg, b, a };
    const Font f = faceFor(big);
    float X = std::round(x * scale), Y = std::round(y * scale);
    const float x0 = X, more = std::round(track * scale);
    for (; *s; s++) {
      int ch = (unsigned char)*s;
      if (ch == '\n') {
        Y += std::round(high[f] * scale);
        X = x0;
        continue;
      }
      if (ch < 32 || ch >= 128) continue;
      const Glyph& G = face[f][ch - 32];
      quad(X, Y, X + G.w, Y + std::round((G.v1 - G.v0) * atlasH), G.u0, G.v0, G.u1, G.v1, c);
      X += G.w + more;
    }
  }

  void text(float x, float y, const char* s, Col c, float a = 1, float big = 1) { text(x, y, s, c.r, c.g, c.b, a, big); }

  // text broken into lines of at most w units from x, y on; how high it is. draw: false only measures
  int paragraph(int x, int y, int w, const char* s, Col c, float a = 1, bool draw = true) {
    std::string line, word;
    const int from = y;
    auto print = [&](const std::string& l) {
      if (draw) text((float)x, (float)y, l.c_str(), c, a);
      y += lineH + 2;
    };
    auto put = [&] {
      const std::string longer = line.empty() ? word : line + " " + word;
      if (!line.empty() && textW(longer.c_str()) > w) {
        print(line);
        line = word;
      } else line = longer;
      word.clear();
    };
    for (; *s; s++)
      if (*s == ' ') put();
      else word += *s;
    put();
    print(line);
    return y - from;
  }

  bool over(float x, float y, float w, float h) const {
    return (!clipped || (mx >= clipX0 && mx < clipX1 && my >= clipY0 && my < clipY1)) && mx >= x && mx < x + w && my >= y &&
           my < y + h;
  }

  // ---- motion. Whatever moves hangs on a spring: it starts at once, runs a little past its place and comes back

  // how far the spring id is on its way to where. stiff: how fast, damp: from 1 on it does not run past
  float spring(uintptr_t id, float where, float stiff = 420, float damp = 0.60f) {
    Spring& s = warm[id];
    pull(s, where, stiff, damp);
    return s.at;
  }

  // the same for a place on the screen: the first time it is there already
  float glide(uintptr_t id, float where, float stiff = 420, float damp = 0.74f) {
    const auto [it, fresh] = warm.try_emplace(id);
    if (fresh) it->second.at = where;
    else pull(it->second, where, stiff, damp);
    return it->second.at;
  }

  // goes to 1 while on is true and back to 0, for light and colour
  float ease(uintptr_t id, bool on) { return std::clamp(spring(id, on ? 1.f : 0.f), 0.f, 1.f); }

  // from 0 to 1 since id was first drawn. What was not there in the last picture comes in anew
  float enter(uintptr_t id) {
    Spring& s = warm[id ^ 0xe27e4u];
    if (s.seen + 1 != picture_) s.at = s.v = 0;
    s.seen = picture_;
    pull(s, 1, 210, 0.82f);
    return s.at;
  }

  // everything drawn since `from` (verts.size() then) comes in from below as t goes to 1
  void arrive(size_t from, float t, float way = 26) {
    if (std::fabs(1 - t) < 0.002f) return;
    const float down = (1 - t) * way * scale, a = std::clamp(t * 1.25f, 0.f, 1.f);
    for (size_t i = from; i + 7 < verts.size(); i += 8) verts[i + 1] += down, verts[i + 7] *= a;
  }

  // a key at rest, under the mouse, or pressed in: grows towards you, and gives way under the finger. How lit it is
  float keyFace(uintptr_t id, float x, float y, float w, float h, bool chosen, bool here, bool down, int seed, float a = 1) {
    const float g = spring(id, here ? 1.f : 0.f), press = spring(id ^ 0xd0174u, down ? 1.f : 0.f, 900, 0.7f), lit = std::clamp(g, 0.f, 1.f);
    matter(x, y, w, h, chosen ? SAND : KEY, lit * (1 - 0.6f * std::clamp(press, 0.f, 1.f)), a, seed, 1.8f * g - 3.4f * press);
    return lit;
  }

  static Col mix(Col a, Col b, float t) { return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; }

  void editorShell(const Workbench& pane, const char* name, const char* detail, int& tab) {
    static const char* const tabs[] = { "Select", "Place", "Sculpt", "World" };
    rect(0, 0, (float)pane.w, Workbench::top, GLASS);
    rect(0, Workbench::top, Workbench::rail, (float)pane.viewH(), GLASS, 0.96f);
    rect(Workbench::rail - 1, Workbench::top, 1, (float)pane.viewH(), LINE);
    rect(0, Workbench::top - 1, (float)pane.w, 1, LINE);
    text(14, 13, name, WHITE, 1, 1.18f);
    if (pane.w >= 960) text(248, 16, detail, SOFT);
    for (int i = 0; i < 4; ++i) {
      cx = 10;
      cy = Workbench::top + 12 + i * 40;
      if (button(tabs[i], i == tab, Workbench::rail - 20)) {
        tab = i;
        active = 0;
      }
    }
    if (over(0, 0, (float)pane.w, Workbench::top) || over(0, Workbench::top, Workbench::rail, (float)pane.viewH()))
      wantsMouse = true;
  }

  void editorDock(const Workbench& pane, const char* title, int scroll) {
    const float x = (float)pane.dockX(), w = (float)pane.dockW();
    rect(x, Workbench::top, w, (float)pane.viewH(), GLASS, 0.96f);
    rect(x, Workbench::top, 1, (float)pane.viewH(), LINE);
    if (over(x, Workbench::top, w, (float)pane.viewH())) wantsMouse = true;
    panelX = pane.dockX();
    cx = panelX + 10;
    cw = pane.dockW() - 24;
    text((float)cx, Workbench::top + 7, title, WHITE, 1, 1.04f);
    rect(x + 10, Workbench::top + 36, w - 20, 1, LINE);
    clipped = true;
    clipX0 = x + 1.f;
    clipY0 = Workbench::top + 38.f;
    clipX1 = (float)pane.w;
    clipY1 = (float)pane.h - Workbench::bottom;
    cy = Workbench::top + 44 - scroll;
  }

  void editorDockEnd(const Workbench& pane, int& scroll) {
    clipped = false;
    scrolled(pane.w - 6, Workbench::top + 38, pane.h - Workbench::bottom,
             over((float)pane.dockX(), Workbench::top + 36, (float)pane.dockW(), pane.viewH() - 36.f), scroll);
  }

  void editorFooter(const Workbench& pane, const char* timing, const char* help) {
    rect(0, (float)pane.h - Workbench::bottom, (float)pane.w, Workbench::bottom, GLASS);
    rect(0, (float)pane.h - Workbench::bottom, (float)pane.w, 1, LINE);
    text(12, pane.h - 25.f, timing, ACCENT);
    if (textW(timing) + textW(help) + 38 < pane.w) text((float)pane.w - textW(help) - 12, pane.h - 25.f, help, SOFT);
    if (over(0, (float)pane.h - Workbench::bottom, (float)pane.w, Workbench::bottom)) wantsMouse = true;
  }

  // after what can be scrolled was drawn down to cy, with y0 to y1 in sight: the wheel, and a bar at x
  void scrolled(int x, int y0, int y1, bool here, int& scroll) {
    const int most = std::max(0, cy + scroll + 10 - y1);
    if (here) scroll -= wheel * 70;
    scroll = std::clamp(scroll, 0, most);
    if (!most) return;
    const float h = float(y1 - y0), bar = std::max(28.f, h * h / (h + most));
    matter((float)x - 1, (float)y0, 6, h, GROOVE, 0, 0.8f, 3);
    matter((float)x - 1, glide(0x5c011u, y0 + (h - bar) * scroll / most, 700, 1), 6, bar, BAR, 0, 0.9f, GOLD);
  }

  // ---- a page: a rail of tabs on the left, the heading, what is on it, and below it what the thing under the mouse does
  struct Page {
    int x, y, w, h, rail = 216;

    // the part beside the rail
    int left() const { return x + rail + 26; }

    int wide() const { return w - rail - 52; }

    static constexpr int HEAD = 74, FOOT = 74;
  };

  void pageBegin(const Page& p, const char* title, int scroll) {
    matter((float)p.x, (float)p.y, (float)p.w, (float)p.h, SLAB, 0, 1, 5);
    if (over((float)p.x, (float)p.y, (float)p.w, (float)p.h)) wantsMouse = true;
    // the rail lies deeper
    matter(p.x + 12.f, p.y + 12.f, p.rail - 10.f, p.h - 24.f, WELL, 0, 1, 23);
    // the chosen entry's sand slides from one to the next, under all their names. It lies where tab() said in the last picture
    railOn = railSeen + 1 == picture_;
    if (railOn) matter(railX, railY = glide(0x7ab1u, railTo, 380), railW, railH, SAND, 0, 1, 23);
    carved((float)p.left(), p.y + 24.f, title);
    matter((float)p.left(), p.y + Page::HEAD - 7.f, (float)p.wide(), 5, RULE);
    clipped = true;
    clipX0 = p.left() - 14.f;
    clipX1 = p.x + p.w - 16.f;
    clipY0 = float(p.y + Page::HEAD);
    clipY1 = float(p.y + p.h - Page::FOOT);
    panelX = p.left() - 10;
    cx = cx0();
    cw = p.wide();
    cy = p.y + Page::HEAD + 2 - scroll;
    pageFrom = verts.size();
    pageId = 5381;
    for (const char* c = title; *c; c++) pageId = pageId * 33 + (unsigned char)*c;
  }

  // a title, with a soft shadow under its letters
  void carved(float x, float y, const char* s, Col c = WHITE, float big = 2) {
    text(x, y + 2, s, { 0, 0.012f, 0.018f }, 0.45f, big);
    text(x, y, s, c, 1, big);
  }

  // else_: what stands below while the mouse is over nothing
  void pageEnd(const Page& p, int& scroll, const char* else_) {
    clipped = false;
    arrive(pageFrom, enter(pageId), 14);
    scrolled(p.x + p.w - 14, p.y + Page::HEAD, p.y + p.h - Page::FOOT, over((float)p.x, (float)p.y, (float)p.w, (float)p.h),
             scroll);
    const float y = float(p.y + p.h - Page::FOOT);
    matter((float)p.left(), y + 4, (float)p.wide(), 5, RULE);
    paragraph(p.left(), (int)y + 15, p.wide(), tip.empty() ? else_ : tip.c_str(), tip.empty() ? SOFT : WHITE);
  }

  // one entry of the rail
  bool tab(const char* name, Icon pic, bool on, int w, int h) {
    const uintptr_t id = (uintptr_t)name ^ 0x7ab0;
    const float x = (float)cx, y = (float)cy;
    const bool here = over(x, y, (float)w, (float)h);
    if (on) railX = x, railTo = y, railW = (float)w, railH = (float)h, railSeen = picture_;
    const float g = ease(id, here || on), lit = railOn ? std::clamp(1 - std::fabs(railY - y) / h, 0.f, 1.f) : 0;  // sand under it
    bool clicked = false;
    if (here && mPressed) active = id;
    if (here && mReleased && active == id) clicked = true;
    if (!on && g > 0.01f && lit < 0.5f) round(x, y, (float)w, (float)h, RAISED, 0.55f * g);
    const Col c = mix(mix(SOFT, WHITE, g), INK, lit);
    sign(pic, x + 10 + 2 * g * (1 - lit), y + (h - 24) / 2.f, c);
    text(x + 44 + 2 * g * (1 - lit), y + (h - lineH + 3) / 2.f, name, c);
    cy += h + 2;
    return clicked;
  }

  // ---- panel layout widgets
  void panel(int x, int y, int w, int h) {
    glass((float)x, (float)y, (float)w, (float)h);
    if (over((float)x, (float)y, (float)w, (float)h)) wantsMouse = true;
    panelX = x;
    cx = x + 10;
    cy = y + 8;
    cw = w - 20;
  }

  void label(const char* s, float r = SOFT.r, float gg = SOFT.g, float b = SOFT.b) {
    text((float)cx, (float)cy, s, r, gg, b);
    cy += lineH + 2;
  }

  void label(const char* s, Col c) { label(s, c.r, c.g, c.b); }

  void labelf(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    label(buf);
  }

  // words of any length, broken to the width there is
  void words(const char* s, Col c = SOFT) { cy += paragraph(cx, cy, cw, s, c); }

  // the name of a group of rows
  void heading(const char* s) {
    cy += 10;
    text((float)cx, (float)cy, s, ACCENT, 1, 1.1f);
    cy += high[SUB] + 6;
  }

  bool header(const char* s, bool& open) {
    uintptr_t id = (uintptr_t)&open;
    const float h = lineH + 10.f;
    bool here = over((float)cx - 6, (float)cy, (float)cw + 12, h);
    if (here) round((float)cx - 6, (float)cy, (float)cw + 12, h, RAISED, 0.5f);
    sign(open ? DOWN : RIGHT, cx - 5.f, cy + (h - 24) / 2, ACCENT);
    text((float)cx + 22, (float)cy + 6, s, WHITE);
    if (here && mPressed) {
      open = !open;
      active = id;
    }
    cy += lineH + 16;
    return open;
  }

  // primary: the one to press, or the one that is chosen. tall: 0 the usual height
  bool button(const char* s, bool primary = true, int w = 0, int tall = 0, int pic = -1) {
    const float size = tall > 40 ? 1.1f : 1.f;
    const int tw = textW(s, size), full = tw + (pic >= 0 ? 32 : 0), bw = w ? w : full + 28, bh = tall ? tall : lineH + 11;
    const uintptr_t id = (uintptr_t)s ^ ((uintptr_t)cy << 20) ^ (uintptr_t)cx;
    const bool h = over((float)cx, (float)cy, (float)bw, (float)bh);
    bool clicked = false;
    if (h && mPressed) active = id;
    if (h && mReleased && active == id) clicked = true;
    const float x = (float)cx, y = (float)cy, tx = x + std::max(6, (bw - full) / 2);
    const Col ink = primary ? INK : WHITE;
    keyFace(id, x, y, (float)bw, (float)bh, primary, h, h && mDown && active == id, seedOf((uintptr_t)s));
    if (pic >= 0) sign((Icon)pic, tx - 4, y + (bh - 24) / 2, ink);
    text(tx + full - tw, y + (bh - (tall > 40 ? high[SUB] : lineH - 3)) / 2, s, ink, 1, size);
    cx += bw + 8;
    return clicked;
  }

  // a wide key for a place to go to: its globe, its name, a line about it. True when it was clicked
  // shortened with two dots when there is no room for it
  std::string fit(std::string t, float w, float big = 1) const {
    if (textW(t.c_str(), big) <= w) return t;
    while (t.size() > 1 && textW((t + "..").c_str(), big) > w) t.pop_back();
    return t + "..";
  }

  bool placeKey(const char* name, const char* what, int globe, bool now) {
    const float x = (float)cx, y = (float)cy, w = (float)cw, h = 68;
    const bool here = over(x, y, w, h);
    const float g = keyFace(0x91a0u + globe, x, y, w, h, now, here, here && mDown, 11 + globe * 5);
    matter(x + 10, y + 4, 60, 60, Matter(GLOBE + globe), g, 1, -1, 3 * spring(0x91c0u + globe, here ? 1.f : 0.f, 260, 0.45f));
    text(x + 86, y + 12, name, now ? INK : WHITE, 1, 1.15f);
    text(x + 86, y + 38, fit(what, w - 100).c_str(), now ? INK : SOFT);
    if (now) text(x + w - textW("You are here") - 18, y + 14, "You are here", INK);
    cy += (int)h + 8;
    return here && mPressed;
  }

  // a key with a power's sign on the left
  bool powerKey(const char* s, int which, float x, float y, float w, float h, bool on) {
    const uintptr_t id = (uintptr_t)s ^ 0x5e1;
    const bool here = over(x, y, w, h);
    if (here && mPressed) active = id;
    const bool clicked = here && mReleased && active == id;
    const float g = keyFace(id, x, y, w, h, on, here, here && mDown && active == id, seedOf((uintptr_t)which * 977 + 5)), Y = y;
    const Col c = on ? INK : mix({ 0.86f, 0.89f, 0.85f }, WHITE, g);
    powerSign(which, x + 9, Y + (h - 24) / 2, on ? INK : mix(ACCENT, WHITE, 0.35f * g));
    text(x + 40, Y + (h - lineH + 3) / 2, s, c);
    return clicked;
  }

  void newline() {
    cx = cx0();
    cy += lineH + 19;
  }

  int cx0() const { return panelX + 10; }

  int panelX = 0;
  // room for the names beside sliders, and the height of a row. keyFor: what a slider belongs to when its number is a copy
  int labelW = 130, rowH = 28;
  const void* keyFor = nullptr;

  // the name of a row, bright under the mouse. where: to be answered with the height of the middle
  bool row(const char* name, float& middle) {
    const bool here = over(cx - 10.f, (float)cy, cw + 20.f, (float)rowH);
    const float g = rowH > 30 ? ease((uintptr_t)name ^ 0x3300, here) : 0;
    if (g > 0.01f) round(cx - 10.f, cy + 1.f, cw + 20.f, rowH - 2.f, RAISED, 0.34f * g);
    middle = cy + rowH * 0.5f;
    text((float)cx, middle - (lineH - 3) * 0.5f, name, here ? WHITE : rowH > 30 ? mix(SOFT, WHITE, 0.55f) : SOFT);
    return here;
  }

  bool sliderD(const char* name, double& v, double a, double b, const char* fmt = "%.2f", uintptr_t key = 0) {
    uintptr_t id = keyFor ? (uintptr_t)keyFor : key ? key : (uintptr_t)&v;
    const int lw = labelW, sw = std::max(24, cw - lw - 66), x = cx + lw;
    float m;
    row(name, m);
    const bool h = over(x - 8.f, (float)cy, sw + 16.f, (float)rowH);
    if (h && mPressed) active = id;
    bool changed = false;
    if (active == id && mDown) {
      double nv = a + (b - a) * std::clamp((mx - x) / (double)sw, 0.0, 1.0);
      if (nv != v) {
        v = nv;
        changed = true;
      }
    }
    const bool held = active == id && mDown;
    // under the finger the knob is where the mouse is; set from elsewhere (a level, a reset) it runs there
    const float to = std::clamp(float((v - a) / (b - a)), 0.f, 1.f), t = glide(id ^ 0x511d, to, held ? 4000.f : 300.f, 1), kx = x + sw * t,
                g = ease(id, h || active == id), out = spring(id ^ 0x6e0b, held ? 1.6f : h ? 1.f : 0.f);
    matter((float)x, m - 4, (float)sw, 8, GROOVE, 0.6f * g, 1, 3);
    if (sw * t > 1) matter((float)x, m - 4, std::max(8.f, sw * t), 8, BAR, 0.5f * g, 1, GOLD);
    matter(kx - 9, m - 9, 18, 18, BEAD, g, 1, 7, 1.6f * out);
    char buf[64];
    snprintf(buf, sizeof buf, fmt, v);
    text(float(cx + cw - textW(buf)), m - (lineH - 3) * 0.5f, buf, mix(WHITE, ACCENT, g));
    cy += rowH;
    return changed;
  }

  bool sliderF(const char* name, float& v, float a, float b, const char* fmt = "%.2f") {
    double d = v;
    bool c = sliderD(name, d, a, b, fmt, (uintptr_t)&v);
    v = (float)d;
    return c;
  }

  // a switch
  bool checkbox(const char* name, bool& v) {
    float m;
    const bool h = row(name, m), clicked = h && mPressed;
    if (clicked) v = !v;
    const uintptr_t id = (uintptr_t)name ^ 0x5a;
    const float x = float(cx + std::max(labelW, textW(name) + 10)), at = glide(id, v ? 1.f : 0.f, 520, 0.58f), g = std::clamp(at, 0.f, 1.f),
                here = spring(id ^ 0x77, h ? 1.f : 0.f);
    matter(x, m - 12, 46, 24, GROOVE, 0.6f * std::clamp(here, 0.f, 1.f), 1, 9);
    if (g > 0.01f) matter(x + 2, m - 10, 42, 20, SAND, 0, g, 9);
    matter(x + 3 + 22 * std::clamp(at, -0.05f, 1.05f), m - 9, 18, 18, BEAD, 0, 1, 2, 0.8f * here);
    text(x + 56, m - (lineH - 3) * 0.5f, v ? "On" : "Off", mix(SOFT, WHITE, g));
    cy += rowH;
    return clicked;
  }

  // the box of a row that holds a choice
  bool box(float x, float m, float w, bool lit) {
    const float h = std::min(32.f, rowH - 4.f);
    const bool here = over(x, m - h / 2, w, h);
    matter(x, m - h / 2, w, h, GROOVE, ease((uintptr_t)(m * 8) ^ 0xb0c5, here || lit), 1, 31);
    return here;
  }

  // cycles through options on click
  bool choice(const char* name, int& v, const std::vector<std::string>& opts) {
    float m;
    row(name, m);
    const float x = float(cx + labelW), bw = float(cw - labelW);
    const bool h = box(x, m, bw, false), left = h && mx <= x + bw / 2, right = h && !left;
    const float toLeft = spring((uintptr_t)name ^ 0x1ef7, left ? 1.f : 0.f), toRight = spring((uintptr_t)name ^ 0x219b, right ? 1.f : 0.f);
    sign(LEFT, x + 4 - 3 * toLeft, m - 12, mix(SOFT, ACCENT, std::clamp(toLeft, 0.f, 1.f)));
    sign(RIGHT, x + bw - 28 + 3 * toRight, m - 12, mix(SOFT, ACCENT, std::clamp(toRight, 0.f, 1.f)));
    const char* now = opts[std::clamp(v, 0, (int)opts.size() - 1)].c_str();
    text(x + (bw - textW(now)) / 2, m - (lineH - 3) * 0.5f, now, WHITE);
    bool ch = false;
    if (h && mPressed) {
      v = (v + (right ? 1 : (int)opts.size() - 1)) % (int)opts.size();
      ch = true;
    }
    cy += rowH;
    return ch;
  }

  // side by side in one trough; the one that was pressed, or -1
  int segments(const char* const* names, int n, int now) {
    const float w = float(cw) / n, h = lineH + 15.f, x = (float)cx, y = (float)cy;
    int go = -1;
    matter(x, y, (float)cw, h, GROOVE, 0, 1, 13);
    // the sand slides to the one that is chosen
    const float at = now >= 0 ? glide((uintptr_t)names ^ 0x5e65, x + w * now, 380) : -9 * w;
    if (now >= 0) matter(at + 3, y + 3, w - 6, h - 6, SAND, 0, 1, 17);
    for (int k = 0; k < n; k++) {
      const float X = x + w * k;
      const bool here = over(X, y, w, h);
      const float g = ease((uintptr_t)names[k] ^ 0x991, here), lit = std::clamp(1 - std::fabs(at - X) / w, 0.f, 1.f);
      if (k != now && g > 0.01f) round(X + 3, y + 3, w - 6, h - 6, RAISED, 0.5f * g);
      text(X + (w - textW(names[k])) / 2, y + (h - lineH + 3) / 2, names[k], mix(mix(SOFT, WHITE, 0.4f + 0.6f * g), INK, lit));
      if (here && mPressed) go = k;
    }
    cy += (int)h + 10;
    return go;
  }

  // a box that opens into a list under itself and pushes what follows down. True when one was picked
  bool dropdown(const char* name, int& v, const std::vector<std::string>& opts, bool& open) {
    float m;
    row(name, m);
    const float x = float(cx + labelW), w = float(cw - labelW), h = float(lineH + 10);
    const bool on = box(x, m, w, open), press = mPressed;
    bool picked = false;
    text(x + 12, m - (lineH - 3) * 0.5f, opts[std::clamp(v, 0, (int)opts.size() - 1)].c_str(), WHITE);
    sign(DOWN, x + w - 30, m - 12, ACCENT);
    if (on && press) open = !open;
    cy += rowH;
    if (!open || on && press) return false;
    matter(x, (float)cy, w, h * opts.size(), GROOVE, 0, 1, 40);
    for (int i = 0; i < (int)opts.size(); i++) {
      const bool here = over(x, (float)cy, w, h);
      if (here) round(x + 2, (float)cy, w - 4, h, RAISED);
      text(x + 12, cy + 6.f, opts[i].c_str(), i == v ? ACCENT : here ? WHITE : SOFT);
      if (here && press) {
        v = i;
        picked = true;
      }
      cy += (int)h;
    }
    if (press) open = false;
    cy += 6;
    return picked;
  }

private:
  struct Spring {
    float at = 0, v = 0;
    unsigned seen = 0;
  };

  // in small steps, so that it stays calm at any frame rate
  void pull(Spring& s, float where, float stiff, float damp) const {
    if (s.at == where && s.v == 0) return;
    const int n = std::max(1, (int)std::ceil(dt * 240));
    const float t = dt / n, c = 2 * damp * std::sqrt(stiff);
    for (int i = 0; i < n; i++) {
      s.v += (stiff * (where - s.at) - c * s.v) * t;
      s.at += s.v * t;
    }
    const float near_ = 0.0005f * std::max(1.f, std::fabs(where));
    if (std::fabs(where - s.at) < near_ && std::fabs(s.v) < 20 * near_) s.at = where, s.v = 0;
  }

  std::unordered_map<uintptr_t, Spring> warm;
  unsigned picture_ = 1;  // counts what was drawn, for enter()
  size_t pageFrom = 0;    // what stands on the page begins here in verts
  uintptr_t pageId = 0;
  float railX = 0, railY = 0, railTo = 0, railW = 0, railH = 0;  // the chosen entry of the rail, and where its sand is now
  unsigned railSeen = 0;
  bool railOn = false;
  float dt = 0;
  std::chrono::steady_clock::time_point before{};
};
