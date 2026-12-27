// The buildable generator and its small power grid (sandbox::PowerGrid). Part of struct Game (game.h).
//
// One generator is a source, a load and a copper coil of 18 m in a grid of its own. The grid is solved every tick and
// its wire temperature is stepped with sandbox::PowerGrid::stepWireThermal. A hot coil has more resistance, so the load
// gets less power: the generator's light dims and its E prompt shows the percentage and the wire heat.

// how bright a generator is: 0 when off or cold, up to 1 at full output
float Game::generatorGlow(const Survival::Thing& t) const {
  const auto it = surv->generators.find(thingKey(t));
  if (it == surv->generators.end()) return 0;
  const Survival::Generator& g = it->second;
  if (!g.on || g.burn <= 0) return 0;
  return std::max(0.15f, g.output);
}

void Game::powerTick(float dt) {
  using S = Survival;
  S& s = *surv;
  if (dt <= 0) return;
  bool any = false;
  for (const S::Thing& t : s.things)
    if (t.shape == S::B_GENERATOR) any = true;
  if (!any) return;
  const sandbox::AnalyticAdapter world(planet::body);
  const sandbox::PlanetaryInterior& interior = sandbox::PlanetaryInterior::cached(world, sandbox::InteriorMode::Physical);
  const uint8_t body = (uint8_t)world.body();
  for (const S::Thing& t : s.things) {
    if (t.shape != S::B_GENERATOR) continue;
    S::Generator& g = s.generators[thingKey(t)];
    if (!g.gridReady) {
      g.grid = sandbox::PowerGrid();
      const sandbox::D3 n{ t.n.x, t.n.y, t.n.z };
      const float h = t.y;
      g.sourceId = g.loadId = g.wireId = 0;
      std::string err;
      sandbox::GridNode src;
      src.kind = sandbox::GridNodeKind::VoltageSource;
      src.body = body;
      src.n = n;
      src.height = h + 0.30f;
      src.volts = 0.0;
      src.internalResistanceOhms = 0.0;
      src.maxCurrentAmps = 0.0;
      if (g.grid.addNode(src, &err)) g.sourceId = src.id;
      sandbox::GridNode load;
      load.kind = sandbox::GridNodeKind::Load;
      load.body = body;
      load.n = n;
      load.height = h + 18.30f;  // the coil's 18 m: along the line through the generator
      load.resistanceOhms = 0.30;
      load.maxCurrentAmps = 1000.0;
      if (g.grid.addNode(load, &err)) g.loadId = load.id;
      sandbox::GridWire wire;
      wire.body = body;
      wire.a = g.sourceId;
      wire.b = g.loadId;
      wire.conductor = sandbox::Conductor::Copper;
      wire.crossSectionM2 = 1.0e-6;
      wire.maxCurrentAmps = 1000.0;
      if (g.sourceId && g.loadId && g.grid.addWire(wire, &err)) g.wireId = wire.id;
      if (g.sourceId && g.loadId && g.wireId) {
        g.grid.setConductorTemperatureK(std::clamp((double)g.wireT, 200.0, 1500.0), &err);
        g.gridReady = true;
      }
    }
    if (!g.gridReady) continue;
    bool running = g.on && g.burn > 0;
    if (running) {
      g.burn -= dt;
      if (g.burn <= 0) g.burn = 0, g.on = false, running = false;
    }
    std::string err;
    g.grid.setSource(g.sourceId, running ? 12.0 : 0.0, 0.0, 0.0, &err);
    g.grid.ensureSolved(world, &err);
    const sandbox::D3 genN{ t.n.x, t.n.y, t.n.z };
    const double ambientK = interior.sampleInterior(genN, 0.0).temperatureK;
    const double pressurePa = interior.sampleInterior(genN, 0.0).pressurePa;
    const double cooling = sandbox::DefaultWireCoolingWPerM2K * (1.0 + pressurePa / 100000.0);
    g.grid.stepWireThermal(world, dt, ambientK, cooling, &err);
    g.grid.ensureSolved(world, &err);
    const sandbox::GridWireResult* wr = g.grid.wireResult(g.wireId);
    if (wr) {
      g.wireT = float(wr->conductorTemperatureK);
      g.wireHeat = float(wr->heatWatts);
    }
    if (running && g.loadId) {
      const sandbox::GridNodeResult* lr = g.grid.nodeResult(g.loadId);
      // full load when the copper coil is cold (ambient temperature)
      const double rWire = sandbox::conductorResistivityOhmMeters(sandbox::Conductor::Copper, ambientK) *
                           18.0 / 1.0e-6;
      const double full = 12.0 * 12.0 * 0.30 / ((0.30 + rWire) * (0.30 + rWire));
      g.output = lr ? float(std::clamp(lr->heatWatts / full, 0.0, 1.0)) : 0.f;
    } else g.output = 0;
  }
}
