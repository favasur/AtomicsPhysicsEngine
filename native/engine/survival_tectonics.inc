// The living planet under the survival game: a planet-scale plate mosaic, its boundary faults, subducting slabs and
// earthquakes, plus the landforms they raise and cut into the ground.
// Part of struct Game (game.h); included by app.cpp after survival_power.inc.
//
// The world comes from a seed and the planet radius only (sandbox::PlateTectonics): rigid plates on the sphere with
// Euler rotation vectors, Voronoi plate boundaries, boundary motion that makes thrust, normal and rate-state
// strike-slip faults, a slab under every convergent boundary, and elastic stress transfer from each earthquake to
// patches of the other faults. It does not depend on where the player starts: a player may begin far from every
// boundary and feel nothing until a large quake happens nearby. The survival world is 3 km in radius, so the interior
// is sampled in EarthAnalogue mode and the slabs use smallWorldTectonicParams, whose cold core stays cold through a
// session and whose rate-state plate speed clears the 1e-12 m/s slip floor.
//
// Geological time is accelerated: each real second advances the world by TectonicSecondsPerRealSecond, stepped in
// fixed sandbox::PlateTectonics steps so results do not depend on frame rate. Earthquakes are drained from
// pendingEvents() and felt where the player stands: the camera shakes, rock booms, the HUD says what slipped, and the
// journal (Esc) shows the plates, the nearest boundaries and slab, the loading of the nearest faults, and quake
// history. Every geological epoch the plate world rebuilds itself from the fault activity of the last one: plate
// rotation vectors and cell seeds move, plates grow, shrink, split and merge, and boundaries are born or retired, so
// the mosaic is not fixed. Large earthquakes grow fresh scarps on their boundary. The boundary arcs are copied into
// planet::tectonicArcs so the ground itself carries the mountains, trenches, rift valleys and fresh scarps above them
// (planet.h tectonicLift and planetground.glsl tectonicLift are the same function).

namespace {

// ~95 geological years each real second: the first events arrive within a few tens of seconds of play, and the
// cold slab still stays cold for a long session (its thermal time constant is ~24000 years).
constexpr double TectonicSecondsPerRealSecond = 3.0e9;
constexpr double TectonicGeologicalStep = 1.0e8;  // one plate-world step, about 3.2 years
constexpr int TectonicStepsPerTick = 12;          // catch-up limit for one frame (about 0.4 s of real time)
constexpr int TectonicAdvanceGuard = 20000;       // most steps one explicit advance may run
constexpr size_t TectonicLogSize = 4;
constexpr double TectonicMillimetresPerYearPerMps = 3.15576e10;  // 1 m/s in mm per Julian year

}  // namespace

void Game::tectonicsClear() {
  tectWorld.reset();
  planet::tectonicArcCount = 0;  // the ground goes back to its own shape
  tectAccum = tectTime = 0.0;
  tectLastMagnitude = tectLargestMagnitude = 0.0;
  tectSurfaceK = tectSurfaceG = 0.0;
  tectSlabLengthM = tectSlabThicknessM = tectSlabTipDepthM = tectSlabTipCoreK = tectSlabTipAmbientK = 0.0;
  tectSlabSinkMps = tectBrittleDepthM = 0.0;
  tectShake = 0.f;
  tectQuiet = 999.f;
  for (float& f : tectLoad) f = 0.f;
  for (int k = 0; k < 3; k++) {
    tectNearFault[k] = -1;
    tectNearStyle[k] = 0;
    tectNearDistM[k] = 0.0;
  }
  tectPlates = tectFaults = tectSlabs = 0;
  tectNearestFaultM = tectNearestSlabM = 0.0;
  tectSeismogenic = tectDeepNodes = 0;
  tectEvents = tectFelt = 0;
  tectEpochs = tectBorn = tectRetired = tectSplits = tectMerges = 0;
  tectScarps = 0;
  tectScarpM = 0.0;
  tectLog.clear();
}

// Copies the current plate boundaries (start, end, style, height, width, side, scarp offset, centre and span) into
// planet::tectonicArcs. Called at start and after every advance, because an epoch can move, add or retire boundaries.
void Game::syncTectonicLandforms() {
  if (!tectWorld || !planet::wild) {
    planet::tectonicArcCount = 0;
    return;
  }
  const std::vector<sandbox::PlateBoundaryArc>& arcs = tectWorld->boundaries();
  const int count = int(std::min<size_t>(arcs.size(), planet::ARCS));
  for (int i = 0; i < count; i++) {
    const sandbox::PlateBoundaryArc& in = arcs[size_t(i)];
    planet::TectonicArc& out = planet::tectonicArcs[i];
    out.a = { in.start.x, in.start.y, in.start.z };
    out.b = { in.end.x, in.end.y, in.end.z };
    out.style = double(int(in.style));  // 0 convergent, 1 divergent, 2 transform
    out.amp = in.amplitudeFrac;
    out.width = in.widthFrac;
    out.side = in.sideSign;
    out.scarp = in.scarpOffsetM;
    out.scarpCentre = in.scarpCentre;
    out.scarpSpan = in.scarpSpan;
  }
  planet::tectonicArcCount = count;
}

void Game::tectonicsInit() {
  tectonicsClear();
  if (!surv || !planet::wild) return;
  const sandbox::PlanetaryInterior& interior =
      sandbox::PlanetaryInterior::cached(planet::body, planet::R, sandbox::InteriorMode::EarthAnalogue);
  sandbox::PlateWorldParams params;
  // The plate world is the same for every visit to the survival planet; the player's place plays no part in it.
  params.seed = (planet::worldSeed ? planet::worldSeed : 0x77ec70a1c5eed123ull) ^ static_cast<uint64_t>(planet::R);
  params.maxBoundaries = planet::ARCS;
  tectWorld = std::make_unique<sandbox::PlateTectonics>(interior, params);
  syncTectonicLandforms();
  tectQuiet = 999.f;
  refreshTectonicSnapshot();
}

void Game::refreshTectonicSnapshot() {
  if (!tectWorld) return;
  const sandbox::PlateTectonics& w = *tectWorld;
  const planet::D3 n = under();
  const sandbox::D3 here = sandbox::normalized(sandbox::D3{ n.x, n.y, n.z });
  tectPlates = w.plateCount();
  tectFaults = w.faultCount();
  tectSlabs = w.slabCount();
  tectSeismogenic = 0;
  for (int i = 0; i < w.faultCount(); i++) tectSeismogenic += w.fault(i).seismogenicCount();

  // The three boundary faults nearest to the player, nearest first: style, distance and loading.
  for (int k = 0; k < 3; k++) {
    tectNearFault[k] = -1;
    tectNearStyle[k] = 0;
    tectNearDistM[k] = 0.0;
    tectLoad[k] = 0.f;
  }
  double used[3] = { 1e30, 1e30, 1e30 };
  for (int i = 0; i < w.faultCount(); i++) {
    const double angle = std::acos(std::clamp(sandbox::dot3(here, w.boundaries()[size_t(i)].mid), -1.0, 1.0));
    const double dist = angle * w.radiusM();
    for (int k = 0; k < 3; k++) {
      if (dist < used[k]) {
        for (int m = 2; m > k; m--) {
          used[m] = used[m - 1];
          tectNearFault[m] = tectNearFault[m - 1];
          tectNearDistM[m] = tectNearDistM[m - 1];
          tectNearStyle[m] = tectNearStyle[m - 1];
        }
        used[k] = dist;
        tectNearFault[k] = i;
        tectNearDistM[k] = dist;
        tectNearStyle[k] = int(w.boundaries()[size_t(i)].faultStyle);
        break;
      }
    }
  }
  for (int k = 0; k < 3; k++) {
    if (tectNearFault[k] < 0) continue;
    const sandbox::FaultSystem& f = w.fault(tectNearFault[k]);
    double load = 0.0;
    for (const sandbox::FaultPatch& p : f.patches()) {
      if (!p.seismogenic || !(p.criticalShearPa > 0.0)) continue;
      load = std::max(load, p.shearStressPa / p.criticalShearPa);
    }
    tectLoad[k] = float(std::clamp(load, 0.0, 1.5));
  }
  tectNearestFaultM = tectNearFault[0] >= 0 ? tectNearDistM[0] : 0.0;

  // The nearest subducting slab and its cold core.
  double slabAngle = 0.0;
  const int si = w.nearestSlab(here, &slabAngle);
  tectNearestSlabM = si >= 0 ? slabAngle * w.radiusM() : 0.0;
  tectSlabLengthM = tectSlabThicknessM = tectSlabTipDepthM = tectSlabTipCoreK = tectSlabTipAmbientK = 0.0;
  tectSlabSinkMps = tectBrittleDepthM = 0.0;
  tectDeepNodes = 0;
  if (si >= 0) {
    const sandbox::SubductingSlab& slab = w.slab(si);
    tectSlabLengthM = slab.slabLengthM();
    tectSlabThicknessM = slab.slabThicknessM();
    tectSlabSinkMps = slab.sinkingSpeedMps();
    tectBrittleDepthM = slab.maxBrittleDepthM();
    for (const sandbox::SlabNode& node : slab.nodes())
      if (node.deepQuake) tectDeepNodes++;
    if (slab.nodeCount() > 0) {
      const sandbox::SlabNode& tip = slab.node(slab.nodeCount() - 1);
      tectSlabTipDepthM = tip.depthM;
      tectSlabTipCoreK = tip.slabTemperatureK;
      tectSlabTipAmbientK = tip.ambientTemperatureK;
    }
  }
  const sandbox::PlanetaryInterior& interior =
      sandbox::PlanetaryInterior::cached(planet::body, planet::R, sandbox::InteriorMode::EarthAnalogue);
  const sandbox::InteriorSample hereSample = interior.sampleInterior(here, 0.0);
  tectSurfaceK = hereSample.temperatureK;
  tectSurfaceG = hereSample.gravityMps2;
  tectEpochs = w.epochs();
  tectBorn = w.faultsBorn();
  tectRetired = w.faultsRetired();
  tectSplits = w.plateSplits();
  tectMerges = w.plateMerges();
  tectScarps = 0;
  tectScarpM = 0.0;
  for (const sandbox::PlateBoundaryArc& a : w.boundaries()) {
    if (a.scarpOffsetM <= 0.0) continue;
    tectScarps++;
    tectScarpM = std::max(tectScarpM, a.scarpOffsetM);
  }
}

// One new earthquake: how hard it is felt depends on its magnitude, its depth and how far its boundary fault is from
// the player along the surface. Weak or distant ones pass unnoticed; the rest shake the view, sound through the rock
// and are written to the HUD and journal.
void Game::tectonicsFelt(const sandbox::TectonicEvent& e) {
  if (!surv || !tectWorld) return;
  const sandbox::Earthquake& q = e.quake;
  const double R = std::max(tectWorld->radiusM(), 1.0);
  const planet::D3 n = under();
  const sandbox::D3 here = sandbox::normalized(sandbox::D3{ n.x, n.y, n.z });
  // Use the quake's own epicentre: a boundary can be retired by a plate epoch while the event is still pending.
  sandbox::D3 at = e.epicenter;
  if (!(sandbox::dot3(at, at) > 0.25)) {
    if (e.faultIndex < 0 || e.faultIndex >= tectWorld->faultCount()) return;
    at = tectWorld->boundaries()[size_t(e.faultIndex)].mid;
  } else {
    at = sandbox::normalized(at);
  }
  const double angle = std::acos(std::clamp(sandbox::dot3(here, at), -1.0, 1.0));
  const double distanceM = R * angle;
  const double nearness = std::clamp(1.0 - distanceM / (1.15 * R), 0.0, 1.0);
  const double shallow = 1.0 - 0.55 * std::clamp(q.centroidDepthFraction / 0.02, 0.0, 1.0);
  double strength = std::clamp((q.magnitude - 2.0) / 1.4, 0.0, 1.2) * (0.35 + 0.65 * shallow) * nearness;
  if (surv->inCave) strength *= 1.25;  // closed rock carries the shaking better
  if (!(strength >= 0.06)) return;     // not felt from where the player stands

  const float s = float(std::clamp(strength, 0.0, 1.0));
  tectFelt++;
  tectLastMagnitude = q.magnitude;
  tectLargestMagnitude = std::max(tectLargestMagnitude, q.magnitude);
  tectQuiet = 0.f;
  tectShake = std::max(tectShake, 0.55f + 1.1f * s);
  jerk(0.30f + 0.75f * s);
  if (s > 0.35f) sound.boom = 0.55f * s * loud();
  sound.rock = (0.35f + 0.45f * s) * loud();

  const double depthM = q.centroidDepthFraction * R;
  char msg[180];
  if (s >= 0.45f) {
    const char* verb = e.style == sandbox::FaultStyle::Thrust      ? "A thrust fault slips"
                       : e.style == sandbox::FaultStyle::Normal    ? "A normal fault drops"
                                                                   : "A strike-slip fault snaps";
    if (surv->inCave)
      snprintf(msg, sizeof msg, "%s! Dust falls from the cave roof (M %.1f, %.0f m deep).", verb, q.magnitude, depthM);
    else
      snprintf(msg, sizeof msg, "%s. The ground shakes (M %.1f, %.0f m deep).", verb, q.magnitude, depthM);
  } else {
    snprintf(msg, sizeof msg, "A %s tremor runs through the ground (M %.1f).", sandbox::faultStyleName(e.style),
             q.magnitude);
  }
  if (!testing) tell(msg, 4.5f);

  TectonicLogEntry entry;
  entry.magnitude = float(q.magnitude);
  entry.depthM = float(depthM);
  entry.feature = int(e.feature);
  entry.age = 0.f;
  tectLog.insert(tectLog.begin(), entry);
  if (tectLog.size() > TectonicLogSize) tectLog.resize(TectonicLogSize);
  refreshTectonicSnapshot();
}

// Steps the geological clock by geologicalSeconds and feels every earthquake that happened. Non-positive or
// non-finite times are ignored; the work is bounded by TectonicAdvanceGuard steps.
void Game::tectonicsAdvance(double geologicalSeconds) {
  if (!tectWorld || !(geologicalSeconds > 0.0) || !std::isfinite(geologicalSeconds)) return;
  double remaining = geologicalSeconds;
  int calls = 0;
  while (tectWorld && remaining >= TectonicGeologicalStep * (1.0 - 1.0e-9) && calls < TectonicAdvanceGuard) {
    tectWorld->step(TectonicGeologicalStep);
    remaining -= TectonicGeologicalStep;
    calls++;
    const std::vector<sandbox::TectonicEvent>& events = tectWorld->pendingEvents();
    for (const sandbox::TectonicEvent& e : events) {
      tectEvents++;
      tectonicsFelt(e);
    }
    if (tectWorld) tectWorld->clearPendingEvents();
  }
  if (tectWorld) {
    tectTime = tectWorld->timeSeconds();
    syncTectonicLandforms();  // an epoch may have moved, added or retired boundaries
  }
  refreshTectonicSnapshot();
}

void Game::tectonicsTick(float dt) {
  if (!surv || !tectWorld || !(dt > 0.f) || !std::isfinite(dt)) return;
  const double realDt = std::min(double(dt), 1.0);  // a stalled frame must not fast-forward the planet
  tectAccum += realDt * TectonicSecondsPerRealSecond;
  double advance = 0.0;
  int steps = 0;
  while (tectAccum >= TectonicGeologicalStep && steps < TectonicStepsPerTick) {
    tectAccum -= TectonicGeologicalStep;
    advance += TectonicGeologicalStep;
    steps++;
  }
  // too far behind (paused debugger, slow load): drop the backlog rather than spiral
  if (tectAccum > TectonicGeologicalStep * TectonicStepsPerTick) tectAccum = 0.0;
  if (advance > 0.0) tectonicsAdvance(advance);

  tectQuiet += float(realDt);
  for (TectonicLogEntry& l : tectLog) l.age += float(realDt);
  if (tectShake > 0.f) {
    jolt = std::max(jolt, std::min(0.9f, 0.30f * tectShake) * set_[Settings::SHAKE]);
    tectShake = std::max(0.f, tectShake - float(realDt) * 1.6f);
  }
  refreshTectonicSnapshot();
}

// The journal's account of the planet under the player, drawn when the Esc menu shows the journal.
void Game::tectonicsJournal() {
  ui.heading("The planet under your feet");
  if (!tectWorld) {
    ui.words("The ground is still.");
    return;
  }
  char b[360];
  snprintf(b, sizeof b,
           "Your world is %.2f km in radius. The crust here is broken into %d plates; their boundaries carry %d active "
           "faults (%d seismogenic patches) and %d subducting slabs. At the surface here the interior model gives %.1f C "
           "and gravity %.2f m/s2.",
           planet::R / 1000.0, tectPlates, tectFaults, tectSeismogenic, tectSlabs, tectSurfaceK - 273.15, tectSurfaceG);
  ui.words(b);
  if (tectNearFault[0] >= 0) {
    const sandbox::FaultStyle s0 = static_cast<sandbox::FaultStyle>(std::clamp(tectNearStyle[0], 0, 2));
    snprintf(b, sizeof b, "The nearest plate boundary is %.0f m away (%s fault, loaded to %.0f %% of its strength).",
             tectNearestFaultM, sandbox::faultStyleName(s0), tectLoad[0] * 100.0);
    ui.words(b);
    for (int k = 1; k < 3; k++) {
      if (tectNearFault[k] < 0) continue;
      const sandbox::FaultStyle sk = static_cast<sandbox::FaultStyle>(std::clamp(tectNearStyle[k], 0, 2));
      snprintf(b, sizeof b, "  Next nearest: a %s fault %.0f m away, loaded to %.0f %%.", sandbox::faultStyleName(sk),
               tectNearDistM[k], tectLoad[k] * 100.0);
      ui.words(b);
    }
  }
  if (tectSlabs > 0 && tectSlabThicknessM > 0.0) {
    snprintf(b, sizeof b,
             "The nearest cold slab dives under its boundary %.0f m from you: %.0f m thick and %.0f m long, its tip "
             "%.0f m down at %.0f C in %.0f C mantle. It sinks %.1f mm a year; its brittle core reaches %.0f m and "
             "holds %d deep-quake points.",
             tectNearestSlabM, tectSlabThicknessM, tectSlabLengthM, tectSlabTipDepthM, tectSlabTipCoreK - 273.15,
             tectSlabTipAmbientK - 273.15, tectSlabSinkMps * TectonicMillimetresPerYearPerMps, tectBrittleDepthM,
             tectDeepNodes);
    ui.words(b);
  }
  snprintf(b, sizeof b, "The clock is at %.0f years; %d earthquakes have happened across the world, %d were felt here.",
           tectTime / (365.25 * 86400.0), tectEvents, tectFelt);
  ui.words(b);
  if (tectEpochs > 0) {
    if (tectScarpM > 0.0)
      snprintf(b, sizeof b,
               "The plate mosaic has shifted %d times: %d boundaries were born, %d retired, %d plates split and %d "
               "merged. %d boundaries show fresh quake scarps up to %.1f m.",
               tectEpochs, tectBorn, tectRetired, tectSplits, tectMerges, tectScarps, tectScarpM);
    else
      snprintf(b, sizeof b,
               "The plate mosaic has shifted %d times: %d boundaries were born, %d retired, %d plates split and %d "
               "merged.",
               tectEpochs, tectBorn, tectRetired, tectSplits, tectMerges);
    ui.words(b);
  }
  if (tectEvents > 0) {
    snprintf(b, sizeof b, "The strongest was M %.1f.", tectLargestMagnitude);
    ui.words(b);
  }
  for (const TectonicLogEntry& l : tectLog) {
    const sandbox::TectonicFeature feature = static_cast<sandbox::TectonicFeature>(std::clamp(l.feature, 0, 2));
    const sandbox::FaultStyle style = feature == sandbox::TectonicFeature::ThrustStickSlip ? sandbox::FaultStyle::Thrust
                                      : feature == sandbox::TectonicFeature::NormalStickSlip ? sandbox::FaultStyle::Normal
                                                                                             : sandbox::FaultStyle::StrikeSlip;
    snprintf(b, sizeof b, "  M %.1f, %s fault, %.0f m deep, %.0f s ago", l.magnitude, sandbox::faultStyleName(style),
             l.depthM, l.age);
    ui.words(b);
  }
}
