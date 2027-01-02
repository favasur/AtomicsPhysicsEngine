// The things of the camp that work (enum Build, B_RAINCATCH to B_GRINDSTONE; shaders/curios.glsl): a rain catcher under a tarp,
// cairns that show the way back, a tripod that roasts, a harp the wind plays, a pendulum that writes down shocks, a sundial,
// a glass that tells of rain, a needle that leans to the hollows, a snare for hares and a grindstone. Part of struct Game (game.h).

static float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

static bool isCurio(int shape) { return shape >= Survival::B_RAINCATCH && shape <= Survival::B_GRINDSTONE; }

// a blade: what the grindstone can sharpen
static bool blade(int item) {
  using S = Survival;
  return item == S::KNIFE || item == S::IRON_KNIFE || item == S::SWORD || item == S::IRON_SPEAR || item == S::SPEAR ||
         item >= 0 && (S::tool(item).chop > 0 || S::tool(item).mine > 0);
}

// why nothing will ever come to a snare here; "": something will
static const char* snareIdle(const Game& G, const Survival::Thing& t) {
  Vec3 at;
  float turn;
  G.thingAt(t, at, turn);
  for (const Survival::Fire& f : G.surv->fires) {
    const Vec3 p = G.localOf(f.n, f.y);
    if (f.left > 0 && std::hypot(p.x - at.x, p.z - at.z) < 18) return "Too near the smoke of a fire: no hare comes here";
  }
  // treeIn only knows the trees round you. From farther off the snare says what it saw while you were with it (curioTick)
  const bool trees = std::hypot(at.x - G.eye.x, at.z - G.eye.z) < 13 ? treeIn(G, { at.x, 0, at.z }, 0, 9, 9) : t.b == 1;
  return trees ? "" : "No trees near: hares keep to the edge of the woods";
}

// four to nine minutes, another time for every snare
static float snareTime(const Survival::Thing& t) { return 240 + 300 * (float)std::fmod(std::fabs(t.n.x) * 91370 + std::fabs(t.n.z) * 5113, 1.0); }

bool Game::dryRack(uint64_t key) const {
  for (const Survival::Thing& t : surv->things)
    if (t.shape == Survival::B_RACK && thingKey(t) == key) {
      Vec3 at;
      float turn;
      thingAt(t, at, turn);
      return coveredAt(at);
    }
  return false;
}

// how far out from the middle of a tarp on posts its low edge drips
static constexpr float DRIP = 1.78f;

// is this catcher under the low edge of a tarp that hangs?
static bool underEave(const Game& G, const Survival::Thing& catcher) {
  Vec3 at, c;
  float a, turn, u, v;
  G.thingAt(catcher, at, a);
  for (const Survival::Thing& o : G.surv->things) {
    if (o.shape != Survival::B_TARP_POSTS) continue;
    G.thingAt(o, c, turn);
    inAxes(c, turn, at, u, v);
    if (std::fabs(u) < 0.5f * o.how && std::fabs(v - DRIP) < 0.3f && std::fabs(at.y - c.y) < 0.6f) return true;
  }
  return false;
}

// the fire a tripod stands over; null: there is none, or only a dead one is left
static Survival::Fire* fireUnder(Game& G, const Survival::Thing& t) {
  Vec3 at;
  float a;
  G.thingAt(t, at, a);
  for (Survival::Fire& f : G.surv->fires) {
    const Vec3 p = G.localOf(f.n, f.y);
    if (std::hypot(p.x - at.x, p.z - at.z) < 0.5f && std::fabs(p.y - at.y) < 0.8f) return &f;
  }
  return nullptr;
}

// the two that have a place of their own: under a tarp's edge, and over a fire
Survival::Thing Game::curioPlaced(int shape, Vec3 to, bool& fits, const char*& why) {
  using S = Survival;
  S& s = *surv;
  S::Thing t;
  t.shape = shape;
  Vec3 at = to;
  float turn = yaw + 3.14159265f;
  auto done = [&](const char* no) {
    t.n = W.chart.dir(at.x, at.z);
    t.y = float(at.y + W.datum);
    t.turn = turn - turnAt(t.n, 0);
    why = no;
    fits = !*no;
    return t;
  };
  float best = 1.6f;
  bool found = false, low = false;
  if (shape == S::B_RAINCATCH) {
    for (const S::Thing& o : s.things) {
      if (o.shape != S::B_TARP_POSTS) continue;
      Vec3 c;
      float a, u, v;
      thingAt(o, c, a);
      inAxes(c, a, to, u, v);
      const float most = std::max(0.f, 0.5f * o.how - 0.35f);
      Vec3 p = fromAxes(c, a, std::clamp(u, -most, most), 0, DRIP);
      const float off = std::hypot(p.x - to.x, p.z - to.z);
      if (off >= best) continue;
      p.y = std::max(groundAt(p.x, p.z), standing(p.x, p.z, c.y + 0.25f));
      best = off;
      found = true;
      low = p.y > c.y + 0.22f;
      at = p;
      turn = a;
    }
    if (!found) {
      for (const S::Thing& o : s.things) {
        Vec3 c;
        float a;
        thingAt(o, c, a);
        if (o.shape == S::B_TARP && std::hypot(c.x - to.x, c.z - to.z) < 2.5f)
          return done("That tarp's edges lie on the ground: hang one on posts");
      }
      return done("Look under the low edge of a tarp on posts");
    }
  } else {
    for (const S::Fire& f : s.fires) {
      const Vec3 p = localOf(f.n, f.y);
      const float off = std::hypot(p.x - to.x, p.z - to.z);
      if (off >= best) continue;
      best = off;
      found = true;
      at = p;
    }
    if (!found) return done("Put it over a campfire");
  }
  if (std::hypot(at.x - eye.x, at.z - eye.z) > 6) return done("Too far");
  if (low) return done("The tarp hangs too low there");
  for (const S::Thing& o : s.things) {
    if (o.shape != shape) continue;
    Vec3 c;
    float a;
    thingAt(o, c, a);
    if (std::hypot(c.x - at.x, c.z - at.z) < 0.6f) return done("Something stands there");
  }
  return done("");
}

// ---- the sky: its axis, and the ways of the compass, both read from the sun itself

// the sun as the camera counts when the sky stands at angle a
static Vec3 sunLocal(const Game& G, float a) {
  return G.planetSun(G.sunHomeFor(a, G.yearAngle()));
}

// the line the sky turns about, the end that stands above the ground
Vec3 Game::skyAxis() const {
  const planet::D3 s = spinAxis();
  Vec3 p = planetSun({ (float)planet::dot(s, home[0]), (float)planet::dot(s, home[1]), (float)planet::dot(s, home[2]) });
  if (p.y < 0) p = { -p.x, -p.y, -p.z };
  return p;
}

// north is along the axis of the sky, east where the sun comes up
std::string Game::bearingWord(float dx, float dz) const {
  const Vec3 p = skyAxis(), noon = unit(add({ 0, 1, 0 }, p, -p.y)), side = cross(p, noon);
  // at noon the sun moves towards the west
  const Vec3 later = sunLocal(*this, 0.01f), now_ = sunLocal(*this, 0);
  const float way = dot(add(later, now_, -1), side) * dot(now_, noon) - dot(add(later, now_, -1), noon) * dot(now_, side);
  Vec3 east = way > 0 ? Vec3{ -side.x, -side.y, -side.z } : side;
  const float nl = std::max(1e-4f, std::hypot(p.x, p.z)), el = std::max(1e-4f, std::hypot(east.x, east.z));
  const float north = (dx * p.x + dz * p.z) / nl, e = (dx * east.x + dz * east.z) / el;
  static constexpr const char* WORD[8] = { "north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west" };
  return WORD[((int)std::lround(std::atan2(e, north) / 0.7853982f) + 8) % 8];
}

// ---- wind, air and iron

// metres a second round you, in gusts
float Game::gust() const {
  const float t = (float)beach.simTime;
  return windy() * std::max(0.f, 0.82f + 0.24f * std::sin(t * 0.7f) + 0.14f * std::sin(t * 1.9f + 1));
}

// a string in the wind sheds eddies 0.2 v / d times a second (d: 1.2 mm of gut), and the string whose overtone lies nearest
// to that takes it up
void Game::harpNote(float speed, int& string, float& hz, float& loud_) {
  static constexpr float NOTE[6] = { 130.8f, 146.8f, 164.8f, 196.0f, 220.0f, 261.6f };
  const float shed = 0.2f * speed / 0.0012f;
  float best = 1e9f;
  string = 0;
  hz = NOTE[0];
  for (int i = 0; i < 6; i++) {
    const float f = NOTE[i] * std::max(1.f, std::round(shed / NOTE[i]));
    if (std::fabs(f - shed) < best) best = std::fabs(f - shed), string = i, hz = f;
  }
  loud_ = speed < 1.8f ? 0.f : std::min(1.f, 0.12f + (speed - 1.8f) / 15);
}

// hectopascals: of the sky now, going over to that of the next in the last minute before it
static constexpr float AIR[5] = { 1016, 1018, 1010, 1000, 990 };

float Game::glassPressure() const {
  const int want = std::clamp((int)set_[Settings::WEATHER], 0, 4);
  const float over = want ? 0.f : std::clamp(1 - (float)skyFor / 60, 0.f, 1.f);
  return AIR[kind] + (AIR[weatherNext] - AIR[kind]) * over;
}

// the nearest way into the hollow within 900 m of a needle
const planet::D3* Game::hollowNear(const Survival::Thing& t) {
  using S = Survival;
  S& s = *surv;
  const uint64_t key = thingKey(t);
  auto it = hollows.find(key);
  if (it == hollows.end()) {
    std::pair<bool, planet::D3> found{ false, {} };
    double best = 900.0 * 900.0;
    S::squares(t.n, S::LARGE, 900, [&](int face, int i, int j) {
      const S::Site& q = s.siteAt(face, i, j);
      if (q.what != S::CAVE) return;
      const planet::D3 d = q.n - t.n;
      const double far_ = planet::dot(d, d) * planet::R * planet::R;
      if (far_ < best) best = far_, found = { true, q.n };
    });
    it = hollows.emplace(key, found).first;
  }
  return it->second.first ? &it->second.second : nullptr;
}

// ---- what is seen of them

float Game::curioPose(const Survival::Thing& t) {
  using S = Survival;
  const S& s = *surv;
  Vec3 at;
  float turn;
  thingAt(t, at, turn);
  switch (t.shape) {
    case S::B_RAINCATCH: return t.how + (sky.rain > 0.05f && t.how < 1 && underEave(*this, t) ? 2.f : 0.f);
    case S::B_CAIRN: {
      // the board points back along the trail: to the cairn put up before this one, else to your bed
      const S::Thing* before = nullptr;
      for (const S::Thing& o : s.things) {
        if (&o == &t || o.shape == S::B_CAIRN && o.n.x == t.n.x && o.n.y == t.n.y && o.n.z == t.n.z) break;
        if (o.shape == S::B_CAIRN) before = &o;
      }
      Vec3 to = at;
      float a;
      if (before) thingAt(*before, to, a);
      else if (s.bed.x || s.bed.y || s.bed.z) to = localOf(s.bed, float(at.y + W.datum));
      return std::hypot(to.x - at.x, to.z - at.z) < 1 ? 0.f : std::remainder(std::atan2(to.x - at.x, to.z - at.z) - turn, 6.2831853f);
    }
    case S::B_TRIPOD: return float(t.a + 10 * t.b);
    case S::B_HARP: {
      int string;
      float hz, much;
      harpNote(gust(), string, hz, much);
      return string + std::min(0.99f, much);
    }
    case S::B_SEISMO: {
      const auto it = swings.find(thingKey(t));
      const float angle = it == swings.end() ? 0.f : it->second.at;
      const float way = std::fmod(std::round((t.how * 6.2831853f - turn) / 6.2831853f * 64) + 640, 64.f);
      return 64 * way + 2 * std::min(31.f, std::round(t.t / 12)) + std::clamp(angle, -0.9f, 0.9f) + 1;
    }
    case S::B_SUNDIAL: return std::asin(std::clamp(skyAxis().y, 0.f, 1.f));
    case S::B_GLASSJAR: return std::clamp((1018 - glassPressure()) / 28, 0.f, 1.f);
    case S::B_SNARE: return t.a ? 1.f : 0.f;
    case S::B_GRINDSTONE:
    case S::B_LODESTONE: {
      const auto it = swings.find(thingKey(t));
      return it == swings.end() ? 0.f : it->second.at;
    }
  }
  return 0;
}

// ---- unprotected gameplay hooks: rafts, log cabins, clay deposits and cave crawl

namespace survveh = sandbox::vehicle;

// Water query that adds downhill river flow (from the mainland towards the sea) to the boat swell.
static std::map<std::array<int, 3>, planet::D3> gSurvRiverFlowCache;
static uint64_t gSurvRiverFlowSeed = ~uint64_t(0);
struct SurvWaterQuery final : survveh::WaterQuery {
  const survveh::WaterQuery& base;
  explicit SurvWaterQuery(const survveh::WaterQuery& b) : base(b) {}
  double planetRadius() const override { return base.planetRadius(); }
  double localGravityMps2(const sandbox::PlanetAnchor& a) const override { return base.localGravityMps2(a); }
  bool sampleWater(const sandbox::PlanetAnchor& a, double t, survveh::WaterSample& s) const override {
    if (!base.sampleWater(a, t, s) || !s.valid) return false;
    planet::D3 n{ a.nx, a.ny, a.nz };
    const double nl = std::sqrt(planet::dot(n, n));
    if (!(nl > 1e-9)) return true;
    n = n * (1.0 / nl);
    const double gate = planet::riverGate(n);
    if (gate <= 0.02) return true;
    planet::D3 hint{ 1, 0, 0 };
    if (std::fabs(n.x) > 0.7) hint = planet::D3{ 0, 1, 0 };
    planet::D3 e = hint - n * planet::dot(hint, n);
    const double el = std::sqrt(planet::dot(e, e));
    if (!(el > 1e-9)) return true;
    e = e * (1.0 / el);
    const planet::D3 nn = planet::cross(n, e);
    const double epsM = 2.0, ang = epsM / std::max(100.0, planet::R);
    auto h = [&](const planet::D3& d) { return planet::height(planet::unit(d), true); };
    const double gx = (h(n + e * ang) - h(n - e * ang)) / (2 * epsM);
    const double gz = (h(n + nn * ang) - h(n - nn * ang)) / (2 * epsM);
    const double slope = std::hypot(gx, gz);
    planet::D3 dir{};
    double speed = 0.0;
    if (slope >= 1.0e-4) {
      const double inv = 1.0 / slope;
      dir = (e * (-gx) + nn * (-gz)) * inv;
      speed = std::min(2.4, (0.12 + 10.0 * slope) * gate);
    } else {
      // Flat lowland channel: follow the river contour downstream towards the coast.
      if (gSurvRiverFlowSeed != planet::worldSeed) {
        gSurvRiverFlowSeed = planet::worldSeed;
        gSurvRiverFlowCache.clear();
      }
      const std::array<int, 3> key{ int(std::lround(n.x * 512.0)), int(std::lround(n.y * 512.0)), int(std::lround(n.z * 512.0)) };
      auto it = gSurvRiverFlowCache.find(key);
      if (it != gSurvRiverFlowCache.end()) dir = it->second;
      else {
        planet::D3 ng{};
        planet::noise(21, n, &ng);
        planet::D3 tan = planet::cross(n, ng);
        tan = tan - n * planet::dot(tan, n);
        const double tl = std::sqrt(planet::dot(tan, tan));
        if (tl > 1e-9) {
          tan = tan * (1.0 / tl);
          auto probe = [&](const planet::D3& d, double metres) { return h(planet::unit(n + d * (metres / std::max(100.0, planet::R)))); };
          const double p60 = probe(tan, 60.0), m60 = probe(tan * -1.0, 60.0);
          double sign = 0.0;
          if (p60 < m60 - 0.01) sign = 1.0;
          else if (m60 < p60 - 0.01) sign = -1.0;
          else {
            const double p240 = probe(tan, 240.0), m240 = probe(tan * -1.0, 240.0);
            sign = p240 <= m240 ? 1.0 : -1.0;
          }
          dir = tan * sign;
        }
        if (gSurvRiverFlowCache.size() > 8192) gSurvRiverFlowCache.clear();
        gSurvRiverFlowCache[key] = dir;
      }
      speed = 0.42 * gate;
    }
    if (speed > 0.0) {
      const planet::D3 flow = dir * speed;
      s.velocityPlanet.x += flow.x;
      s.velocityPlanet.y += flow.y;
      s.velocityPlanet.z += flow.z;
    }
    return true;
  }
};

namespace {
struct SurvRaft {
  sandbox::wood_raft::Raft raft;
  uint64_t id = 0;
  float seedBase = 9000.f;
};
std::vector<std::unique_ptr<SurvRaft>> gSurvRafts;
float gRaftNextSeed = 9000.f;

struct SurvCabin {
  bool active = false, roof = false;
  uint64_t chart = 0;
  int house = -1, roofShape = 0;
  std::unique_ptr<sandbox::log_cabin::CabinBuilder> builder;
};
SurvCabin gSurvCabin;

struct SurvCrawl {
  bool wasInCave = false;
  uint64_t caveId = 0;
  std::unique_ptr<sandbox::cave_crawl::CrawlProfile> profile;
  std::unique_ptr<sandbox::cave_crawl::CrawlWalker> walker;
  Vec3 last{};
  sandbox::cave_crawl::Posture posture = sandbox::cave_crawl::Posture::Standing;
  float drop = 0.f, applied = 0.f;
};
SurvCrawl gSurvCrawl;

static sandbox::ChartFrame survChartFrame(const Game& G) {
  sandbox::ChartFrame f;
  f.id = G.W.chart.id;
  f.N[0] = G.W.chart.N.x, f.N[1] = G.W.chart.N.y, f.N[2] = G.W.chart.N.z;
  f.X[0] = G.W.chart.X.x, f.X[1] = G.W.chart.X.y, f.X[2] = G.W.chart.X.z;
  f.Z[0] = G.W.chart.Z.x, f.Z[1] = G.W.chart.Z.y, f.Z[2] = G.W.chart.Z.z;
  return f;
}

static bool survWaterNear(Game& G) {
  const float* w = G.beach.stateAt(9);
  return w[3] > 0.f && std::hypot(w[0] - G.eye.x, w[2] - G.eye.z) < 9.0f;
}

static float gSurvSmoke = 0.f;

// Smoke cells and indoor smoke choking; a roof over the chimney top acts as a cap that keeps rain out.
static void curioSmokeTick(Game& G, float dt) {
  using S = Survival;
  S& s = *G.surv;
  if (s.inCave) {
    gSurvSmoke = std::max(0.f, gSurvSmoke - dt * 0.5f);
    return;
  }
  float source = 0.f;
  bool enclosed = false;
  for (S::Thing& t : s.things) {
    if (t.shape != S::H_HEARTH || t.t <= 0) continue;
    Vec3 c;
    float turn;
    G.thingAt(t, c, turn);
    const float d = std::hypot(c.x - G.eye.x, c.z - G.eye.z);
    if (d > 30.f) continue;
    const int n = flues(G, t);
    const Vec3 top = fromAxes(c, turn, 0, HEARTH_TOP + FLUE * n + 0.05f, FLUE_BACK);
    bool cap = false;
    if (n > 0) {
      for (const S::Piece& p : s.pieces) {
        if (p.group() != S::Piece::ROOFS && p.group() != S::Piece::FLOORS) continue;
        Vec3 pc;
        float pt;
        G.pieceAt(s.houses[p.house], p, pc, pt);
        float u, v;
        inAxes(pc, pt, top, u, v);
        if (std::fabs(u) < 1.55f && std::fabs(v) < 1.55f && pc.y > top.y - 0.15f && pc.y < top.y + 5.f) {
          cap = true;
          break;
        }
      }
    }
    const bool roofed = G.shelterHere() > 0.5f;
    const bool headCovered = G.coveredAt({ G.eye.x, G.eye.y - 0.9f, G.eye.z });
    // Sparse buoyant smoke cells rise in local chart-up (the planet radial up near the player).
    if (d < 30.f && Game::any(0, 1) < dt * (n ? 2.6f : 1.4f)) {
      G.sparks(n ? top : fromAxes(c, turn, 0, 0.75f, 0.32f), 1, true);
      if (!s.sparks.empty()) {
        s.sparks.back().life *= 2.4f;
        s.sparks.back().v.y += 0.18f;
      }
    }
    // Rain cannot put out a fire whose chimney has a cap roof above it.
    if (!cap && G.sky.rain > 0.15f) t.t = std::max(0.f, t.t - dt * 2.5f * G.sky.rain);
    if (roofed && headCovered && n == 0 && d < 8.f) {
      source += 1.f - d / 8.f;
      enclosed = true;
    }
  }
  // Smoke cells at head height add to the density only inside the roofed room.
  float atHead = 0.f;
  if (enclosed) {
    for (const S::Spark& o : s.sparks) {
      if (!o.steam) continue;
      if (std::hypot(o.p.x - G.eye.x, o.p.z - G.eye.z) < 2.4f && std::fabs(o.p.y - G.eye.y) < 1.3f) atHead += 1.f;
    }
  }
  const float build = source * 0.22f + std::min(atHead, 6.f) * 0.015f;
  gSurvSmoke = std::clamp(gSurvSmoke + (enclosed ? build * dt : -dt * 0.6f), 0.f, 2.f);
  if (gSurvSmoke > 0.55f && enclosed && !s.creative) {
    const float dmg = (gSurvSmoke - 0.55f) * dt * 0.035f;
    if (dmg > 0.f && s.health > 0.02f) {
      s.health = std::max(0.01f, s.health - dmg);
      if (Game::any(0, 1) < dt * 0.45f) G.tell("Smoke builds under the roof. Build a chimney or open a vent.", 2.5f);
    }
  }
}

static bool survRaftNear(Game& G, int& idx, float& dist) {
  idx = -1;
  dist = 1e9f;
  for (size_t i = 0; i < gSurvRafts.size(); i++) {
    if (!gSurvRafts[i]) continue;
    const auto& a = gSurvRafts[i]->raft.vessel().state().anchor;
    double x = 0, z = 0;
    G.W.chart.at(planet::D3{ a.nx, a.ny, a.nz }, x, z);
    const float d = std::hypot(float(x) - G.eye.x, float(z) - G.eye.z);
    if (d < dist) dist = d, idx = int(i);
  }
  return idx >= 0;
}

// One visual wreck per raft log, moved from the shared Raft vessel each frame. `whole` keeps it out of pickup.
static void survRaftSync(Game& G, SurvRaft& R) {
  using S = Survival;
  S& s = *G.surv;
  const auto& logs = R.raft.logs();
  if (logs.empty()) return;
  const auto st = R.raft.vessel().state();
  const survveh::Vec3 up = survveh::normalized(survveh::Vec3{ st.anchor.nx, st.anchor.ny, st.anchor.nz });
  const survveh::Vec3 com = up * (planet::R + st.anchor.height);
  const survveh::Quat q = survveh::normalized(st.orientation);
  const survveh::Vec3 fw = survveh::rotate(q, survveh::Vec3{ 1, 0, 0 });
  const survveh::Vec3 comLocal = R.raft.hull().comLocal;
  planet::D3 cx, cz;
  G.W.chart.axes(planet::D3{ st.anchor.nx, st.anchor.ny, st.anchor.nz }, cx, cz);
  const float fx = float(survveh::dot(fw, survveh::Vec3{ cx.x, cx.y, cx.z })),
              fz = float(survveh::dot(fw, survveh::Vec3{ cz.x, cz.y, cz.z })), fl = std::hypot(fx, fz);
  const float fdx = fl > 1e-4f ? fx / fl : 1.f, fdz = fl > 1e-4f ? fz / fl : 0.f;
  const float yaw_ = std::atan2(-fdz, fdx);
  const Quat lq = upright({ 0, 1, 0 }, { std::sin(yaw_), 0, std::cos(yaw_) });
  for (size_t i = 0; i < logs.size(); i++) {
    const float seed = R.seedBase + float(i);
    const survveh::Vec3 cw = com + survveh::rotate(q, logs[i].centerLocal - comLocal);
    const float cl = survveh::lengthOf(cw);
    const planet::D3 d{ cw.x / cl, cw.y / cl, cw.z / cl };
    double x = 0, z = 0;
    G.W.chart.at(d, x, z);
    const float y = float(cl - planet::R - G.W.datum);
    S::Wreck* wr = nullptr;
    for (S::Wreck& w : s.wrecks)
      if (w.whole && w.seed == seed) {
        wr = &w;
        break;
      }
    if (!wr) {
      S::Wreck w;
      w.item = S::LOG;
      w.shape = S::S_LOG;
      w.seed = seed;
      w.size = 1.0f;
      w.whole = true;
      w.rests = true;
      w.h = { 1.40f, 0.18f, 0.18f };
      w.p = { float(x), y, float(z) };
      w.q = lq;
      s.wrecks.push_back(w);
    } else {
      wr->p = { float(x), y, float(z) };
      wr->q = lq;
      wr->h = { 1.40f, 0.18f, 0.18f };
      wr->age = 0.f;
      wr->rests = true;
      wr->whole = true;
      wr->v = {};
      wr->w = {};
    }
  }
}

static void survRaftsRestore(Game& G) {
  using S = Survival;
  S& s = *G.surv;
  for (const S::RaftSave& rs : s.rafts) {
    bool have = false;
    for (const auto& R : gSurvRafts)
      if (R && std::fabs(R->seedBase - rs.seedBase) < 0.01f) have = true;
    if (have) continue;
    auto R = std::make_unique<SurvRaft>();
    R->id = rs.id;
    R->seedBase = rs.seedBase;
    sandbox::wood_raft::RaftModule module;
    module.log = sandbox::wood_raft::LogSpec{ 0.18, 3.2, 480.0 };
    module.logCount = std::clamp(rs.logs, 1, 16);
    if (!R->raft.create(module)) continue;
    for (int k = 16; k < rs.logs; k++)
      if (!R->raft.appendSingleLog(sandbox::wood_raft::LogSpec{ 0.18, 3.2, 480.0 })) break;
    const sandbox::PlanetAnchor anchor{ rs.n.x, rs.n.y, rs.n.z, rs.height };
    const survveh::Quat rq{ rs.q.x, rs.q.y, rs.q.z, rs.q.w };
    R->raft.vessel().setWorldState(anchor, rq, survveh::Vec3{ rs.v.x, rs.v.y, rs.v.z },
                                   survveh::Vec3{ rs.w.x, rs.w.y, rs.w.z });
    gSurvRafts.push_back(std::move(R));
  }
}

static void survRaftTick(Game& G, float dt) {
  using S = Survival;
  S& s = *G.surv;
  if (!s.inCave && !s.rafts.empty()) {
    bool matched = false;
    for (const auto& R : gSurvRafts) {
      if (!R) continue;
      for (const S::RaftSave& rs : s.rafts)
        if (std::fabs(rs.seedBase - R->seedBase) < 0.01f)
          for (const Survival::Wreck& w : s.wrecks)
            if (w.whole && w.seed == R->seedBase) matched = true;
    }
    // A freshly loaded save has raft records but no wreck visuals yet: rebuild the vessels from the save.
    if (!matched) gSurvRafts.clear();
    survRaftsRestore(G);
    for (const S::RaftSave& rs : s.rafts) gRaftNextSeed = std::max(gRaftNextSeed, rs.seedBase + 32.f);
  }
  if (s.inCave || gSurvRafts.empty()) return;
  // A new game or a load clears the wrecks: drop raft state that has no visuals in this world.
  std::erase_if(gSurvRafts, [&](const std::unique_ptr<SurvRaft>& R) {
    for (const S::RaftSave& rs : s.rafts)
      if (std::fabs(rs.seedBase - R->seedBase) < 0.01f) return false;
    for (const Survival::Wreck& w : s.wrecks)
      if (w.whole && w.seed == R->seedBase) return false;
    return true;
  });
  if (gSurvRafts.empty()) return;
  sandbox::AnalyticAdapter world(planet::body);
  survveh::WorldWaterQuery base(world, G.waves, 0.0);
  base.setWindMps(std::max(0.0, double(G.windy())));
  SurvWaterQuery water(base);
  int nearIdx = -1;
  float nearDist = 0;
  survRaftNear(G, nearIdx, nearDist);
  const float throttle = float(in.key['W'] || in.key[VK_UP]) - float(in.key['S'] || in.key[VK_DOWN]);
  const float steer = float(in.key['A'] || in.key[VK_LEFT]) - float(in.key['D'] || in.key[VK_RIGHT]);
  for (size_t i = 0; i < gSurvRafts.size(); i++) {
    auto& R = gSurvRafts[i];
    if (!R) continue;
    const auto before = R->raft.vessel().state();
    planet::D3 bcx, bcz;
    G.W.chart.axes(planet::D3{ before.anchor.nx, before.anchor.ny, before.anchor.nz }, bcx, bcz);
    double bx = 0, bz = 0;
    G.W.chart.at(planet::D3{ before.anchor.nx, before.anchor.ny, before.anchor.nz }, bx, bz);
    const float bxChart = float(bx - G.eye.x), bzChart = float(bz - G.eye.z);
    if (int(i) == nearIdx && nearDist < 4.5f) {
      const double mass = std::max(1.0, R->raft.totalMassKg());
      const survveh::Vec3 fwd = survveh::rotate(survveh::normalized(before.orientation), survveh::Vec3{ 1, 0, 0 });
      if (throttle > 0.f) R->raft.vessel().bump(fwd * (mass * 1.15 * double(dt)));
      if (throttle < 0.f) R->raft.vessel().bump(fwd * (-mass * 0.85 * double(dt)));
      if (std::fabs(steer) > 0.01f) {
        survveh::Vec3 w = R->raft.vessel().state().angularVelocityLocal;
        w.z += steer * 0.5 * double(dt);
        w.z = std::clamp(w.z, -0.8, 0.8);
        R->raft.vessel().setAngularVelocityLocal(w);
      }
    }
    R->raft.step(water, std::clamp(dt, 0.f, 0.1f));
    survRaftSync(G, *R);
    const auto after = R->raft.vessel().state();
    double ax = 0, az = 0;
    G.W.chart.at(planet::D3{ after.anchor.nx, after.anchor.ny, after.anchor.nz }, ax, az);
    if (int(i) == nearIdx && nearDist < 2.1f && !menuOpen) {
      G.eye.x = float(ax) + bxChart;
      G.eye.z = float(az) + bzChart;
      G.eye.y = G.waterTop() + 1.25f;
      G.vel = {};
      G.airborne = false;
    }
    // Keep the saved raft state in step with the live vessel (motion survives save and load).
    S::RaftSave rs;
    rs.id = R->id;
    rs.seedBase = R->seedBase;
    rs.logs = R->raft.logCount();
    rs.n = planet::D3{ after.anchor.nx, after.anchor.ny, after.anchor.nz };
    rs.height = after.anchor.height;
    rs.q = Quat{ float(after.orientation.x), float(after.orientation.y), float(after.orientation.z), float(after.orientation.w) };
    rs.v = { float(after.velocityLocal.x), float(after.velocityLocal.y), float(after.velocityLocal.z) };
    rs.w = { float(after.angularVelocityLocal.x), float(after.angularVelocityLocal.y), float(after.angularVelocityLocal.z) };
    bool found = false;
    for (S::RaftSave& out : s.rafts)
      if (std::fabs(out.seedBase - rs.seedBase) < 0.01f) {
        out = rs;
        found = true;
        break;
      }
    if (!found) s.rafts.push_back(rs);
  }
  s.rafts.erase(std::remove_if(s.rafts.begin(), s.rafts.end(), [&](const S::RaftSave& rs) {
                  return std::none_of(gSurvRafts.begin(), gSurvRafts.end(),
                                      [&](const std::unique_ptr<SurvRaft>& R) { return R && std::fabs(R->seedBase - rs.seedBase) < 0.01f; });
                }),
                s.rafts.end());
}

static bool curioRaftUse(Game& G, bool doIt, std::string& words) {
  using S = Survival;
  S& s = *G.surv;
  int nearIdx = -1;
  float dist = 0;
  if (survRaftNear(G, nearIdx, dist) && dist < 4.5f && s.have[S::LOG] > 0 && gSurvRafts[nearIdx]->raft.logCount() < 12) {
    words = "E  lash a log to the raft (1 log)";
    if (doIt) {
      const sandbox::wood_raft::LogSpec log{ 0.18, 3.2, 480.0 };
      if (gSurvRafts[nearIdx]->raft.appendSingleLog(log)) {
        s.have[S::LOG]--;
        survRaftSync(G, *gSurvRafts[nearIdx]);
        G.sound.chop = 0.5f * G.loud();
        G.tell("You lash another log on.", 2.5f);
      }
    }
    return true;
  }
  if (gSurvRafts.size() >= 4 || s.have[S::LOG] < 4) return false;
  if (G.pitch <= -0.35f || !survWaterNear(G)) return false;
  words = "E  tie a raft of four logs";
  if (!doIt) return true;
  sandbox::AnalyticAdapter world(planet::body);
  survveh::WorldWaterQuery base(world, G.waves, 0.0);
  base.setWindMps(std::max(0.0, double(G.windy())));
  SurvWaterQuery water(base);
  const planet::D3 n = G.under();
  const sandbox::PlanetAnchor nearAnchor{ n.x, n.y, n.z, 0.0 };
  sandbox::wood_raft::RaftModule module;
  module.log = sandbox::wood_raft::LogSpec{ 0.18, 3.2, 480.0 };
  module.logCount = 4;
  auto R = std::make_unique<SurvRaft>();
  R->id = uint64_t(7000 + gSurvRafts.size());
  R->seedBase = gRaftNextSeed;
  if (!R->raft.create(module) || !R->raft.spawnNearWater(world, water, nearAnchor, G.beach.simTime, R->id)) {
    G.tell("No open water near here.", 3.f);
    return true;
  }
  gRaftNextSeed += 32.f;
  s.have[S::LOG] -= 4;
  gSurvRafts.push_back(std::move(R));
  survRaftSync(G, *gSurvRafts.back());
  G.sound.chop = 0.6f * G.loud();
  G.sound.splash = 0.4f * G.loud();
  G.jerk(0.04f);
  G.tell("You tie four logs into a raft.", 3.f);
  return true;
}

static int cabinWallPiece(Game& G, int house, int wall) {
  using S = Survival;
  int i = 0, j = 0, side = 0;
  if (wall == 0) i = 0, j = 0, side = 0;
  else if (wall == 1) i = 0, j = -1, side = 0;
  else if (wall == 2) i = 0, j = 0, side = 1;
  else i = -1, j = 0, side = 1;
  for (size_t k = 0; k < G.surv->pieces.size(); k++) {
    const S::Piece& p = G.surv->pieces[k];
    if (p.house == house && p.group() == S::Piece::EDGES && p.i == i && p.j == j && p.k == 0 && p.side == side) return int(k);
  }
  return -1;
}

static void cabinUpdatePieces(Game& G, SurvCabin& C) {
  using S = Survival;
  if (!C.builder || C.house < 0) return;
  auto& s = *G.surv;
  const auto& mask = C.builder->placedMask();
  const auto& slots = C.builder->plan().slots;
  bool wall[4] = { false, false, false, false };
  for (size_t i = 0; i < slots.size() && i < mask.size(); i++) {
    if (!mask[i]) continue;
    const int w = (slots[i].alongX ? 0 : 2) + (slots[i].wallSide ? 1 : 0);
    if (w >= 0 && w < 4) wall[w] = true;
  }
  for (int w = 0; w < 4; w++) {
    if (!wall[w] || cabinWallPiece(G, C.house, w) >= 0) continue;
    S::Piece np;
    np.house = C.house;
    np.shape = w == 0 ? S::S_DOOR : w == 2 ? S::B_LOGWINDOW : S::S_LOGWALL;
    if (w == 0) np.i = 0, np.j = 0, np.side = 0;
    else if (w == 1) np.i = 0, np.j = -1, np.side = 0;
    else if (w == 2) np.i = 0, np.j = 0, np.side = 1;
    else np.i = -1, np.j = 0, np.side = 1;
    np.k = 0;
    np.half = 0;
    s.pieces.push_back(np);
  }
}

static void cabinFields(Game& G, const SurvCabin& C) {
  using S = Survival;
  S& s = *G.surv;
  s.cabinActive = C.active && C.chart == G.W.chart.id;
  s.cabinChart = C.chart;
  s.cabinHouse = C.house;
  s.cabinRoof = C.roof;
  s.cabinRoofShape = C.roofShape;
  s.cabinMask.clear();
  if (C.builder) {
    const auto& mask = C.builder->placedMask();
    for (size_t i = 0; i < mask.size(); i++)
      if (mask[i]) s.cabinMask.push_back(int(i));
  }
}

static void cabinRestore(Game& G) {
  using S = Survival;
  S& s = *G.surv;
  if (s.cabinHouse < 0 || s.cabinChart != G.W.chart.id || s.cabinHouse >= int(s.houses.size())) return;
  if (gSurvCabin.chart == s.cabinChart && gSurvCabin.house == s.cabinHouse && gSurvCabin.builder &&
      gSurvCabin.roof == s.cabinRoof && gSurvCabin.active == s.cabinActive &&
      gSurvCabin.builder->placedCount() == (int)s.cabinMask.size())
    return;
  gSurvCabin = SurvCabin{};
  gSurvCabin.chart = s.cabinChart;
  gSurvCabin.house = s.cabinHouse;
  gSurvCabin.roof = s.cabinRoof;
  gSurvCabin.roofShape = s.cabinRoofShape;
  gSurvCabin.active = s.cabinActive && !s.cabinRoof;
  gSurvCabin.builder = std::make_unique<sandbox::log_cabin::CabinBuilder>(sandbox::log_cabin::CabinSpec{});
  for (int slot : s.cabinMask) {
    const char* why = nullptr;
    gSurvCabin.builder->place(slot, &why);
  }
  for (int n = gSurvCabin.builder->placedCount(); n < int(s.cabinMask.size()); n++) {
    const char* why = nullptr;
    if (!gSurvCabin.builder->placeNext(&why)) break;
  }
  cabinUpdatePieces(G, gSurvCabin);
  cabinFields(G, gSurvCabin);
}

static bool curioCabinUse(Game& G, bool doIt, std::string& words) {
  using S = Survival;
  S& s = *G.surv;
  if (s.have[S::HAMMER] <= 0) return false;
  if (gSurvCabin.active && (gSurvCabin.chart != G.W.chart.id || gSurvCabin.house < 0 || gSurvCabin.house >= int(s.houses.size())))
    gSurvCabin.active = false;
  if (gSurvCabin.active) {
    if (gSurvCabin.roof || !gSurvCabin.builder) {
      gSurvCabin.active = false;
      return false;
    }
    const S::House& h = s.houses[gSurvCabin.house];
    const Vec3 c = G.localOf(h.n, h.y);
    const Vec3 to = G.aimPoint();
    if (std::hypot(to.x - c.x, to.z - c.z) > 5.5f) return false;
    if (gSurvCabin.builder->complete()) {
      int ri = -1;
      for (int shape : { int(S::S_ROOF), int(S::B_THATCH), int(S::B_SHINGLES) }) {
        const int cand = planOf(shape);
        if (cand >= 0 && missing(s, PIECES[cand]).empty()) {
          ri = cand;
          break;
        }
      }
      if (ri < 0) ri = planOf(S::S_ROOF);
      if (ri < 0) return false;
      const std::string no = missing(s, PIECES[ri]);
      const char* label = PIECES[ri].shape == S::B_THATCH ? "thatch roof" : PIECES[ri].shape == S::B_SHINGLES ? "shingle roof" : "log roof";
      words = no.empty() ? std::string("E  put the ") + label + " on the cabin" : no;
      if (doIt && no.empty()) {
        payFor(s, PIECES[ri]);
        S::Piece rp;
        rp.house = gSurvCabin.house;
        rp.shape = PIECES[ri].shape;
        rp.i = 0, rp.j = 0, rp.k = 0, rp.side = 0, rp.half = 0;
        s.pieces.push_back(rp);
        gSurvCabin.roof = true;
        gSurvCabin.roofShape = rp.shape;
        gSurvCabin.active = false;
        cabinFields(G, gSurvCabin);
        G.sound.chop = 0.7f * G.loud();
        G.sound.thud = 0.6f * G.loud();
        G.jerk(0.05f);
        G.tell("The log cabin is roofed. The door opens with E.", 3.f);
      } else if (doIt) G.tell(no.c_str(), 2.5f);
      return true;
    }
    if (s.have[S::LOG] <= 0) {
      words = "You need one more log for the next cabin log";
      return true;
    }
    const int total = gSurvCabin.builder->plan().slotCount();
    words = "E  lay cabin log " + std::to_string(gSurvCabin.builder->placedCount() + 1) + "/" + std::to_string(total) + " (1 log)";
    if (doIt) {
      const char* why = nullptr;
      if (gSurvCabin.builder->placeNext(&why)) {
        s.have[S::LOG]--;
        cabinUpdatePieces(G, gSurvCabin);
        cabinFields(G, gSurvCabin);
        G.sound.chop = 0.5f * G.loud();
        G.sound.thud = 0.35f * G.loud();
        G.jerk(0.03f);
        if (gSurvCabin.builder->complete()) G.tell("The cabin logs are all laid. Put the roof on next.", 3.f);
      } else G.tell(why && *why ? why : "Cannot lay the next log.", 2.5f);
    }
    return true;
  }
  if (s.have[S::LOG] < 4 || G.pitch > -0.2f) return false;
  int lp, lt;
  if (G.lookedAt(lp, lt, 3.2f)) return false;
  S::House h;
  bool fresh = false, fits = false;
  const char* why = nullptr;
  S::Piece p = G.snapped(S::S_FLOOR, h, fresh, fits, why);
  if (!fresh || !fits) return false;
  words = "E  start a log cabin (4 logs: floor and first log)";
  if (!doIt) return true;
  const int fi = planOf(S::S_FLOOR);
  if (fi < 0 || !missing(s, PIECES[fi]).empty()) return false;
  payFor(s, PIECES[fi]);
  s.houses.push_back(h);
  s.pieces.push_back(p);
  gSurvCabin = SurvCabin{};
  gSurvCabin.active = true;
  gSurvCabin.chart = G.W.chart.id;
  gSurvCabin.house = int(s.houses.size()) - 1;
  gSurvCabin.builder = std::make_unique<sandbox::log_cabin::CabinBuilder>(sandbox::log_cabin::CabinSpec{});
  if (gSurvCabin.builder->placeNext(&why)) s.have[S::LOG]--;
  cabinUpdatePieces(G, gSurvCabin);
  cabinFields(G, gSurvCabin);
  G.sound.chop = 0.6f * G.loud();
  G.sound.thud = 0.4f * G.loud();
  G.jerk(0.04f);
  G.tell("You set the floor and lay the first cabin log.", 3.f);
  return true;
}

static bool curioGravelUse(Game& G, bool doIt, std::string& words);

// Dig clay where the continuous clay deposit field has a shallow seam. The legacy river/swamp dig stays as fallback.
static bool curioClayUse(Game& G, bool doIt, std::string& words) {
  using S = Survival;
  S& s = *G.surv;
  if (curioGravelUse(G, doIt, words)) return true;
  if (G.pitch >= -0.6f) return false;
  const Vec3 e = G.eye, d = G.fwd();
  Vec3 hit{};
  bool found = false;
  for (float t = 0.6f; t < 3.2f; t += 0.15f) {
    const Vec3 p = Game::add(e, d, t);
    if (p.y > G.groundAt(p.x, p.z)) continue;
    hit = p;
    found = true;
    break;
  }
  if (!found) return false;
  for (const Game::Near& o : G.near_) {
    if (!o.f) continue;
    const Vec3 p = Game::add(o.p, { 0, 0.08f, 0 });
    if (leng(Game::add(p, e, -1)) > 2.9f) continue;
    const Vec3 ab = Game::add(Game::add(e, d, 3.2f), e, -1), ap = Game::add(p, e, -1);
    const float l2 = ab.x * ab.x + ab.y * ab.y + ab.z * ab.z;
    const float t = std::clamp((ap.x * ab.x + ap.y * ab.y + ap.z * ab.z) / std::max(l2, 1e-6f), 0.f, 1.f);
    const Vec3 q = Game::add(e, ab, t);
    if (leng(Game::add(p, q, -1)) < 0.55f) return false;
  }
  sandbox::AnalyticAdapter world(planet::body);
  sandbox::clay::ClayField field(world, survChartFrame(G), sandbox::activePlanetSeed());
  const sandbox::clay::ClayColumnSample col = field.column(hit.x, hit.z);
  int best = -1;
  for (int i = 0; i < int(sandbox::clay::ClayTypeCount); i++) {
    const auto& L = col.layers[i];
    if (!L.present || L.thicknessM < 0.25 || L.depthBelowSurfaceM > 2.5) continue;
    if (best < 0 || L.thicknessM > col.layers[best].thicknessM) best = i;
  }
  if (best < 0) return false;
  const char* name = sandbox::clay::clayTypeName(static_cast<sandbox::clay::ClayType>(best));
  words = std::string("E  dig clay (") + name + ")";
  if (doIt && s.clayIn <= 0) {
    s.clayIn = 0.8f;
    G.gain(S::CLAY, 1);
    G.jerk(0.04f);
    G.sound.thud = 0.35f * G.loud();
    const std::string msg = std::string("You dig out a lump of ") + name + ".";
    G.tell(msg.c_str(), 2.f);
  }
  return true;
}
// ---- Brick making: items lie in piles on the ground; B combines a matching pile into a brick ----
// The 0.5 m bricks cure in the weather. E picks up a cured brick and keeps it; Q puts the chosen
// carried item (or a stored brick) back on the ground.

enum class SurvRaw : uint8_t {
  Clay = 0,
  Sand,
  Fibre,
  LimestonePowder,
  Gravel,
  Count = 5
};
static constexpr int kSurvRawCount = int(SurvRaw::Count);
static constexpr int kSurvBrickRecipes = 3;

struct SurvBrickRecipe {
  sandbox::homestead::WallMaterialKind kind;
  int need[kSurvRawCount];
  int water;
  float mixRatio;
  const char* name;
};

static const SurvBrickRecipe& survBrickRecipe(int i) {
  static const SurvBrickRecipe R[kSurvBrickRecipes] = {
      { sandbox::homestead::WallMaterialKind::Adobe, { 1, 1, 1, 0, 0 }, 0, 0.20f, "Adobe brick" },
      { sandbox::homestead::WallMaterialKind::Hempcrete, { 0, 0, 1, 1, 0 }, 1, 0.0f, "Hempcrete brick" },
      { sandbox::homestead::WallMaterialKind::Concrete, { 1, 2, 0, 2, 3 }, 0, 0.60f, "Concrete brick" },
  };
  return R[std::clamp(i, 0, kSurvBrickRecipes - 1)];
}

struct SurvPile {
  uint64_t id = 0, chart = 0, seed = 0;
  Vec3 pos{};  // chart-local base centre on the ground
  int count[kSurvRawCount] = {};
  int water = 0;
};

struct SurvBrick {
  uint64_t id = 0, chart = 0, seed = 0;
  Vec3 pos{};  // chart-local base centre on the ground
  sandbox::homestead::Brick brick{};
};

struct SurvLimestone {
  uint64_t key = 0, chart = 0, seed = 0;
  Vec3 pos{};
  float size = 1.0f, turn = 0.0f;
  int left = 0;
  sandbox::homestead::LimestoneKind kind = sandbox::homestead::LimestoneKind::ShelfGrainstone;
};

struct SurvClayState {
  std::vector<SurvPile> piles;
  std::vector<SurvBrick> bricks;
  std::vector<SurvLimestone> lime;
  std::vector<sandbox::homestead::Brick> stored;  // cured bricks taken up with E
  std::unordered_map<uint64_t, int> limeUsed;     // pieces broken from an outcrop, by key
  int powder = 0, gravel = 0;
  int sel = 0;  // 0..4 raw item, 5..7 brick kind
  uint64_t nextId = 1;
  uint64_t seed = ~uint64_t(0);
  double lastLived = -1.0;
  bool tookQ = false;
  uint64_t limeChart = 0, limeSeed = ~uint64_t(0);
  float limeX = 1e9f, limeZ = 1e9f;
};
SurvClayState gSurvClay;

static const char* survRawName(int r) {
  switch (SurvRaw(std::clamp(r, 0, kSurvRawCount - 1))) {
    case SurvRaw::Clay: return "Clay";
    case SurvRaw::Sand: return "Sand";
    case SurvRaw::Fibre: return "Fibre";
    case SurvRaw::LimestonePowder: return "Limestone powder";
    case SurvRaw::Gravel: return "Gravel";
    default: return "Clay";
  }
}

static const char* survBrickKindTitle(sandbox::homestead::WallMaterialKind kind) {
  switch (kind) {
    case sandbox::homestead::WallMaterialKind::Adobe: return "Adobe brick";
    case sandbox::homestead::WallMaterialKind::Hempcrete: return "Hempcrete brick";
    case sandbox::homestead::WallMaterialKind::Concrete: return "Concrete brick";
    default: return "Brick";
  }
}

static int survSelCount() { return kSurvRawCount + kSurvBrickRecipes; }

static int survRawStock(const Game& G, int r) {
  using S = Survival;
  const S& s = *G.surv;
  if (s.creative) return 999;
  switch (SurvRaw(std::clamp(r, 0, kSurvRawCount - 1))) {
    case SurvRaw::Clay: return s.have[S::CLAY];
    case SurvRaw::Sand: return s.have[S::SAND];
    case SurvRaw::Fibre: return s.have[S::FIBRE];
    case SurvRaw::LimestonePowder: return gSurvClay.powder;
    case SurvRaw::Gravel: return gSurvClay.gravel;
    default: return 0;
  }
}

static bool survRawTake(Game& G, int r, int n) {
  using S = Survival;
  S& s = *G.surv;
  if (s.creative) return true;
  if (survRawStock(G, r) < n) return false;
  switch (SurvRaw(std::clamp(r, 0, kSurvRawCount - 1))) {
    case SurvRaw::Clay: s.have[S::CLAY] -= n; break;
    case SurvRaw::Sand: s.have[S::SAND] -= n; break;
    case SurvRaw::Fibre: s.have[S::FIBRE] -= n; break;
    case SurvRaw::LimestonePowder: gSurvClay.powder -= n; break;
    case SurvRaw::Gravel: gSurvClay.gravel -= n; break;
    default: break;
  }
  return true;
}

static int survStoredCount(sandbox::homestead::WallMaterialKind kind) {
  int n = 0;
  for (const sandbox::homestead::Brick& b : gSurvClay.stored)
    if (b.material.kind == kind) n++;
  return n;
}

static int survSelStock(const Game& G, int sel) {
  if (G.surv->creative) return 999;
  if (sel < kSurvRawCount) return survRawStock(G, sel);
  return survStoredCount(survBrickRecipe(sel - kSurvRawCount).kind);
}

static std::string survSelLabel(int sel) {
  if (sel < kSurvRawCount) return survRawName(sel);
  return survBrickRecipe(sel - kSurvRawCount).name;
}

static bool survPileEmpty(const SurvPile& p) {
  if (p.water > 0) return false;
  for (int r = 0; r < kSurvRawCount; r++)
    if (p.count[r] > 0) return false;
  return true;
}

static std::string survPileContents(const SurvPile& p) {
  std::string out;
  for (int r = 0; r < kSurvRawCount; r++) {
    if (!p.count[r]) continue;
    if (!out.empty()) out += ", ";
    out += std::to_string(p.count[r]) + " " + survRawName(r);
  }
  if (p.water > 0) {
    if (!out.empty()) out += ", ";
    out += std::to_string(p.water) + " Water";
  }
  if (out.empty()) out = "empty";
  return out;
}

static int survPileNear(const Game& G, float maxDist) {
  int best = -1;
  float bestD = maxDist;
  for (int i = 0; i < (int)gSurvClay.piles.size(); i++) {
    const SurvPile& p = gSurvClay.piles[i];
    if (p.chart != G.W.chart.id || p.seed != planet::worldSeed) continue;
    if (std::fabs(p.pos.y - G.eye.y) > 2.9f) continue;
    const float d = std::hypot(p.pos.x - G.eye.x, p.pos.z - G.eye.z);
    if (d > bestD) continue;
    bestD = d;
    best = i;
  }
  return best;
}

static bool survPileHasRecipe(const SurvPile& p, int recipe) {
  const SurvBrickRecipe& r = survBrickRecipe(recipe);
  if (p.water < r.water) return false;
  for (int i = 0; i < kSurvRawCount; i++)
    if (p.count[i] < r.need[i]) return false;
  return true;
}

static void survPileConsume(SurvPile& p, int recipe) {
  const SurvBrickRecipe& r = survBrickRecipe(recipe);
  p.water = std::max(0, p.water - r.water);
  for (int i = 0; i < kSurvRawCount; i++) p.count[i] = std::max(0, p.count[i] - r.need[i]);
}

static bool survPileMissing(const SurvPile& p, int recipe, std::string& why) {
  const SurvBrickRecipe& r = survBrickRecipe(recipe);
  why.clear();
  for (int i = 0; i < kSurvRawCount; i++) {
    const int d = r.need[i] - p.count[i];
    if (d <= 0) continue;
    if (!why.empty()) why += ", ";
    why += std::to_string(d) + " " + survRawName(i);
  }
  if (p.water < r.water) {
    if (!why.empty()) why += ", ";
    why += "water (pour from a vessel)";
  }
  return why.empty();
}

static bool survClayGroundAt(const Game& G, Vec3& at) {
  if (G.pitch > -0.15f || G.surv->inCave) return false;
  const Vec3 e = G.eye, d = G.fwd();
  for (float t = 0.7f; t < 2.6f; t += 0.12f) {
    const Vec3 p = Game::add(e, d, t);
    const float g = G.groundAt(p.x, p.z);
    if (p.y <= g + 0.02f) {
      at = { p.x, g + 0.004f, p.z };
      return true;
    }
  }
  return false;
}

static bool survDropGroundAt(const Game& G, Vec3& at) {
  if (survClayGroundAt(G, at)) return true;
  if (G.surv->inCave) return false;
  const Vec3 f = G.fwd();
  const float l = std::hypot(f.x, f.z);
  if (l < 1e-4f) return false;
  const float x = G.eye.x + f.x / l * 1.15f, z = G.eye.z + f.z / l * 1.15f;
  at = { x, G.groundAt(x, z) + 0.004f, z };
  return true;
}

static void survPlaceRawAt(Game& G, int raw, const Vec3& at) {
  int near_ = -1;
  float best = 1.0f;
  for (int i = 0; i < (int)gSurvClay.piles.size(); i++) {
    const SurvPile& p = gSurvClay.piles[i];
    if (p.chart != G.W.chart.id || p.seed != planet::worldSeed) continue;
    if (std::fabs(p.pos.y - at.y) > 1.2f) continue;
    const float d = std::hypot(p.pos.x - at.x, p.pos.z - at.z);
    if (d < best) best = d, near_ = i;
  }
  if (near_ < 0) {
    SurvPile p;
    p.id = gSurvClay.nextId++;
    p.chart = G.W.chart.id;
    p.seed = planet::worldSeed;
    p.pos = at;
    gSurvClay.piles.push_back(p);
    near_ = (int)gSurvClay.piles.size() - 1;
  }
  gSurvClay.piles[near_].count[raw]++;
  G.sound.thud = 0.2f * G.loud();
}

static bool survPlaceStoredBrickAt(Game& G, int recipe, const Vec3& at) {
  using S = Survival;
  S& s = *G.surv;
  const SurvBrickRecipe& r = survBrickRecipe(recipe);
  sandbox::homestead::Brick b;
  if (!s.creative) {
    int pick = -1;
    for (int i = 0; i < (int)gSurvClay.stored.size(); i++)
      if (gSurvClay.stored[i].material.kind == r.kind) {
        pick = i;
        break;
      }
    if (pick < 0) return false;
    b = gSurvClay.stored[pick];
    gSurvClay.stored.erase(gSurvClay.stored.begin() + pick);
  } else {
    b = sandbox::homestead::make_brick(r.kind, r.mixRatio, 0.03f, 1.0f);
  }
  SurvBrick sb;
  sb.id = gSurvClay.nextId++;
  sb.chart = G.W.chart.id;
  sb.seed = planet::worldSeed;
  sb.pos = at;
  sb.brick = b;
  gSurvClay.bricks.push_back(sb);
  G.sound.thud = 0.25f * G.loud();
  return true;
}

static void survTellSel(Game& G) {
  const std::string msg =
      std::string("Place: ") + survSelLabel(gSurvClay.sel) + " (" + std::to_string(survSelStock(G, gSurvClay.sel)) + ")";
  G.tell(msg.c_str(), 2.f);
}

static void survPlaceSelected(Game& G) {
  Vec3 at{};
  if (!survDropGroundAt(G, at)) return;
  if (gSurvClay.sel < kSurvRawCount) {
    const int raw = gSurvClay.sel;
    if (survSelStock(G, gSurvClay.sel) <= 0) {
      const std::string msg = std::string("You have no ") + survRawName(raw) + ".";
      G.tell(msg.c_str(), 1.8f);
      return;
    }
    if (survRawTake(G, raw, 1)) survPlaceRawAt(G, raw, at);
    return;
  }
  const int recipe = gSurvClay.sel - kSurvRawCount;
  if (survSelStock(G, gSurvClay.sel) <= 0) {
    const std::string msg = std::string("You have no cured ") + survBrickRecipe(recipe).name + ".";
    G.tell(msg.c_str(), 2.f);
    return;
  }
  survPlaceStoredBrickAt(G, recipe, at);
}

// B combines the nearest pile when it holds a full recipe. Creative mode makes a brick for nothing.
static bool curioCombinePiles(Game& G) {
  using S = Survival;
  S& s = *G.surv;
  if (s.inCave || menuOpen || editing) return false;
  const int at = survPileNear(G, 3.2f);
  if (at < 0) return false;
  SurvPile& p = gSurvClay.piles[at];
  int pick = -1;
  for (int i = 0; i < kSurvBrickRecipes; i++)
    if (survPileHasRecipe(p, i)) {
      pick = i;
      break;
    }
  if (pick < 0) {
    if (s.creative) {
      pick = gSurvClay.sel >= kSurvRawCount ? gSurvClay.sel - kSurvRawCount : 0;
    } else {
      std::string why, bestWhy;
      int best = 0;
      size_t bestLen = (size_t)-1;
      for (int i = 0; i < kSurvBrickRecipes; i++) {
        survPileMissing(p, i, why);
        if (why.size() < bestLen) bestLen = why.size(), best = i, bestWhy = why;
      }
      const std::string msg = std::string("Not enough for a ") + survBrickRecipe(best).name + ". Need " + bestWhy + ".";
      G.tell(msg.c_str(), 3.f);
      return true;
    }
  }
  const SurvBrickRecipe& r = survBrickRecipe(pick);
  const Vec3 base = p.pos;
  if (!s.creative) survPileConsume(p, pick);
  const bool empty = survPileEmpty(p);
  SurvBrick sb;
  sb.id = gSurvClay.nextId++;
  sb.chart = G.W.chart.id;
  sb.seed = planet::worldSeed;
  const float a = float((sb.id * 2654435761u) % 628u) / 100.f;
  const float rad = 0.14f + 0.06f * float(sb.id % 3u);
  sb.pos = { base.x + std::cos(a) * rad, base.y, base.z + std::sin(a) * rad };
  sb.pos.y = G.groundAt(sb.pos.x, sb.pos.z) + 0.004f;
  sb.brick = sandbox::homestead::make_brick(r.kind, r.mixRatio, 0.65f, 0.0f);
  gSurvClay.bricks.push_back(sb);
  if (!s.creative && empty) gSurvClay.piles.erase(gSurvClay.piles.begin() + at);
  G.sound.thud = 0.45f * G.loud();
  G.jerk(0.02f);
  const std::string msg = std::string("You make a 0.5 m ") + sandbox::homestead::wall_material_name(r.kind) +
                          " brick. Leave it to cure.";
  G.tell(msg.c_str(), 3.f);
  return true;
}

// Q places the chosen item on the floor; R chooses what Q places (with an empty hand).
static void curioClayControls(Game& G, float dt, const Input& mine) {
  using S = Survival;
  S& s = *G.surv;
  (void)dt;
  gSurvClay.tookQ = false;
  const bool live = !menuOpen && !editing && !G.cine && !s.inCave;
  if (!live || s.building >= 0 || s.making >= 0 || s.hand >= 0) return;
  if (mine.hit['R']) {
    gSurvClay.sel = (gSurvClay.sel + 1) % survSelCount();
    survTellSel(G);
    return;
  }
  if (mine.hit['Q']) {
    survPlaceSelected(G);
    gSurvClay.tookQ = true;
  }
}

static bool curioClayTookQ() { return gSurvClay.tookQ; }

// E on gravel ground: a small shovel-less dig, like sand.
static bool curioGravelUse(Game& G, bool doIt, std::string& words) {
  using S = Survival;
  S& s = *G.surv;
  if (G.pitch > -0.6f || G.footing() != synth::Steps::GRAVEL) return false;
  words = "E  dig gravel";
  if (doIt && s.clayIn <= 0) {
    s.clayIn = 0.6f;
    gSurvClay.gravel++;
    G.jerk(0.03f);
    G.sound.rock = 0.3f * G.loud();
    const std::string msg = std::string("+1 Gravel (") + std::to_string(gSurvClay.gravel) + ")";
    G.tell(msg.c_str(), 2.f);
  }
  return true;
}

// ---- Limestone outcrops ----
// Natural limestone is mostly shallow warm marine carbonate (shelves, reefs, lagoons, ooid shoals) within
// about 40 degrees of the equator, away from muddy river mouths. Small tufa/travertine deposits form at
// freshwater springs, lake shores and marshes. The fields in LimestoneDepositType hold these settings.

static uint64_t survMix64(uint64_t h) {
  h ^= h >> 30;
  h *= 0xbf58476d1ce4e5b9ull;
  h ^= h >> 27;
  h *= 0x94d049bb133111ebull;
  h ^= h >> 31;
  return h;
}

static uint64_t survLimeHash(int ix, int iz, uint64_t seed) {
  const uint64_t h = seed ^ (uint64_t(uint32_t(ix)) * 0x9e3779b97f4a7c15ull) ^
                     (uint64_t(uint32_t(iz)) * 0xc2b2ae3d27d4eb4full);
  return survMix64(h);
}

static double survUnit(uint64_t h, int k) {
  const uint64_t v = survMix64(h ^ (uint64_t(k + 1) * 0x9e3779b97f4a7c15ull));
  return double(v >> 11) * (1.0 / 9007199254740992.0);
}

static void survLimeAround(Game& G) {
  using sandbox::homestead::LimestoneKind;
  using sandbox::homestead::limestoneDepositType;
  gSurvClay.lime.clear();
  gSurvClay.limeChart = G.W.chart.id;
  gSurvClay.limeSeed = planet::worldSeed;
  gSurvClay.limeX = G.eye.x;
  gSurvClay.limeZ = G.eye.z;
  if (G.surv->inCave) return;
  static constexpr float kCell = 8.0f, kRadius = 42.0f;
  const int r = int(std::ceil(kRadius / kCell));
  const int cx = (int)std::floor(G.eye.x / kCell), cz = (int)std::floor(G.eye.z / kCell);
  auto slopeAt = [&](float x, float z) {
    const float h0 = G.groundAt(x, z), hx = G.groundAt(x + 1.2f, z), hz = G.groundAt(x, z + 1.2f);
    return std::hypot(hx - h0, hz - h0) / 1.2f;
  };
  for (int dz = -r; dz <= r; dz++)
    for (int dx = -r; dx <= r; dx++) {
      const int ix = cx + dx, iz = cz + dz;
      const uint64_t h = survLimeHash(ix, iz, planet::worldSeed);
      const float x = (ix + 0.15f + 0.70f * float(survUnit(h, 0))) * kCell;
      const float z = (iz + 0.15f + 0.70f * float(survUnit(h, 1))) * kCell;
      if (std::hypot(x - G.eye.x, z - G.eye.z) > kRadius) continue;
      const double roll = survUnit(h, 2);
      if (roll > 0.24) continue;  // most cells have no outcrop
      const planet::D3 n = G.W.chart.dir(x, z);
      const double y = planet::height(n, true);
      if (!(y > 0.4 && y < 60.0)) continue;
      const double lat = std::fabs(n.y);
      const bool warm = planet::clime(n).cold < 0.5 && lat <= 0.643;  // within about 40 degrees
      planet::D3 grad;
      const double v = planet::noise(21, n, &grad);
      const double away = planet::R * std::fabs(v) / std::max(std::sqrt(planet::dot(grad, grad)), 1.0);
      const bool nearRiver = planet::riverGate(n) > 0.5 && away < 14.0;
      if (nearRiver) continue;
      const double slope = slopeAt(x, z);
      LimestoneKind kind;
      bool made = false;
      if (warm) {
        const int pickT = int(survUnit(h, 3) * 3.0);
        const LimestoneKind marine[3] = { LimestoneKind::ShelfGrainstone, LimestoneKind::ReefTalus,
                                          LimestoneKind::LagoonalMud };
        kind = marine[std::clamp(pickT, 0, 2)];
        const auto& t = limestoneDepositType(kind);
        if (y >= t.minHeightM && y <= t.maxHeightM && lat <= t.maxAbsLatDeg * 0.0174532925 && slope <= t.maxSlopeDeg * 0.0174532925 && roll < 0.16)
          made = true;
      }
      if (!made) {
        kind = LimestoneKind::TufaTravertine;
        const auto& t = limestoneDepositType(kind);
        const bool wet = planet::swamp(n, 99) > 0.35 || planet::oasis(n) > 0.55;
        if (wet && y >= t.minHeightM && y <= t.maxHeightM && lat <= t.maxAbsLatDeg * 0.0174532925 &&
            slope <= t.maxSlopeDeg * 0.0174532925 && roll < 0.12)
          made = true;
      }
      if (!made) continue;
      const uint64_t key = survMix64(h ^ (uint64_t(G.W.chart.id) * 0xc2b2ae3d27d4eb4full));
      const int total = 6 + int(survUnit(h, 4) * 5.0);
      const auto it = gSurvClay.limeUsed.find(key);
      const int used = it == gSurvClay.limeUsed.end() ? 0 : it->second;
      if (used >= total) continue;
      SurvLimestone rock;
      rock.key = key;
      rock.chart = G.W.chart.id;
      rock.seed = planet::worldSeed;
      rock.pos = { x, G.groundAt(x, z) + 0.02f, z };
      rock.size = 0.8f + 0.45f * float(survUnit(h, 5));
      rock.turn = float(survUnit(h, 6) * 6.2831853);
      rock.left = total - used;
      rock.kind = kind;
      gSurvClay.lime.push_back(rock);
    }
}

static int survLimeLookedAt(const Game& G) {
  static constexpr float kReach = 3.2f;
  int best = -1;
  float bestMiss = 1e9f;
  const Vec3 e = G.eye, d = G.fwd();
  const float dd = dot(d, d);
  if (dd <= 1e-9f) return -1;
  for (int i = 0; i < (int)gSurvClay.lime.size(); i++) {
    const SurvLimestone& r = gSurvClay.lime[i];
    if (r.chart != G.W.chart.id || r.seed != planet::worldSeed) continue;
    const Vec3 c{ r.pos.x, r.pos.y + 0.22f * r.size, r.pos.z };
    const Vec3 rel = Game::add(c, e, -1);
    const float dist = leng(rel);
    const float t = std::clamp(dot(rel, d) / dd, 0.f, kReach + 0.5f);
    const Vec3 q = Game::add(e, d, t);
    const float miss = leng(Game::add(q, c, -1));
    if (dist > kReach + 0.5f || t < 0.1f) continue;
    if (miss > std::max(0.18f, r.size * 0.45f + 0.12f)) continue;
    if (miss < bestMiss) bestMiss = miss, best = i;
  }
  return best;
}

static int survBrickLookedAt(const Game& G) {
  static constexpr float kReach = 3.2f;
  int best = -1;
  float bestMiss = 1e9f;
  const Vec3 e = G.eye, d = G.fwd();
  const float dd = dot(d, d);
  if (dd <= 1e-9f) return -1;
  for (int i = 0; i < (int)gSurvClay.bricks.size(); i++) {
    const SurvBrick& sb = gSurvClay.bricks[i];
    if (sb.chart != G.W.chart.id || sb.seed != planet::worldSeed) continue;
    const Vec3 c{ sb.pos.x, sb.pos.y + sb.brick.height_m * 0.5f, sb.pos.z };
    const Vec3 rel = Game::add(c, e, -1);
    const float dist = leng(rel);
    const float t = std::clamp(dot(rel, d) / dd, 0.f, kReach + 0.5f);
    const Vec3 q = Game::add(e, d, t);
    const float miss = leng(Game::add(q, c, -1));
    if (dist > kReach + 0.5f || t < 0.1f) continue;
    if (miss > std::max(0.12f, sb.brick.length_m * 0.5f + 0.08f)) continue;
    if (miss < bestMiss) bestMiss = miss, best = i;
  }
  return best;
}

static bool curioBrickUse(Game& G, bool doIt, std::string& words) {
  const int at = survBrickLookedAt(G);
  if (at < 0) return false;
  SurvBrick& sb = gSurvClay.bricks[at];
  const sandbox::homestead::Brick& b = sb.brick;
  const int pct = int(std::clamp(b.cure_fraction, 0.f, 1.f) * 100.f + 0.5f);
  const char* title = survBrickKindTitle(b.material.kind);
  char buf[160];
  if (b.cure_fraction < 0.99f) {
    if (b.material.kind == sandbox::homestead::WallMaterialKind::Concrete)
      snprintf(buf, sizeof buf, "%s (0.5 m): cured %d%%. It hardens in wet air.", title, pct);
    else if (b.material.kind == sandbox::homestead::WallMaterialKind::Hempcrete)
      snprintf(buf, sizeof buf, "%s (0.5 m): cured %d%%. It hardens in air.", title, pct);
    else
      snprintf(buf, sizeof buf, "%s (0.5 m): cured %d%%. It dries in air and softens in rain.", title, pct);
    words = buf;
    if (doIt) G.tell("Let the brick cure first.", 2.f);
    return true;
  }
  words = std::string("E  pick up the ") + title;
  if (doIt) {
    gSurvClay.stored.push_back(b);
    gSurvClay.bricks.erase(gSurvClay.bricks.begin() + at);
    G.sound.thud = 0.3f * G.loud();
    const std::string msg = std::string("You pick up the ") + title + ".";
    G.tell(msg.c_str(), 2.f);
  }
  return true;
}

static bool curioLimestoneUse(Game& G, bool doIt, std::string& words) {
  using S = Survival;
  const int at = survLimeLookedAt(G);
  if (at < 0) return false;
  SurvLimestone& r = gSurvClay.lime[at];
  S& s = *G.surv;
  const bool pick = s.hand >= 0 && S::tool(s.hand).mine > 0;
  const auto& type = sandbox::homestead::limestoneDepositType(r.kind);
  if (!pick) {
    words = std::string(type.name) + " outcrop. A pickaxe breaks it into powder";
    return true;
  }
  words = std::string("E  break ") + type.name + " into powder";
  if (doIt) {
    gSurvClay.powder++;
    gSurvClay.limeUsed[r.key]++;
    r.left--;
    G.jerk(0.03f);
    G.sound.rock = 0.55f * G.loud();
    const std::string msg = std::string("+1 Limestone powder (") + std::to_string(gSurvClay.powder) + ")";
    G.tell(msg.c_str(), 2.f);
    if (r.left <= 0) gSurvClay.lime.erase(gSurvClay.lime.begin() + at);
  }
  return true;
}

static bool survIsVesselShape(int shape) {
  using S = Survival;
  return shape == S::H_JUG || shape == S::H_BOWL || shape == S::H_CUPS || shape == S::H_POT;
}

static const char* survVesselName(int shape) {
  using S = Survival;
  switch (shape) {
    case S::H_JUG: return "jug";
    case S::H_BOWL: return "bowl";
    case S::H_CUPS: return "clay cup";
    case S::H_POT: return "pot";
    default: return "vessel";
  }
}

static bool curioVesselUse(Game& G, Survival::Thing& t, bool doIt, std::string& words) {
  if (!survIsVesselShape(t.shape)) return false;
  const char* name = survVesselName(t.shape);
  if (t.a) {
    const int at = survPileNear(G, 3.4f);
    if (at < 0) {
      words = std::string("Full ") + name + ". Bring it to the pile and press E to pour";
      return true;
    }
    SurvPile& p = gSurvClay.piles[at];
    words = std::string("E  pour water from the ") + name + " on the pile";
    if (doIt) {
      p.water++;
      t.a = 0;
      G.sound.splash = 0.4f * G.loud();
      const std::string msg = std::string("You pour water on the pile (") + std::to_string(p.water) + " water).";
      G.tell(msg.c_str(), 2.4f);
    }
    return true;
  }
  const float* w = G.beach.stateAt(9);
  if (w[3] > 0.f && std::hypot(w[0] - G.eye.x, w[2] - G.eye.z) < 2.8f) {
    words = std::string("E  fill the ") + name + " with water";
    if (doIt) {
      t.a = 1;
      G.sound.splash = 0.35f * G.loud();
      const std::string msg = std::string("The ") + name + " is full of water.";
      G.tell(msg.c_str(), 2.f);
    }
    return true;
  }
  return false;
}

static void curioClayHousekeeping(Game& G, float dt) {
  using S = Survival;
  const S& s = *G.surv;
  if (gSurvClay.seed != planet::worldSeed || s.lived + 1e-3 < gSurvClay.lastLived) {
    gSurvClay = SurvClayState{};
    gSurvClay.seed = planet::worldSeed;
  }
  gSurvClay.seed = planet::worldSeed;
  gSurvClay.lastLived = s.lived;
  const float step = std::clamp(dt, 0.f, 0.5f);
  if (step <= 0.f) return;
  const double height = std::max(0.0, double(G.eye.y + G.W.datum));
  const float temp = G.airTempC(G.under(), height);
  const float rain = std::clamp(G.sky.rain, 0.f, 1.f);
  for (SurvBrick& sb : gSurvClay.bricks) {
    if (sb.chart != G.W.chart.id || sb.seed != planet::worldSeed) continue;
    const float shelter = G.coveredAt(sb.pos) ? 1.f : 0.f;
    sandbox::homestead::advance_brick_cure(sb.brick, temp, rain, shelter, double(step));
  }
  if (s.inCave) {
    if (!gSurvClay.lime.empty() || gSurvClay.limeChart != 0) {
      gSurvClay.lime.clear();
      gSurvClay.limeChart = 0;
    }
    return;
  }
  if (gSurvClay.limeChart != G.W.chart.id || gSurvClay.limeSeed != planet::worldSeed ||
      std::hypot(G.eye.x - gSurvClay.limeX, G.eye.z - gSurvClay.limeZ) > 5.f)
    survLimeAround(G);
}

static void curioClayPrompt(Game& G, std::string& prompt) {
  using S = Survival;
  const S& s = *G.surv;
  if (s.inCave || s.building >= 0 || s.making >= 0) return;
  const int pileIdx = survPileNear(G, 3.2f);
  Vec3 ground{};
  const bool onGround = survClayGroundAt(G, ground);
  std::string line;
  if (pileIdx >= 0) {
    const SurvPile& p = gSurvClay.piles[pileIdx];
    int pick = -1;
    for (int i = 0; i < kSurvBrickRecipes; i++)
      if (survPileHasRecipe(p, i)) {
        pick = i;
        break;
      }
    if (pick >= 0) {
      line = std::string("B  make ") + survBrickRecipe(pick).name + (s.creative ? " (free in creative)" : "");
    } else if (s.creative) {
      const int k = gSurvClay.sel >= kSurvRawCount ? gSurvClay.sel - kSurvRawCount : 0;
      line = std::string("B  make ") + survBrickRecipe(k).name + " (free in creative)";
    } else {
      std::string why, bestWhy;
      int best = 0;
      size_t bestLen = (size_t)-1;
      for (int i = 0; i < kSurvBrickRecipes; i++) {
        survPileMissing(p, i, why);
        if (why.size() < bestLen) bestLen = why.size(), best = i, bestWhy = why;
      }
      line = std::string("B  ") + survBrickRecipe(best).name + " needs " + bestWhy;
    }
    line += "   Pile: " + survPileContents(p);
  }
  if (s.hand < 0 && (onGround || pileIdx >= 0 || prompt.empty())) {
    if (!line.empty()) line += "   ";
    line += "Q  place " + survSelLabel(gSurvClay.sel) + " (" + std::to_string(survSelStock(G, gSurvClay.sel)) + ")";
    line += "   R  choose";
  }
  if (line.empty()) return;
  if (!prompt.empty()) prompt += "   ";
  prompt += line;
}

// ---- local sliding snow track patch around the player ----
// Only the deformation lives here: snow_depth comes from the elevation/weather snow formula and the base planet
// surface is never changed. The patch scrolls in whole texels as the player walks.
static float curioSnowDepthAt(Game& G, float x, float z) {
  if ((G.surv && G.surv->inCave) || planet::body || G.bubble || planet::columnWorld()) return 0.f;
  const planet::D3 n = G.W.chart.dir(x, z);
  const double h = std::max(0.0, double(G.groundAt(x, z)) + G.W.datum);
  const float temp = G.airTempC(n, h);
  const float frost = float(sandbox::seasons::snowFraction(temp));
  if (frost <= 0.01f) return 0.f;
  const float cold = std::clamp((4.f - temp) / 12.f, 0.f, 1.f);
  return frost * (0.10f + 0.34f * cold);
}

static void curioSnowTick(Game& G, float dt) {
  if (G.surv && G.surv->inCave) {
    G.snowDepthHere = 0.f;
    return;
  }
  gSnowTracks.recenter({ G.eye.x, G.eye.z });
  const float snowDepth = curioSnowDepthAt(G, G.eye.x, G.eye.z);
  G.snowDepthHere = snowDepth;
  if (snowDepth <= 0.01f) return;
  const double height = std::max(0.0, double(G.eye.y + G.W.datum));
  const float frost = float(sandbox::seasons::snowFraction(G.airTempC(G.under(), height)));
  const float snowfallRate = 0.035f * frost * std::clamp(G.sky.rain, 0.f, 1.f);
  if (snowfallRate > 1e-4f) gSnowTracks.relax_snowfall(std::clamp(dt, 0.f, 0.25f), snowfallRate);
  if (G.stamp && !G.fly && !G.airborne && G.footing() == synth::Steps::SNOW) {
    sandbox::snow::Vec2 dir{ G.vel.x, G.vel.z };
    float len = std::hypot(dir.x, dir.z);
    if (len < 0.05f) {
      dir = { std::sin(G.yaw), std::cos(G.yaw) };
      len = 1.f;
    }
    dir.x /= len;
    dir.z /= len;
    const Vec3 r = G.right();
    const float side = G.leftFoot ? 0.11f : -0.11f;
    const float fx = G.eye.x - r.x * side, fz = G.eye.z - r.z * side;
    const float area = G.surv && G.surv->creative ? sandbox::snow::kFootCreativeAreaM2 : sandbox::snow::kFootAreaM2;
    const float rho = sandbox::snow::snow_density_kg_m3(G.windy(), 3.f);
    gSnowTracks.stamp_contact({ fx, fz }, dir, sandbox::snow::kFootHalfLen, sandbox::snow::kFootHalfWidth, snowDepth,
                              sandbox::snow::kRiderWeightN, area, rho, sandbox::snow::kFootPackRatio);
  }
}

// ---- indoor microclimate: nearby formed bricks set the shelter wall state ----

struct SurvShelterClimate {
  sandbox::homestead::RoomClimate room{};
  sandbox::homestead::WallState wall{};
  uint64_t chart = 0;
  uint64_t seed = ~uint64_t(0);
  double lastLived = -1.0;
  Vec3 anchor{};
  bool hasRoom = false;
  bool indoors = false;
  bool usedBricks = false;
  int brickCount = 0;
};
SurvShelterClimate gSurvClimate;

static float survClimateMixRatio(sandbox::homestead::WallMaterialKind kind) {
  if (kind == sandbox::homestead::WallMaterialKind::Adobe) return 0.20f;
  if (kind == sandbox::homestead::WallMaterialKind::Concrete) return 0.60f;
  return 0.0f;
}

static bool survClimateWallFromBricks(const Game& G, Vec3 at) {
  int count[4] = {};
  float width[4] = {}, moisture[4] = {}, cure[4] = {}, erosion[4] = {};
  for (const SurvBrick& sb : gSurvClay.bricks) {
    if (sb.chart != G.W.chart.id || sb.seed != planet::worldSeed) continue;
    if (std::fabs(sb.pos.y - at.y) > 5.f) continue;
    if (std::hypot(sb.pos.x - at.x, sb.pos.z - at.z) > 8.f) continue;
    const int k = int(sb.brick.material.kind);
    if (k < 0 || k >= 4) continue;
    count[k]++;
    width[k] += sb.brick.width_m;
    moisture[k] += sb.brick.moisture;
    cure[k] += sb.brick.cure_fraction;
    erosion[k] += sb.brick.rain_erosion;
  }
  int best = -1;
  for (int k = 0; k < 4; k++)
    if (count[k] > 0 && (best < 0 || count[k] > count[best])) best = k;
  if (best < 0) return false;
  const float n = float(count[best]);
  const auto kind = static_cast<sandbox::homestead::WallMaterialKind>(best);
  // One brick width makes one wall leaf; four or more bricks can make a second, thicker leaf.
  const float layers = count[best] >= 4 ? 2.0f : 1.0f;
  const float thickness = std::clamp((width[best] / n) * layers, 0.10f, 0.45f);
  gSurvClimate.wall = sandbox::homestead::make_wall_state(kind, survClimateMixRatio(kind), thickness, moisture[best] / n);
  gSurvClimate.wall.cure_fraction = std::clamp(cure[best] / n, 0.f, 1.f);
  gSurvClimate.wall.rain_erosion = std::clamp(erosion[best] / n, 0.f, 1.f);
  gSurvClimate.usedBricks = true;
  gSurvClimate.brickCount = count[best];
  return true;
}

static float survClimateHeating(const Game& G) {
  const Survival& s = *G.surv;
  if (G.homeWarm) return 1800.0f;
  for (const Survival::Fire& f : s.fires) {
    if (f.left <= 0) continue;
    const Vec3 p = G.localOf(f.n, f.y);
    if (std::hypot(p.x - G.eye.x, p.y - G.eye.y + 1.f, p.z - G.eye.z) < 4.f) return 1800.0f;
  }
  return 0.0f;
}

static void curioClimateTick(Game& G, float dt) {
  using S = Survival;
  S& s = *G.surv;
  const double height = std::max(0.0, double(G.eye.y + G.W.datum));
  const float outside = G.airTempC(G.under(), height);
  if (gSurvClimate.seed != planet::worldSeed || gSurvClimate.chart != G.W.chart.id ||
      s.lived + 1e-3 < gSurvClimate.lastLived) {
    gSurvClimate = SurvShelterClimate{};
    gSurvClimate.room.air_temp_c = outside;
    gSurvClimate.room.volume_m3 = 36.0f;
    gSurvClimate.room.wall_area_m2 = 24.0f;
    gSurvClimate.room.air_changes_per_hour = 0.35f;
    gSurvClimate.room.wall_mass_share = 0.02f;
    gSurvClimate.wall = sandbox::homestead::make_wall_state(sandbox::homestead::WallMaterialKind::WattleAndDaub,
                                                            0.0f, 0.12f, 0.15f);
    gSurvClimate.wall.cure_fraction = 1.0f;
    gSurvClimate.chart = G.W.chart.id;
    gSurvClimate.seed = planet::worldSeed;
  }
  gSurvClimate.lastLived = s.lived;
  const bool indoors = G.beach.indoors && !s.inCave;
  if (indoors) {
    gSurvClimate.anchor = G.eye;
    gSurvClimate.hasRoom = true;
    if (!survClimateWallFromBricks(G, gSurvClimate.anchor)) {
      gSurvClimate.wall = sandbox::homestead::make_wall_state(sandbox::homestead::WallMaterialKind::WattleAndDaub,
                                                              0.0f, 0.12f, 0.15f);
      gSurvClimate.wall.cure_fraction = 1.0f;
      gSurvClimate.usedBricks = false;
      gSurvClimate.brickCount = 0;
    }
    gSurvClimate.room.heating_w = survClimateHeating(G);
    gSurvClimate.room.solar_gain_w = 0.0f;
    sandbox::homestead::step_indoor_microclimate(gSurvClimate.room, gSurvClimate.wall, outside, double(dt));
    // Cold rooms pull warmth down; warm rooms add warmth. 15 C is the neutral point of this correction.
    if (dt > 0.0f) {
      s.warmth += dt * (gSurvClimate.room.air_temp_c - 15.0f) / 600.0f;
      s.warmth = std::clamp(s.warmth, 0.f, 1.f);
    }
    gSurvClimate.indoors = true;
  } else {
    gSurvClimate.indoors = false;
    gSurvClimate.room.heating_w = 0.0f;
    if (gSurvClimate.hasRoom && std::hypot(G.eye.x - gSurvClimate.anchor.x, G.eye.z - gSurvClimate.anchor.z) < 10.f) {
      sandbox::homestead::step_indoor_microclimate(gSurvClimate.room, gSurvClimate.wall, outside, double(dt));
    } else {
      gSurvClimate.hasRoom = false;
      gSurvClimate.room.air_temp_c = outside;
    }
  }
}

static void curioClimatePrompt(Game& G, std::string& prompt) {
  if (!gSurvClimate.indoors) return;
  char buf[64];
  const char* wall = gSurvClimate.usedBricks
                         ? sandbox::homestead::wall_material_name(gSurvClimate.wall.material.kind)
                         : "daub";
  snprintf(buf, sizeof buf, "Room %.0f C (%s)", gSurvClimate.room.air_temp_c, wall);
  if (!prompt.empty()) prompt += "   ";
  prompt += buf;
}

}  // namespace

// ---- what E does with them

bool Game::curioUse(bool doIt, std::string& words) {
  using S = Survival;
  S& s = *surv;
  if (s.inCave || seat >= 0 || s.building >= 0) return false;
  int piece, thing;
  const bool seen = lookedAt(piece, thing, 3.2f);
  if (seen && thing >= 0 && survIsVesselShape(s.things[thing].shape)) {
    if (curioVesselUse(*this, s.things[thing], doIt, words)) return true;
  }
  if (!seen || thing < 0 || !isCurio(s.things[thing].shape)) {
    if (seen) return false;  // a piece or another thing: build/home/reach handle it
    if (gSurvCabin.active && curioCabinUse(*this, doIt, words)) return true;
    if (curioRaftUse(*this, doIt, words)) return true;
    if (curioBrickUse(*this, doIt, words)) return true;
    if (curioLimestoneUse(*this, doIt, words)) return true;
    if (curioClayUse(*this, doIt, words)) return true;
    if (curioCabinUse(*this, doIt, words)) return true;
    return false;
  }
  S::Thing& t = s.things[thing];
  Vec3 at;
  float turn;
  thingAt(t, at, turn);
  auto num = [](float v) { return std::to_string((int)std::lround(v)); };
  switch (t.shape) {
    case S::B_RAINCATCH: {
      const bool covered = underEave(*this, t), rains = sky.rain > 0.05f;
      const int cups = int(t.how * 8 + 0.001f);
      if (!cups)
        words = !covered ? "Empty, and no tarp edge above it: it will not fill"
                : rains  ? "Filling: " + num(t.how * 100) + " %"
                         : "Empty. It fills when rain runs off the tarp";
      else if (s.drink > 0.98f && !s.creative) words = "Water for later: " + std::to_string(cups) + " drinks. You are not thirsty";
      else {
        words = "E  drink rain water (" + std::to_string(cups) + " left)";
        if (doIt) t.how = std::max(0.f, t.how - 0.125f), drinkUp();
      }
      return true;
    }
    case S::B_SNARE: {
      const char* why = snareIdle(*this, t);
      if (t.a) {
        words = "E  take the hare and set the snare again";
        if (doIt) gain(S::MEAT, 1), gain(S::HIDE, 1), t.a = 0, t.t = 0, sound.creak = 0.2f * loud();
      } else words = *why ? why : "Set. Leave it alone for some minutes, or a night";
      return true;
    }
    case S::B_GRINDSTONE: {
      if (!blade(s.hand)) {
        words = "Hold a knife, an axe, a pickaxe, a spear or a sword to sharpen it";
        return true;
      }
      const std::string name = S::nameOf(s.hand);
      const int left = s.keen[s.hand];
      if (left > S::KEEN * 3 / 4) words = name + " is sharp: " + std::to_string(left) + " good blows";
      else {
        words = "E  sharpen: " + name;
        if (doIt) {
          s.keen[s.hand] = S::KEEN;
          swings[thingKey(t)].speed = 22;
          sound.rock = 0.25f * loud();
          tell((name + ": sharp for sixty blows").c_str(), 2.5f);
        }
      }
      return true;
    }
    case S::B_CAIRN: {
      words = t.a ? "E  show this cairn from far off" : "E  stop showing this cairn from far off";
      if (doIt) t.a = !t.a, sound.thud = 0.15f * loud();
      return true;
    }
    case S::B_TRIPOD: {
      S::Fire* f = fireUnder(*this, t);
      const bool burns = f && f->left > 0;
      if (f && f->coal) return false;  // the fire has charcoal to give first
      if (t.b) {
        words = "E  take the roast meat (" + std::to_string(t.b) + ")";
        if (doIt) gain(S::ROAST, t.b), t.b = 0;
      } else if (!burns) {
        if (!f) words = "There is no fire under it";
        else if (s.have[S::STICK] > 1) {
          words = "E  put wood on the fire";
          if (doIt) s.have[S::STICK] -= 2, f->left = std::max(f->left, 0.f) + 240, sound.thud = 0.2f * loud();
        } else words = "The fire is out. It wants two sticks";
      } else if (t.a) words = "Roasting " + std::to_string(t.a) + ": " + num(100 * t.t / TRIPOD_TIME) + " %";
      else if (s.have[S::MEAT]) {
        const int n = std::min(3, s.have[S::MEAT]);
        words = "E  hang up " + std::to_string(n) + " raw meat";
        if (doIt) s.have[S::MEAT] -= n, t.a = n, t.t = 0, sound.creak = 0.2f * loud();
      } else return false;  // nothing to hang: the words of the fire serve
      return true;
    }
    case S::B_HARP: {
      int string;
      float hz, much;
      const float v = gust();
      harpNote(v, string, hz, much);
      words = much > 0 ? "The harp sings at " + num(hz) + " Hz: a wind of " + num(v) + " m/s"
                       : "Still. No string stirs in less than 2 m/s of wind";
      return true;
    }
    case S::B_SEISMO: {
      if (t.t < 5) words = "It hangs still and has written nothing down";
      else {
        const float a = t.how * 6.2831853f;
        words = "E  wipe the tray. Strongest shock: " + num(t.t) + " mm of swing, from the " +
                bearingWord(std::sin(a), std::cos(a)) + " (" + std::to_string(t.a) + " felt)";
        if (doIt) t.t = t.how = 0, t.a = 0, sound.creak = 0.15f * loud();
      }
      return true;
    }
    case S::B_SUNDIAL: {
      const Vec3 p = skyAxis(), noon = unit(add({ 0, 1, 0 }, p, -p.y)), side = cross(p, noon), sun = sunLocal(*this, sunAngle);
      if (sun.y < 0.04f) words = "The sun is down: the dial says nothing";
      else if (sky.gloom > 0.5f) words = "No shadow under this cloud";
      else {
        const Vec3 later = sunLocal(*this, sunAngle + 0.01f);
        const float h = std::atan2(dot(sun, side), dot(sun, noon)), h1 = std::atan2(dot(later, side), dot(later, noon));
        const float hour = 12 + (std::remainder(h1 - h, 6.2831853f) > 0 ? h : -h) * 12 / 3.14159265f;
        const int whole = ((int)std::lround(hour) + 24) % 24;
        words = whole == 12 ? "The shadow lies on the red line: noon"
                            : "The shadow says about " + std::to_string((whole + 11) % 12 + 1) +
                                  (whole < 12 ? " in the morning" : " in the afternoon");
      }
      return true;
    }
    case S::B_GLASSJAR: {
      const int want = std::clamp((int)set_[Settings::WEATHER], 0, 4);
      const float p = glassPressure(), d = AIR[weatherNext] - AIR[kind];
      const bool wet = kind >= 3, wetNext = weatherNext >= 3;
      words = num(p) + " hPa. ";
      if (want || std::fabs(d) < 1) words += wet ? "The water stands high: the rain stays" : "The water is still: the weather holds";
      else if (d < 0)
        words += wetNext && !wet ? "The water climbs: rain in about " + num(std::max(5.f, (float)skyFor)) + " s"
                                 : std::string(wet ? "The water climbs: it will rain harder" : "The water climbs a little: cloud is coming");
      else words += wet && !wetNext ? "The water sinks: the rain ends in about " + num(std::max(5.f, (float)skyFor)) + " s"
                                    : std::string(wet ? "The water sinks a little: the rain eases" : "The water sinks: clearer weather");
      return true;
    }
    case S::B_LODESTONE: {
      if (const planet::D3* n = hollowNear(t)) {
        const Vec3 to = localOf(*n, float(at.y + W.datum));
        const float far_ = std::hypot(to.x - at.x, to.z - at.z);
        words = "The red end leans " + bearingWord(to.x - at.x, to.z - at.z) + ": a hollow about " +
                num(std::max(1.f, std::round(far_ / 10)) * 10) + " m that way";
      } else words = "No hollow within 900 m pulls at it. It settles to the north";
      return true;
    }
  }
  return false;
}

// ---- once a frame

// a blast somewhere: what the ground carries to each pendulum falls off with the way
void Game::shockFelt(Vec3 p, float strength) {
  using S = Survival;
  for (S::Thing& t : surv->things) {
    if (t.shape != S::B_SEISMO) continue;
    Vec3 at;
    float turn;
    thingAt(t, at, turn);
    const float far_ = std::hypot(p.x - at.x, p.y - at.y, p.z - at.z);
    if (far_ > 400) continue;
    const float kick = 1.4f * std::sqrt(std::max(0.f, strength)) / (1 + std::pow(far_ / 25, 1.5f));
    if (kick < 0.02f) continue;
    Swing& w = swings[thingKey(t)];
    w.speed += w.speed < 0 ? -kick : kick;
    const float expect = std::min(720.f, kick / 3.5f * 800);  // the swing it will reach, mm
    if (expect > t.t) t.how = std::fmod(std::atan2(p.x - at.x, p.z - at.z) / 6.2831853f + 1, 1.f);
    t.a = std::min(99, t.a + 1);
  }
}

void Game::curioTick(float dt) {
  using S = Survival;
  S& s = *surv;
  // Restore the camera before cave walking runs (caveOn runs after survive in moving.inc).
  if (s.inCave && gSurvCrawl.applied > 0.f) {
    s.caveEye.y += gSurvCrawl.applied;
    gSurvCrawl.applied = 0.f;
  }
  const float step = std::min(dt, 0.1f);
  float heard = 0, note = 440;
  for (S::Thing& t : s.things) {
    if (!isCurio(t.shape)) continue;
    Vec3 at;
    float turn;
    thingAt(t, at, turn);
    const float off = std::hypot(at.x - eye.x, at.z - eye.z);
    if (t.shape == S::B_RAINCATCH) {
      // what falls on the cloth runs off its edge: rain x area, a full bucket in some five minutes of hard rain
      if (sky.rain > 0.05f && t.how < 1 && underEave(*this, t)) t.how = std::min(1.f, t.how + sky.rain * step / 300);
    } else if (t.shape == S::B_TRIPOD && t.a) {
      const S::Fire* f = fireUnder(*this, t);
      if (!f || f->left <= 0) continue;
      if ((t.t += step) >= TRIPOD_TIME) {
        t.b += t.a;
        t.a = 0;
        t.t = 0;
        if (off < 25) tell("The meat on the tripod is done.", 3);
      }
    } else if (t.shape == S::B_HARP && off < 16 && !s.inCave) {
      int string;
      float hz, much;
      harpNote(gust(), string, hz, much);
      much /= 1 + off * off / 30;
      if (much > heard) heard = much, note = hz;
    } else if (t.shape == S::B_SEISMO) {
      // a pendulum of 0.8 m: angle'' = -g/L sin(angle), a little rubbed away
      Swing& w = swings[thingKey(t)];
      if (shakeFor > 0 && step > 0) w.speed += any(-1.f, 1.f) * 4.5f * step;  // an earthquake
      for (int i = 0; i < 6; i++) {
        const float h = step / 6;
        w.speed -= (12.3f * std::sin(w.at) + 0.35f * w.speed) * h;
        w.at = std::clamp(w.at + w.speed * h, -0.9f, 0.9f);
      }
      const float mm = std::fabs(w.at) * 800;
      if (mm > t.t && mm >= 5) t.t = mm;
    } else if (t.shape == S::B_SNARE) {
      // hares keep away while you stand about. A night's sleep counts too (sleepAt)
      if (off < 13) t.b = treeIn(*this, { at.x, 0, at.z }, 0, 9, 9);
      if (t.a || off < 14 || *snareIdle(*this, t)) continue;
      if ((t.t += step) >= snareTime(t)) t.a = 1, t.t = 0;
    } else if (t.shape == S::B_GRINDSTONE) {
      Swing& w = swings[thingKey(t)];
      w.at = std::remainder(w.at + w.speed * step, 6.2831853f);
      w.speed *= std::exp(-1.1f * step);
    } else if (t.shape == S::B_LODESTONE && off < 60) {
      Vec3 to;
      if (const planet::D3* n = hollowNear(t)) to = add(localOf(*n, float(at.y + W.datum)), at, -1);
      else to = skyAxis();
      // a needle on water: it swings past, and settles
      Swing& w = swings[thingKey(t)];
      const float aim = std::atan2(to.x, to.z) - turn;
      for (int i = 0; i < 4; i++) {
        const float h = step / 4;
        w.speed -= (9 * std::sin(std::remainder(w.at - aim, 6.2831853f)) + 1.6f * w.speed) * h;
        w.at = std::remainder(w.at + w.speed * h, 6.2831853f);
      }
    }
  }
  if (heard > 0.01f) sound.harpHz = note, sound.harp = heard * loud();
  if (s.cabinHouse < 0 && !s.cabinActive && !s.cabinRoof && gSurvCabin.house >= 0) gSurvCabin = SurvCabin{};
  cabinRestore(*this);
  if (gSurvCabin.chart == s.cabinChart && gSurvCabin.house == s.cabinHouse && gSurvCabin.builder) cabinFields(*this, gSurvCabin);
  survRaftTick(*this, dt);
  curioSmokeTick(*this, dt);
  curioClayHousekeeping(*this, dt);
  // Cave crawl hook: classify the low-roof pinches with CrawlWalker and lower the camera in curioHud.
  if (s.inCave) {
    if (!gSurvCrawl.wasInCave || gSurvCrawl.caveId != s.caveIs || !gSurvCrawl.walker) {
      gSurvCrawl.caveId = s.caveIs;
      gSurvCrawl.profile = std::make_unique<sandbox::cave_crawl::CrawlProfile>(sandbox::cave_crawl::CrawlSpec{},
                                                                               s.caveIs ^ 0x9e3779b97f4a7c15ull);
      gSurvCrawl.walker = std::make_unique<sandbox::cave_crawl::CrawlWalker>(*gSurvCrawl.profile, 0.0, 0.0);
      gSurvCrawl.last = s.caveEye;
      gSurvCrawl.wasInCave = true;
      gSurvCrawl.posture = sandbox::cave_crawl::Posture::Standing;
      gSurvCrawl.drop = 0.f;
    }
    const float h = std::clamp(dt, 0.f, 0.1f);
    const float moved = std::hypot(s.caveEye.x - gSurvCrawl.last.x, s.caveEye.z - gSurvCrawl.last.z);
    gSurvCrawl.last = s.caveEye;
    const double wanted = h > 1e-4f ? double(moved) / double(h) : 0.0;
    const sandbox::cave_crawl::CrawlStepResult res = gSurvCrawl.walker->step(h, wanted, true);
    const sandbox::cave_crawl::Posture before = gSurvCrawl.posture;
    gSurvCrawl.posture = res.posture;
    gSurvCrawl.drop = std::max(0.f, 1.7f - float(res.eyeHeightM));
    s.crawlPosture = int(gSurvCrawl.posture);
    s.crawlDrop = gSurvCrawl.drop;
    if (before != sandbox::cave_crawl::Posture::Crawling && gSurvCrawl.posture == sandbox::cave_crawl::Posture::Crawling)
      tell("The roof is low: you crawl.", 2.5f);
    else if (before == sandbox::cave_crawl::Posture::Crawling && gSurvCrawl.posture != sandbox::cave_crawl::Posture::Crawling)
      tell("The roof opens up again.", 2.f);
  } else {
    gSurvCrawl.wasInCave = false;
    gSurvCrawl.posture = sandbox::cave_crawl::Posture::Standing;
    gSurvCrawl.drop = 0.f;
  }
}

// the marks of your cairns, seen from far off
void Game::curioHud(int w, int h) {
  using S = Survival;
  const S& s = *surv;
  if (s.inCave) {
    if (!menuOpen && !editing && !cine) {
      if (gSurvCrawl.drop > 0.f && gSurvCrawl.caveId == s.caveIs && gSurvCrawl.applied <= 0.f) {
        const bool dryHead = s.cave_.water < -1e8f || s.caveEye.y - gSurvCrawl.drop > s.cave_.water + 0.05f;
        if (dryHead) {
          surv->caveEye.y -= gSurvCrawl.drop;
          gSurvCrawl.applied = gSurvCrawl.drop;
        }
      }
      if (gSurvCrawl.caveId == s.caveIs && gSurvCrawl.posture != sandbox::cave_crawl::Posture::Standing) {
        const char* word = gSurvCrawl.posture == sandbox::cave_crawl::Posture::Crawling ? "Crawling under the low rock"
                                                                                       : "Crouching under the low rock";
        const float l = (float)ui.textW(word), x = 16.f, y = (float)h - 44.f;
        ui.chip(x - 8.f, y - 5.f, l + 20.f, ui.lineH + 10.f, 0.55f);
        ui.text(x, y, word, 1, 0.86f, 0.92f, 1.f);
      }
    }
    return;
  }
  if (menuOpen || editing || cine) return;
  const Vec3 f = fwd(), r = right(), up = { r.y * f.z - r.z * f.y, r.z * f.x - r.x * f.z, r.x * f.y - r.y * f.x };
  const float focal = 0.5f * h / tan_();
  int shown = 0;
  for (const S::Thing& t : s.things) {
    if (t.shape != S::B_CAIRN || t.a || shown >= 6) continue;
    Vec3 at;
    float turn;
    thingAt(t, at, turn);
    const Vec3 v = add(add(at, { 0, 2, 0 }), eye, -1);
    const float far_ = leng(v), z = dot(v, f);
    if (far_ < 14 || far_ > 2000 || z < 1) continue;
    const float x = 0.5f * w + dot(v, r) / z * focal, y = 0.5f * h - dot(v, up) / z * focal;
    if (x < 30 || x > w - 30 || y < 30 || y > h - 100) continue;
    shown++;
    for (int k = -5; k <= 5; k++) {
      const float wide = 2 * (5.5f - std::abs(k));
      ui.rect(x - 0.5f * wide, y + k, wide, 1, 0.92f, 0.70f, 0.36f, 0.9f);
    }
    char text[32];
    snprintf(text, sizeof text, "cairn %d m", int(far_ + 0.5f));
    ui.text(x - 0.5f * ui.textW(text), y + 9, text, 0.96f, 0.90f, 0.76f, 0.9f);
  }
}
