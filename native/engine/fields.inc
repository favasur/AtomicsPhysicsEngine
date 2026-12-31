// Black holes, tornadoes, earthquakes and the bubbles, for what the processor moves: the planks and stones of broken houses
// (wreck.inc). They also pull trees and houses apart. The card does the same to sand, water and loose bodies (powers() in
// shaders/powers.glsl): the formulas here are those. Part of struct Game (game.h).

// the wind inside a tornado
static Vec3 twisterWind(Vec3 A, float R, float S, Vec3 p) {
  const float dx = A.x - p.x, dz = A.z - p.z, y = p.y - A.y, H = 4.5f * R, l = std::max(std::hypot(dx, dz), 0.05f);
  if (y < -2 || y > H || l > 2.4f * R) return {};
  const float core = R * (0.16f + 0.34f * std::max(y, 0.f) / H), q = l / core, round_ = S * (q < 1 ? q : 1 / q), ux = dx / l, uz = dz / l,
              in_ = S * 0.45f * (float)planet::step(0.8, 1.6, q) * (float)planet::step(0.6 * H, 0.0, y);
  return { -uz * round_ + ux * in_, S * 0.75f * std::exp(-0.18f * q * q) * (float)planet::step(H, 0.7 * H, y), ux * round_ + uz * in_ };
}

bool Game::fieldsOn() const {
  if (tractor) return true;
  for (const Effect& e : fx)
    if (e.age >= 0 && (e.kind <= SHIELD || e.kind == GEYSER || e.kind == QUAKE || e.kind == PUSH)) return true;
  return false;
}

// What pushes a loose thing at p that moves with v. light: 1 for dust, less for heavy things. fall: what is left of gravity.
// inside: it is in a black hole and gone
Vec3 Game::fieldAt(Vec3 p, Vec3 v, float light, float& fall, bool& inside) const {
  Vec3 a{};
  auto pull = [&](Vec3 to) {
    const Vec3 d = add(to, p, -1);
    if (leng(d) > 13) return;
    a = add(add(a, d, 34 * std::min(1.f, 2 * light + 0.15f)), v, -7);
    fall = 0;
  };
  if (tractor) pull(add(eye, fwd(), 4.2f));
  for (const Effect& e : fx) {
    if (e.age < 0) continue;
    const Vec3 d = add(e.p, p, -1);
    const float R = e.R, S = e.S, l = std::max(leng(d), 0.02f);
    if (l > 12 * R + 4) continue;
    switch (e.kind) {
      case HOLE: {
        if (l < 0.45f * R) inside = true;
        if (l > 8 * R) break;
        const Vec3 u = add({}, d, 1 / l), side = cross({ 0.15f, 1, 0.1f }, u);
        const float g = std::min(S * R * R / (l * l + 0.05f * R * R), 160.f) * (float)planet::step(8.0 * R, 5.0 * R, l);
        a = add(add(a, u, g), side, 0.45f * g / std::max(leng(side), 1e-3f));
        a = add(a, v, -1.2f * (float)planet::step(2.5 * R, R, l));
        fall *= (float)planet::step(R, 4.0 * R, l);
        break;
      }
      case TORNADO: {
        const Vec3 w = twisterWind(e.p, R, S, p);
        if (dot3(w, w) > 0.01f) a = add(a, add(w, v, -1), 0.35f + 4.65f * light);
        break;
      }
      case FLOATS:
        if (l < R) fall = 0, a = add(add(a, { 0, 0.22f, 0 }), v, -0.25f);
        break;
      case FLIPPED:
        if (l < R) fall = -1;
        break;
      case SHIELD:
        if (l < R + 0.3f && l > 0.45f * R) a = add(a, d, -std::max(0.f, 90 + 60 * dot3(v, d) / l) / l);
        break;
      case QUAKE:
        if (l < R && p.y - groundAt(p.x, p.z) < 0.6f)
          a = add(a, { any(-0.75f, 0.75f) * S, any(-0.3f, 1.9f) * S, any(-0.75f, 0.75f) * S },
                  (float)planet::step(0.0, 0.4, e.age) * (float)planet::step(e.life, e.life - 1.0, e.age));
        break;
      case PUSH:
        if (l < R && -dot3(d, e.c) > 0.55f * l)
          a = add(a, add(add(e.c, d, -0.35f / l), { 0, 0.15f, 0 }), S * (1 - l / R) * std::max(light, 0.12f));
        break;
      case GEYSER:
        if (std::hypot(d.x, d.z) < 0.8f * R && d.y < 0.5f && d.y > -S * S / 22)
          a = add(a, { 2 * d.x, 34 * std::max(light, 0.3f), 2 * d.z });
        break;
    }
  }
  return a;
}

// Three times a second they take what stands: the houses near them go to parts, which then fly in the wind above, and trees fall
void Game::ravage(float t) {
  if ((ravageIn -= t) > 0 || t <= 0 || planet::body || bubble || surv && surv->inCave) return;
  ravageIn = 0.3f;
  float hum = 0;
  for (size_t i = 0; i < fx.size(); i++) {
    const Effect e = fx[i];  // a copy: what breaks may start effects of its own
    if (e.age < 0) continue;
    const float near_ = 1 / (1 + 0.06f * leng(add(e.p, eye, -1)));
    if (e.kind == TORNADO) {
      hum = std::max(hum, 0.45f * near_);
      fellTrees(e.p, 0.5f * e.R);
      blastBuilt(e.p, 0.75f * e.R, 3);
    } else if (e.kind == HOLE) {  // it eats its way outwards
      const float far_ = e.R * std::min(5.5f, 1.5f + 0.4f * e.age);
      hum = std::max(hum, 0.35f * near_);
      fellTrees(e.p, 0.6f * far_);
      blastBuilt(e.p, far_, 1.5f);
    } else if (e.kind == QUAKE) {
      const float a = any(0, 6.283f), r = e.R * std::sqrt(any(0, 1)), x = e.p.x + r * std::cos(a), z = e.p.z + r * std::sin(a);
      fellTrees({ x, groundAt(x, z), z }, 1.6f);
      if (surv && !surv->pieces.empty()) {  // one part of a house gives way, and what hung on it follows
        Vec3 at;
        float turn;
        const Survival::Piece& o = surv->pieces[rand() % surv->pieces.size()];
        pieceAt(surv->houses[o.house], o, at, turn);
        if (std::hypot(at.x - e.p.x, at.z - e.p.z) < e.R) blastBuilt(add(at, { 0, boxOf(o.shape).mid, 0 }), 0.35f, 1);
      }
    }
  }
  if (hum > 0.03f) sound.hiss = hum * loud();
}

// a blast sets off the cans round it, one after the other as it gets there, and any bomb that still waits
void Game::chain(Vec3 p, float power_) {
  if (power_ < 0.6f || plays()) return;
  const float R = 2.4f * std::pow(power_, 0.6f) + 0.3f;
  for (int i = 0; i < Beach::BODIES; i++) {
    const float* b = beach.stateAt(32 + i);
    if (b[3] < 0.5f) continue;
    const float d = std::hypot(b[0] - p.x, std::hypot(b[1] - p.y, b[2] - p.z));
    if (d > R) continue;
    const double at = beach.simTime + 0.05 + d / 16;
    auto it = std::find_if(fuses.begin(), fuses.end(), [&](const Fuse& f) { return f.slot == i; });
    if (it != fuses.end()) it->at = std::min(it->at, at);
    else if ((int)b[3] == 4) fuses.push_back({ i, 0, at, 0.9f });
  }
}
