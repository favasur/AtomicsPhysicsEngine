// The small planet in Sandbox, where it is called Zaluskia, and the old homesteads on the large one. In both there is a Survival
// object, as in the survival game, but nobody plays it (plays() is false): it holds what stands there, so that houses are drawn,
// stop you, can be used with E, and break. Part of struct Game (game.h).

#include "homestead_plan.inc"

// ---- the two worlds of Sandbox

static std::wstring zaluskiaStem() {
  wchar_t b[32];
  swprintf(b, std::size(b), L"zaluskia_%08x", (uint32_t)planet::worldSeed);
  return b;
}

std::wstring Game::guestFile() const {
  if (testing) return L"";
  return docs + L"\\..\\saves\\" + (planet::wild ? zaluskiaStem() : planetStem() + L"_homes") + L".txt";
}

void Game::makeGuest() {
  using S = Survival;
  surv = new S;
  survIn = guestFile();
  surv->load(survIn);
  std::copy(surv->have, surv->have + S::ITEMS, surv->bag);
  surv->creative = true;  // nothing hurts, nothing is used up
  std::fill(surv->have, surv->have + S::ITEMS, 0);
  farms.clear();
  if (beach.vk) beach.makeGear();
}

// one frame of it: animals, what flies and falls, seats, doors
void Game::lookOn(float dt) {
  using S = Survival;
  S& s = *surv;
  prompt.clear();
  s.hand = s.building = s.making = -1;
  if (planet::body || bubble || editing || eye.y + W.datum > 1500) {
    solids.clear();
    near_.clear();
    beach.floorN = 0;
    beach.indoors = false;
    return;
  }
  s.lived += dt;
  chartOn();
  if (!planet::wild) farmsOn();
  if (!planet::wild && s.pieces.empty() && s.things.empty() && s.wrecks.empty() && W.wood.cuts.empty()) {
    solids.clear();
    beach.floorN = 0;
    return;
  }
  lookRound();
  if (planet::wild && !s.inCave) {
    prepareCave();
    flyBirds(dt);
    swimFish(dt);
    beastsOn(dt);
  }
  s.health = s.food = s.drink = s.warmth = 1;
  s.torchLeft = 300;
  s.lanternLeft = 600;
  s.have[S::LANTERN] = s.inCave;  // light in a cave
  flyThings(dt);
  homeTick(dt);
  fallsOn(dt);
  beach.indoors = !s.pieces.empty() && shelterHere() > 0.7f && !s.inCave;
  if (menuOpen || fly) return;
  auto reach = [&](bool doIt) {
    if (s.inCave) return false;
    if (buildUse(doIt, prompt)) return true;
    if (seat >= 0) {
      prompt = "Resting. Any step gets you up";
      if (doIt) getUp();
      return true;
    }
    return homeUse(doIt, prompt);
  };
  std::fill(s.have, s.have + S::ITEMS, 99);
  if (reach(false) && in.hit['E']) {
    in.hit['E'] = false;  // else the sandbox picks something up with it
    reach(true);
  }
  std::fill(s.have, s.have + S::ITEMS, 0);
}

// ---- the homesteads: one in a few squares of 1.5 km has a level clearing where somebody lived

static constexpr int FARMS = 125, FARM_TRIES = 70;

// how good a place is for the house, whose front looks along f: 13 m wide, 9 m deep
static double farmland(planet::D3 n, planet::D3 f) {
  using planet::D3;
  const double y = planet::height(n, true);
  if (y < 2.0 || y > 420 || planet::rural(n) > 0.4) return -1e9;
  const D3 r = planet::cross(n, f);
  double lo = y, hi = y;
  for (int a = -1; a <= 1; a++)
    for (int b = -1; b <= 1; b++) {
      const double h = planet::height(planet::unit(n + r * (6.5 * a / planet::R) + f * (5.0 * b / planet::R)), true);
      lo = std::min(lo, h);
      hi = std::max(hi, h);
      if (hi - lo > 1.7) return -1e9;
    }
  return 3 - 3 * (hi - lo) + 4 * std::min(0.4, planet::Wood::density(n, y)) - 2 * planet::clime(n).cold;
}

static bool farmTry(Game::Farm& o, uint64_t id, int face, int i, int j) {
  using planet::D3;
  if (o.tries >= FARM_TRIES) return false;
  const int k = o.tries++;
  const double u = std::tan(((i + Survival::rnd(id, 10 + 3 * k)) / FARMS * 2 - 1) * planet::PI / 4),
               v = std::tan(((j + Survival::rnd(id, 11 + 3 * k)) / FARMS * 2 - 1) * planet::PI / 4);
  double p[3];
  const int ax = face >> 1;
  const double w = face & 1 ? -1 : 1;
  p[ax] = w;
  p[(ax + 1) % 3] = u * w;
  p[(ax + 2) % 3] = v * w;
  const D3 n = planet::unit({ p[0], p[1], p[2] }), h = std::fabs(n.x) < 0.75 ? D3{ 1, 0, 0 } : D3{ 0, 0, 1 },
           x = planet::unit(h - n * planet::dot(h, n)), z = planet::cross(x, n);
  const double a = 6.2832 * Survival::rnd(id, 12 + 3 * k);
  const D3 f = x * std::cos(a) + z * std::sin(a);
  if (const double g = farmland(n, f); g > o.worth) o.worth = g, o.n = n, o.f = f;
  return true;
}

// Looks for them a little every frame, and raises the house when you come near: what has been there once is kept, broken or not
void Game::farmsOn() {
  using S = Survival;
  using planet::D3;
  S& s = *surv;
  const D3 me = under();
  int work = 2;
  S::squares(me, FARMS, 700, [&](int face, int i, int j) {
    const uint64_t id = S::name(face, i, j, 77);
    if (S::rnd(id, 1) > 0.30) return;
    Farm& o = farms[id];
    while (work > 0 && farmTry(o, id, face, i, j)) work--;
    if (o.up || o.tries < FARM_TRIES || o.worth < 0) return;
    const D3 d = o.n - me;
    if (planet::dot(d, d) * planet::R * planet::R < 500.0 * 500) raiseFarm(o);
  });
  // the trees that stand in its way
  if (s.houses.empty() || (ctx.frame & 15)) return;
  auto& wood = W.wood;
  for (const S::House& h : s.houses) {
    const D3 d = h.n - me;
    if (planet::dot(d, d) * planet::R * planet::R > 130.0 * 130) continue;
    const Vec3 c = localOf(h.n, h.y);
    const float turn = turnAt(h.n, h.turn);
    for (size_t i = 0; i < std::min<size_t>(wood.order.size(), 2500); i++) {
      auto& t = wood.t[(wood.at[1] + wood.order[i].first & wood.SIDE - 1) + wood.SIDE * (wood.at[2] + wood.order[i].second & wood.SIDE - 1)];
      if (t.kind < 0) continue;
      double x, z;
      W.chart.at(t.n, x, z);
      float u, v;
      inAxes(c, turn, { (float)x, 0, (float)z }, u, v);
      const float far_ = t.kind >= 24 && t.kind < 36 ? 1.6f : 0.2f;
      if (u < -1.6f - far_ || u > 13.6f + far_ || v < -4.7f - 2 * far_ || v > 4.6f + far_) continue;
      wood.gone.insert({ t.face, t.i, t.j });
      t.kind = -1;
      wood.dirty = wood.now = W.dirty = true;
    }
  }
}

void Game::raiseFarm(Farm& o) {
  using S = Survival;
  using planet::D3;
  S& s = *surv;
  o.up = true;
  for (const S::House& h : s.houses) {
    const D3 d = h.n - o.n;
    if (planet::dot(d, d) * planet::R * planet::R < 60 * 60) return;  // it is there already, as you left it
  }
  const D3 r = planet::cross(o.n, o.f);
  double hi = -1e9;
  for (int a = -4; a <= 4; a++)
    for (int b = -2; b <= 3; b++)
      hi = std::max(hi, planet::height(planet::unit(o.n + r * (2.0 * a / planet::R) + o.f * (1.5 * b / planet::R)), true));
  D3 cx, cz;
  W.chart.axes(o.n, cx, cz);
  S::House h;
  // v runs to the back, u along the front
  const float yaw_ = (float)std::atan2(-planet::dot(o.f, cx), -planet::dot(o.f, cz));
  h.n = o.n;
  h.y = float(hi) - 0.05f;
  h.turn = yaw_ - turnAt(o.n, 0);
  const Vec3 c = fromAxes(localOf(h.n, h.y), yaw_, -6, 0, -1.5f);  // so that its middle stands on n
  h.n = W.chart.dir(c.x, c.z);
  h.turn = yaw_ - turnAt(h.n, 0);
  const int at = (int)s.houses.size();
  s.houses.push_back(h);
  for (const auto& p : HOME_PIECES) s.pieces.push_back({ at, p[0], p[1], p[2], p[3], p[4] });
  const Vec3 foot = localOf(h.n, h.y);
  for (const HomeThing& q : HOME_THINGS) {
    S::Thing t;
    t.shape = q.shape;
    const Vec3 p = fromAxes(foot, yaw_, q.u, q.y, q.v);
    t.n = W.chart.dir(p.x, p.z);
    t.y = h.y + q.y;
    t.turn = yaw_ + q.turn - turnAt(t.n, 0);
    t.how = q.how;
    t.a = q.a;
    t.b = q.b;
    t.t = q.shape == S::H_HEARTH ? 1e6f : q.t;  // somebody keeps the fire up
    std::copy(q.hold, q.hold + 4, t.hold);
    s.things.push_back(t);
  }
}

// to the nearest one: from the page of the worlds, and for the tests
bool Game::toFarm() {
  using S = Survival;
  using planet::D3;
  if (planet::wild) mode(false);
  if (planet::body) goTo(0);
  startPlanet();
  if (!surv) makeGuest();
  const D3 me = under();
  const Farm* best = nullptr;
  double near2 = 1e18;
  for (double r = 1500; !best && r < 40000; r *= 2)
    S::squares(me, FARMS, r, [&](int face, int i, int j) {
      const uint64_t id = S::name(face, i, j, 77);
      if (S::rnd(id, 1) > 0.30) return;
      Farm& o = farms[id];
      while (farmTry(o, id, face, i, j)) {}
      const D3 d = o.n - me;
      if (o.worth < 0 || planet::dot(d, d) >= near2) return;
      near2 = planet::dot(d, d);
      best = &o;
    });
  if (!best) return false;
  const D3 r = planet::cross(best->n, best->f), at = planet::unit(best->n + best->f * (17 / planet::R) + r * (7 / planet::R));
  placeOn(at, planet::unit(best->n - at), 1.7);
  pitch = 0;
  raiseFarm(farms[farmOf(best)]);
  sunAngle = 0.42f;
  return true;
}

uint64_t Game::farmOf(const Farm* o) const {
  for (const auto& [id, f] : farms)
    if (&f == o) return id;
  return 0;
}
