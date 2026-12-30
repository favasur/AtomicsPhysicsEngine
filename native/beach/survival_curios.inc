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
  const float tilt = 0.45f;
  return G.planetSun(Game::unit({ -std::cos(a) * std::cos(tilt), std::sin(a), std::cos(a) * std::sin(tilt) }));
}

// the line the sky turns about, the end that stands above the ground
Vec3 Game::skyAxis() const {
  Vec3 p = unit(cross(sunLocal(*this, 0), sunLocal(*this, 1.5707963f)));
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

// ---- what E does with them

bool Game::curioUse(bool doIt, std::string& words) {
  using S = Survival;
  S& s = *surv;
  int piece, thing;
  if (s.inCave || seat >= 0 || s.building >= 0 || !lookedAt(piece, thing, 3.2f) || thing < 0 || !isCurio(s.things[thing].shape))
    return false;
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
}

// the marks of your cairns, seen from far off
void Game::curioHud(int w, int h) {
  using S = Survival;
  const S& s = *surv;
  if (s.inCave || menuOpen || editing || cine) return;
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
