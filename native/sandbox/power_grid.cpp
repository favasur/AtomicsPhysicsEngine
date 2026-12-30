#include "power_grid.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace sandbox {
namespace {

constexpr std::size_t kNoIndex = static_cast<std::size_t>(-1);
constexpr double kPi = 3.14159265358979323846;

bool fail(std::string* error, const std::string& message) {
  if (error != nullptr) *error = message;
  return false;
}

bool finite(double value) { return std::isfinite(value); }

bool finiteNonNegative(double value) { return std::isfinite(value) && value >= 0.0; }

bool finitePositive(double value) { return std::isfinite(value) && value > 0.0; }

bool validKind(uint8_t kind) { return kind <= static_cast<uint8_t>(GridNodeKind::Switch); }

bool validConductor(uint8_t conductor) { return conductor <= static_cast<uint8_t>(Conductor::Iron); }

bool validPolarity(uint8_t polarity) { return polarity <= static_cast<uint8_t>(Polarity::Neutral); }

bool contactOpen(const GridNode& node) {
  return (node.kind == GridNodeKind::Switch || node.kind == GridNodeKind::Relay) && !node.closed;
}

struct DisjointSet {
  explicit DisjointSet(std::size_t count) : parent(count) {
    for (std::size_t i = 0; i < count; i++) parent[i] = i;
  }

  std::size_t find(std::size_t x) {
    std::size_t root = x;
    while (parent[root] != root) root = parent[root];
    while (parent[x] != root) {
      const std::size_t next = parent[x];
      parent[x] = root;
      x = next;
    }
    return root;
  }

  void unite(std::size_t a, std::size_t b) {
    a = find(a);
    b = find(b);
    if (a == b) return;
    if (a < b) {
      parent[b] = a;
    } else {
      parent[a] = b;
    }
  }

  std::vector<std::size_t> parent;
};

// Dense double Gaussian elimination with scaled partial pivoting. A zero or near-zero pivot relative to its row
// reports a singular or inconsistent network; every returned value must be finite.
bool solveLinearSystem(std::vector<double>& a, std::vector<double>& b, std::size_t n, std::vector<double>& x,
                       std::string* error) {
  x.assign(n, 0.0);
  if (n == 0) return true;
  std::vector<double> scale(n, 0.0);
  for (std::size_t r = 0; r < n; r++) {
    double rowMax = 0.0;
    for (std::size_t c = 0; c < n; c++) rowMax = std::max(rowMax, std::fabs(a[r * n + c]));
    scale[r] = rowMax;
  }
  for (std::size_t col = 0; col < n; col++) {
    std::size_t pivot = col;
    double bestRatio = -1.0;
    for (std::size_t r = col; r < n; r++) {
      const double entry = std::fabs(a[r * n + col]);
      const double ratio = scale[r] > 0.0 ? entry / scale[r] : 0.0;
      if (ratio > bestRatio) {
        bestRatio = ratio;
        pivot = r;
      }
    }
    if (!(bestRatio > 1e-12) || !(std::fabs(a[pivot * n + col]) > 0.0)) {
      return fail(error, "singular or inconsistent electrical network");
    }
    if (pivot != col) {
      for (std::size_t c = 0; c < n; c++) std::swap(a[col * n + c], a[pivot * n + c]);
      std::swap(b[col], b[pivot]);
      std::swap(scale[col], scale[pivot]);
    }
    const double diagonal = a[col * n + col];
    for (std::size_t r = col + 1; r < n; r++) {
      const double factor = a[r * n + col] / diagonal;
      if (factor == 0.0) continue;
      a[r * n + col] = 0.0;
      for (std::size_t c = col + 1; c < n; c++) a[r * n + c] -= factor * a[col * n + c];
      b[r] -= factor * b[col];
    }
  }
  for (std::size_t row = n; row-- > 0;) {
    double sum = b[row];
    for (std::size_t c = row + 1; c < n; c++) sum -= a[row * n + c] * x[c];
    x[row] = sum / a[row * n + row];
    if (!finite(x[row])) return fail(error, "non-finite voltage or current in electrical network");
  }
  return true;
}

}  // namespace

void PowerGrid::markDirty() {
  dirty_ = true;
  solved_ = false;
  nodeResults_.clear();
  wireResults_.clear();
  tripEvents_.clear();
}

void PowerGrid::rebuildNodeIndex() {
  nodeIndex_.clear();
  for (std::size_t i = 0; i < nodes_.size(); i++) nodeIndex_[nodes_[i].id] = i;
}

void PowerGrid::rebuildWireIndex() {
  wireIndex_.clear();
  for (std::size_t i = 0; i < wires_.size(); i++) wireIndex_[wires_[i].id] = i;
}

void PowerGrid::rebuildTransformerIndex() {
  transformerIndex_.clear();
  for (std::size_t i = 0; i < transformers_.size(); i++) transformerIndex_[transformers_[i].id] = i;
}

bool PowerGrid::validateNode(const GridNode& node, std::string* error) const {
  const uint8_t kind = static_cast<uint8_t>(node.kind);
  if (!validKind(kind)) return fail(error, "invalid grid node kind");
  const D3& n = node.n;
  if (!finite(n.x) || !finite(n.y) || !finite(n.z) || n.x * n.x + n.y * n.y + n.z * n.z <= 1e-12) {
    return fail(error, "grid node direction must be finite and non-zero");
  }
  if (!finite(node.height)) return fail(error, "grid node height must be finite");
  if (!finite(node.volts) || !finiteNonNegative(node.internalResistanceOhms) ||
      !finiteNonNegative(node.resistanceOhms) || !finiteNonNegative(node.maxCurrentAmps)) {
    return fail(error, "grid node electrical parameters must be finite and non-negative");
  }
  if (node.kind == GridNodeKind::Load) {
    if (!finitePositive(node.resistanceOhms)) return fail(error, "a load needs positive resistanceOhms");
    if (!finitePositive(node.maxCurrentAmps)) return fail(error, "a load needs positive maxCurrentAmps");
  }
  return true;
}

bool PowerGrid::validateWire(const GridWire& wire, std::string* error) const {
  if (!validConductor(static_cast<uint8_t>(wire.conductor))) return fail(error, "invalid wire conductor");
  if (!validPolarity(static_cast<uint8_t>(wire.polarity))) return fail(error, "invalid wire polarity");
  if (!finitePositive(wire.crossSectionM2)) return fail(error, "wire crossSectionM2 must be positive and finite");
  if (!finitePositive(wire.maxCurrentAmps)) return fail(error, "wire maxCurrentAmps must be positive and finite");
  if (wire.a == wire.b) return fail(error, "wire endpoints must be two distinct nodes");
  const auto a = nodeIndex_.find(wire.a);
  const auto b = nodeIndex_.find(wire.b);
  if (a == nodeIndex_.end() || b == nodeIndex_.end()) return fail(error, "wire endpoint node does not exist");
  if (nodes_[a->second].body != wire.body || nodes_[b->second].body != wire.body) {
    return fail(error, "wire and both endpoint nodes must belong to the same body");
  }
  return true;
}

bool PowerGrid::validateTransformer(const IdealTransformer& transformer, std::string* error) const {
  if (!finitePositive(transformer.ratio)) return fail(error, "transformer ratio must be positive and finite");
  if (transformer.primary == transformer.secondary) {
    return fail(error, "transformer primary and secondary must be distinct nodes");
  }
  const auto primary = nodeIndex_.find(transformer.primary);
  const auto secondary = nodeIndex_.find(transformer.secondary);
  if (primary == nodeIndex_.end() || secondary == nodeIndex_.end()) {
    return fail(error, "transformer endpoint node does not exist");
  }
  if (nodes_[primary->second].body != transformer.body || nodes_[secondary->second].body != transformer.body) {
    return fail(error, "transformer and both endpoint nodes must belong to the same body");
  }
  return true;
}

bool PowerGrid::addNode(GridNode& node, std::string* error) {
  if (error != nullptr) error->clear();
  if (!validateNode(node, error)) return false;
  uint64_t id = node.id;
  if (id == 0) {
    if (nextNodeId_ == 0 || nodeIndex_.find(nextNodeId_) != nodeIndex_.end()) {
      return fail(error, "grid node id space exhausted");
    }
    id = nextNodeId_++;
  } else {
    if (nodeIndex_.find(id) != nodeIndex_.end()) return fail(error, "duplicate grid node id");
    if (id >= nextNodeId_) {
      if (id == (std::numeric_limits<uint64_t>::max)()) {
        nextNodeId_ = 0;
      } else {
        nextNodeId_ = id + 1;
      }
    }
  }
  node.id = id;
  nodes_.push_back(node);
  nodeIndex_[id] = nodes_.size() - 1;
  markDirty();
  return true;
}

bool PowerGrid::addWire(GridWire& wire, std::string* error) {
  if (error != nullptr) error->clear();
  if (!validateWire(wire, error)) return false;
  uint64_t id = wire.id;
  if (id == 0) {
    if (nextWireId_ == 0 || wireIndex_.find(nextWireId_) != wireIndex_.end()) {
      return fail(error, "grid wire id space exhausted");
    }
    id = nextWireId_++;
  } else {
    if (wireIndex_.find(id) != wireIndex_.end()) return fail(error, "duplicate grid wire id");
    if (id >= nextWireId_) {
      if (id == (std::numeric_limits<uint64_t>::max)()) {
        nextWireId_ = 0;
      } else {
        nextWireId_ = id + 1;
      }
    }
  }
  wire.id = id;
  wires_.push_back(wire);
  wireIndex_[id] = wires_.size() - 1;
  WireThermalState thermal;
  thermal.substance = conductorSubstance(wire.conductor);
  const BulkProperties props = bulkProperties(thermal.substance, RoomTemperatureK);
  thermal.massKg = props.densityKgM3 * wire.crossSectionM2;  // nominal 1 m length until the world span is known
  thermal.temperatureK = conductorTemperatureK_;
  thermal.body = ThermalBody(thermal.substance, thermal.massKg, thermal.temperatureK);
  wireThermals_.push_back(thermal);
  markDirty();
  return true;
}

bool PowerGrid::addTransformer(IdealTransformer& transformer, std::string* error) {
  if (error != nullptr) error->clear();
  if (!validateTransformer(transformer, error)) return false;
  uint64_t id = transformer.id;
  if (id == 0) {
    if (nextTransformerId_ == 0 || transformerIndex_.find(nextTransformerId_) != transformerIndex_.end()) {
      return fail(error, "grid transformer id space exhausted");
    }
    id = nextTransformerId_++;
  } else {
    if (transformerIndex_.find(id) != transformerIndex_.end()) return fail(error, "duplicate grid transformer id");
    if (id >= nextTransformerId_) {
      if (id == (std::numeric_limits<uint64_t>::max)()) {
        nextTransformerId_ = 0;
      } else {
        nextTransformerId_ = id + 1;
      }
    }
  }
  transformer.id = id;
  transformers_.push_back(transformer);
  transformerIndex_[id] = transformers_.size() - 1;
  markDirty();
  return true;
}

bool PowerGrid::removeWire(uint64_t id, std::string* error) {
  if (error != nullptr) error->clear();
  const auto it = wireIndex_.find(id);
  if (it == wireIndex_.end()) return fail(error, "unknown grid wire id");
  const std::size_t index = it->second;
  wires_.erase(wires_.begin() + static_cast<std::ptrdiff_t>(index));
  if (index < wireThermals_.size()) wireThermals_.erase(wireThermals_.begin() + static_cast<std::ptrdiff_t>(index));
  rebuildWireIndex();
  markDirty();
  return true;
}

bool PowerGrid::removeTransformer(uint64_t id, std::string* error) {
  if (error != nullptr) error->clear();
  const auto it = transformerIndex_.find(id);
  if (it == transformerIndex_.end()) return fail(error, "unknown grid transformer id");
  transformers_.erase(transformers_.begin() + static_cast<std::ptrdiff_t>(it->second));
  rebuildTransformerIndex();
  markDirty();
  return true;
}

bool PowerGrid::removeNode(uint64_t id, std::string* error) {
  if (error != nullptr) error->clear();
  const auto it = nodeIndex_.find(id);
  if (it == nodeIndex_.end()) return fail(error, "unknown grid node id");
  for (const GridWire& wire : wires_) {
    if (wire.a == id || wire.b == id) return fail(error, "grid node is still used by a wire");
  }
  for (const IdealTransformer& transformer : transformers_) {
    if (transformer.primary == id || transformer.secondary == id) {
      return fail(error, "grid node is still used by a transformer");
    }
  }
  nodes_.erase(nodes_.begin() + static_cast<std::ptrdiff_t>(it->second));
  rebuildNodeIndex();
  markDirty();
  return true;
}

const GridNode* PowerGrid::findNode(uint64_t id) const {
  const auto it = nodeIndex_.find(id);
  return it == nodeIndex_.end() ? nullptr : &nodes_[it->second];
}

const GridWire* PowerGrid::findWire(uint64_t id) const {
  const auto it = wireIndex_.find(id);
  return it == wireIndex_.end() ? nullptr : &wires_[it->second];
}

const IdealTransformer* PowerGrid::findTransformer(uint64_t id) const {
  const auto it = transformerIndex_.find(id);
  return it == transformerIndex_.end() ? nullptr : &transformers_[it->second];
}

std::vector<GridNode> PowerGrid::nodes() const {
  std::vector<GridNode> out = nodes_;
  std::sort(out.begin(), out.end(), [](const GridNode& a, const GridNode& b) { return a.id < b.id; });
  return out;
}

std::vector<GridWire> PowerGrid::wires() const {
  std::vector<GridWire> out = wires_;
  std::sort(out.begin(), out.end(), [](const GridWire& a, const GridWire& b) { return a.id < b.id; });
  return out;
}

std::vector<IdealTransformer> PowerGrid::transformers() const {
  std::vector<IdealTransformer> out = transformers_;
  std::sort(out.begin(), out.end(), [](const IdealTransformer& a, const IdealTransformer& b) { return a.id < b.id; });
  return out;
}

std::vector<GridNode> PowerGrid::nodes(int body) const {
  std::vector<GridNode> out;
  if (body < 0 || body > 255) return out;
  const uint8_t want = static_cast<uint8_t>(body);
  for (const GridNode& node : nodes_) {
    if (node.body == want) out.push_back(node);
  }
  std::sort(out.begin(), out.end(), [](const GridNode& a, const GridNode& b) { return a.id < b.id; });
  return out;
}

std::vector<GridWire> PowerGrid::wires(int body) const {
  std::vector<GridWire> out;
  if (body < 0 || body > 255) return out;
  const uint8_t want = static_cast<uint8_t>(body);
  for (const GridWire& wire : wires_) {
    if (wire.body == want) out.push_back(wire);
  }
  std::sort(out.begin(), out.end(), [](const GridWire& a, const GridWire& b) { return a.id < b.id; });
  return out;
}

std::vector<IdealTransformer> PowerGrid::transformers(int body) const {
  std::vector<IdealTransformer> out;
  if (body < 0 || body > 255) return out;
  const uint8_t want = static_cast<uint8_t>(body);
  for (const IdealTransformer& transformer : transformers_) {
    if (transformer.body == want) out.push_back(transformer);
  }
  std::sort(out.begin(), out.end(), [](const IdealTransformer& a, const IdealTransformer& b) { return a.id < b.id; });
  return out;
}

bool PowerGrid::setSwitchClosed(uint64_t id, bool closed, std::string* error) {
  if (error != nullptr) error->clear();
  const auto it = nodeIndex_.find(id);
  if (it == nodeIndex_.end()) return fail(error, "unknown grid node id");
  GridNode& node = nodes_[it->second];
  if (node.kind != GridNodeKind::Switch) return fail(error, "node is not a switch");
  if (node.closed == closed) return true;
  node.closed = closed;
  markDirty();
  return true;
}

bool PowerGrid::setRelayClosed(uint64_t id, bool closed, std::string* error) {
  if (error != nullptr) error->clear();
  const auto it = nodeIndex_.find(id);
  if (it == nodeIndex_.end()) return fail(error, "unknown grid node id");
  GridNode& node = nodes_[it->second];
  if (node.kind != GridNodeKind::Relay) return fail(error, "node is not a relay");
  if (node.closed == closed) return true;
  node.closed = closed;
  markDirty();
  return true;
}

bool PowerGrid::setSource(uint64_t id, double volts, double internalResistanceOhms, double maxCurrentAmps,
                          std::string* error) {
  if (error != nullptr) error->clear();
  const auto it = nodeIndex_.find(id);
  if (it == nodeIndex_.end()) return fail(error, "unknown grid node id");
  GridNode& node = nodes_[it->second];
  if (node.kind != GridNodeKind::VoltageSource) return fail(error, "node is not a voltage source");
  if (!finite(volts) || !finiteNonNegative(internalResistanceOhms) || !finiteNonNegative(maxCurrentAmps)) {
    return fail(error, "source parameters must be finite and non-negative");
  }
  if (node.volts == volts && node.internalResistanceOhms == internalResistanceOhms &&
      node.maxCurrentAmps == maxCurrentAmps) {
    return true;
  }
  node.volts = volts;
  node.internalResistanceOhms = internalResistanceOhms;
  node.maxCurrentAmps = maxCurrentAmps;
  markDirty();
  return true;
}

bool PowerGrid::setLoad(uint64_t id, double resistanceOhms, double maxCurrentAmps, std::string* error) {
  if (error != nullptr) error->clear();
  const auto it = nodeIndex_.find(id);
  if (it == nodeIndex_.end()) return fail(error, "unknown grid node id");
  GridNode& node = nodes_[it->second];
  if (node.kind != GridNodeKind::Load) return fail(error, "node is not a load");
  if (!finitePositive(resistanceOhms)) return fail(error, "load resistanceOhms must be positive and finite");
  if (!finitePositive(maxCurrentAmps)) return fail(error, "load maxCurrentAmps must be positive and finite");
  if (node.resistanceOhms == resistanceOhms && node.maxCurrentAmps == maxCurrentAmps) return true;
  node.resistanceOhms = resistanceOhms;
  node.maxCurrentAmps = maxCurrentAmps;
  markDirty();
  return true;
}

bool PowerGrid::setWireGeometry(uint64_t id, Conductor conductor, double crossSectionM2, std::string* error) {
  if (error != nullptr) error->clear();
  const auto it = wireIndex_.find(id);
  if (it == wireIndex_.end()) return fail(error, "unknown grid wire id");
  GridWire& wire = wires_[it->second];
  if (!validConductor(static_cast<uint8_t>(conductor))) return fail(error, "invalid wire conductor");
  if (!finitePositive(crossSectionM2)) return fail(error, "wire crossSectionM2 must be positive and finite");
  if (wire.conductor == conductor && wire.crossSectionM2 == crossSectionM2) return true;
  wire.conductor = conductor;
  wire.crossSectionM2 = crossSectionM2;
  markDirty();
  return true;
}

bool PowerGrid::setWireRating(uint64_t id, double maxCurrentAmps, std::string* error) {
  if (error != nullptr) error->clear();
  const auto it = wireIndex_.find(id);
  if (it == wireIndex_.end()) return fail(error, "unknown grid wire id");
  GridWire& wire = wires_[it->second];
  if (!finitePositive(maxCurrentAmps)) return fail(error, "wire maxCurrentAmps must be positive and finite");
  if (wire.maxCurrentAmps == maxCurrentAmps) return true;
  wire.maxCurrentAmps = maxCurrentAmps;
  markDirty();
  return true;
}

bool PowerGrid::setWireInsulation(uint64_t id, bool insulated, Polarity polarity, std::string* error) {
  if (error != nullptr) error->clear();
  const auto it = wireIndex_.find(id);
  if (it == wireIndex_.end()) return fail(error, "unknown grid wire id");
  GridWire& wire = wires_[it->second];
  if (!validPolarity(static_cast<uint8_t>(polarity))) return fail(error, "invalid wire polarity");
  if (wire.insulated == insulated && wire.polarity == polarity) return true;
  wire.insulated = insulated;
  wire.polarity = polarity;
  markDirty();
  return true;
}

bool PowerGrid::setTransformerRatio(uint64_t id, double ratio, std::string* error) {
  if (error != nullptr) error->clear();
  const auto it = transformerIndex_.find(id);
  if (it == transformerIndex_.end()) return fail(error, "unknown grid transformer id");
  if (!finitePositive(ratio)) return fail(error, "transformer ratio must be positive and finite");
  IdealTransformer& transformer = transformers_[it->second];
  if (transformer.ratio == ratio) return true;
  transformer.ratio = ratio;
  markDirty();
  return true;
}

bool PowerGrid::setConductorTemperatureK(double temperatureK, std::string* error) {
  if (error != nullptr) error->clear();
  if (!finitePositive(temperatureK)) return fail(error, "conductor temperature must be positive and finite");
  const double copper = conductorResistivityOhmMeters(Conductor::Copper, temperatureK);
  const double iron = conductorResistivityOhmMeters(Conductor::Iron, temperatureK);
  if (!finitePositive(copper) || !finitePositive(iron)) {
    return fail(error, "conductor temperature has no finite positive copper and iron resistivity");
  }
  bool changed = conductorTemperatureK_ != temperatureK;
  for (const WireThermalState& thermal : wireThermals_)
    if (thermal.temperatureK != temperatureK) changed = true;
  if (!changed) return true;
  conductorTemperatureK_ = temperatureK;
  for (WireThermalState& thermal : wireThermals_) {
    thermal.temperatureK = temperatureK;
    if (thermal.body.valid()) thermal.body.setTemperature(temperatureK);
  }
  markDirty();
  return true;
}

bool PowerGrid::wireTemperatureK(uint64_t id, double& out) const {
  const auto it = wireIndex_.find(id);
  if (it == wireIndex_.end()) return false;
  if (it->second < wireThermals_.size()) out = wireThermals_[it->second].temperatureK;
  else out = conductorTemperatureK_;
  return true;
}

bool PowerGrid::stepWireThermal(const WorldAdapter& world, double dtSeconds, double ambientK,
                                double coolingWattsPerM2K, std::string* error) {
  if (error != nullptr) error->clear();
  if (!finiteNonNegative(dtSeconds)) return fail(error, "wire thermal dt must be non-negative and finite");
  if (!finiteNonNegative(ambientK) || ambientK > ThermalBody::MaxTemperatureK) {
    return fail(error, "wire ambient temperature must be finite and in range");
  }
  if (!finiteNonNegative(coolingWattsPerM2K)) {
    return fail(error, "wire cooling coefficient must be non-negative and finite");
  }
  if (dtSeconds == 0.0) return true;
  if (!ensureSolved(world, error)) return false;
  if (wireThermals_.size() != wires_.size()) return fail(error, "internal wire thermal state mismatch");

  const double radius = world.radius();
  if (!finitePositive(radius)) return fail(error, "world adapter radius must be positive and finite");
  const uint8_t body = static_cast<uint8_t>(world.body());
  const std::size_t N = nodes_.size();
  std::vector<double> px(N, 0.0), py(N, 0.0), pz(N, 0.0);
  for (std::size_t i = 0; i < N; i++) {
    if (nodes_[i].body != body) continue;
    const PlanetAnchor anchor{ nodes_[i].n.x, nodes_[i].n.y, nodes_[i].n.z, nodes_[i].height };
    double x = 0.0, y = 0.0, z = 0.0;
    world.planetPoint(anchor, x, y, z);
    if (!finite(x) || !finite(y) || !finite(z)) {
      return fail(error, "world adapter returned a non-finite planet point");
    }
    px[i] = x, py[i] = y, pz[i] = z;
  }

  std::vector<WireThermalState> updated = wireThermals_;
  bool changed = false;
  for (std::size_t wi = 0; wi < wires_.size(); wi++) {
    const GridWire& wire = wires_[wi];
    if (wire.body != body) continue;
    const auto ia = nodeIndex_.find(wire.a);
    const auto ib = nodeIndex_.find(wire.b);
    if (ia == nodeIndex_.end() || ib == nodeIndex_.end()) {
      return fail(error, "wire endpoint node does not exist");
    }
    const double dx = px[ia->second] - px[ib->second];
    const double dy = py[ia->second] - py[ib->second];
    const double dz = pz[ia->second] - pz[ib->second];
    const double length = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (!finite(length)) return fail(error, "wire length is not finite");
    if (!(length > 0.0) || wire.failed) continue;  // burned or zero-length wires do not heat

    WireThermalState& thermal = updated[wi];
    const Substance substance = conductorSubstance(wire.conductor);
    const BulkProperties props = bulkProperties(substance, RoomTemperatureK);
    const double massKg = props.densityKgM3 * wire.crossSectionM2 * length;
    if (!finitePositive(massKg)) return fail(error, "wire thermal mass must be positive and finite");
    if (!thermal.body.valid() || thermal.substance != substance ||
        std::fabs(thermal.massKg - massKg) > 1e-12 * std::max(1.0, massKg)) {
      thermal.substance = substance;
      thermal.massKg = massKg;
      thermal.temperatureK = std::clamp(thermal.temperatureK, 1.0, ThermalBody::MaxTemperatureK);
      thermal.body = ThermalBody(substance, massKg, thermal.temperatureK);
    }
    const double heatWatts = wi < wireResults_.size() ? wireResults_[wi].heatWatts : 0.0;
    if (!finiteNonNegative(heatWatts)) return fail(error, "wire Joule heat is not finite");
    const double circumference = 2.0 * std::sqrt(kPi * wire.crossSectionM2);
    const double surfaceM2 = circumference * length;
    const double coolingWPerK = coolingWattsPerM2K * surfaceM2;
    if (!finiteNonNegative(coolingWPerK)) return fail(error, "wire cooling conductance is not finite");

    const double oldTemperature = thermal.temperatureK;
    if (heatWatts == 0.0 && oldTemperature == ambientK) continue;  // already at equilibrium
    if (!thermal.body.step(ambientK, dtSeconds, coolingWPerK, heatWatts)) {
      return fail(error, "wire ThermalBody step failed");
    }
    double newTemperature = thermal.body.temperatureK();
    if (!finitePositive(newTemperature)) return fail(error, "wire temperature is not finite");
    const double maxTemperature = props.boilingPointK - 1e-6;
    if (newTemperature > maxTemperature) {  // keep the resistivity model inside its finite liquid range
      thermal.body.setTemperature(maxTemperature);
      newTemperature = maxTemperature;
    }
    thermal.temperatureK = newTemperature;
    if (newTemperature != oldTemperature) changed = true;
  }
  wireThermals_ = std::move(updated);
  if (changed) markDirty();
  return true;
}

bool PowerGrid::resetFailures() {
  bool changed = false;
  for (GridNode& node : nodes_) {
    if (node.failed) {
      node.failed = false;
      changed = true;
    }
  }
  for (GridWire& wire : wires_) {
    if (wire.failed) {
      wire.failed = false;
      changed = true;
    }
  }
  if (changed) markDirty();
  return true;
}

bool PowerGrid::solvePass(const WorldAdapter& world, const std::vector<uint8_t>& nodeFailed,
                          const std::vector<uint8_t>& wireFailed, uint32_t iteration,
                          std::vector<GridNodeResult>& nodeResults, std::vector<GridWireResult>& wireResults,
                          std::vector<GridTripEvent>& trips, std::string* error) const {
  const std::size_t N = nodes_.size();
  const std::size_t W = wires_.size();
  const std::size_t T = transformers_.size();
  if (nodeFailed.size() != N || wireFailed.size() != W) return fail(error, "internal grid failure state mismatch");
  nodeResults.assign(N, GridNodeResult{});
  wireResults.assign(W, GridWireResult{});
  trips.clear();

  const double radius = world.radius();
  if (!finitePositive(radius)) return fail(error, "world adapter radius must be positive and finite");
  const uint8_t body = static_cast<uint8_t>(world.body());

  std::vector<uint8_t> activeNode(N, 0), activeWire(W, 0), activeTransformer(T, 0);
  for (std::size_t i = 0; i < N; i++) activeNode[i] = nodes_[i].body == body ? 1 : 0;
  for (std::size_t i = 0; i < W; i++) activeWire[i] = wires_[i].body == body ? 1 : 0;
  for (std::size_t i = 0; i < T; i++) activeTransformer[i] = transformers_[i].body == body ? 1 : 0;

  // Full 3D planet-space positions at each node's anchor; wire spans are chords between these points.
  std::vector<double> px(N, 0.0), py(N, 0.0), pz(N, 0.0);
  for (std::size_t i = 0; i < N; i++) {
    if (!activeNode[i]) continue;
    const PlanetAnchor anchor{ nodes_[i].n.x, nodes_[i].n.y, nodes_[i].n.z, nodes_[i].height };
    double x = 0.0, y = 0.0, z = 0.0;
    world.planetPoint(anchor, x, y, z);
    if (!finite(x) || !finite(y) || !finite(z)) {
      return fail(error, "world adapter returned a non-finite planet point");
    }
    px[i] = x;
    py[i] = y;
    pz[i] = z;
  }

  // Derive each active wire's metric chord and resistance, even for wires already burned open.
  for (std::size_t wi = 0; wi < W; wi++) {
    if (!activeWire[wi]) continue;
    const GridWire& wire = wires_[wi];
    const auto ia = nodeIndex_.find(wire.a);
    const auto ib = nodeIndex_.find(wire.b);
    if (ia == nodeIndex_.end() || ib == nodeIndex_.end()) return fail(error, "wire endpoint node does not exist");
    const double dx = px[ia->second] - px[ib->second];
    const double dy = py[ia->second] - py[ib->second];
    const double dz = pz[ia->second] - pz[ib->second];
    const double length = std::sqrt(dx * dx + dy * dy + dz * dz);
    const double temperatureK = wi < wireThermals_.size() ? wireThermals_[wi].temperatureK : conductorTemperatureK_;
    const double resistivity = conductorResistivityOhmMeters(wire.conductor, temperatureK);
    const double resistance = resistivity * length / wire.crossSectionM2;
    if (!finite(length) || !finite(resistivity) || !(resistivity > 0.0) || !finite(resistance)) {
      return fail(error, "wire length or resistance is not finite");
    }
    if (!wireFailed[wi]) {
      if (!(length > 0.0)) return fail(error, "a live wire cannot have zero length");
      if (!(resistance > 0.0)) return fail(error, "a live wire resistance must be positive and finite");
      if (!finite(1.0 / resistance)) return fail(error, "wire resistance is too small to solve in double precision");
    }
    wireResults[wi].lengthMeters = length;
    wireResults[wi].resistanceOhms = resistance;
    wireResults[wi].conductorTemperatureK = temperatureK;
    wireResults[wi].resistivityOhmMeters = resistivity;
  }

  // Electrical nets: node cores plus two terminal elements per wire. Closed junctions join a wire terminal to the
  // node core; an open Switch/Relay leaves each terminal isolated in its own net.
  const std::size_t elements = N + 2 * W;
  DisjointSet netDsu(elements);
  for (std::size_t wi = 0; wi < W; wi++) {
    if (!activeWire[wi] || wireFailed[wi]) continue;
    const GridWire& wire = wires_[wi];
    const auto ia = nodeIndex_.find(wire.a);
    const auto ib = nodeIndex_.find(wire.b);
    if (ia == nodeIndex_.end() || ib == nodeIndex_.end()) return fail(error, "wire endpoint node does not exist");
    const std::size_t ea = N + 2 * wi;
    const std::size_t eb = ea + 1;
    if (!contactOpen(nodes_[ia->second])) netDsu.unite(ia->second, ea);
    if (!contactOpen(nodes_[ib->second])) netDsu.unite(ib->second, eb);
  }

  // A net exists only if something electrical touches it: a live wire terminal, a shunt/reference device, or a
  // transformer winding. Dead connector/switch cores are left out instead of creating empty 0 = 0 rows.
  std::vector<uint8_t> usedRoot(elements, 0);
  for (std::size_t wi = 0; wi < W; wi++) {
    if (!activeWire[wi] || wireFailed[wi]) continue;
    const std::size_t ea = N + 2 * wi;
    usedRoot[netDsu.find(ea)] = 1;
    usedRoot[netDsu.find(ea + 1)] = 1;
  }
  for (std::size_t i = 0; i < N; i++) {
    if (!activeNode[i]) continue;
    const GridNode& node = nodes_[i];
    const bool needed = node.kind == GridNodeKind::Ground || node.kind == GridNodeKind::VoltageSource ||
                        (node.kind == GridNodeKind::Load && !nodeFailed[i]);
    if (needed) usedRoot[netDsu.find(i)] = 1;
  }
  for (std::size_t ti = 0; ti < T; ti++) {
    if (!activeTransformer[ti]) continue;
    const IdealTransformer& transformer = transformers_[ti];
    const auto pi = nodeIndex_.find(transformer.primary);
    const auto si = nodeIndex_.find(transformer.secondary);
    if (pi == nodeIndex_.end() || si == nodeIndex_.end()) {
      return fail(error, "transformer endpoint node does not exist");
    }
    usedRoot[netDsu.find(pi->second)] = 1;
    usedRoot[netDsu.find(si->second)] = 1;
  }

  std::vector<std::size_t> rootNet(elements, kNoIndex);
  std::size_t netCount = 0;
  for (std::size_t e = 0; e < elements; e++) {
    if (netDsu.find(e) == e && usedRoot[e]) rootNet[e] = netCount++;
  }
  auto netOf = [&](std::size_t element) -> std::size_t {
    const std::size_t root = netDsu.find(element);
    return rootNet[root];
  };

  std::vector<std::size_t> coreNet(N, kNoIndex);
  for (std::size_t i = 0; i < N; i++) {
    if (activeNode[i]) coreNet[i] = netOf(i);
  }
  std::vector<std::size_t> endNetA(W, kNoIndex), endNetB(W, kNoIndex);
  for (std::size_t wi = 0; wi < W; wi++) {
    if (!activeWire[wi] || wireFailed[wi]) continue;
    endNetA[wi] = netOf(N + 2 * wi);
    endNetB[wi] = netOf(N + 2 * wi + 1);
    if (endNetA[wi] == kNoIndex || endNetB[wi] == kNoIndex) return fail(error, "internal wire net was not created");
  }

  std::vector<uint8_t> grounded(netCount, 0), referenced(netCount, 0);
  for (std::size_t i = 0; i < N; i++) {
    if (!activeNode[i] || coreNet[i] == kNoIndex) continue;
    const GridNode& node = nodes_[i];
    const std::size_t net = coreNet[i];
    if (node.kind == GridNodeKind::Ground) {
      grounded[net] = 1;
      referenced[net] = 1;
    } else if (node.kind == GridNodeKind::VoltageSource) {
      referenced[net] = 1;
    } else if (node.kind == GridNodeKind::Load && !nodeFailed[i]) {
      referenced[net] = 1;
    }
  }

  // Split the electrical network into resistor/transformer-connected groups; each referenced group is one MNA block.
  DisjointSet groupDsu(netCount);
  for (std::size_t wi = 0; wi < W; wi++) {
    if (!activeWire[wi] || wireFailed[wi]) continue;
    if (endNetA[wi] != endNetB[wi]) groupDsu.unite(endNetA[wi], endNetB[wi]);
  }
  for (std::size_t ti = 0; ti < T; ti++) {
    if (!activeTransformer[ti]) continue;
    const IdealTransformer& transformer = transformers_[ti];
    const auto pi = nodeIndex_.find(transformer.primary);
    const auto si = nodeIndex_.find(transformer.secondary);
    if (pi == nodeIndex_.end() || si == nodeIndex_.end()) {
      return fail(error, "transformer endpoint node does not exist");
    }
    const std::size_t p = coreNet[pi->second];
    const std::size_t s = coreNet[si->second];
    if (p == kNoIndex || s == kNoIndex) return fail(error, "internal transformer net was not created");
    if (p == s) return fail(error, "transformer connects the same electrical net");
    groupDsu.unite(p, s);
  }
  std::vector<std::size_t> rootGroup(netCount, kNoIndex), groupOfNet(netCount, kNoIndex);
  std::size_t groupCount = 0;
  for (std::size_t net = 0; net < netCount; net++) {
    const std::size_t root = groupDsu.find(net);
    if (rootGroup[root] == kNoIndex) rootGroup[root] = groupCount++;
    groupOfNet[net] = rootGroup[root];
  }

  std::vector<std::vector<std::size_t>> groupNets(groupCount), groupWires(groupCount), groupLoads(groupCount),
      groupSources(groupCount), groupTransformers(groupCount);
  std::vector<uint8_t> groupReferenced(groupCount, 0);
  for (std::size_t net = 0; net < netCount; net++) {
    const std::size_t group = groupOfNet[net];
    groupNets[group].push_back(net);
    if (referenced[net]) groupReferenced[group] = 1;
  }
  for (std::size_t wi = 0; wi < W; wi++) {
    if (!activeWire[wi] || wireFailed[wi]) continue;
    groupWires[groupOfNet[endNetA[wi]]].push_back(wi);
  }
  for (std::size_t i = 0; i < N; i++) {
    if (!activeNode[i] || coreNet[i] == kNoIndex) continue;
    const GridNode& node = nodes_[i];
    const std::size_t group = groupOfNet[coreNet[i]];
    if (node.kind == GridNodeKind::VoltageSource) {
      groupSources[group].push_back(i);
    } else if (node.kind == GridNodeKind::Load && !nodeFailed[i]) {
      groupLoads[group].push_back(i);
    }
  }
  for (std::size_t ti = 0; ti < T; ti++) {
    if (!activeTransformer[ti]) continue;
    const IdealTransformer& transformer = transformers_[ti];
    const auto pi = nodeIndex_.find(transformer.primary);
    if (pi == nodeIndex_.end()) return fail(error, "transformer endpoint node does not exist");
    const std::size_t p = coreNet[pi->second];
    if (p == kNoIndex) return fail(error, "internal transformer net was not created");
    groupTransformers[groupOfNet[p]].push_back(ti);
  }

  std::vector<double> netVoltage(netCount, 0.0);
  std::vector<double> sourceCurrent(N, 0.0);
  std::vector<std::size_t> netVar(netCount, kNoIndex);

  for (std::size_t group = 0; group < groupCount; group++) {
    // A group with no ground/source/load has an arbitrary common-mode voltage; report zero volts and no current.
    if (!groupReferenced[group]) continue;
    const std::vector<std::size_t>& nets = groupNets[group];
    const std::size_t localNets = nets.size();
    for (std::size_t j = 0; j < localNets; j++) netVar[nets[j]] = j;
    const std::size_t sourceCount = groupSources[group].size();
    const std::size_t transformerCount = groupTransformers[group].size();
    const std::size_t dim = localNets + sourceCount + transformerCount;
    std::vector<double> matrix(dim * dim, 0.0), rhs(dim, 0.0), solution;

    for (std::size_t wi : groupWires[group]) {
      const std::size_t p = endNetA[wi];
      const std::size_t q = endNetB[wi];
      if (p == q) continue;
      const double conductance = 1.0 / wireResults[wi].resistanceOhms;
      if (!finite(conductance)) return fail(error, "wire conductance is not finite");
      const std::size_t lp = netVar[p];
      const std::size_t lq = netVar[q];
      if (!grounded[p]) {
        matrix[lp * dim + lp] += conductance;
        matrix[lp * dim + lq] -= conductance;
      }
      if (!grounded[q]) {
        matrix[lq * dim + lq] += conductance;
        matrix[lq * dim + lp] -= conductance;
      }
    }

    for (std::size_t nodeIndex : groupLoads[group]) {
      const GridNode& load = nodes_[nodeIndex];
      const double conductance = 1.0 / load.resistanceOhms;
      if (!finite(conductance)) return fail(error, "load conductance is not finite");
      const std::size_t net = coreNet[nodeIndex];
      if (!grounded[net]) matrix[netVar[net] * dim + netVar[net]] += conductance;
    }

    for (std::size_t s = 0; s < sourceCount; s++) {
      const std::size_t nodeIndex = groupSources[group][s];
      const GridNode& source = nodes_[nodeIndex];
      const std::size_t net = coreNet[nodeIndex];
      const std::size_t lp = netVar[net];
      const std::size_t aux = localNets + s;
      // Branch current is delivered by the source into the net; terminal voltage is EMF - I * internal R.
      if (!grounded[net]) matrix[lp * dim + aux] -= 1.0;
      matrix[aux * dim + lp] += 1.0;
      matrix[aux * dim + aux] += source.internalResistanceOhms;
      rhs[aux] = source.volts;
    }

    for (std::size_t t = 0; t < transformerCount; t++) {
      const std::size_t transformerIndex = groupTransformers[group][t];
      const IdealTransformer& transformer = transformers_[transformerIndex];
      const auto pi = nodeIndex_.find(transformer.primary);
      const auto si = nodeIndex_.find(transformer.secondary);
      if (pi == nodeIndex_.end() || si == nodeIndex_.end()) {
        return fail(error, "transformer endpoint node does not exist");
      }
      const std::size_t p = coreNet[pi->second];
      const std::size_t s = coreNet[si->second];
      const std::size_t lp = netVar[p];
      const std::size_t ls = netVar[s];
      const std::size_t aux = localNets + sourceCount + t;
      const double ratio = transformer.ratio;
      // Auxiliary current enters the primary winding; -i / ratio enters the secondary. V_secondary = ratio V_primary.
      if (!grounded[p]) matrix[lp * dim + aux] += 1.0;
      if (!grounded[s]) matrix[ls * dim + aux] += -1.0 / ratio;
      matrix[aux * dim + ls] += 1.0;
      matrix[aux * dim + lp] += -ratio;
    }

    // A grounded net is pinned to 0 V and its KCL row is replaced, so the reference can absorb any current.
    for (std::size_t net : nets) {
      if (!grounded[net]) continue;
      const std::size_t row = netVar[net];
      for (std::size_t c = 0; c < dim; c++) matrix[row * dim + c] = 0.0;
      rhs[row] = 0.0;
      matrix[row * dim + row] = 1.0;
    }

    if (!solveLinearSystem(matrix, rhs, dim, solution, error)) return false;
    for (std::size_t net : nets) netVoltage[net] = solution[netVar[net]];
    for (std::size_t s = 0; s < sourceCount; s++) {
      const std::size_t nodeIndex = groupSources[group][s];
      sourceCurrent[nodeIndex] = solution[localNets + s];
    }
    for (std::size_t net : nets) netVar[net] = kNoIndex;
  }

  // Assemble node results from net voltages and source branch currents.
  for (std::size_t i = 0; i < N; i++) {
    if (!activeNode[i]) continue;
    const GridNode& node = nodes_[i];
    const double voltage = coreNet[i] == kNoIndex ? 0.0 : netVoltage[coreNet[i]];
    if (!finite(voltage)) return fail(error, "non-finite node voltage");
    GridNodeResult& result = nodeResults[i];
    result.voltageVolts = voltage;
    if (node.kind == GridNodeKind::VoltageSource) {
      const double current = sourceCurrent[i];
      const double heat = current * current * node.internalResistanceOhms;
      if (!finite(current) || !finite(heat)) return fail(error, "non-finite source result");
      result.currentAmps = current;
      result.heatWatts = heat;
    } else if (node.kind == GridNodeKind::Load && !nodeFailed[i]) {
      const double current = voltage / node.resistanceOhms;
      const double heat = current * current * node.resistanceOhms;
      if (!finite(current) || !finite(heat)) return fail(error, "non-finite load result");
      result.currentAmps = current;
      result.heatWatts = heat;
    }
  }

  // Wire branch currents, Joule heating and wire overcurrent events.
  for (std::size_t wi = 0; wi < W; wi++) {
    if (!activeWire[wi] || wireFailed[wi]) continue;
    const GridWire& wire = wires_[wi];
    const double va = netVoltage[endNetA[wi]];
    const double vb = netVoltage[endNetB[wi]];
    const double resistance = wireResults[wi].resistanceOhms;
    const double current = (va - vb) / resistance;
    const double heat = current * current * resistance;
    if (!finite(current) || !finite(heat)) return fail(error, "non-finite wire result");
    GridWireResult& result = wireResults[wi];
    result.voltageDropVolts = va - vb;
    result.currentAmps = current;
    result.heatWatts = heat;
    if (std::fabs(current) > wire.maxCurrentAmps) {
      GridTripEvent event;
      event.kind = GridTripEvent::Kind::Wire;
      event.id = wire.id;
      event.currentAmps = std::fabs(current);
      event.maxCurrentAmps = wire.maxCurrentAmps;
      event.heatWatts = heat;
      event.iteration = iteration;
      trips.push_back(event);
    }
  }

  // Load overcurrent events use the load results computed above; loads burn open just like wires.
  for (std::size_t i = 0; i < N; i++) {
    if (!activeNode[i] || nodes_[i].kind != GridNodeKind::Load || nodeFailed[i]) continue;
    const GridNode& load = nodes_[i];
    const GridNodeResult& result = nodeResults[i];
    if (std::fabs(result.currentAmps) > load.maxCurrentAmps) {
      GridTripEvent event;
      event.kind = GridTripEvent::Kind::Load;
      event.id = load.id;
      event.currentAmps = std::fabs(result.currentAmps);
      event.maxCurrentAmps = load.maxCurrentAmps;
      event.heatWatts = result.heatWatts;
      event.iteration = iteration;
      trips.push_back(event);
    }
  }
  return true;
}

bool PowerGrid::ensureSolved(const WorldAdapter& world, std::string* error) {
  // Clean fast path: one boolean check, no adapter call, allocation or math.
  if (solved_ && !dirty_) {
    if (error != nullptr) error->clear();
    return true;
  }
  if (error != nullptr) error->clear();
  dirty_ = true;
  solved_ = false;
  nodeResults_.clear();
  wireResults_.clear();
  tripEvents_.clear();

  std::vector<uint8_t> nodeFailed(nodes_.size(), 0), wireFailed(wires_.size(), 0);
  for (std::size_t i = 0; i < nodes_.size(); i++) nodeFailed[i] = nodes_[i].failed ? 1 : 0;
  for (std::size_t i = 0; i < wires_.size(); i++) wireFailed[i] = wires_[i].failed ? 1 : 0;

  std::vector<GridNodeResult> nodeResults;
  std::vector<GridWireResult> wireResults;
  std::vector<GridTripEvent> events;
  const std::size_t maxPasses = nodes_.size() + wires_.size() + 2;
  for (std::size_t pass = 0; pass < maxPasses; pass++) {
    std::vector<GridTripEvent> passTrips;
    if (!solvePass(world, nodeFailed, wireFailed, static_cast<uint32_t>(pass), nodeResults, wireResults, passTrips,
                   error)) {
      return false;
    }
    if (passTrips.empty()) {
      for (std::size_t i = 0; i < nodes_.size(); i++) nodes_[i].failed = nodeFailed[i] != 0;
      for (std::size_t i = 0; i < wires_.size(); i++) wires_[i].failed = wireFailed[i] != 0;
      nodeResults_ = std::move(nodeResults);
      wireResults_ = std::move(wireResults);
      tripEvents_ = std::move(events);
      dirty_ = false;
      solved_ = true;
      solveCount_++;
      return true;
    }
    bool applied = false;
    for (const GridTripEvent& trip : passTrips) {
      if (trip.kind == GridTripEvent::Kind::Wire) {
        const auto it = wireIndex_.find(trip.id);
        if (it == wireIndex_.end()) return fail(error, "trip event references an unknown wire");
        if (!wireFailed[it->second]) {
          wireFailed[it->second] = 1;
          applied = true;
          events.push_back(trip);
        }
      } else {
        const auto it = nodeIndex_.find(trip.id);
        if (it == nodeIndex_.end()) return fail(error, "trip event references an unknown load");
        if (!nodeFailed[it->second]) {
          nodeFailed[it->second] = 1;
          applied = true;
          events.push_back(trip);
        }
      }
    }
    if (!applied) return fail(error, "overcurrent trip did not change the network");
  }
  return fail(error, "overcurrent trips did not settle");
}

const GridNodeResult* PowerGrid::nodeResult(uint64_t id) const {
  const auto it = nodeIndex_.find(id);
  if (it == nodeIndex_.end() || it->second >= nodeResults_.size()) return nullptr;
  return &nodeResults_[it->second];
}

const GridWireResult* PowerGrid::wireResult(uint64_t id) const {
  const auto it = wireIndex_.find(id);
  if (it == wireIndex_.end() || it->second >= wireResults_.size()) return nullptr;
  return &wireResults_[it->second];
}

}  // namespace sandbox
