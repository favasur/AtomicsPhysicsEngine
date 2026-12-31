// Bezier road network near the start (road.h): the 127.4 m S-curve from the first test, split at its midpoint through a
// shared node, plus a branch that joins at that node to make a T junction. Segments pin their ends to the shared node
// elevation, so the deck stays continuous across the junction. Part of struct Game (game.h).

void Game::makeRoads() {
  road::clear();
  roadChart = 0;
  if (planet::body != 0 || planet::columnWorld() || planet::foreign) return;
  const planet::D3 n = under();
  double sx, sz;
  W.chart.at(n, sx, sz);
  planet::D3 cx, cz;
  W.chart.axes(n, cx, cz);
  const planet::D3 f = cx * std::sin(yaw) + cz * std::cos(yaw);
  double fx = planet::dot(f, W.chart.X), fz = planet::dot(f, W.chart.Z);
  const double fl = std::hypot(fx, fz);
  if (fl > 1e-9) {
    fx /= fl;
    fz /= fl;
  }
  const double px = fz, pz = -fx;  // to the side of the way you face
  auto at = [&](double ahead, double side) { return road::V2{ sx + fx * ahead + px * side, sz + fz * ahead + pz * side }; };
  road::RoadNetwork& net = road::network();
  net.chart = W.chart;
  net.body = planet::body;
  // the original S-curve control points; De Casteljau at t = 0.5 keeps the exact shape through the shared midpoint node
  const road::V2 s0 = at(8, -62), s1 = at(30, -20), s2 = at(-14, 20), s3 = at(8, 62);
  const road::V2 mid = s0 * 0.125 + s1 * 0.375 + s2 * 0.375 + s3 * 0.125;
  const road::V2 l1 = (s0 + s1) * 0.5, l2 = (s0 + s1 * 2 + s2) * 0.25;
  const road::V2 r1 = (s1 + s2 * 2 + s3) * 0.25, r2 = (s2 + s3) * 0.5;
  const int n0 = net.addNode(s0), n1 = net.addNode(mid), n2 = net.addNode(s3), n3 = net.addNode(at(56, 0));
  // the T junction gets all three procedural markings; per-node rules are optional (see RoadNetwork::setMarking)
  net.setMarking(n1, road::kMarkTurnArcs | road::kMarkStopBars | road::kMarkHatch);
  net.addSegment(n0, n1, l1, l2, 3.5, 0.10, 1.5);   // S-curve, left half
  net.addSegment(n1, n2, r1, r2, 3.5, 0.10, 1.5);   // S-curve, right half
  net.addSegment(n1, n3, at(20, 4), at(42, -4), 3.5, 0.10, 1.5);  // branch, T junction at the midpoint
  net.build();
  updateRoadMesh();
}

void Game::updateRoadMesh() {
  if (!beach.ROADVstage.b) return;  // before Beach::init: planetFrame() calls this on the first frame
  std::vector<road::Vertex> v;
  road::buildMesh(W.chart, W.datum, v);
  double bb[4] = { 0, 0, 0, 0 };
  const std::vector<road::GpuSample> gs = road::network().gpuSamples(W.chart, W.datum, bb);
  beach.setRoads(v, gs, bb[0], bb[1], bb[2], bb[3]);
  roadChart = W.chart.id;
}

// CPU raycast onto H_final in the view chart: march the look ray and bisect the first crossing of the road/terrain surface
bool Game::roadRaycast(double& outX, double& outZ, float maxDist) const {
  if (!beach.live() || planet::body != 0 || planet::columnWorld() || planet::foreign) return false;
  const planet::D3 up = W.chart.dir(eye.x, eye.z);
  planet::D3 cx, cz;
  W.chart.axes(up, cx, cz);
  const Vec3 f = fwd();
  const double dx = cx.x * f.x + up.x * f.y + cz.x * f.z;
  const double dy = cx.y * f.x + up.y * f.y + cz.y * f.z;
  const double dz = cx.z * f.x + up.z * f.y + cz.z * f.z;
  const double ox = eye.x, oy = eye.y + W.datum, oz = eye.z;
  auto surface = [&](double x, double z) {
    const planet::D3 n = W.chart.dir(x, z);
    return road::height(n, planet::height(n));
  };
  auto above = [&](double t) { return oy + dy * t - surface(ox + dx * t, oz + dz * t); };
  const double step = 0.35;
  double tPrev = 0, fPrev = above(0);
  if (fPrev <= 0) {
    outX = ox;
    outZ = oz;
    return true;
  }
  for (double t = step; t <= double(maxDist) + 1e-9; t += step) {
    const double ft = above(t);
    if (ft <= 0) {
      double a = tPrev, b = t;
      for (int i = 0; i < 18; i++) {
        const double m = 0.5 * (a + b);
        if (above(m) > 0) a = m;
        else b = m;
      }
      outX = ox + dx * b;
      outZ = oz + dz * b;
      return true;
    }
    tPrev = t;
    fPrev = ft;
  }
  (void)fPrev;
  return false;
}

// two-click road placement tool (F6): LMB sets the start, LMB again sets the end. A click snaps to an existing node, or
// splits the road it lands on with De Casteljau, or makes a new node. P1 and P2 follow the node tangents, the junction
// pads are rebuilt, and ROADV/ROADG go up through their staging buffers. RMB clears the start; F7 cycles marking rules.
void Game::roadTool(float dt) {
  (void)dt;
  if (in.hit[VK_F6]) {
    in.hit[VK_F6] = false;
    if (plays() || editing || menuOpen || planet::body != 0 || planet::columnWorld() || planet::foreign || !beach.live()) {
      roadToolOn = false;
      tell("Road tool works on the home sandbox planet, on the ground.", 3.f);
    } else {
      roadToolOn = !roadToolOn;
      roadHasStart = false;
      roadToolPrevL = in.left;
      roadToolPrevR = in.right;
      tell(roadToolOn ? "Road tool on: LMB sets start and end; RMB clears start; F7 changes junction markings; F6 exits."
                      : "Road tool off.",
           4.f);
    }
  }
  if (!roadToolOn) {
    roadToolPrevL = in.left;
    roadToolPrevR = in.right;
    return;
  }
  if (in.hit[VK_F7]) {
    in.hit[VK_F7] = false;
    static const uint32_t cycle[] = {
      road::kMarkAll, road::kMarkStopBars | road::kMarkTurnArcs, road::kMarkStopBars | road::kMarkHatch,
      road::kMarkTurnArcs | road::kMarkHatch, road::kMarkStopBars, road::kMarkTurnArcs, road::kMarkHatch, road::kMarkNone,
    };
    constexpr int n = int(sizeof cycle / sizeof cycle[0]);
    int k = 0;
    for (int i = 0; i < n; i++)
      if (cycle[i] == roadMarkPreset) k = (i + 1) % n;
    roadMarkPreset = cycle[k];
    char t[140];
    snprintf(t, sizeof t, "Road tool markings: %s%s%s", roadMarkPreset & road::kMarkTurnArcs ? "turn arcs " : "",
             roadMarkPreset & road::kMarkStopBars ? "stop bars " : "", roadMarkPreset & road::kMarkHatch ? "hatch box" : "");
    tell(roadMarkPreset ? t : "Road tool markings: none", 2.5f);
  }
  if (plays() || editing || menuOpen || planet::body != 0 || planet::columnWorld() || planet::foreign || !beach.live()) {
    roadToolPrevL = in.left;
    roadToolPrevR = in.right;
    in.left = in.right = false;
    return;
  }
  const bool pressL = in.left && !roadToolPrevL, pressR = in.right && !roadToolPrevR;
  roadToolPrevL = in.left;
  roadToolPrevR = in.right;
  if (pressR) {
    roadHasStart = false;
    tell("Road tool: start point cleared.", 2.f);
  }
  if (pressL) {
    double x = 0, z = 0;
    if (!roadRaycast(x, z)) {
      tell("Road tool: aim at the ground within reach.", 2.5f);
    } else if (!roadHasStart) {
      roadStartX = x;
      roadStartZ = z;
      roadHasStart = true;
      tell("Road tool: start set. Aim and click again for the end.", 2.5f);
    } else {
      road::RoadNetwork& net = road::network();
      const int id = net.placeSegment(road::V2{ roadStartX, roadStartZ }, road::V2{ x, z }, 3.5, 0.10, 1.5, roadMarkPreset);
      if (id < 0) {
        tell("Road tool: both clicks hit the same node. Pick another end.", 3.f);
      } else {
        updateRoadMesh();  // rebuilds the strip mesh and ROADG samples into their staging buffers
        roadHasStart = false;
        char t[120];
        snprintf(t, sizeof t, "Road tool: segment %d added (%d nodes, %d segments).", id, int(net.nodes.size()), int(net.segs.size()));
        tell(t, 2.5f);
      }
    }
  }
  in.left = in.right = false;  // the tool consumes its clicks so the sandbox does not dig or throw
}
