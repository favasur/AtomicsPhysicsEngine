// --beach-shot terrain homestead [farm wreck zaluskia]: the old house on the large planet, its rooms, and what bombs do to it; then the small
// planet in Sandbox, from the ground, from the air and from space, and back again. Writes docs\\home_*.png. Included by app.cpp.
std::string testHomestead(void (*pump)()) {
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
  const wchar_t* line = wcsstr(platform::commandLineC(), L" terrain homestead") + 18;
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
  };
  auto say = [&](const char* what, bool good) { note("%-60s %s\n", what, good ? "ok" : "FAILED"); };
  auto pic = [&](const std::wstring& n) {
    G.shot = docs + L"\\home_" + n + L".png";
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
  const bool all = !want(L"farm") && !want(L"wreck") && !want(L"zaluskia") && !want(L"slice");
  auto look = [&](const std::wstring& n, float u, float y, float v, float u1, float y1, float v1, int wait = 12) {
    const auto& h = G.surv->houses[0];
    for (int i = 0; i < wait; i++) {  // the map of the ground may change meanwhile
      const Vec3 c = G.localOf(h.n, h.y);
      const float t = G.turnAt(h.n, h.turn);
      G.fly = true;
      G.vel = {};
      G.lookAt(fromAxes(c, t, u, y, v), fromAxes(c, t, u1, y1, v1));
      run(1);
    }
    pic(n);
  };
  auto at = [&](float u, float y, float v) {
    const auto& h = G.surv->houses[0];
    return fromAxes(G.localOf(h.n, h.y), G.turnAt(h.n, h.turn), u, y, v);
  };
  run(20);
  if (all || want(L"farm")) {
    say("nobody plays survival here", !G.plays() && G.surv);
    const auto t0 = std::chrono::steady_clock::now();
    const bool there = G.toFarm();
    note("  looked for %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    say("there is a homestead", there && G.surv->houses.size() == 1);
    if (!there) return log;
    run(90);
    pic(L"come");
    speed("in front of the homestead");
    look(L"front", 2, 3.0f, -14, 6, 2.4f, 0, 40);
    look(L"above", 20, 9, -18, 6, 1, 0, 40);
    look(L"hall", 0.6f, 1.7f, -0.9f, 5.6f, 1.1f, 3.4f, 30);
    speed("in the hall");
    look(L"forge", 8.2f, 1.9f, -0.9f, 10.6f, 0.9f, 2.6f);
    look(L"loft", 10.3f, 4.6f, 2.6f, 11.6f, 3.8f, -0.6f);
    const size_t p0 = G.surv->pieces.size(), t0_ = G.surv->things.size();
    int loose = 0;
    for (int r : restAll(G)) loose += r < 0;
    note("  %d pieces, %d things, %d pieces hang in the air\n", (int)p0, (int)t0_, loose);
    say("the whole house holds", loose == 0);
    look(L"blast_0", 3, 4.0f, -15, 4, 1.8f, 0, 20);
    G.boom(at(1.5f, 1.0f, -2.2f), 2.2f);
    run(6);
    pic(L"blast_1");
    run(20);
    pic(L"blast_2");
    run(60);
    pic(L"blast_3");
    run(200);
    pic(L"blast_4");
    speed("with the wreck");
    const size_t p1 = G.surv->pieces.size();
    int rest_ = 0;
    float under_ = 0;
    for (auto& o : G.surv->wrecks) rest_ += o.rests, under_ = std::max(under_, G.groundAt(o.p.x, o.p.z) - o.p.y);
    note("  %d pieces stand, %d things, %d loose parts, %d at rest, the deepest %.2f m in the ground\n", (int)p1, (int)G.surv->things.size(),
         (int)G.surv->wrecks.size(), rest_, under_);
    say("the blast broke a part of it", p1 < p0 && p1 > 0);
    say("its parts lie on the ground", rest_ > 0.7 * G.surv->wrecks.size() && under_ < 0.35f);
    loose = 0;
    for (int r : restAll(G)) loose += r < 0;
    say("nothing is left hanging in the air", loose == 0);
    for (int i = 0; i < 4; i++) {
      G.boom(at(2.0f + 3 * i, 0.6f, 0.5f), 5);
      run(25);
    }
    pic(L"blast_5");
    run(260);
    pic(L"blast_6");
    note("  %d pieces stand after four large ones\n", (int)G.surv->pieces.size());
    say("four large ones flatten it", G.surv->pieces.size() < p0 / 4);
  }
  if (all || want(L"wreck")) {  // a tornado, a black hole, no gravity and an earthquake, and cans that set each other off
    struct One {
      const char* n;
      const wchar_t* file;
      int kind;
      float R, S, life;
      int frames;
    };
    if (!want(L"farm") && !G.toFarm()) return log;
    run(60);
    const auto pieces = G.surv->pieces;  // each of them gets the house whole
    const auto things = G.surv->things;
    look(L"wreck_before", 2, 4.0f, -15, 5, 2.4f, 0, 20);
    speed("before any of it");
    for (const One& o : { One{ "a tornado takes the house apart", L"wreck_tornado", Game::TORNADO, 5, 17, 25, 300 },
                          { "a black hole swallows it", L"wreck_hole", Game::HOLE, 1.1f, 170, 14, 420 },
                          { "an earthquake breaks it", L"wreck_quake", Game::QUAKE, 19, 9, 8, 420 } }) {
      G.surv->pieces = pieces;
      G.surv->things = things;
      G.surv->falls.clear();
      G.surv->wrecks.clear();
      G.fx.clear();
      const size_t p0 = G.surv->pieces.size();
      look(std::wstring(o.file) + L"_0", 2, 4.0f, -15, 5, 2.4f, 0, 20);
      G.start(o.kind, at(5, o.kind == Game::HOLE ? 2.5f : 0, 1), o.R, o.S, o.life);
      float top = 0;
      size_t most = 0;
      for (int i = 1; i <= o.frames; i++) {
        run(1);
        G.vel = {};
        for (auto& w : G.surv->wrecks) top = std::max(top, w.p.y - G.groundAt(w.p.x, w.p.z));
        most = std::max(most, G.surv->wrecks.size());
        if (i == 60 || i == 150 || i == o.frames) pic(std::wstring(o.file) + L"_" + std::to_wstring(i));
      }
      speed(o.n);
      note("  %d of %d pieces stand, at most %d loose parts, now %d, the highest %.1f m up\n", (int)G.surv->pieces.size(), (int)p0, (int)most,
           (int)G.surv->wrecks.size(), top);
      say(o.n, p0 > 10 && G.surv->pieces.size() < (o.kind == Game::QUAKE ? 9 * p0 / 10 : p0 / 2) && most > 5);
      if (o.kind == Game::TORNADO) say("and its planks fly in the wind", top > 6);
    }
    G.fx.clear();
    const Vec3 c = at(0, 0, -16);
    int slots[4];
    for (int k = 0; k < 4; k++) {
      G.nextSlot();
      slots[k] = G.slot;
      G.spawn[0] = c.x + 1.0f * k;
      G.spawn[1] = G.groundAt(c.x + 1.0f * k, c.z) + 0.4f;
      G.spawn[2] = c.z;
      G.spawn[3] = 4.25f;
      G.spawnV[0] = G.spawnV[1] = G.spawnV[2] = 0;
      G.spawnV[3] = G.sizes[4];
      run(20);
    }
    G.lookAt(Game::add(c, { 1, 3, -6 }), c);
    run(60);
    auto cans = [&] {
      int n = 0;
      for (int k : slots) n += (int)G.beach.stateAt(32 + k)[3] == 4;
      return n;
    };
    const int before = cans();
    G.boom({ c.x - 0.8f, c.y + 0.2f, c.z }, 1);
    run(12);
    pic(L"wreck_cans");
    run(110);
    note("  %d cans before, %d after\n", before, cans());
    say("one blast sets off a row of cans", before >= 3 && cans() == 0);
  }
  if (all || want(L"slice")) {  // the laser right through the house: once down the middle, once level through the walls
    if (!all) say("there is a homestead", G.toFarm());
    run(60);
    const size_t p0 = G.surv->pieces.size();
    auto sweep = [&](Vec3 a, Vec3 z, int n) {
      G.power = Game::LASER;
      for (int i = 0; i <= n; i++) {
        const float t = i / float(n);
        G.fly = true;
        G.vel = {};
        G.lookAt(G.eye, G.add(G.add({}, a, 1 - t), z, t));
        in.key['L'] = i > 0;
        run(1);
      }
      in.key['L'] = false;
    };
    look(L"slice_0", 3, 2.4f, -13, 5, 1.8f, 0, 20);
    sweep(at(4.4f, 9, 0), at(4.4f, -1.5f, -2), 70);
    pic(L"slice_1");
    int slit = 0, off = 0;
    for (auto& p : G.surv->pieces) slit += p.cuts > 0, off += p.topless();
    note("  %d of %d pieces cut through, %d without their top\n", slit, (int)p0, off);
    say("the laser goes right through the house", slit >= 3);
    sweep(at(-6, 1.3f, 0), at(18, 1.3f, 0), 80);
    pic(L"slice_2");
    run(12);
    pic(L"slice_3");
    run(25);
    pic(L"slice_4");
    run(240);
    pic(L"slice_5");
    off = 0;
    for (auto& p : G.surv->pieces) off += p.topless();
    int whole = 0, loose = 0;
    for (auto& w : G.surv->wrecks) whole += w.whole;
    for (int r : restAll(G)) loose += r < 0;
    note("  %d of %d pieces stand, %d of them cut off, %d large parts lie about, %d hang in the air\n", (int)G.surv->pieces.size(), (int)p0, off,
         whole, loose);
    for (auto& t : G.surv->things) {
      Vec3 c;
      float a;
      G.thingAt(t, c, a);
      if (c.y - G.groundAt(c.x, c.z) > 2.2f) note("  still up there: shape %d, %.1f m over the ground\n", t.shape, c.y - G.groundAt(c.x, c.z));
    }
    say("a level cut takes the top off", off >= 2 && whole >= 2);
    say("nothing is left hanging in the air", loose == 0);
    speed("the sliced house");
    // a tree near by: the beam is drawn across its trunk
    const planet::Wood::Tree* tree = nullptr;
    Vec3 foot;
    float best = 1e9f;
    for (const auto& t : G.W.wood.t) {
      if (t.kind < 26 || t.kind == 31 || t.kind >= 34 || G.W.wood.cuts.count({ t.face, t.i, t.j })) continue;
      double x, z;
      G.W.chart.at(t.n, x, z);
      const float l = float(std::hypot(x - G.eye.x, z - G.eye.z));
      if (l > 5 && l < best) best = l, tree = &t, foot = { float(x), float(t.y - G.W.datum), float(z) };
    }
    say("there is a tree near the house", tree);
    if (tree) {
      const std::array<int, 3> who{ tree->face, tree->i, tree->j };
      const float l = std::hypot(foot.x - G.eye.x, foot.z - G.eye.z), ax = (foot.x - G.eye.x) / l, az = (foot.z - G.eye.z) / l;
      // from where no other trunk stands in the way
      float ax2 = ax, az2 = az, room = -1;
      for (int k = 0; k < 24; k++) {
        const float w = 0.2618f * k, dx = ax * std::cos(w) - az * std::sin(w), dz = ax * std::sin(w) + az * std::cos(w);
        float near_ = 9;
        for (const auto& t : G.W.wood.t) {
          if (t.kind < 24 || t.face == who[0] && t.i == who[1] && t.j == who[2]) continue;
          double x, z;
          G.W.chart.at(t.n, x, z);
          const float px_ = float(x) - foot.x, pz_ = float(z) - foot.z, s = std::clamp(-(px_ * dx + pz_ * dz), 0.f, 7.f);
          near_ = std::min(near_, std::hypot(px_ + s * dx, pz_ + s * dz));
        }
        if (near_ > room) room = near_, ax2 = dx, az2 = dz;
      }
      note("  a tree of kind %d, the next trunk is %.1f m from the line of sight\n", tree->kind, room);
      G.eye = { foot.x - ax2 * 6, foot.y + 2.2f, foot.z - az2 * 6 };
      const Vec3 c{ foot.x, foot.y + 1.1f, foot.z };
      run(30);
      sweep(G.add(c, { -az2, 0, ax2 }, 2.2f), G.add(c, { az2, 0, -ax2 }, 2.2f), 40);
      pic(L"slice_6");
      run(60);
      pic(L"slice_7");
      run(200);
      pic(L"slice_8");
      const auto cut = G.W.wood.cuts.find(who);
      say("the laser fells a tree", cut != G.W.wood.cuts.end() && cut->second.deep >= 1);
    }
  }
  if (all || want(L"zaluskia")) {
    G.mode(false, true);
    run(60);
    say("you are on Zaluskia, and it is Sandbox", planet::wild && !G.plays() && G.surv);
    pic(L"zaluskia");
    speed("on Zaluskia");
    G.boom(G.spot(7), 2);
    run(8);
    pic(L"zaluskia_boom");
    run(60);
    G.fly = true;
    G.pitch = -0.3f;
    for (float up_ : { 60.f, 700.f, 5000.f }) {
      G.eye.y = float(std::max(planet::height(G.under()), 0.0) + up_ - G.W.datum);
      G.pitch = up_ > 2000 ? -1.2f : -0.35f;
      G.vel = {};
      run(40);
      pic(L"zaluskia_" + std::to_wstring((int)up_));
      if (up_ > 60) continue;
      // the way into the nearest cave from near and far: rock on grass, never a square on the land
      const Survival::Find* cave = nullptr;
      planet::D3 at;
      float best = 1e9f, high = 0;
      for (const auto& o : G.near_)
        if (o.f->shape == Survival::S_MOUTH && o.far_ < best) best = o.far_, cave = o.f, at = o.f->n, high = o.f->y;
      say("there is a cave near", cave);
      for (float far_ : { 14.f, 45.f, 70.f, 110.f, 150.f }) {
        if (!cave) break;
        const Vec3 p = G.localOf(at, high);
        G.eye = { p.x + 0.8f * far_, p.y + 0.45f * far_, p.z + 0.4f * far_ };
        G.lookAt(G.eye, p);
        G.vel = {};
        run(40);
        G.lookAt(G.eye, G.localOf(at, high));
        run(10);
        pic(L"cave_" + std::to_wstring((int)far_));
      }
    }
    speed("5 km over it");
    G.travel(1);
    run(40);
    say("from there to the moon, in the large sky", planet::body == 1 && !planet::wild);
    pic(L"zaluskia_moon");
    G.travel(0);
    run(40);
    say("and to the large planet", planet::body == 0 && !planet::wild && planet::R > 50000);
    G.mode(true);
    run(40);
    say("survival is as it was", planet::wild && G.plays());
    G.mode(false);
    run(20);
    say("and back", !planet::wild && !G.plays());
  }
  set_ = keep;
  G.give();
  return log;
}
