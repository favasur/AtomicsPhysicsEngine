// --beach-shot terrain space [night belt pieces entry stars]: the sky far out, the belt and landing on one of its rocks, a world that is blown
// up and landing on a piece of it, and coming down through the air. Writes docs\\space_*.png. Included by beachmap.cpp.
std::string testSpace(void (*pump)()) {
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
  const wchar_t* line = wcsstr(GetCommandLineW(), L" terrain space") + 14;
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
    G.shot = docs + L"\\space_" + n + L".png";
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
  [[maybe_unused]] auto up = [&](double metres, float tilt, float turn) {
    G.fly = true;
    G.eye.y = float(std::max(planet::height(G.under()), 0.0) + metres - G.W.datum);
    G.vel = {};
    G.pitch = tilt;
    G.yaw += turn;
    run(12);
  };
  auto face = [&](D3 d) {
    Game::Frame3 q = G.frame3();
    q.F = planet::unit(d);
    q.R = planet::unit(planet::cross(q.F, planet::D3{ 0.3, 0.8, 0.52 }));
    q.U = planet::cross(q.R, q.F);
    q.V = {};
    G.settle(G.standAt(), q);
  };
  auto outTo = [&](D3 fromPlanet) {  // stand at a place given from the planet's middle
    G.fly = true;
    if (G.beach.live()) {
      G.eye.y = 60000;
      run(3);
    }
    G.settle(fromPlanet - G.middle(planet::body), G.frame3());
    G.vel = {};
  };
  const bool all = !want(L"night") && !want(L"belt") && !want(L"pieces") && !want(L"entry") && !want(L"cut") && !want(L"stars") && !want(L"around");
  run(20);
  if (all || want(L"night")) {
    const float was = G.sunAngle;
    G.sunAngle = 4.4f;
    G.yaw = 0.7f;
    G.pitch = 0.55f;
    run(60);
    pic(L"night");
    speed("a clear night on the beach");
    G.sunAngle = was;
    outTo(G.under() * (planet::R + 80000));
    for (int i = 0; i < 4; i++) {
      face(i == 0 ? D3{ -0.8786, 0.4549, -0.1510 } : i == 1 ? D3{ 0.1961, 0.5883, 0.7845 } : i == 2 ? D3{ 0.7, -0.7, 0.05 } : D3{ -0.55, -0.37, 0.74 });
      run(20);
      pic(L"deep_" + std::to_wstring(i));
    }
    speed("deep sky");
  }
  // down to the rock that is nearest, on foot at the end
  auto land = [&](const wchar_t* name) {
    G.findRocks();
    say("there are rocks about", !G.rocks.empty());
    if (G.rocks.empty()) return;
    int n = 0;
    bool shot = false;
    in.key['W'] = true;
    while (planet::body != planet::ROCK && n++ < 2500) {
      if (G.rocks.empty()) break;
      const planet::Loose& l = G.rocks[0];
      face(D3{ l.x, l.y, l.z } - G.middle(planet::body) - G.standAt());
      run(1);
      if (!shot && !G.rocks.empty() && G.toRock(G.rocks[0]) < 14 * G.rocks[0].R) {
        shot = true;
        pic(std::wstring(name) + L"_near");
      }
    }
    in.key['W'] = false;
    say("you get to it by flying", planet::body == planet::ROCK);
    if (planet::body != planet::ROCK) return;
    run(3);
    pic(std::wstring(name) + L"_there");
    note("  radius %.0f m, pull %.2f m/s2, after %d frames\n", planet::R, G.grav(), n);
    // the sunny side
    G.fly = true;
    const double a = G.sunAngle, t = 0.45;
    const D3 sun = planet::unit(G.home[0] * (-std::cos(a) * std::cos(t)) + G.home[1] * std::sin(a) + G.home[2] * (std::cos(a) * std::sin(t))),
             side = planet::unit(planet::cross(sun, D3{ 0.3, 0.8, 0.52 }));
    for (int k = 0; k < 2; k++) {
      G.pitch = -0.35f;
      G.placeOn(planet::unit(sun * 0.45 + side * (k ? -0.9 : 0.9)), planet::cross(sun, side), 60);
      run(20);
      pic(std::wstring(name) + (k ? L"_low_b" : L"_low_a"));
      G.placeOn(planet::unit(sun * 0.45 + side * (k ? -0.9 : 0.9)), planet::cross(sun, side), 1.7);
      G.pitch = -0.10f;
      run(60);
      const float* st = G.beach.stateAt(1);
      note("  ground %.2f m, formula %.2f m, slope %.2f\n", st[0] + G.W.datum, planet::height(G.under()), 0.0);
      say("you stand on it, on the ground the formula says", G.beach.live() && !G.fly && std::fabs(st[0] + G.W.datum - planet::height(G.under())) < 0.3);
      pic(std::wstring(name) + (k ? L"_ground_b" : L"_ground_a"));
      // where the tools lie: one that slides down a steep slope ploughs a groove
      for (int b = 0; b < 6; b++) {
        const float* r = G.beach.stateAt(32 + b);
        note("  thing %d: %.2f %.2f %.2f from the eye, kind %.0f\n", b, r[0] - G.eye.x, r[1] - G.eye.y, r[2] - G.eye.z, r[3]);
      }
      // the ground before your feet, from two sides
      for (int j = 0; j < 2; j++) {
        G.pitch = -1.1f;
        G.yaw += 0.8f;
        run(30);
        pic(std::wstring(name) + (k ? L"_feet_b" : L"_feet_a") + std::to_wstring(j));
      }
    }
    speed("on the rock");
    // a jump there: v = 3 m/s up, so v^2 / 2g high
    const float y0 = G.eye.y;
    float top = y0;
    in.hit[VK_SPACE] = true;
    int f = 0;
    do {
      run(1);
      top = std::max(top, G.eye.y);
    } while (G.airborne && ++f < 3000);
    note("  a jump goes %.1f m up and lasts %.0f s, v^2/2g is %.1f m\n", top - y0, f / 60.0, 4.5 / G.grav());
    say("you fall back to it", !G.airborne && std::fabs(top - y0 - 4.5 / G.grav()) < 0.12 * 4.5 / G.grav() + 0.3);
    G.fly = true;
    G.pitch = 1.3f;
    in.key[VK_SPACE] = in.key['W'] = true;
    n = 0;
    while (planet::body == planet::ROCK && n++ < 2500) run(1);
    in.key[VK_SPACE] = in.key['W'] = false;
    say("and you get away from it", planet::body != planet::ROCK);
  };
  if (all || want(L"belt")) {
    note("the belt\n");
    const D3 x = planet::unit(planet::cross(planet::sys.belt, D3{ 1, 0, 0 }));
    outTo(x * 1.30e6 + planet::sys.belt * 2.0e5);
    face(planet::cross(planet::sys.belt, x) - planet::sys.belt * 0.22);
    run(20);
    pic(L"belt_over");
    outTo(x * 1.30e6);
    face(planet::cross(planet::sys.belt, x));
    run(20);
    note("  %d rocks near you\n", (int)G.rocks.size());
    pic(L"belt_in");
    speed("in the belt");
    land(L"belt");
  }
  if (all || want(L"cut")) {  // the laser through an asteroid, seen from ten radii
    note("an asteroid is cut\n");
    const D3 x = planet::unit(planet::cross(planet::sys.belt, D3{ 1, 0, 0 }));
    outTo(x * 1.30e6);
    run(5);
    G.findRocks();
    say("there are rocks to cut", !G.rocks.empty());
    if (!G.rocks.empty()) {
      const planet::Loose l = G.rocks[0];
      const D3 c{ l.x, l.y, l.z };
      const D3 from = planet::unit(G.middle(planet::body) + G.standAt() - c);
      outTo(c + from * (l.R * 8.5));
      auto to = [&] { return c - G.middle(planet::body) - G.standAt(); };
      face(to());
      run(15);
      pic(L"cut_0");
      const D3 side = planet::unit(planet::cross(from, D3{ 0.2, 1, 0.1 })), up_ = planet::cross(side, from);
      G.power = Game::LASER;
      for (int i = 0; i <= 50; i++) {
        const double t = i / 25.0 - 1;
        face(to() + (up_ * (1.7 * t) + side * (0.25 * t + 0.1)) * l.R);
        in.key['L'] = i > 0;
        run(1);
        if (i == 25) pic(L"cut_1");
      }
      in.key['L'] = false;
      say("the laser cuts an asteroid in two", G.slicedRocks.size() == 1);
      face(to());
      run(30);
      pic(L"cut_2");
      run(500);
      face(to());
      run(5);
      pic(L"cut_3");
      speed("before the halves");
      if (!G.slicedRocks.empty()) {  // to its edge and in between
        const D3 n = G.slicedRocks[0].n, off = n * (G.slicedRocks[0].off * l.R);
        const D3 along = planet::unit(from - n * planet::dot(from, n));
        outTo(c + off + along * (l.R * 1.9));
        face(along * -1.0);
        run(15);
        pic(L"cut_4");
        say("you fly between the halves", planet::body != planet::ROCK);
      }
    }
  }
  if (all || want(L"pieces")) {
    note("the moon is blown up\n");
    if (planet::body) G.goTo(0);
    G.lost[1] = { true, false, 0.001f, 0.37f, 0 };
    const D3 m = G.middle(1);
    outTo(m + planet::unit(planet::cross(m, D3{ 0.3, 0.8, 0.5 })) * planet::RMOON * 7.0);
    for (int i = 0; i < 3; i++) {
      face(m - G.middle(planet::body) - G.standAt());
      run(i == 0 ? 160 : 700);
      pic(L"pieces_" + std::to_wstring(i));
    }
    speed("before the pieces");
    land(L"piece");
  }
  if (all || want(L"entry")) {
    note("re-entry\n");
    for (auto& l : G.lost) l = {};
    G.travel(0);
    run(20);
    outTo(G.under() * (planet::R + 90000));
    in.key['W'] = in.key[VK_SHIFT] = true;
    float press = 0, at = 0, fast = 0;
    bool shot = false;
    for (int i = 0; i < 900 && G.eye.y + G.W.datum > 900; i++) {
      G.pitch = -1.05f;
      G.roll = 0;
      run(1);
      const float v = std::sqrt(G.vel.x * G.vel.x + G.vel.y * G.vel.y + G.vel.z * G.vel.z);
      if (G.entryPress > press) press = G.entryPress, at = float(G.eye.y + G.W.datum), fast = v;
      if (!shot && press > 50 && G.entryPress < press) shot = true, pic(L"entry");
      if (i % 60 == 0) note("  %6.1f km up, %6.2f km/s, %5.0f m/s2\n", (G.eye.y + G.W.datum) / 1000, v / 1000, G.entryPress);
    }
    in.key['W'] = in.key[VK_SHIFT] = false;
    note("  held back most, %.0f m/s2, at %.1f km and %.2f km/s\n", press, at / 1000, fast / 1000);
    say("the air slows you on the way down", press > 10);
    run(200);
    say("and lets go of you when you are down", G.entryPress < 1);
  }
  if (all || want(L"stars")) {
    note("another star\n");
    G.travel(0);
    run(20);
    const uint32_t home_ = planet::worldSeed;
    const double R0 = planet::R;
    outTo(G.under() * (planet::R + 120000));
    face(planet::cross(G.standAt(), D3{ 0.3, 0.8, 0.52 }));
    run(30);
    pic(L"stars_0");
    say("there are stars round you", G.sky_.n > 100);
    const D3 to = toD3(G.sky_.star[3].pos);
    outTo(planet::unit(to) * (planet::R + 120000));  // on the side of it, so that nothing stands before it
    face(to);
    run(5);
    say("you look at a star", G.star_.seen);
    pic(L"stars_1");
    speed("stars marked");
    const std::string name = G.star_.aim.name;
    in.hit['T'] = true;
    run(60);
    pic(L"stars_2");
    speed("in the jump");
    auto t1 = std::chrono::steady_clock::now();
    for (int i = 0; i < 200 && !(G.away() && !G.star_.phase); i++) run(1);
    note("  the rest of the jump took %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count());
    say("T takes you there", G.away() && planet::worldSeed != home_ && name == G.star_.at.name);
    note("  %s: %.0f km in radius, pull %.2f, %.0f K\n", G.star_.world.name, planet::R / 1000, planet::pull0, G.star_.heat);
    say("above a world of its own", planet::body == 0 && G.deep() && planet::R >= 60000);
    run(30);
    pic(L"stars_3");
    for (int i = 0; i < 6; i++) {
      if (i) {  // on to the next ones
        G.land([&] {
          universe::Star s;
          for (int k = 20 * i; k < G.sky_.n; k++)  // a small red sun, then an orange one
            if (universe::starById(UNIVERSE, G.sky_.star[k].id, s) && s.cls == (i & 1 ? 'M' : 'K')) break;
          return s;
        }());
        G.star_.phase = 0;
        run(30);
        note("  %s: %.0f km in radius, pull %.2f, %.0f K\n", G.star_.world.name, planet::R / 1000, planet::pull0, G.star_.heat);
        pic(L"stars_from_" + std::to_wstring(i));
      }
      G.startPlanet();
      run(80);
      pic(L"stars_land_" + std::to_wstring(i));
      G.yaw += 3.1416f;  // from the sea to the woods
      run(60);
      pic(L"stars_wood_" + std::to_wstring(i));
      G.sky_.update(UNIVERSE, G.star_.here);
    }
    say("you can stand and dig there", G.beach.live());
    speed("on the ground there");
    universe::Star h;
    say("home is a star too", universe::starById(UNIVERSE, {}, h) && h.id.home());
    G.land(h);
    G.star_.phase = 0;
    run(30);
    say("and you come back to the same world", !G.away() && planet::worldSeed == home_ && planet::R == R0 && planet::pullOf(0) == 1);
  }
  if (all || want(L"around")) {
    note("what hangs round other stars\n");
    G.travel(0);
    run(20);
    const uint32_t home_ = planet::worldSeed;
    const planet::System at_ = planet::sys;
    auto night = [&](const std::wstring& k) {  // at night, towards the moon
      const float sun0 = G.sunAngle;
      G.sunAngle = 4.4f;
      run(3);
      D3 cx, cz;
      G.W.chart.axes(G.under(), cx, cz);
      const D3 way = planet::unit(G.wayTo(1));
      G.yaw = (float)std::atan2(planet::dot(way, cx), planet::dot(way, cz));
      G.pitch = std::clamp((float)std::asin(std::clamp(planet::dot(way, G.under()), -1.0, 1.0)), 0.30f, 1.0f);
      run(50);
      pic(L"around_" + k + L"_night");
      G.sunAngle = sun0;
    };
    night(L"home");  // to compare the others with
    G.sky_.update(UNIVERSE, G.star_.here);
    std::vector<universe::Star> to;
    for (int k = 3; k < G.sky_.n && to.size() < 4; k += 9) {
      universe::Star s;
      if (universe::starById(UNIVERSE, G.sky_.star[k].id, s) && !s.id.home()) to.push_back(s);
    }
    bool moons = true, apart_ = true, worlds = true;
    std::set<int> looks;
    double least = 1e9, most = 0;
    for (uint32_t i = 0; i < 4000; i++) {  // nothing runs into anything, whatever the number
      const double R0 = 60000 + 180000 * ((i * 37) % 101) / 100.0;
      const planet::System o = planet::systemOf(planet::hash(i + 1), R0);
      const double r = planet::RMOON * o.moon, gap = o.way < o.in_ ? o.in_ - o.way - r : o.way - o.out_ - r;
      least = std::min(least, gap);
      most = std::max(most, r / o.way);
      if (gap < 100000 || o.in_ < 2.8 * R0 || o.way - r - 400000 < R0 + 150000 || o.way - r - 400000 < 2.6 * R0 || o.far_[0] - o.way < 550000 ||
          o.far_[0] - o.out_ < 500000)
        apart_ = false;
      looks.insert(o.look & 7);
    }
    int warm = 0, dry = 0, wet = 0, seen_ = 0;
    for (int k = 0; k < G.sky_.n; k++) {
      universe::Star s;
      if (!universe::starById(UNIVERSE, G.sky_.star[k].id, s) || s.id.home()) continue;
      const universe::Planet p = worldOf(s);
      seen_++;
      warm += p.temp > 260 && p.temp < 316;
      dry += p.sea < 0.1f;
      wet += p.sea > 0.7f;
    }
    note("  of %d stars near home %d have a planet as warm as home, %d a dry one, %d one nearly all sea\n", seen_, warm, dry, wet);
    note("  at least %.0f km between moon and belt, a moon is at most %.1f degrees wide\n", least / 1000, 114.6 * most);
    say("moon, belt and worlds keep clear of each other everywhere", apart_ && looks.size() == 7);
    int n = 0;
    for (const auto& s : to) {
      G.land(s);
      G.star_.phase = 0;
      G.star_.warp = 0;
      run(20);
      const planet::System& o = planet::sys;
      note("  %s: moon %.0f km wide at %.0f km, colour %d, belt %.0f to %.0f km of kind %d, %d worlds of cubes, land %+d m, heat %+d, rain %+d\n",
           G.star_.world.name, planet::RB[1] / 500, o.way / 1000, o.look & 7, o.in_ / 1000, o.out_ / 1000, o.stone, planet::has(2) + planet::has(3),
           o.raise, o.heat, o.rain);
      say("you come out above the planet", planet::body == 0 && G.away());
      const std::wstring k = std::to_wstring(n++);
      // over the ring, planet and all
      const D3 x = planet::unit(planet::cross(o.belt, D3{ 1, 0, 0 }));
      outTo(planet::unit(x + o.belt * 0.45) * (o.out_ * 1.25));
      face(planet::unit(x + o.belt * 0.45) * -1.0);
      run(20);
      pic(L"around_" + k + L"_ring");
      const D3 m = G.middle(1), side = planet::unit(planet::cross(m, D3{ 0.3, 0.8, 0.5 }));
      outTo(m + planet::unit(side + planet::unit(m) * -0.6) * planet::RB[1] * 4.0);
      face(m - G.middle(planet::body) - G.standAt());
      run(20);
      pic(L"around_" + k + L"_moon");
      G.travel(1);
      run(60);
      const float* st = G.beach.stateAt(1);
      const bool good = G.beach.live() && planet::body == 1 && std::fabs(st[0] + G.W.datum - planet::height(G.under())) < 0.3;
      note("  its ground %.2f m, formula %.2f m, pull %.2f m/s2\n", st[0] + G.W.datum, planet::height(G.under()), G.grav());
      moons = moons && good;
      G.pitch = 0.12f;
      run(5);
      pic(L"around_" + k + L"_moon_ground");
      for (int b = 2; b < 4; b++) {
        if (!planet::has(b)) continue;
        G.travel(b);
        run(60);
        const bool fits = G.beach.live() && planet::body == b && std::fabs(st[0] + G.W.datum - planet::height(G.under())) < 0.3;
        note("  %s: ground %.2f m, formula %.2f m\n", G.bodyName(b).c_str(), st[0] + G.W.datum, planet::height(G.under()));
        worlds = worlds && fits;
        pic(L"around_" + k + (b == 2 ? L"_ice" : L"_lava"));
      }
      G.travel(0);
      run(60);
      night(k);
    }
    say("you stand on every moon as the formula has it", moons);
    say("and on the worlds of cubes", worlds);
    // which star you were at is kept
    const std::wstring f = docs + L"\\star_test.txt";
    const std::string name = G.star_.world.name;
    const D3 stood = G.under();
    G.keepStar(f);
    universe::Star h;
    universe::starById(UNIVERSE, {}, h);
    G.land(h);
    G.star_.phase = 0;
    run(10);
    say("home has its own moon and belt again", planet::worldSeed == home_ && planet::RB[1] == planet::RMOON && planet::sys.in_ == at_.in_ && planet::sys.look == 0 &&
                                                   planet::sys.raise == 0 && planet::pullOf(1) == planet::MOONG);
    G.backToStar(f);
    G.star_.phase = 0;
    run(30);
    say("the sandbox goes on at the star you left, where you stood", G.away() && name == G.star_.world.name && planet::dot(stood, G.under()) > 1 - 1e-9 && !G.fly);
    planet::worldSeed = 12345;  // another home world, from the start menu
    G.mode(false);
    say("another home world ends the visit", !G.away() && planet::sys.look == 0);
    G.backToStar(f);
    say("and is not left for a star another world went to", !G.away());
    planet::worldSeed = home_;
    G.mode(false);
    run(10);
    _wremove(f.c_str());
  }
  set_ = keep;
  G.give();
  return log;
}
