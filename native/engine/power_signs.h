// A sign for every power of the sandbox, in the order of POWER in game.h, drawn as lines on a field of 24 x 24. Included inside
// struct UI (ui.h). x0, y0: where on the sheet there is room, y1: where that room ends
void powerSigns(std::vector<uint8_t>& a, int x0, int y0, int y1) {
  using Line = std::array<float, 4>;
  std::vector<Line> l;
  int which = 0, x = x0, y = y0;
  const int n = dots(24);
  auto path = [&](std::initializer_list<float> p, bool closed = false) {
    const float* q = p.begin();
    const size_t m = p.size() / 2;
    for (size_t i = 0; i + 1 < m; i++) l.push_back({ q[2 * i], q[2 * i + 1], q[2 * i + 2], q[2 * i + 3] });
    if (closed) l.push_back({ q[2 * m - 2], q[2 * m - 1], q[0], q[1] });
  };
  // angles in turns, from the right on clockwise
  auto arc = [&](float X, float Y, float rx, float ry, float from = 0, float to = 1) {
    float ox = 0, oy = 0;
    for (int i = 0; i <= 18; i++) {
      const float w = 6.28318f * (from + (to - from) * i / 18), qx = X + rx * std::cos(w), qy = Y + ry * std::sin(w);
      if (i) l.push_back({ ox, oy, qx, qy });
      ox = qx, oy = qy;
    }
  };
  auto rays = [&](float X, float Y, float r0, float r1, int many, float from = 0) {
    for (int k = 0; k < many; k++) {
      const float w = 6.28318f * (from + float(k) / many);
      path({ X + r0 * std::cos(w), Y + r0 * std::sin(w), X + r1 * std::cos(w), Y + r1 * std::sin(w) });
    }
  };
  auto done = [&](float width = 1.7f) {
    if (x + n + 2 >= atlasW) x = x0, y += n + 2;
    if (which < 64 && y + n < y1 && y + n < atlasH) {
      for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
          const float u = (i + 0.5f) * 24 / n, v = (j + 0.5f) * 24 / n;
          float best = 99;
          for (const Line& s : l) {
            const float dx = s[2] - s[0], dy = s[3] - s[1],
                        t = std::clamp(((u - s[0]) * dx + (v - s[1]) * dy) / std::max(1e-6f, dx * dx + dy * dy), 0.f, 1.f);
            best = std::min(best, std::hypot(u - s[0] - dx * t, v - s[1] - dy * t));
          }
          a[size_t(y + j) * atlasW + x + i] = (uint8_t)(255 * std::clamp((width * 0.5f - best) * n / 24 + 0.5f, 0.f, 1.f));
        }
      power[which] = { x, y, n };
    } else if (which < 64) power[which] = { 0, 0, 0 };
    which++;
    x += n + 2;
    l.clear();
  };
  // can bomb
  arc(12, 6, 5, 2), arc(12, 19, 5, 2, 0, 0.5f), path({ 7, 6, 7, 19 }), path({ 17, 6, 17, 19 }), path({ 12, 6, 13, 2.5f, 16, 2 }), done();
  // crate bomb
  path({ 4, 7, 20, 7, 20, 20, 4, 20 }, true), path({ 4, 7, 20, 20 }), path({ 20, 7, 4, 20 }), path({ 12, 7, 12, 4, 15, 2.5f }), done();
  // cluster bomb
  arc(12, 12, 3.6f, 3.6f);
  for (int k = 0; k < 6; k++) arc(12 + 8.4f * std::cos(k * 1.0472f), 12 + 8.4f * std::sin(k * 1.0472f), 1.5f, 1.5f);
  done(1.6f);
  // implosion: arrows inwards
  arc(12, 12, 1.4f, 1.4f);
  path({ 3, 3, 8.6f, 8.6f, 8.6f, 4.8f }), path({ 8.6f, 8.6f, 4.8f, 8.6f }), path({ 21, 3, 15.4f, 8.6f, 15.4f, 4.8f }), path({ 15.4f, 8.6f, 19.2f, 8.6f });
  path({ 3, 21, 8.6f, 15.4f, 8.6f, 19.2f }), path({ 8.6f, 15.4f, 4.8f, 15.4f }), path({ 21, 21, 15.4f, 15.4f, 15.4f, 19.2f }), path({ 15.4f, 15.4f, 19.2f, 15.4f });
  done(1.6f);
  // nuke: the mushroom
  arc(12, 8, 8, 5, 0.5f, 1), arc(6.5f, 8.4f, 2.6f, 2.4f, 0.1f, 0.55f), arc(17.5f, 8.4f, 2.6f, 2.4f, -0.05f, 0.4f), path({ 8, 10.6f, 16, 10.6f });
  path({ 10, 10.6f, 10, 17, 7, 21 }), path({ 14, 10.6f, 14, 17, 17, 21 }), path({ 4, 21, 20, 21 }), done();
  // depth charge
  path({ 2, 6, 5, 4, 8, 6, 11, 4, 14, 6, 17, 4, 20, 6, 22, 5 }), path({ 8, 11, 16, 11, 16, 20, 8, 20 }, true), path({ 8, 14, 16, 14 }), path({ 8, 17, 16, 17 }), done();
  // air strike
  path({ 2, 7, 9, 5, 12, 2, 13.5f, 2.5f, 12, 6, 19, 5, 21, 3, 22, 4, 21, 7.5f, 12, 9 }, true);
  for (int k = 0; k < 3; k++) path({ 6.f + 5 * k, 13.f + k, 6.f + 5 * k, 17.f + k });
  path({ 3, 21.5f, 21, 21.5f }), done(1.5f);
  // meteor
  arc(8, 16, 4.6f, 4.6f), path({ 8.5f, 8.5f, 15, 2 }), path({ 13, 11, 21, 3 }), path({ 15.5f, 15.5f, 22, 9 }), done();
  // meteor shower
  arc(5, 11, 2, 2), arc(12, 17, 2.4f, 2.4f), arc(18.5f, 19.5f, 1.8f, 1.8f), path({ 7, 9, 13, 3 }), path({ 14.4f, 14.6f, 21, 8 }), path({ 20, 17.6f, 22.5f, 15 }), done(1.6f);
  // lightning
  path({ 5, 7.5f, 19, 7.5f }), arc(8, 6, 3.4f, 3, 0.4f, 0.95f), arc(14.5f, 5.4f, 4, 3.4f, 0.52f, 1.08f), path({ 13, 9, 9, 15, 13, 15, 10, 22 }), done();
  // orbital beam
  path({ 8, 2, 16, 2, 14, 5, 10, 5 }, true), path({ 11, 6, 11, 19 }), path({ 13, 6, 13, 19 }), arc(12, 19.5f, 7, 2.4f), done(1.5f);
  // laser eyes
  arc(6, 9, 3.6f, 3), arc(15, 9, 3.6f, 3), path({ 6, 9, 10, 21 }), path({ 15, 9, 19, 21 }), done(1.8f);
  // chisel
  path({ 14, 3, 20, 9, 12, 14, 9, 11 }, true), path({ 9, 11, 4, 19, 12, 14 }), path({ 3, 21, 8, 21 }), done();
  // axe
  path({ 6, 21, 15, 5 }), path({ 12.4f, 4, 17, 6.6f, 19, 13, 21.6f, 7, 18.6f, 3, 13.5f, 2 }, true), done(1.9f);
  // hammer
  path({ 5, 21, 13.4f, 10.4f }), path({ 8.6f, 6.6f, 12.4f, 3, 20.6f, 9.6f, 17, 13.6f }, true), done(1.9f);
  // rock cannon
  path({ 4, 13, 15, 6, 18, 10.5f, 7, 18 }, true), arc(7, 18.5f, 3, 3), arc(20.6f, 5, 1.6f, 1.6f), done();
  // grow ray, shrink ray
  path({ 9, 15, 15, 15, 15, 9, 9, 9 }, true), path({ 3, 9, 3, 3, 9, 3 }), path({ 21, 15, 21, 21, 15, 21 }), path({ 3, 3, 7, 7 }), path({ 21, 21, 17, 17 }), done();
  path({ 3, 3, 21, 3, 21, 21, 3, 21 }, true), path({ 6, 6, 10.5f, 10.5f, 10.5f, 7 }), path({ 10.5f, 10.5f, 7, 10.5f }), path({ 18, 18, 13.5f, 13.5f, 13.5f, 17 }), path({ 13.5f, 13.5f, 17, 13.5f }), done(1.6f);
  // tractor beam
  path({ 9, 3, 3, 21 }), path({ 15, 3, 21, 21 }), path({ 8, 3, 16, 3 }), path({ 9, 13, 15, 13, 15, 18, 9, 18 }, true), path({ 12, 10.5f, 12, 6, 10, 8 }), path({ 12, 6, 14, 8 }), done(1.6f);
  // force push
  path({ 3, 8, 3, 16 }), arc(4, 12, 5, 7, -0.17f, 0.17f), arc(5, 12, 9, 10, -0.16f, 0.16f), path({ 17, 12, 22, 12, 19.6f, 9.6f }), path({ 22, 12, 19.6f, 14.4f }), done();
  // black hole
  arc(12, 12, 4, 4), arc(12, 12, 10, 3.2f, -0.12f, 0.62f), arc(12, 12, 6.6f, 6.6f, 0.53f, 0.97f), done(1.8f);
  // tornado
  arc(12, 4.5f, 8.5f, 2.2f), arc(12.6f, 9.5f, 6, 1.8f, -0.05f, 0.55f), arc(11.4f, 13.6f, 4.2f, 1.5f, -0.05f, 0.55f), arc(12.4f, 17.2f, 2.6f, 1.2f, -0.05f, 0.55f), path({ 12, 19.6f, 11, 22 }), done(1.6f);
  // zero gravity
  arc(12, 12, 9.4f, 9.4f), path({ 9.5f, 9.5f, 14.5f, 8, 16, 13, 11, 14.5f }, true), arc(7.4f, 15.6f, 1, 1), done(1.6f);
  // flip gravity
  path({ 7, 20, 7, 5, 3.6f, 8.6f }), path({ 7, 5, 10.4f, 8.6f }), path({ 14, 3, 21, 3 }), path({ 14, 6, 21, 6, 21, 12, 14, 12 }, true), done();
  // shield dome
  arc(12, 18, 9.4f, 13, 0.5f, 1), path({ 2, 18, 22, 18 }), arc(12, 18, 4.4f, 13, 0.5f, 1), path({ 4.6f, 11, 19.4f, 11 }), done(1.5f);
  // earthquake
  path({ 2, 12, 6, 12, 8, 6, 11, 19, 14, 4, 16.5f, 15, 18, 12, 22, 12 }), done(1.8f);
  // raise hill
  path({ 2, 20, 8, 12, 12, 9.6f, 16, 12, 22, 20 }, true), path({ 12, 7, 12, 1.8f, 9.6f, 4.2f }), path({ 12, 1.8f, 14.4f, 4.2f }), done();
  // sinkhole
  path({ 2, 8, 7, 8 }), path({ 17, 8, 22, 8 }), arc(12, 8, 5, 2), path({ 7, 8, 9, 20, 15, 20, 17, 8 }), path({ 12, 11, 12, 17, 10, 15 }), path({ 12, 17, 14, 15 }), done(1.6f);
  // volcano
  path({ 2, 21, 9, 10, 15, 10, 22, 21 }, true), path({ 12, 8, 12, 2 }), path({ 9.4f, 7.6f, 6.6f, 3.6f }), path({ 14.6f, 7.6f, 17.4f, 3.6f }), path({ 10.6f, 10, 11.4f, 14, 10, 17 }), done();
  // geyser
  path({ 11, 21, 11, 8 }), path({ 13, 21, 13, 8 }), arc(7.6f, 8, 3.4f, 5, 0.5f, 1), arc(16.4f, 8, 3.4f, 5, 0.5f, 1), path({ 4, 21, 20, 21 }), path({ 4.2f, 10.6f, 4.2f, 13 }), path({ 19.8f, 10.6f, 19.8f, 13 }), done(1.6f);
  // flood
  path({ 5, 11, 12, 4, 19, 11 }), path({ 7, 9.4f, 7, 14 }), path({ 17, 9.4f, 17, 14 });
  for (int k = 0; k < 2; k++) path({ 2, 17.f + 4 * k, 5, 15.f + 4 * k, 8.4f, 17.f + 4 * k, 12, 15.f + 4 * k, 15.6f, 17.f + 4 * k, 19, 15.f + 4 * k, 22, 17.f + 4 * k });
  done(1.6f);
  // drain
  path({ 3, 5, 6, 3.4f, 9, 5, 12, 3.4f, 15, 5, 18, 3.4f, 21, 5 }), path({ 4, 9, 20, 9, 14, 15, 14, 20, 10, 20, 10, 15 }, true), done(1.7f);
  // whirlpool
  arc(12, 12, 10, 6, 0, 0.75f), arc(12, 12, 7, 4, 0.75f, 1.5f), arc(12, 12, 4, 2.2f, 0.5f, 1.25f), path({ 12, 6, 13, 8 }), done(1.8f);
  // part the sea
  arc(3, 9, 5, 5, -0.25f, 0.12f), arc(21, 9, 5, 5, 0.38f, 0.75f), path({ 7, 12, 9, 21 }), path({ 17, 12, 15, 21 }), path({ 2, 21, 9, 21 }), path({ 15, 21, 22, 21 }), path({ 12, 14, 12, 16 }), path({ 12, 19, 12, 21 }), done(1.7f);
  // giant wave
  path({ 2, 20, 22, 20 }), arc(12.6f, 13, 9.4f, 9.6f, 0.36f, 0.92f), arc(16.4f, 9.4f, 4.6f, 4.4f, 0.0f, 0.55f), done(1.8f);
  // super jump, rocket jump
  arc(14, 4, 2, 2), path({ 13, 8, 11, 13, 15, 15, 13, 19 }), path({ 8, 9, 13, 8, 17, 11 }), path({ 11, 13, 7, 16 }), path({ 5, 21.5f, 17, 21.5f }), done(1.8f);
  path({ 12, 2, 15.6f, 7, 15.6f, 14, 8.4f, 14, 8.4f, 7 }, true), path({ 8.4f, 10, 5, 14.6f, 8.4f, 14 }), path({ 15.6f, 10, 19, 14.6f, 15.6f, 14 }), path({ 10, 16.6f, 12, 22, 14, 16.6f }), done();
  // freeze time
  rays(12, 12, 0, 10, 6, 0.25f);
  for (int k = 0; k < 6; k++) {
    const float w = 6.28318f * (0.25f + k / 6.f), X = 12 + 6.6f * std::cos(w), Y = 12 + 6.6f * std::sin(w);
    for (float s : { -0.7f, 0.7f }) path({ X, Y, X + 3 * std::cos(w + s), Y + 3 * std::sin(w + s) });
  }
  done(1.5f);
  // slow motion
  path({ 6, 3, 18, 3 }), path({ 6, 21, 18, 21 }), path({ 7.4f, 3, 7.4f, 7, 12, 12, 7.4f, 17, 7.4f, 21 }), path({ 16.6f, 3, 16.6f, 7, 12, 12, 16.6f, 17, 16.6f, 21 }), path({ 10, 18.6f, 14, 18.6f }), done();
  // blow up, put it back
  arc(10, 13, 6, 6, 0.02f, 0.72f), path({ 11, 7, 12.6f, 11, 10, 13, 15.8f, 13.6f }), path({ 15, 3, 18.6f, 4, 17.4f, 7.6f, 14.4f, 6.4f }, true), arc(20.4f, 11.4f, 1.2f, 1.2f), done();
  arc(12, 12, 4, 4), arc(12, 12, 9.2f, 9.2f, -0.12f, 0.68f), path({ 7.8f, 7, 7.6f, 3, 3.4f, 5 }), done();
  // campfire
  path({ 4, 18, 20, 22 }), path({ 20, 18, 4, 22 }), path({ 12, 2, 16.6f, 8.6f, 15.4f, 14.6f, 12, 16.4f, 8.6f, 14.6f, 7.4f, 10, 10, 11, 12, 2 }), done();
  // planck dive: boxes within boxes
  path({ 2, 2, 22, 2, 22, 22, 2, 22 }, true), path({ 7, 7, 17, 7, 17, 17, 7, 17 }, true), path({ 10.6f, 10.6f, 13.4f, 10.6f, 13.4f, 13.4f, 10.6f, 13.4f }, true);
  path({ 2, 2, 7, 7 }), path({ 22, 2, 17, 7 }), path({ 2, 22, 7, 17 }), path({ 22, 22, 17, 17 }), done(1.4f);
}
