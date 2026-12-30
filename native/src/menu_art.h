// Procedural menu materials: planks, bark twigs, cord lashings, riveted scrap, stitched canvas and a star chart.
// All drawn with UI quads, since the start menu runs on OpenGL before the Vulkan world exists. Included by start_menu.h.
#pragma once

namespace MenuArt {

using C = UI::Col;

// The materials of the crafting board (shaders/board.comp), baked into pictures by `--beach-shot terrain survival menubake`
// and embedded beside the other menu pictures: the start menu draws with OpenGL, before the Vulkan world exists, so it cannot
// run that shader itself. Picture 4 is the board, 5 the stitched canvas, 6 the metal of the scrap.
static constexpr int BOARD_TEX = 4, CANVAS_TEX = 5, METAL_TEX = 6;
static constexpr float BOARD_UNITS = 580, CANVAS_UNITS = 396, METAL_UNITS_W = 512, METAL_UNITS_H = 256;

// a picture cut into nine and stretched: its corners stay `b` units across, the edges and middle stretch
inline void nine(UI& ui, int k, float x, float y, float w, float h, float b, float units, float a = 1) {
  const float u = b / units, xs[4] = { x, x + b, x + w - b, x + w }, us[4] = { 0, u, 1 - u, 1 };
  for (int j = 0; j < 3; j++) {
    const float ys[4] = { y, y + b, y + h - b, y + h };
    for (int i = 0; i < 3; i++)
      if (xs[i + 1] > xs[i] && ys[j + 1] > ys[j])
        ui.picture(xs[i], ys[j], xs[i + 1] - xs[i], ys[j + 1] - ys[j], k, us[i], us[j], us[i + 1], us[j + 1], a);
  }
}

// a material at its own scale: the part of the picture that fits, or all of it when the face is larger
inline void face(UI& ui, int k, float x, float y, float w, float h, float unitsW, float unitsH, float a = 1) {
  const float u = std::min(1.f, w / unitsW), v = std::min(1.f, h / unitsH);
  ui.picture(x, y, w, h, k, (1 - u) * 0.5f, (1 - v) * 0.5f, (1 + u) * 0.5f, (1 + v) * 0.5f, a);
}
static constexpr C WOOD{ 0.175f, 0.115f, 0.072f }, GRAIN{ 0.245f, 0.165f, 0.102f }, WOOD_LIGHT{ 0.315f, 0.220f, 0.138f },
    DARK{ 0.055f, 0.035f, 0.022f }, TWIG{ 0.300f, 0.205f, 0.125f }, TWIG_LIGHT{ 0.435f, 0.315f, 0.195f },
    CORD{ 0.680f, 0.545f, 0.355f }, CANVAS{ 0.690f, 0.610f, 0.470f }, CANVAS_STAIN{ 0.590f, 0.510f, 0.375f },
    STITCH{ 0.410f, 0.300f, 0.180f }, SCRAP{ 0.215f, 0.230f, 0.220f }, SCRAP_LIGHT{ 0.320f, 0.335f, 0.320f },
    RUST{ 0.420f, 0.205f, 0.105f }, RIVET{ 0.520f, 0.490f, 0.440f }, INK{ 0.095f, 0.062f, 0.032f },
    PALE{ 0.950f, 0.920f, 0.860f }, SAND{ 0.965f, 0.780f, 0.430f }, PALE_DIM{ 0.560f, 0.480f, 0.390f }, GOOD{ 0.360f, 0.700f, 0.310f },
    SPACE{ 0.018f, 0.035f, 0.052f }, STEEL{ 0.055f, 0.105f, 0.135f }, STEEL_LIGHT{ 0.105f, 0.180f, 0.215f },
    CYAN{ 0.360f, 0.820f, 0.860f }, AMBER{ 0.980f, 0.720f, 0.360f };

inline float rnd(float a, float b) {
  const float v = std::sin(a * 12.9898f + b * 78.233f) * 43758.5453f;
  return v - std::floor(v);
}

inline void nail(UI& ui, float x, float y, float r) {
  ui.rect(x - r, y - r, 2 * r, 2 * r, DARK, 0.85f);
  ui.rect(x - r * 0.65f, y - r * 0.65f, 1.3f * r, 1.3f * r, RIVET);
  ui.rect(x - r * 0.3f, y - r * 0.65f, 0.6f * r, 0.5f * r, PALE, 0.45f);
}

// a weathered plank, grain along its long side
inline void plank(UI& ui, float x, float y, float w, float h, float seed) {
  ui.rect(x, y, w, h, DARK);
  ui.rect(x + 1, y + 1, w - 2, h - 2, WOOD);
  const bool alongX = w >= h;
  const float len = alongX ? w : h, wide = alongX ? h : w;
  for (int i = 0; i < 5; i++) {
    const float t = (i + 0.5f + 0.3f * (rnd(seed, i) - 0.5f)) / 5.f * wide;
    const float a = 0.20f + 0.45f * rnd(seed + 3, i);
    if (alongX) ui.rect(x + 2, y + t, w - 4, std::max(1.f, 0.025f * wide), i & 1 ? GRAIN : DARK, a);
    else ui.rect(x + t, y + 2, std::max(1.f, 0.025f * wide), h - 4, i & 1 ? GRAIN : DARK, a);
  }
  const float kx = x + w * (0.2f + 0.6f * rnd(seed, 9)), ky = y + wide * (0.25f + 0.5f * rnd(seed, 10));
  ui.rect(kx - 5, ky - 2, 10, 4, DARK, 0.45f);
  ui.rect(kx - 2, ky - 1, 4, 2, DARK, 0.7f);
  if (rnd(seed, 11) > 0.45f) {
    const float n = std::min(w, h) * 0.09f;
    nail(ui, x + n, y + n, 2.2f);
    nail(ui, x + w - n, y + h - n, 2.2f);
  }
}

// a bark twig from (x0,y0) to (x1,y1), with nodes and a highlight along one side
inline void twig(UI& ui, float x0, float y0, float x1, float y1, float r, float seed) {
  const float dx = x1 - x0, dy = y1 - y0, len = std::hypot(dx, dy);
  const int n = std::max(2, int(len / std::max(3.f, 1.4f * r)));
  for (int i = 0; i < n; i++) {
    const float f = (i + 0.5f) / n, f2 = (i + 1.f) / n;
    const float wob = (rnd(seed, i) - 0.5f) * r * 0.7f;
    const float ax = x0 + dx * f, ay = y0 + dy * f + wob, bx = x0 + dx * f2, by = y0 + dy * f2 + wob;
    const float thick = r * (0.85f + 0.30f * rnd(seed + 7, i)), step = std::max(1.f, thick * 0.9f);
    for (float t = 0; t < 1.f; t += step / std::max(1.f, std::hypot(bx - ax, by - ay)))
      ui.rect(ax + (bx - ax) * t - thick, ay + (by - ay) * t - thick, 2 * thick, 2 * thick, DARK, 0.65f);
    ui.rect(std::min(ax, bx) - thick * 0.7f, std::min(ay, by) - thick * 0.7f,
            std::fabs(bx - ax) + 1.4f * thick, std::fabs(by - ay) + 1.4f * thick, TWIG);
    ui.rect(ax - thick * 0.4f, ay - thick * 0.7f, std::fabs(bx - ax) + 0.8f * thick, std::max(1.f, thick * 0.45f), TWIG_LIGHT, 0.7f);
    if (i && i % 7 == 0) ui.rect(ax - thick, ay - thick * 1.1f, 2 * thick, thick * 0.5f, DARK, 0.5f);
  }
}

// cord wrapped round a joint
inline void lash(UI& ui, float x, float y, float r) {
  for (int i = -1; i <= 1; i++) {
    const float o = i * r * 0.55f;
    ui.rect(x - r + o, y - r * 1.2f, r * 0.55f, r * 2.4f, DARK, 0.7f);
    ui.rect(x - r + o + 1, y - r * 1.1f, r * 0.40f, r * 2.2f, CORD);
    ui.rect(x - r + o + 1, y - r * 1.1f, r * 0.40f, r * 0.45f, PALE, 0.35f);
  }
}

// a riveted scrap of sheet iron, rust creeping from its edges
inline void scrap(UI& ui, float x, float y, float w, float h, float seed) {
  ui.rect(x, y, w, h, DARK, 0.85f);
  if (ui.backTex[METAL_TEX]) {
    face(ui, METAL_TEX, x + 1, y + 1, w - 2, h - 2, METAL_UNITS_W, METAL_UNITS_H);
    ui.rect(x + 1, y + 1, w - 2, 1, SCRAP_LIGHT, 0.55f);
    const float m = std::min(12.f, std::min(w, h) * 0.22f);
    nail(ui, x + m, y + m, 2.2f);
    nail(ui, x + w - m, y + m, 2.2f);
    nail(ui, x + m, y + h - m, 2.2f);
    nail(ui, x + w - m, y + h - m, 2.2f);
    return;
  }
  ui.rect(x + 1, y + 1, w - 2, h - 2, SCRAP);
  for (int i = 0; i < 7; i++) {
    const float rx = x + rnd(seed, i * 2) * w, ry = y + rnd(seed, i * 2 + 1) * h;
    const float rw = 4 + 14 * rnd(seed + 2, i), rh = 3 + 10 * rnd(seed + 5, i);
    ui.rect(std::max(x + 1, rx), std::max(y + 1, ry), std::min(rw, x + w - 1 - rx), std::min(rh, y + h - 1 - ry),
            i & 1 ? RUST : SCRAP_LIGHT, 0.16f + 0.28f * rnd(seed + 9, i));
  }
  ui.rect(x + 1, y + 1, w - 2, 1, SCRAP_LIGHT, 0.55f);
  const float m = std::min(12.f, std::min(w, h) * 0.22f);
  nail(ui, x + m, y + m, 2.2f);
  nail(ui, x + w - m, y + m, 2.2f);
  nail(ui, x + m, y + h - m, 2.2f);
  nail(ui, x + w - m, y + h - m, 2.2f);
}

// stitched canvas, with a hem and faint stains
inline void canvas(UI& ui, float x, float y, float w, float h, float seed) {
  if (ui.backTex[CANVAS_TEX]) {
    if (w >= 30 && h >= 30) nine(ui, CANVAS_TEX, x - 6, y - 6, w + 12, h + 12, 16, CANVAS_UNITS);
    else face(ui, CANVAS_TEX, x, y, w, h, CANVAS_UNITS, CANVAS_UNITS);
    return;
  }
  ui.rect(x, y, w, h, DARK, 0.8f);
  ui.rect(x + 2, y + 2, w - 4, h - 4, CANVAS);
  for (int i = 0; i < 5; i++)
    ui.rect(x + 6 + rnd(seed, i * 3) * (w - 30), y + 6 + rnd(seed, i * 3 + 1) * (h - 26),
            14 + 26 * rnd(seed + 4, i), 8 + 20 * rnd(seed + 8, i), CANVAS_STAIN, 0.22f);
  const float stitch = 11;
  for (float u = x + 8; u < x + w - 12; u += stitch) {
    ui.rect(u, y + 5, 4, 1.5f, STITCH, 0.8f);
    ui.rect(u, y + h - 7, 4, 1.5f, STITCH, 0.8f);
  }
  for (float v = y + 8; v < y + h - 12; v += stitch) {
    ui.rect(x + 5, v, 1.5f, 4, STITCH, 0.8f);
    ui.rect(x + w - 7, v, 1.5f, 4, STITCH, 0.8f);
  }
}

// weathered plank board framed with lashed sticks and scrap corners
inline void board(UI& ui, float x, float y, float w, float h, float seed) {
  if (ui.backTex[BOARD_TEX]) {
    // the board as the crafting screen makes it: its own shadow, twigs and lashings are in the picture
    if (w >= 70 && h >= 70) nine(ui, BOARD_TEX, x - 34, y - 34, w + 68, h + 68, 64, BOARD_UNITS);
    else face(ui, BOARD_TEX, x, y, w, h, BOARD_UNITS, BOARD_UNITS);
    return;
  }
  ui.rect(x - 6, y - 6, w + 12, h + 12, DARK, 0.55f);
  const int rows = std::max(3, int(h / 62));
  const float ph = h / rows;
  for (int i = 0; i < rows; i++) plank(ui, x, y + i * ph, w, ph, seed + i * 7);
  twig(ui, x - 3, y - 3, x + w + 3, y - 3, 5, seed + 1);
  twig(ui, x - 3, y + h + 3, x + w + 3, y + h + 3, 5, seed + 2);
  twig(ui, x - 3, y - 3, x - 3, y + h + 3, 5, seed + 3);
  twig(ui, x + w + 3, y - 3, x + w + 3, y + h + 3, 5, seed + 4);
  lash(ui, x - 3, y - 3, 7);
  lash(ui, x + w + 3, y - 3, 7);
  lash(ui, x - 3, y + h + 3, 7);
  lash(ui, x + w + 3, y + h + 3, 7);
  lash(ui, x + w * 0.36f, y - 3, 6);
  lash(ui, x + w * 0.70f, y + h + 3, 6);
}

// the Survival card: lashed twigs over planks, a stitched canvas label, and rusty scrap corners
inline void survivalCard(UI& ui, float x, float y, float w, float h, float seed, float g) {
  ui.rect(x - 4, y - 4, w + 8, h + 8, DARK, 0.45f + 0.25f * g);
  if (ui.backTex[BOARD_TEX]) face(ui, BOARD_TEX, x, y, w, h, BOARD_UNITS, BOARD_UNITS);
  else {
    const int rows = 4;
    for (int i = 0; i < rows; i++) plank(ui, x, y + i * h / rows, w, h / rows, seed + i * 11);
  }
  // a scrap patch in one corner and a canvas strip for the words
  scrap(ui, x + w - 72, y + 10, 58, 42, seed + 31);
  scrap(ui, x + 12, y + h - 46, 42, 34, seed + 37);
  canvas(ui, x + 10, y + h - 78, w - 20, 68, seed + 41);
  // crossed twigs framing the picture, tied at every corner and in the middle
  twig(ui, x + 3, y + 3, x + w - 3, y + 3, 5.5f, seed + 1);
  twig(ui, x + 3, y + h - 3, x + w - 3, y + h - 3, 5.5f, seed + 2);
  twig(ui, x + 3, y + 3, x + 3, y + h - 3, 5.5f, seed + 3);
  twig(ui, x + w - 3, y + 3, x + w - 3, y + h - 3, 5.5f, seed + 4);
  twig(ui, x + 3, y + h * 0.58f, x + w - 3, y + h * 0.58f, 3.5f, seed + 5);
  lash(ui, x + 3, y + 3, 8);
  lash(ui, x + w - 3, y + 3, 8);
  lash(ui, x + 3, y + h - 3, 8);
  lash(ui, x + w - 3, y + h - 3, 8);
  if (g > 0.1f) ui.edge(x + 2, y + 2, w - 4, h - 4, SAND, 0.45f + 0.5f * g, UI::LARGE);
}

// the Sandbox card: brushed steel over a dark star chart, in contrast to the Survival ledger
inline void sandboxCard(UI& ui, float x, float y, float w, float h, float seed, float g) {
  ui.rect(x - 4, y - 4, w + 8, h + 8, DARK, 0.5f);
  ui.rect(x, y, w, h, SPACE);
  for (int i = 0; i < 42; i++) {
    const float sx = x + 8 + rnd(seed, i * 2) * (w - 16), sy = y + 8 + rnd(seed, i * 2 + 1) * (h - 76);
    const float r = rnd(seed + 7, i) > 0.85f ? 1.8f : 1.f;
    ui.rect(sx, sy, r, r, PALE, 0.35f + 0.55f * rnd(seed + 3, i));
  }
  // an orbital ring over a curve of planet
  const float cx = x + w * 0.68f, cy = y + h * 0.42f, R = std::min(w * 0.28f, h * 0.30f);
  for (int k = 0; k < 48; k++) {
    const float a = k * 6.2831853f / 48, rr = R * (0.98f + 0.04f * rnd(seed, k));
    ui.rect(cx + std::cos(a) * rr, cy + std::sin(a) * rr * 0.62f, 2, 2, CYAN, 0.6f);
  }
  ui.round(cx - R * 0.52f, cy - R * 0.52f, R * 1.04f, R * 1.04f, STEEL_LIGHT, 0.9f);
  ui.round(cx - R * 0.30f, cy - R * 0.44f, R * 0.72f, R * 0.72f, CYAN, 0.22f);
  ui.rect(x, y + h - 74, w, 74, STEEL, 0.95f);
  ui.rect(x, y + h - 75, w, 1.5f, CYAN, 0.65f);
  ui.rect(x + 1, y + 1, w - 2, 2, STEEL_LIGHT, 0.8f);
  nail(ui, x + 9, y + 9, 2);
  nail(ui, x + w - 9, y + 9, 2);
  if (g > 0.1f) ui.edge(x + 2, y + 2, w - 4, h - 4, CYAN, 0.35f + 0.55f * g, UI::LARGE);
}

// deterministic stars, range rings and a horizon line for the Sandbox mode screen
inline void starChart(UI& ui, float x, float y, float w, float h, float seed) {
  ui.rect(x, y, w, h, SPACE);
  for (int i = 0; i < 110; i++) {
    const float sx = x + rnd(seed, i * 3) * w, sy = y + rnd(seed, i * 3 + 1) * h;
    const float a = 0.25f + 0.65f * rnd(seed + 5, i), r = rnd(seed + 9, i) > 0.90f ? 2.f : 1.f;
    ui.rect(sx, sy, r, r, i % 7 == 0 ? AMBER : PALE, a);
  }
  const float cx = x + w * 0.5f, cy = y + h * 0.62f, R = std::min(w * 0.42f, h * 0.46f);
  for (int ring = 1; ring <= 3; ring++) {
    const float rr = R * ring / 3.f, n = float(ring) * 36;
    for (int k = 0; k < n; k++) {
      const float a = k * 6.2831853f / n;
      ui.rect(cx + std::cos(a) * rr, cy + std::sin(a) * rr * 0.42f, 1.5f, 1.5f, CYAN, 0.24f);
    }
  }
  ui.rect(x + w * 0.5f, y, 1, h, CYAN, 0.12f);
  ui.rect(x, cy, w, 1, CYAN, 0.12f);
  // horizon arc and soft light along the curve
  for (int k = 0; k < 48; k++) {
    const float a = 3.14159265f * k / 47.f, hx = cx - std::cos(a) * R * 1.15f, hy = cy - std::sin(a) * R * 0.46f;
    ui.rect(hx, hy, 2, 2, CYAN, 0.18f + 0.35f * std::sin(a));
  }
  // a planet on the chart, lit from the left
  ui.round(cx - R * 0.30f, cy - R * 0.30f, R * 0.60f, R * 0.60f, STEEL_LIGHT, 0.95f, UI::LARGE);
  ui.round(cx - R * 0.24f, cy - R * 0.26f, R * 0.34f, R * 0.48f, CYAN, 0.28f, UI::LARGE);
  for (int k = 0; k < 12; k++) {
    const float a = k * 6.2831853f / 12;
    ui.rect(cx + std::cos(a) * R * 0.85f, cy + std::sin(a) * R * 0.36f, 3, 3, AMBER, 0.75f);
  }
  // two orbital tracks with a satellite on the outer one
  const float sweep = rnd(seed, 71) * 6.2831853f;
  ui.rect(cx + std::cos(sweep) * R * 1.05f - 2, cy + std::sin(sweep) * R * 0.45f - 2, 5, 5, PALE, 0.95f);
}

// A graduated bar for a world number: fraction 0..1 of the dial, with tick marks and a bright marker.
inline void orbitalGauge(UI& ui, float x, float y, float w, float h, float fraction, const char* label, const char* value) {
  fraction = std::clamp(fraction, 0.f, 1.f);
  ui.rect(x, y, w, h, STEEL, 0.92f);
  ui.edge(x, y, w, h, CYAN, 0.35f);
  ui.text(x + 12, y + 8, label, PALE, 1, 1.0f);
  const float tw = ui.textW(value ? value : "");
  ui.text(x + w - tw - 12, y + 8, value ? value : "", AMBER, 1, 1.0f);
  const float by = y + h - 18, bw = w - 24;
  ui.rect(x + 12, by, bw, 3, STEEL_LIGHT, 0.8f);
  for (int k = 0; k <= 10; k++)
    ui.rect(x + 12 + bw * k / 10.f, by + 4, 1, k % 5 == 0 ? 7 : 4, CYAN, 0.45f);
  ui.rect(x + 12 + bw * fraction - 2, by - 4, 4, 11, AMBER, 0.95f);
}

}  // namespace MenuArt
