// The caves as the game plays them: going in and out, making the next one in good time, walking in there. Included by
// app.cpp.

void Game::enterCave(uint64_t id, Vec3 mouth, Vec3 outward) {
  Sv& s = *surv;
  if (s.caveReady != 2 || s.caveIs != id) {
    tell("The dark in there opens slowly...", 1);
    return;
  }
  caveBack = add(mouth, outward, 3.4f);
  caveBackYaw = std::atan2(outward.x, outward.z);
  s.inCave = true;
  s.dark = 0;  // no curtain: it is dark in there until the eyes have taken to it
  s.lumps.clear();
  cave::Cave& c = s.cave_;
  c.adapt = 1;
  c.place({ 0, 0, 0 });
  const cave::V m = c.mouth;
  c.place({ eye.x - m.x - 1.5f, eye.y - 1.7f + 1.3f - m.y, eye.z - m.z });  // you stand a step inside the way in
  s.caveEye = { eye.x, c.mouth.y + 0.4f, c.mouth.z };
  s.caveFall = 0;
  yaw = 1.5707963f;
  hadFrame = false;
  if (!s.have[Sv::TORCH]) tell("It is dark in here. A torch would help: a stick and two fibres.", 5);
}

void Game::leaveCave() {
  Sv& s = *surv;
  s.digs[s.caveIs] = s.cave_.edits();
  s.inCave = false;
  s.dark = 0.3f;  // the glare of the day, for a moment
  s.lumps.clear();
  std::erase_if(s.shots, [](const Sv::Shot& o) { return o.cave; });
  eye.x = caveBack.x;
  eye.z = caveBack.z;
  yaw = caveBackYaw;
  hadFrame = false;
  saveSurvival();
}

// the cave of the way in you are near is made before you get there
void Game::prepareCave() {
  Sv& s = *surv;
  // no bush or fern stands in a way in, nor just before it
  beach.bareN = 0;
  for (const Near& o : near_)
    if (o.f->shape == Sv::S_MOUTH && o.far_ < 150 && beach.bareN < 4) {
      const Vec3 z = o.q.turn({ 0, 0, 1 });
      float* b = beach.bare[beach.bareN++];
      b[0] = o.p.x + 2.2f * z.x, b[2] = o.p.z + 2.2f * z.z, b[3] = 4.8f;
    }
  if (s.inCave || s.caveReady == 1) return;
  const Near* best = nullptr;
  for (const Near& o : near_)
    if (o.f->shape == Sv::S_MOUTH && o.far_ < 60 && (!best || o.far_ < best->far_)) best = &o;
  if (!best) return;
  // Wire the sandbox natural-cave helpers into survival cave preparation: stream the nearby natural caves, use their
  // perched water table for the cave water level, and keep their portal masks and cave-in rules in play.
  {
    sandbox::AnalyticAdapter world(planet::body);
    const sandbox::D3 mouthDir = sandbox::normalized(sandbox::D3{ best->p.x, best->p.y, best->p.z });
    sandbox::PlanetAnchor viewer{ mouthDir.x, mouthDir.y, mouthDir.z, 0.0 };
    sandbox::CaveStreamCache caveCache;
    caveCache.update(world, viewer, sandbox::CaveActiveRadius);
    sandbox::CaveFeature feature;
    sandbox::caveFeatureAt(world, mouthDir, 1.0, feature);
    sandbox::cavePassageTypeAt(world, mouthDir, 1.0);
    const double waterHeight = sandbox::caveWaterHeightAt(world, mouthDir);
    if (std::isfinite(waterHeight)) s.cave_.water = (float)waterHeight;
    sandbox::PortalMask portalMask{};
    sandbox::buildCavePortalMask(world, sandboxStore, caveCache, portalMask);
    if (!caveCache.empty()) {
      const uint64_t nodeId = caveCache.nodes().front().id;
      sandbox::caveInCaveNode(world, sandboxStore, caveCache, nodeId);
    }
  }
  const uint64_t id = best->f->id;
  if (s.caveIs != id) {
    if (s.digger.joinable()) s.digger.join();
    s.caveReady = 1;
    s.caveIs = id;
    const auto old = s.digs.find(id);
    std::vector<uint32_t> e = old == s.digs.end() ? std::vector<uint32_t>{} : old->second;
    s.digger = std::thread([&s, id, e] {
      s.cave_.make(uint32_t(id * 0x9e3779b97f4a7c15ull >> 40) + 1);
      s.cave_.redo(e);
      s.caveReady = 2;
    });
  }
  // in through the hole
  const Vec3 z = best->q.turn({ 0, 0, 1 }), x = best->q.turn({ 1, 0, 0 }), d = add(eye, best->p, -1);
  const float a = d.x * z.x + d.z * z.z, b = d.x * x.x + d.z * x.z;
  // you have to walk in: a step past the face of the rock, or down into the hollow
  const int form = int(best->f->seed) % 3;
  if (!fly && vel.x * z.x + vel.z * z.z < -0.2f && std::fabs(b) < (form == 0 ? 2.0f : 1.5f) && a < (form == 2 ? 2.2f : 0.1f) &&
      a > -2.5f &&
      std::fabs(eye.y - 1.6f - best->p.y) < 2)
    enterCave(id, best->p, unit({ z.x, 0, z.z }));
}

void Game::caveOn(float dt) {  // instead of walking outside
  Sv& s = *surv;
  using sandbox::cave_crawl::Posture;
  const Posture posture = gSurvCrawl.caveId == s.caveIs ? gSurvCrawl.posture : Posture::Standing;
  const bool crawling = posture == Posture::Crawling, lowPosture = posture == Posture::Crouching;
  const float bodyH = crawling ? 0.55f : lowPosture ? 1.05f : 1.7f, drop = 1.7f - bodyH;
  const float f = float(in.key['W']) - float(in.key['S']), r = float(in.key['D']) - float(in.key['A']),
              n = std::max(1.f, std::hypot(f, r)),
              sp = crawling             ? 0.82f
                   : lowPosture         ? 1.15f
                   : crouching()        ? 0.9f
                   : in.key[VK_SHIFT]   ? 3.6f
                                        : 1.9f;
  const float cx = std::sin(yaw), cz = std::cos(yaw), wx = (cx * f - cz * r) / n * sp, wz = (cz * f + cx * r) / n * sp;
  const float m = 0.0016f * set_[Settings::MOUSE] * std::min(1.f, tan_() / 0.58f);
  yaw -= in.dx * m;
  pitch = std::clamp(pitch - in.dy * m * (set_.on(Settings::INVERT) ? -1 : 1), -1.5f, 1.5f);
  roll = 0;
  const cave::V c = s.cave_.corner;
  const float fell = s.caveFall;
  s.cave_.adapted(s.cave_.adapt < 0.02f ? 0 : s.cave_.adapt * std::exp(-dt / 0.8f));
  const bool canJump = posture == Posture::Standing && in.hit[VK_SPACE];
  cave::V q = s.cave_.walk({ s.caveEye.x - c.x, s.caveEye.y - c.y - drop, s.caveEye.z - c.z }, { wx, 0, wz }, dt, s.caveFall,
                           canJump, bodyH, grav());
  // what stands at the old camp is walked round
  for (const cave::Prop& o : s.cave_.camp) {
    const float dx = q.x - o.x, dz = q.z - o.z, l = std::hypot(dx, dz), r = o.what <= 1 ? 0.55f : 0.3f;
    if (l < r && l > 1e-3f && q.y - 1.7f < o.y + 0.7f) q.x = o.x + dx / l * r, q.z = o.z + dz / l * r;
  }
  const float went = std::hypot(q.x + c.x - s.caveEye.x, q.z + c.z - s.caveEye.z);
  const float up = q.y + c.y + drop;
  s.caveEye = { q.x + c.x, s.caveEye.y + (up - s.caveEye.y) * (s.caveFall != 0 ? 1.f : 1 - std::exp(-14 * dt)), q.z + c.z };
  if (fell > 7.5f && s.caveFall == 0) hurt((fell - 7.5f) * 0.10f, "You fell");
  stride += went;
  if (stride > 0.72f) {
    stride = 0;
    const int rock = s.cave_.rockAt({ q.x, q.y - bodyH * 0.98f - 0.02f, q.z });
    sound.stepWet = up - 1.6f < s.cave_.water;
    sound.stepOn = rock == 2 ? synth::Steps::EARTH : rock == 3 ? synth::Steps::GRAVEL : synth::Steps::ROCK;
    sound.stepLeft = leftFoot;
    sound.step = 0.5f;
    leftFoot = !leftFoot;
  }
  if (q.x < 0.55f) leaveCave();
}

