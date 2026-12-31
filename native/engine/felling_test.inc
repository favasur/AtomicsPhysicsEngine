// --beach-shot terrain felling [oak fir birch giant redwood willow]: trees that are no palms are chopped with the axe, fall as fast as a pole
// of their length does, lie on the ground and are cut into logs. Writes docs\\fell_*.png. Included by app.cpp.
std::string testFelling(void (*pump)()) {
  using S = Settings;
  using planet::D3;
  std::string log;
  char b[400];
  Game& G = *game;
  G.hint = -1;
  const Settings keep = set_;
  set_.file.clear();
  set_.preset(3);
  set_.v[S::WEATHER] = 1;
  G.give();
  const wchar_t* line = wcsstr(platform::commandLineC(), L" terrain felling") + 16;
  auto want = [&](const wchar_t* n) { return wcsstr(line, n) != nullptr; };
  auto run = [&](int n) {
    for (int i = 0; i < n; i++) {
      pump();
      G.control(1 / 60.f);
      G.frame(1 / 60.0);
    }
  };
  auto note = [&](auto... a) {
    snprintf(b, sizeof b, a...);
    log += b;
    // as it goes, so that a run that stops half way still tells where
    if (FILE* f = platform::fopen((docs + L"\\felling_live.txt"), "a")) {
      fputs(b, f);
      fclose(f);
    }
  };
  auto say = [&](const char* what, bool good) { note("%-60s %s\n", what, good ? "ok" : "FAILED"); };
  auto pic = [&](const std::wstring& n) {
    G.shot = docs + L"\\fell_" + n + L".png";
    run(1);
  };
  auto speed = [&](const char* n) {
    vkDeviceWaitIdle(ctx.dev);
    const auto t0 = std::chrono::steady_clock::now();
    run(60);
    vkDeviceWaitIdle(ctx.dev);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 60;
    note("  %-28s %5.1f ms a frame, %.0f fps | gpu before %.1f steps %.1f after %.1f draw %.1f picture %.1f\n", n, ms, 1000 / ms,
         ctx.ms[0], ctx.ms[1], ctx.ms[2], ctx.ms[3], ctx.ms[4]);
  };
  auto up = [&](double metres, float tilt, float turn) {
    G.fly = true;
    G.eye.y = float(std::max(planet::height(G.under()), 0.0) + metres - G.W.datum);
    G.vel = {};
    G.pitch = tilt;
    G.yaw += turn;
    run(12);
  };
  using planet::D3;
  struct One {
    const wchar_t* name;
    const char* say;
    int kind, breed;
    float size;
  };
  static constexpr One ALL[] = { { L"oak", "oak", 28, 0, 1.1f },     { L"fir", "fir", 32, 0, 1 },       { L"birch", "birch", 30, 0, 1 },
                                 { L"giant", "giant", 29, 0, 1 },    { L"redwood", "redwood", 32, 0, 2 }, { L"willow", "willow", 28, 1, 1 } };
  auto& wood = G.W.wood;
  note("started\n");
  run(30);
  note("first frames drawn\n");
  if (!G.surv) return log + "there is no survival state FAILED\n";
  int asked = 0;
  for (const One& w : ALL) asked += want(w.name);
  for (const One& w : ALL) {
    if (asked ? !want(w.name) : &w - ALL > 2) continue;
    wood.cuts.clear();
    G.surv->wrecks.clear();
    G.fly = true;
    // each tree on the same ground, inland: a long one before it may have led out to sea
    G.placeOn(planet::unit(G.home[1] + planet::unit(G.home[1] - G.home[0]) * (25 / planet::R)), G.home[1] - G.home[0], 1.7);
    run(60);
    planet::Wood::Tree* here = nullptr;
    double best = 1e9;
    double x, z;
    const D3 n = G.W.chart.dir(G.eye.x + 9 * std::sin(G.yaw), G.eye.z + 9 * std::cos(G.yaw));
    for (auto& t : wood.t) {
      if (t.face < 0) continue;
      const D3 d = t.n - n;
      const double l = std::sqrt(planet::dot(d, d)) * planet::R;
      if (l < best) best = l, here = &t;
      if (l < 26) t.kind = -1;
    }
    if (!here) continue;
    here->n = n;
    here->y = (float)planet::height(n);
    here->kind = w.kind;
    here->breed = w.breed;
    here->size = w.size;
    wood.dirty = wood.now = true;
    const std::array<int, 3> who{ here->face, here->i, here->j };
    const float ty = here->y;
    const planet::Bole o(w.kind, w.breed, ty, w.size);
    note("%s: trunk %.1f m to its limbs, %.2f m thick, %.1f m high\n", w.say, o.fork, 2 * o.thick, o.top);
    auto foot = [&] {
      G.W.chart.at(n, x, z);
      return Vec3{ (float)x, float(ty - G.W.datum), (float)z };
    };
    G.fly = true;
    G.power = Game::AXE;
    G.using_ = false;
    const float yaw0 = G.yaw;
    auto stand = [&](float back, float up_, float side, float look) {
      const Vec3 f = foot(), e{ f.x - back * std::sin(yaw0) + side * std::cos(yaw0), 0, f.z - back * std::cos(yaw0) - side * std::sin(yaw0) };
      G.vel = {};
      G.lookAt({ e.x, G.groundAt(e.x, e.z) + up_, e.z }, { f.x, f.y + look, f.z });
    };
    auto state = [&] { return wood.cuts.count(who) ? wood.cuts[who].deep : 0.f; };
    const float near_ = 1.5f + o.thick;
    for (int i = 0; i < 25; i++) stand(near_, 1.6f, 0, 1.0f), run(1);
    say("the axe finds the trunk", G.beach.stateAt(23)[0] > 0.5f);
    in.key['Y'] = true;
    int frames = 0;
    for (; frames < 1500 && state() < 0.45f; frames++) stand(near_, 1.6f, 0, 1.0f), run(1);
    in.key['Y'] = false;
    run(12);
    pic(std::wstring(w.name) + L"_1_mouth");
    in.key['Y'] = true;
    for (; frames < 3000 && state() < 1; frames++) stand(near_, 1.6f, 0, 1.0f), run(1);
    in.key['Y'] = false;
    say("it lets go", state() >= 1);
    note("  after %.1f s of chopping\n", frames / 60.f);
    if (state() < 1) continue;
    const float far_ = 0.9f * o.top + 3;
    float fast = 0, was = state();
    int f = 0;
    for (; f < 900 && !(f > 30 && G.tipping.empty()); f++) {
      stand(0.35f * far_, 0.12f * far_ + 1.2f, far_, 0.30f * o.top);
      run(1);
      fast = std::max(fast, (state() - was) * 60);
      was = state();
      if (f % 45 == 0) note("  %.2f s: leans %.0f degrees\n", f / 60.f, (state() - 1) * 57.3f);
      if (std::fabs(state() - 1.45f) < 0.02f || std::fabs(state() - 2.0f) < 0.02f) {
        pic(std::wstring(w.name) + (state() < 1.8f ? L"_2_falls" : L"_3_falls"));
        was = state();  // the picture took a frame of its own
      }
    }
    note("  down after %.1f s, its top at %.1f m/s, it rests at %.0f degrees\n", f / 60.f, fast * o.top, (state() - 1) * 57.3f);
    say("it falls in 1.5 to 9 seconds", f > 90 && f < 540);
    say("no faster than a pole does", fast < 1.15f * std::sqrt(3 * 9.81f / o.top));
    say("it lies", state() > 1.9f && state() < 3.4f);
    for (int i = 0; i < 20; i++) stand(0.35f * far_, 0.12f * far_ + 1.2f, far_, 0.10f * o.top), run(1);
    pic(std::wstring(w.name) + L"_4_lies");
    speed("beside it");
    for (int i = 0; i < 12; i++) stand(1.6f + o.thick, 1.9f, 0.5f, 0.5f), run(1);
    pic(std::wstring(w.name) + L"_5_stump");
    // cut it up: from beside the trunk
    const auto cut = wood.cuts[who];
    const Vec3 on = G.onTrunk(*here, cut, cut.at + 0.35f * (o.fork - cut.at));
    auto above = [&] { G.lookAt({ on.x + (0.9f + o.thick) * std::cos(yaw0), on.y + 0.8f + o.thick, on.z - (0.9f + o.thick) * std::sin(yaw0) }, on); };
    G.vel = {};
    in.key['Y'] = true;
    for (f = 0; f < 1300 && state() < 1 + 4 * 16; f++) {
      above();
      run(1);
      if (G.beach.stateAt(23)[0] < 0.5f && f > 700) break;
    }
    in.key['Y'] = false;
    note("  %d logs after %.0f s, state %.1f\n", (int)G.surv->wrecks.size(), f / 60.f, state());
    say("it is cut into logs", G.surv->wrecks.size() >= 3);
    for (int i = 0; i < 60; i++) stand(0.35f * far_, 0.12f * far_ + 1.2f, 0.6f * far_, 0), run(1);
    pic(std::wstring(w.name) + L"_6_logs");
  }
  wood.cuts.clear();
  set_ = keep;
  G.give();
  return log;
}
