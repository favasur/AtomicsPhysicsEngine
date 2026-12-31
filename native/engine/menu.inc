// The Esc menu: opening and closing it, its pages, what its numbers do to the picture, and the showcase. The numbers themselves
// are in settings.h. Part of struct Game (game.h).

// ---- the Esc menu. Some of its numbers live in the game, where the editor changes them too: take() fetches those, give()
// hands all of them out
void Game::take() {
  float* v = set_.v;
  v[Settings::WAVES] = waves;
  v[Settings::SPEED] = speedOfTime;
  v[Settings::SOAK] = soak;
  v[Settings::BRIGHT] = exposure;
  v[Settings::SHARP] = picture.sharpen;
  v[Settings::AUTO] = picture.mode == 0;
  if (picture.mode > 0 && picture.mode < Picture::N) v[Settings::SCALE] = Picture::SIZE[picture.mode];
}

void Game::give() {
  const Settings& s = set_;
  waves = s[Settings::WAVES];
  speedOfTime = s[Settings::SPEED];
  soak = s.on(Settings::SOAK);
  exposure = s[Settings::BRIGHT];
  picture.sharpen = s[Settings::SHARP];
  picture.mode = s.on(Settings::AUTO) ? 0 : Picture::N;
  picture.target = s[Settings::TARGET];
}

void Game::setMenu(bool on) {
  if (on == menuOpen) return;
  menuOpen = on;
  in.loose = endHeld = false;
  ui.mDown = ui.mPressed = ui.mReleased = false;
  in.left = in.right = in.turn = false;
  if (on) {
    take();
    capture(false);
    int x = 0, y = 0;
    platform::cursorInWindow(hwnd, x, y);
    ui.px = x - ctx.boxX;
    ui.py = y - ctx.boxY;
  } else {
    give();
    set_.save();
    if (!editing && !testing) capture(true);
  }
}

void Game::options(Globals& g) {
  Settings s = set_;
  if (planet::wild && !cine) s.soften();
  using S = Settings;
  const float steps = std::max(1.f, s[S::SHADOWS]), reach = s[S::GRASS];
  const float o[8][4] = { { grav(), s[S::SLOPE], s[S::DUST], s[S::THROW] },
                          { s[S::SHADOWS], std::pow(1.45f, 12 / steps), s[S::AO], s[S::AOQ] },
                          { s[S::REFLECT], s[S::REFLECTQ], s[S::RAYS], s[S::RAYSQ] },
                          { s[S::MIST], cover(), s[S::CLOUDQ], s[S::UPSCALER] > 2.5f ? 0.f : s[S::UPSCALER] },
                          { s[S::VIEW], s[S::MESH], s[S::TREES], 256 },
                          { reach, s[S::BUSHES], s[S::BOUNCE], s[S::WATERQ] },
                          { blastAt.x, blastAt.y, blastAt.z, blast },
                          { s[S::CONTRAST], s[S::COLOUR], s[S::WARM], s[S::VIGNETTE] } };
  memcpy(g.opt, o, sizeof o);
  if (planet::wild) {  // the survival game: damp air, light in shafts, colours of an overcast wood. The horizon is close
    g.opt[2][2] *= 1.7f;
    g.opt[3][0] *= 2.6f;
    g.opt[3][1] = std::min(g.opt[3][1] + 0.35f, 2.6f);
    g.opt[4][2] = std::min(g.opt[4][2], 330.f);
    g.opt[7][0] *= 1.05f;
    g.opt[7][1] *= 0.80f;
    g.opt[7][2] -= 0.10f;
    g.opt[7][3] = std::min(1.f, g.opt[7][3] + 0.35f);
  }
  const sandbox::PlanetaryInterior& interior = sandbox::PlanetaryInterior::cached(planet::body, planet::R, sandbox::InteriorMode::Physical);
  const sandbox::D3 interiorHere{ under().x, under().y, under().z };
  const double interiorTempK = interior.sampleInterior(interiorHere, 0.0).temperatureK;
  // Sand flow model from the lattice physics module. Cold worlds use pore ice: no capillary cohesion, no soaking or
  // drainage, and ice-density pore fill. Temperate worlds use liquid water at room temperature.
  {
    static const sandbox::SandFlowParameters temperate = sandbox::sandFlowParameters(sandbox::RoomTemperatureK);
    static const sandbox::SandFlowParameters ice = sandbox::sandFlowParameters(265.0);
    // Sand parameters are now chosen per cell in sand.comp from PL.clime.w, so the global upload stays temperate.
    const bool frozen = false;
    const sandbox::SandFlowParameters& sp = temperate;
    const float a[4] = { (float)sp.dryFrictionCoefficient, (float)sp.saturatedFrictionCoefficient,
                         (float)sp.capillaryFrictionCoefficient, (float)sp.dryBulkDensityKgM3 };
    const float b[4] = { (float)sp.saturatedBulkDensityKgM3, (float)sp.wettingRatePerS, (float)sp.dryingRatePerS,
                         (float)sp.soakedDryingRatePerS };
    const float c[4] = { (float)sp.capillaryCohesionPa, 0.0f, 0.0f, 0.0f };
    memcpy(g.sandA, a, sizeof a);
    memcpy(g.sandB, b, sizeof b);
    memcpy(g.sandC, c, sizeof c);
  }
  // Water flow model from the same lattice physics module. A frozen world holds water at an ice-shelf underside
  // temperature (265 K) so existing ice stays frozen and holes refreeze. Other worlds run from 20 C to 1 C as the
  // climate cools, crossing the 4 C density maximum; colder water is more viscous and flows more slowly.
  {
    // Water freezing and pore ice are now decided per cell in water.comp and sand.comp from PL.clime.w.
    // Keep a temperate global water model; cold cells override the few values that matter.
    static double cachedT = -1.0;
    static sandbox::WaterFlowParameters wp;
    const double waterT = 293.15;
    if (std::fabs(waterT - cachedT) > 1.0e-3) {
      wp = sandbox::waterFlowParameters(waterT);
      cachedT = waterT;
    }
    const float wa[4] = { (float)wp.viscosityPaS, (float)wp.referenceViscosityPaS, (float)wp.densityKgM3,
                          (float)wp.surfaceTensionNPerM };
    const float wb[4] = { (float)wp.iceDensityKgM3, (float)wp.iceExpansionRatio, (float)wp.meltingPointK,
                          (float)wp.boilingPointK };
    const float wc[4] = { (float)wp.latentHeatFusionJPerKg, (float)wp.latentHeatVaporizationJPerKg,
                          (float)wp.densityMaxTemperatureK, (float)wp.densityMaxKgM3 };
    const float wd[4] = { (float)wp.densityCurvaturePerK2, (float)waterT, (float)wp.freezeRatePerS,
                          (float)wp.meltRatePerS };
    memcpy(g.waterA, wa, sizeof wa);
    memcpy(g.waterB, wb, sizeof wb);
    memcpy(g.waterC, wc, sizeof wc);
    memcpy(g.waterD, wd, sizeof wd);
  }
  // Lava flow model from the basalt/lava physics. Ember's exposed lava is held near 1450 K: molten, hot and
  // hundreds of times more viscous than water, so the crust drifts slowly.
  {
    const sandbox::LavaFlowParameters lp = sandbox::lavaFlowParameters(1450.0);
    const float la[4] = { (float)lp.viscosityPaS, (float)lp.referenceViscosityPaS, (float)lp.densityKgM3,
                          (float)lp.surfaceTensionNPerM };
    const float lb[4] = { (float)lp.solidDensityKgM3, (float)lp.solidExpansionRatio, (float)lp.meltingPointK,
                          (float)lp.boilingPointK };
    const float lc[4] = { (float)lp.latentHeatFusionJPerKg, (float)lp.latentHeatVaporizationJPerKg,
                          (float)lp.referenceTemperatureK, (float)lp.temperatureK };
    const float ld[4] = { (float)lp.heatCapacityJPerKgK, (float)lp.thermalConductivityWPerMK, (float)lp.freezeRatePerS,
                          (float)lp.meltRatePerS };
    memcpy(g.lavaA, la, sizeof la);
    memcpy(g.lavaB, lb, sizeof lb);
    memcpy(g.lavaC, lc, sizeof lc);
    memcpy(g.lavaD, ld, sizeof ld);
  }
  g.lens[0] = 0.014f * s[S::FOCUS];
  g.lens[1] = focusAt;
  g.lens[2] = s[Settings::CLOSE_DETAIL];
  g.opt[8][2] = waveHigh;
  g.opt[8][3] = s[S::CLOUDS];
  blast = 0;
  if (pulling) {
    g.opt[6][0] = pullAt.x;
    g.opt[6][1] = pullAt.y;
    g.opt[6][2] = pullAt.z;
    g.opt[6][3] = -1;
  } else if (sandboxAimFix) {
    g.opt[6][0] = sandboxAimAt[0];
    g.opt[6][1] = sandboxAimAt[1];
    g.opt[6][2] = sandboxAimAt[2];
    g.opt[6][3] = -1;  // interact.comp takes this as the look point for this frame's brush edit
  }
  cloudNumbers(g);
  skyNumbers(g);
  beach.SEG = (int)s[S::MESH];
  beach.maxSteps = (int)s[S::STEPS];
  beach.treesTo = g.opt[4][2];
  beach.grassGroups = (int)std::ceil(reach / 0.28f / 4);
  beach.bushGroups = (int)std::ceil(s[S::BUSHES] / 0.8f / 4);
}

// after a change of the settings by hand: a quality of your own ends the choosing, and the checkbox begins it anew
static void follow(const Settings& was) {
  using S = Settings;
  if (set_.graded(was)) {
    set_.v[S::AUTOPICK] = 0;
    scan.on = false;
  } else if (set_.on(S::AUTOPICK) != was.on(S::AUTOPICK)) {
    scan.on = false;
    if (!set_.on(S::AUTOPICK)) return;
    const int from = std::max(0, scan.level >= 0 ? scan.level : scan.guess());
    set_.preset(from);
    // the widest ground costs more than any level gives back
    set_.v[S::AREA] = S::D[S::AREA].normal;
    scan.begin(from);
  }
}

void Game::menu(int W, int H) {
  using S = Settings;
  Settings& s = set_;
  const Settings was = s;
  const int edge = std::clamp(H / 26, 10, 36);
  const UI::Page p{ edge, edge, std::min(W - 2 * edge, 1120), std::min(H - 2 * edge, 880) };
  static constexpr int PLAY[] = { S::POWERPAGE, S::SHOWCASE, S::WORLDPAGE, S::RECORDPAGE },
                       WILD[] = { S::POWERPAGE, JOURNALPAGE, S::RECORDPAGE }, SET[] = { S::PICTURE, S::PACKPAGE,    S::DETAIL,  S::DISTANCE,
                                                                           S::LOOK,    S::WEATHERPAGE, S::PHYSICS, S::CONTROLS, S::CHEATS };
  if (!plays() && menuPage == JOURNALPAGE) menuPage = S::POWERPAGE;
  if (!shaderpack::available && menuPage == S::PACKPAGE) menuPage = S::PICTURE;
  auto name = [&](int k) {
    return k == JOURNALPAGE ? "Journal" : plays() && k == S::POWERPAGE ? "Make things" : S::PAGE[k];
  };
  static int lastPage = -1;
  if (lastPage != menuPage) {
    lastPage = menuPage;
    menuScroll = 0;
  }
  // the game steps back, and the page glides in when it is opened
  const float in_ = ui.enter(0x3e40u);
  ui.rect(0, 0, (float)W, (float)H, 0.012f, 0.040f, 0.055f, 0.38f * std::min(1.f, in_));
  const size_t from = ui.verts.size();
  ui.pageBegin(p, name(menuPage), menuScroll);
  char t[300];
  const int l = s.level();
  snprintf(t, sizeof t,
           "%s quality, drawn at %u x %u, shown at %u x %u. %.0f frames a second, the card works %.1f ms on each. %s",
           l < 0 ? "Your own" : S::LEVEL[l], ctx.low.width, ctx.low.height, ctx.size.width, ctx.size.height, fps,
           ctx.ms[0] + ctx.ms[1] + ctx.ms[2] + ctx.ms[3] + ctx.ms[4], scan.card.empty() ? "" : scan.words().c_str());
  bool changed = false;
  if (menuPage == S::LOOK) {
    ui.labelW = 236;
    ui.rowH = 40;
    ui.cw -= 30;
    const int y = ui.cy;
    changed = ui.sliderF("Time of day", sunAngle, 0.f, 6.28f);
    ui.cw += 30;
    if (ui.over(ui.cx - 10.f, (float)y, ui.cw + 20.f, 40)) ui.tip = "Moves the sun round the sky: morning, noon, evening, night.";
  }
  if (menuPage == S::PACKPAGE) shaderpack::page(ui, realVulkan());
  else if (menuPage != JOURNALPAGE)
    changed |= settingsRows(ui, s, menuPage, beach.N,
                           ctx.dlss.ready ? "DLSS by NVIDIA. Native is DLAA; it draws no larger than the window."
                                          : ("No DLSS: " + ctx.dlss.why + ". Using the first kind.").c_str());
  if (menuPage == S::RECORDPAGE && recordPage(changed)) return;
  if (menuPage == S::WEATHERPAGE)
    ui.labelf("Now: %s, wind %.0f m/s. K goes to the next kind while you play.", S::SKIES[kind], windy());
  if (menuPage == S::SHOWCASE) showcase();
  else if (menuPage == S::POWERPAGE) powerPage();  // in Survival: survival_craft.inc
  else if (menuPage == S::WORLDPAGE) travelPage();
  else if (menuPage == JOURNALPAGE) journalPage();
  if (!menuOpen) return;
  ui.pageEnd(p, menuScroll, t);

  // the rail: what to do, the settings, and the ways out
  const int nPlay = plays() ? (int)std::size(WILD) : (int)std::size(PLAY),
            nSet = (int)std::size(SET) - (plays() ? 0 : 1) - (shaderpack::available ? 0 : 1), n = nPlay + nSet;  // the cheats are for Survival
  // a low window: lower buttons and tabs, so that they do not run into each other
  const bool low_ = p.h < 620;
  const int high = low_ ? 32 : 40, step = high + (low_ ? 4 : 6), foot = p.y + p.h - 24 - 3 * step + (step - high),
            tall = std::clamp((foot - p.y - 46) / n - 2, 20, 40);
  auto tabs = [&](const int* k, int many) {
    for (int i = 0; i < many; i++) {
      if (!shaderpack::available && k[i] == S::PACKPAGE) continue;
      ui.cx = p.x + 20;
      if (ui.tab(name(k[i]), k[i] == JOURNALPAGE              ? UI::NEWS
                 : plays() && k[i] == S::POWERPAGE ? UI::HAMMER
                                                : pageSign<UI>(k[i]), k[i] == menuPage, p.rail - 28, tall))
        menuPage = k[i];
    }
  };
  ui.cy = p.y + 24;
  tabs(plays() ? WILD : PLAY, nPlay);
  ui.matter(p.x + 22.f, ui.cy + 4.f, p.rail - 34.f, 5, UI::RULE);
  ui.cy += 14;
  tabs(SET, nSet);
  ui.cx = p.x + 20;
  ui.cy = foot;
  const bool report = ui.button("Report an issue (F1)", false, p.rail - 28, high);
  ui.cx = p.x + 20;
  ui.cy = foot + step;
  const bool resume = ui.button("Resume (Esc)", true, p.rail - 28, high);
  ui.cx = p.x + 20;
  ui.cy = foot + 2 * step;
  const bool leave = ui.button("Main menu", false, p.rail - 28, high);
  ui.arrive(from, in_);
  if (changed) {
    follow(was);
    s.dirty = true;
    give();
  }
  if (resume || leave) setMenu(false);
  if (report) ticketOpen();
  if (leave) {
    capture(false);
    wantMenu = true;
  }
}

// what is on the page beside the numbers. True: the menu is closed and the recording begins
bool Game::recordPage(bool& changed) {
  using S = Settings;
  Settings& s = set_;
  ui.labelW = 236;
  ui.rowH = 40;
  int q = (int)s[S::RECRATE], z = (int)s[S::RECSIZE];
  static const std::vector<std::string> rates{ "24", "30", "60", "120" }, sizes(Recorder::SIZE, Recorder::SIZE + Recorder::SIZES);
  if (ui.choice("Frames a second", q, rates)) {
    s.v[S::RECRATE] = (float)q;
    changed = true;
  }
  if (ui.choice("Size of the film", z, sizes)) {
    s.v[S::RECSIZE] = (float)z;
    changed = true;
  }
  int at = filmPlace.now_();
  if (ui.dropdown("Save to", at, filmPlace.names, filmPlace.open) && !testing) {
    filmPlace.pick(hwnd, at);
    ui.mDown = ui.mPressed = ui.mReleased = false;
  }
  ui.labelW = 130;
  ui.rowH = 28;
  ui.labelf("%s, %.0f GB free", FilmPlace::shown(filmPlace.at).c_str(), filmPlace.freeGB);
  ui.cy += 10;
  if (ui.button(filmer.busy ? "Finishing the last film" : "Record (F9)", true, 230, 44, UI::FILM) && !filmer.busy) {
    setMenu(false);
    filmAsked = true;
    return true;
  }
  if (ui.button("Open the folder", false, 226, 44, UI::FOLDER)) {
    const std::wstring& d = filmPlace.at;
    platform::createDirectory(d);
    platform::openExternal(d);
  }
  ui.cx = ui.cx0();
  ui.cy += 58;
  ui.words(
      "The game slows down while it records and waits for every picture. The film plays at full speed and never stutters. "
      "You hear nothing meanwhile: the sound is in the film. F9 or Esc stops.");
  if (const std::string t = filmer.said(); !t.empty()) ui.words(t.c_str(), UI::ACCENT);
  return false;
}

void Game::showcase() {
  if (!beach.live()) {
    ui.label("Come down to the ground first.");
    return;
  }
  ui.words("These happen at the spot you look at.");
  ui.cy += 6;
  // sign: that of the power it looks like most (power_signs.h)
  const struct {
    const char* n;
    int what, sign;
  } A[] = { { "Row of blasts", BLASTS, 2 },      { "Giant wave", TIDE, 34 },    { "Crate tower", TOWER, 1 },
            { "Crate wall", WALL, 1 },           { "Rain of rocks", ROCKRAIN, 8 }, { "Rain of balls", BALLRAIN, 11 },
            { "Clear it all away", CLEARALL, 40 } };
  const int many = std::max(2, ui.cw / 230), bw = (ui.cw + 10) / many - 10;
  for (int i = 0; i < (int)std::size(A); i++) {
    if (ui.powerKey(A[i].n, A[i].sign, float(ui.cx0() + i % many * (bw + 10)), float(ui.cy + i / many * 54), (float)bw, 46, false)) {
      setMenu(false);
      show(A[i].what);
      return;
    }
  }
  ui.cx = ui.cx0();
  ui.cy += ((int)std::size(A) + many - 1) / many * 54 + 6;
  Settings& s = set_;
  bool c = false;
  static constexpr const char *T[] = { "Normal", "Slow", "Very slow" }, *GN[] = { "Earth", "Moon", "None" };
  static constexpr float TV[] = { 1, 0.25f, 0.08f }, GV[] = { 9.81f, 1.62f, 0 };
  auto pick = [&](const char* title, const char* const* names, const float* values, int id) {
    ui.heading(title);
    int now = -1;
    for (int k = 0; k < 3; k++)
      if (std::fabs(s[id] - values[k]) < 0.02f) now = k;
    if (const int k = ui.segments(names, 3, now); k >= 0) {
      s.v[id] = values[k];
      c = true;
    }
  };
  pick("Time", T, TV, Settings::SPEED);
  pick("Gravity", GN, GV, Settings::GRAVITY);
  ui.words("H blast, B ball, C crate, R rock, G wave. Alt with a clump in your hand pulls it out long.");
  if (c) {
    s.dirty = true;
    give();
  }
}
