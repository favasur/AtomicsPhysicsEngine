// --beach-shot terrain: the land and its rocks from fixed places, and the processor's ground checked against the card's. Writes
// docs\terrain.txt and docs\terrain_<view>_after.png. Included by app.cpp.
std::string testSeeds(void (*pump)());
static std::string testCloseDetail(void (*pump)());

std::string testTerrain(void (*pump)()) {
  if (wcsstr(platform::commandLineC(), L" terrain space")) return testSpace(pump);
  if (wcsstr(platform::commandLineC(), L" terrain homestead")) return testHomestead(pump);
  if (wcsstr(platform::commandLineC(), L" terrain felling")) return testFelling(pump);
  if (wcsstr(platform::commandLineC(), L" terrain seeds")) return testSeeds(pump);
  if (wcsstr(platform::commandLineC(), L" terrain close_detail")) return testCloseDetail(pump);
  if (wcsstr(platform::commandLineC(), L" terrain begin")) return testBegin(pump);
  if (wcsstr(platform::commandLineC(), L" terrain props")) return testProps(pump);
  if (wcsstr(platform::commandLineC(), L" terrain trees")) return testTrees(pump);
  if (wcsstr(platform::commandLineC(), L" terrain record")) return testRecord(pump);
  if (wcsstr(platform::commandLineC(), L" terrain memory")) return testMemory(pump);
  if (wcsstr(platform::commandLineC(), L" terrain dive")) return testDive(pump);
  if (wcsstr(platform::commandLineC(), L" terrain plants")) return testPlants(pump);
  if (wcsstr(platform::commandLineC(), L" terrain things")) return testThings(pump);
  if (wcsstr(platform::commandLineC(), L" terrain gas")) return testGas(pump);
  if (wcsstr(platform::commandLineC(), L" terrain sea")) return testSea(pump);
  if (wcsstr(platform::commandLineC(), L" terrain cove")) return testCove(pump);
  if (wcsstr(platform::commandLineC(), L" terrain scan")) return testScan(pump);
  if (wcsstr(platform::commandLineC(), L" terrain forest")) return testForest(pump);
  if (wcsstr(platform::commandLineC(), L" terrain fire")) return testFire(pump);
  if (wcsstr(platform::commandLineC(), L" terrain ice ")) return testIce(pump);
  if (wcsstr(platform::commandLineC(), L" terrain moon")) return testMoon(pump);
  if (wcsstr(platform::commandLineC(), L" terrain survival")) return testSurvival(pump);
  if (wcsstr(platform::commandLineC(), L" terrain worlds")) return testWorlds(pump);
  if (wcsstr(platform::commandLineC(), L" terrain drift")) return testFields(pump);
  if (wcsstr(platform::commandLineC(), L" terrain blobs")) return testBlobs(pump);
  if (wcsstr(platform::commandLineC(), L" palm")) return testPalms(pump);
  if (wcsstr(platform::commandLineC(), L" ground")) return testSoil(pump);
  if (wcsstr(platform::commandLineC(), L" chop")) return testChop(pump);
  if (wcsstr(platform::commandLineC(), L" grass")) return testGrass(pump);
  if (wcsstr(platform::commandLineC(), L" clime")) return testClimes(pump);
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
  auto run = [&](int n) {
    for (int i = 0; i < n; i++) {
      pump();
      G.control(1 / 60.f);
      G.frame(1 / 60.0);
    }
  };
  auto say = [&](const char* what, bool good) {
    snprintf(b, sizeof b, "%-60s %s\n", what, good ? "ok" : "FAILED");
    log += b;
  };
  const D3 home = G.home[1];
  D3 cx, cz;
  planet::Chart::of(home).axes(home, cx, cz);
  auto at = [&](double x, double z) { return planet::unit(home + cx * (x / planet::R) + cz * (z / planet::R)); };
  auto slope = [&](D3 n) {
    D3 ax, az;
    planet::Chart::of(n).axes(n, ax, az);
    auto h = [&](double dx, double dz) {
      return planet::height(planet::unit(n + ax * (dx / planet::R) + az * (dz / planet::R)));
    };
    return std::hypot(h(2, 0) - h(-2, 0), h(0, 2) - h(0, -2)) / 4;
  };
  // the nearest place round the start that fits, searched in rings of 250 m out to 40 km, so every run finds the same one
  auto find = [&](auto fits) {
    for (int r = 1; r <= 160; r++) {
      const int n = 8 * r;
      for (int i = 0; i < n; i++) {
        const double a = 2 * planet::PI * i / n;
        const D3 p = at(std::cos(a) * r * 250.0, std::sin(a) * r * 250.0);
        if (fits(p)) return p;
      }
    }
    return home;
  };

  // away: the way back from the spot to the eye; off: metres back; up: metres over the spot's height (in the air) or the eye's
  // height (on the ground)
  struct View {
    const char* name;
    D3 spot, away;
    double off, up;
    bool ground;
  };

  auto downhill = [&](D3 n) {
    D3 ax, az;
    planet::Chart::of(n).axes(n, ax, az);
    auto h = [&](double dx, double dz) {
      return planet::height(planet::unit(n + ax * (dx / planet::R) + az * (dz / planet::R)));
    };
    const double gx = h(2, 0) - h(-2, 0), gz = h(0, 2) - h(0, -2);
    return planet::unit(ax * -gx + az * -gz);
  };
  const D3 peak = find([&](D3 p) { return planet::height(p, true) > 250; }), hill = find([&](D3 p) {
                                                                               const double y = planet::height(p, true);
                                                                               return y > 140 && y < 220;
                                                                             });
  const D3 steep = find([&](D3 p) {
    const double y = planet::height(p, true);
    return y > 40 && y < 120 && slope(p) > 0.6 && planet::clime(p).desert < 0.02;
  }),
           inland = find([&](D3 p) {
             const double y = planet::height(p, true);
             return y > 20 && y < 60 && slope(p) < 0.15;
           });
  // the plain: over 1 km round a place, how much the height spreads
  auto spread = [&](D3 c) {
    D3 ax, az;
    planet::Chart::of(c).axes(c, ax, az);
    double s1 = 0, s2 = 0;
    int n = 0;
    for (int i = -10; i <= 10; i++)
      for (int j = -10; j <= 10; j++) {
        const double y = planet::height(planet::unit(c + ax * (i * 50.0 / planet::R) + az * (j * 50.0 / planet::R)), true);
        s1 += y;
        s2 += y * y;
        n++;
      }
    return std::sqrt(std::max(0.0, s2 / n - s1 * s1 / n / n));
  };
  const D3 plain = find([&](D3 p) {
    const double y = planet::height(p, true);
    return y > 9 && y < 40 && spread(p) < 14 && slope(p) < 0.2;
  });
  const D3 ax0 = planet::unit(home - G.home[0]);  // inland from the start
  const View V[] = { { "mountains_600m", peak, ax0 * -1.0, 1400, 600, false },
                     { "mountain_120m", hill, downhill(hill), 350, 120, false },
                     { "steep", steep, downhill(steep), 25, 1.7, true },
                     { "inland", inland, ax0 * -1.0, 0, 1.7, true },
                     { "plain", plain, ax0 * -1.0, 0, 1.7, true },
                     { "plain_80m", plain, ax0, 600, 80, false },
                     { "coast", home, ax0, 0, 1.7, true } };
  auto take = [&](const View& v) {
    const D3 away = planet::unit(v.away - v.spot * planet::dot(v.away, v.spot)),
             from = v.off > 0 ? planet::unit(v.spot + away * (v.off / planet::R)) : v.spot;
    const double hs = std::max(0.0, planet::height(v.spot)), hf = std::max(0.0, planet::height(from));
    G.placeOn(from, away * -1.0, v.ground ? 1.7 : std::max(8.0, hs + v.up - hf));
    double x, z;
    G.W.chart.at(v.spot, x, z);
    if (v.ground) {
      G.fly = false;
      if (v.off > 0) G.lookAt(G.eye, { (float)x, float(planet::height(v.spot) - G.W.datum + 6), (float)z });
      else G.pitch = -0.05f;
    } else G.lookAt(G.eye, { (float)x, float(planet::height(v.spot) - G.W.datum), (float)z });
    run(v.ground ? 200 : 120);
    G.shot = docs + L"\\terrain_" + std::wstring(v.name, v.name + strlen(v.name)) + L"_after.png";
    run(1);
  };
  if (wcsstr(platform::commandLineC(), L" rock")) {
    // only bare rock, about a minute
    const View Q[] = { { "rock_mountain", hill, downhill(hill), 350, 120, false },
                       { "rock_sunny", hill, G.W.sun0, 700, 320, false },
                       { "rock_range", peak, ax0 * -1.0, 1400, 600, false },
                       { "rock_slope", steep, downhill(steep), 25, 1.7, true },
                       { "rock_close", steep, downhill(steep), 12, 5, false } };
    for (const View& v : Q) take(v);
    set_ = keep;
    G.give();
    return "pictures only\n";
  }
  for (const View& v : V) {
    snprintf(b, sizeof b, "  %-16s %7.1f m over the sea, slope %.2f\n", v.name, planet::height(v.spot), slope(v.spot));
    log += b;
    take(v);
  }
  // the card's ground against the processor's: 1000 cells of a fresh window, where nobody dug and the sand lies still
  auto heightMatch = [&](D3 spot) {
    G.placeOn(spot, cx, 1.7);
    G.fly = false;
    run(240);
    const auto Sg = ctx.read(G.beach.M[G.beach.s]);
    const int* w = G.beach.pg.win;
    int good = 0, n = 0;
    double worst = 0;
    uint32_t h = 12345;
    // as it was made: loose ground on a steep slope has slid a little by now
    for (int i = 0; i < 1000; i++) {
      h = planet::hash(h + i);
      const int x = w[0] + 40 + int(h % 688), z = w[1] + 40 + int((h >> 12) % 688);
      if (std::hypot((x + 0.5) * planet::DX - G.eye.x, (z + 0.5) * planet::DX - G.eye.z) < 3) {
        i--;
        continue;
      } /* not under your feet: you push loose ground down a steep slope */
      const float gpu = Sg[size_t(((z % 768) + 768) % 768 * 768 + ((x % 768) + 768) % 768) * 4 + 3];
      const double cpu = planet::height(G.W.chart.dir((x + 0.5) * planet::DX, (z + 0.5) * planet::DX)) - G.W.datum;
      const double d = std::fabs(gpu - cpu);
      n++;
      good += d < 0.02;
      if (d > worst) {
        const D3 q = G.W.chart.dir((x + 0.5) * planet::DX, (z + 0.5) * planet::DX);
        snprintf(b, sizeof b, "    worst so far: cell %d %d, card %.2f, processor %.2f, without falls %.2f, falls near %d\n",
                 x - w[0], z - w[1], gpu, cpu, planet::height(q, false, true) - G.W.datum, (int)planet::falls.size());
        if (d > 0.05) log += b;
      }
      worst = std::max(worst, d);
    }
    snprintf(b, sizeof b, "  heights: %d of %d within 2 cm, worst %.3f m\n", good, n, worst);
    log += b;
    return good >= n * 995 / 1000;
  };
  snprintf(b, sizeof b, "  the plain over 1 km: heights spread %.1f m\n", spread(plain));
  log += b;
  say("the plain has hills of its own", spread(plain) >= 3);
  // no walls: down the steep slope and across it, every half metre for 60 m, the ground never climbs more than 1.5 m in a metre.
  // Sharp gully creases once made 2.4 m steps in half a metre
  {
    const D3 dn = downhill(steep), al = planet::unit(planet::cross(steep, dn));
    double mx = 0;
    for (const D3 dir : { dn, al }) {
      double prev = 0;
      for (int i = -60; i <= 60; i++) {
        const double y = planet::height(planet::unit(steep + dir * (i * 0.5 / planet::R)));
        if (i > -60) mx = std::max(mx, std::fabs(y - prev) / 0.5);
        prev = y;
      }
    }
    snprintf(b, sizeof b, "  the steep slope at its steepest: %.2f\n", mx);
    log += b;
    say("no walls on the steep slope", mx < 1.5);
  }
  say("the card's ground is the processor's, inland", heightMatch(inland));
  say("and on a steep slope", heightMatch(steep));
  set_ = keep;
  G.give();
  return log;
}

// --beach-shot terrain seeds: the world seed reaches the land. Two seeds give different ground, and the card's ground matches
// the processor's for each, so the seed reaches the shaders too.
std::string testSeeds(void (*pump)()) {
  using planet::D3;
  std::string log;
  char b[400];
  Game& G = *game;
  G.hint = -1;
  const Settings keep = set_;
  set_.file.clear();
  set_.preset(3);
  set_.v[Settings::WEATHER] = 1;
  G.give();
  auto say = [&](const char* what, bool good) {
    snprintf(b, sizeof b, "%-60s %s\n", what, good ? "ok" : "FAILED");
    log += b;
  };
  auto run = [&](int n) {
    for (int i = 0; i < n; i++) {
      pump();
      G.control(1 / 60.f);
      G.frame(1 / 60.0);
    }
  };
  // the processor's ground at fixed places all round the small planet
  auto heights = [&](std::vector<double>& out) {
    out.clear();
    for (int i = 0; i < 400; i++) {
      const double y = 1.4 * ((i + 0.5) / 400 - 0.5), r = std::sqrt(1 - y * y), a = i * 2.399963;
      out.push_back(planet::height(D3{ r * std::cos(a), y, r * std::sin(a) }, true));
    }
  };
  // the card's ground against the processor's where you stand, as in testTerrain
  auto match = [&](const char* what) {
    D3 cx, cz;
    planet::Chart::of(G.home[1]).axes(G.home[1], cx, cz);
    G.placeOn(G.home[1], cx, 1.7);
    G.fly = false;
    run(240);
    const auto Sg = ctx.read(G.beach.M[G.beach.s]);
    const int* w = G.beach.pg.win;
    int good = 0, n = 0;
    double worst = 0;
    uint32_t h = 12345;
    for (int i = 0; i < 1000; i++) {
      h = planet::hash(h + i);
      const int x = w[0] + 40 + int(h % 688), z = w[1] + 40 + int((h >> 12) % 688);
      if (std::hypot((x + 0.5) * planet::DX - G.eye.x, (z + 0.5) * planet::DX - G.eye.z) < 3) {
        i--;
        continue;
      }
      const float gpu = Sg[size_t(((z % 768) + 768) % 768 * 768 + ((x % 768) + 768) % 768) * 4 + 3];
      const double cpu = planet::height(G.W.chart.dir((x + 0.5) * planet::DX, (z + 0.5) * planet::DX)) - G.W.datum;
      const double d = std::fabs(gpu - cpu);
      n++;
      good += d < 0.02;
      worst = std::max(worst, d);
    }
    snprintf(b, sizeof b, "  %s: %d of %d within 2 cm, worst %.3f m\n", what, good, n, worst);
    log += b;
    return good >= n * 995 / 1000;
  };

  planet::landSeed(0);
  G.mode(true);
  run(90);
  std::vector<double> h0;
  heights(h0);
  say("the default seed: card matches the processor", match("default"));

  planet::landSeed(0x9e3779b9u);
  G.mode(true);
  run(90);
  std::vector<double> h1;
  heights(h1);
  say("a different seed: card matches the processor", match("9e3779b9"));

  int diff = 0;
  for (size_t i = 0; i < h0.size(); i++)
    if (std::fabs(h0[i] - h1[i]) > 0.5) diff++;
  snprintf(b, sizeof b, "  %d of %zu spots differ by over half a metre\n", diff, h0.size());
  log += b;
  say("two seeds give different land", diff > h0.size() * 3 / 4);

  // the sandbox world takes the seed too, and the radius reaches it
  planet::landSeed(0);
  G.mode(false);
  run(90);
  std::vector<double> s0;
  heights(s0);
  planet::landSeed(0x9e3779b9u);
  G.mode(false);
  run(90);
  std::vector<double> s1;
  heights(s1);
  int diffS = 0;
  for (size_t i = 0; i < s0.size(); i++)
    if (std::fabs(s0[i] - s1[i]) > 0.5) diffS++;
  snprintf(b, sizeof b, "  %d of %zu sandbox spots differ by over half a metre\n", diffS, s0.size());
  log += b;
  say("the sandbox takes a seed too", diffS > s0.size() * 3 / 4);
  set_.v[Settings::WORLD_RADIUS] = 90;
  G.mode(false);
  run(90);
  say("the radius reaches the world", std::fabs(planet::R - 90000) < 1 && std::fabs(G.beach.pg.R_ - 90000) < 1);

  // back to the default world, so the save it writes on the way out is the original one
  planet::landSeed(0);
  G.mode(true);
  run(60);
  set_ = keep;
  G.give();
  return log;
}

// Close-up surface detail: near ground gains texture when the slider is up, and it fades away at a distance.
static std::string testCloseDetail(void (*pump)()) {
  using S = Settings;
  std::string log;
  char b[300];
  Game& G = *game;
  G.hint = -1;
  const Settings keep = set_;
  set_.file.clear();
  set_.preset(3);
  set_.v[S::WEATHER] = 1;
  set_.v[S::UPSCALER] = 2;  // plain stretch: no temporal history to muddle the comparison
  set_.v[S::WAVES] = 0;
  set_.v[S::FOCUS] = 1;
  G.give();
  auto run = [&](int n) {
    for (int i = 0; i < n; i++) {
      pump();
      G.control(1 / 60.f);
      G.frame(1 / 60.0);
    }
  };
  auto grab = [&](const wchar_t* name) {
    const std::wstring path = docs + L"\\" + name + L".png";
    G.shot = path;
    run(1);
    int w = 0, h = 0;
    std::vector<uint8_t> px;
    tickets::readPng(path, w, h, px);
    return px;
  };
  auto diff = [](const std::vector<uint8_t>& a, const std::vector<uint8_t>& c) {
    if (a.size() != c.size() || a.empty()) return -1.0;
    double sum = 0;
    size_t n = 0;
    const size_t from = a.size() / 3, to = a.size() * 2 / 3;
    for (size_t i = from; i < to; i += 4)
      if ((i % 4) != 3) {
        sum += std::fabs((int)a[i] - (int)c[i]);
        n++;
      }
    return n ? sum / n : -1.0;
  };
  planet::landSeed(0);
  G.mode(false);
  const planet::D3 home = G.home[1];
  planet::D3 cx, cz;
  planet::Chart::of(home).axes(home, cx, cz);

  set_.v[S::CLOSE_DETAIL] = 0;
  G.give();
  G.placeOn(home, cx, 1.7);
  G.fly = false;
  G.pitch = -0.45f;
  run(90);
  const auto near0 = grab(L"close_detail_near0");
  const auto near0b = grab(L"close_detail_near0b");
  set_.v[S::CLOSE_DETAIL] = 2;
  G.give();
  run(90);
  const auto near2 = grab(L"close_detail_near2");
  const double nearBase = diff(near0, near0b), nearGain = diff(near0, near2);
  snprintf(b, sizeof b, "  near ground: detail off vs on %.2f, off baseline %.2f\n", nearGain, nearBase);
  log += b;
  log += nearGain > 8 && nearGain > nearBase * 2 ? "close detail adds near texture ok\n"
                                                : "close detail adds near texture FAILED\n";

  set_.v[S::CLOSE_DETAIL] = 0;
  G.give();
  G.placeOn(home, cx, 30);
  G.fly = true;
  G.pitch = -0.70f;
  run(90);
  const auto far0 = grab(L"close_detail_far0");
  set_.v[S::CLOSE_DETAIL] = 2;
  G.give();
  run(90);
  const auto far2 = grab(L"close_detail_far2");
  const double farGain = diff(far0, far2);
  snprintf(b, sizeof b, "  30 m away: detail off vs on %.2f\n", farGain);
  log += b;
  log += farGain < nearGain * 0.35 ? "close detail fades with distance ok\n" : "close detail fades with distance FAILED\n";

  set_ = keep;
  G.give();
  return log;
}
