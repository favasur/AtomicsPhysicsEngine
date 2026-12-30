// Headless electrical grid for the sandbox: planet-anchored nodes, finite-resistance wires, ideal transformers,
// a modified-nodal-analysis solver in double precision, overcurrent burnout, and a dirty cache for near-zero
// per-frame cost while the topology is unchanged. No engine, window, GPU or file dependencies.
//
// Every node keeps a full double unit direction plus height over sea and is turned into planet space only through
// the WorldAdapter, so the same graph scales with whatever radius the current world reports. Wires use copper or
// iron resistivities (the conductors obtainable from geology ores) and derive R = rho * L / A from the chord
// between their two planet-space endpoints. Lengths and resistances are derived, never persisted.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "adapter.h"
#include "geology.h"
#include "material_physics.h"

namespace sandbox {

// Resistivity at room temperature in ohm metres for the two geology-derived wire conductors. The values come from
// the lattice/Bloch-Grungeisen model in material_physics.h and match the measured copper and iron references.
constexpr double CopperResistivityOhmMeters = CopperRoomResistivityOhmMeters;
constexpr double IronResistivityOhmMeters = IronRoomResistivityOhmMeters;
// Default surface heat transfer coefficient for the convective cooling of a wire in air, W/(m^2 K).
inline constexpr double DefaultWireCoolingWPerM2K = 8.0;

enum class GridNodeKind : uint8_t {
  Connector = 0,      // passive junction joining every incident wire
  Relay = 1,          // remotely controlled contact, changed with setRelayClosed()
  Ground = 2,         // pins its electrical net to 0 V
  VoltageSource = 3,  // EMF from its net to the 0 V reference, with internal series resistance
  Load = 4,           // resistor from its net to the 0 V reference
  Switch = 5,         // manually controlled contact, changed with setSwitchClosed()
};

// Wire conductor types sourced from OreType::Copper and OreType::Iron. Tin is not a grid conductor.
enum class Conductor : uint8_t { Copper = 0, Iron = 1 };

// Display/identification tint only; polarity never changes electrical behaviour.
enum class Polarity : uint8_t { Positive = 0, Negative = 1, Neutral = 2 };

constexpr double conductorResistivityOhmMeters(Conductor conductor) {
  return conductor == Conductor::Iron ? IronResistivityOhmMeters : CopperResistivityOhmMeters;
}

inline Substance conductorSubstance(Conductor conductor) {
  return conductor == Conductor::Iron ? Substance::Iron : Substance::Copper;
}

// Temperature-dependent conductor resistivity from the same lattice-derived Bloch-Grungeisen model. At
// RoomTemperatureK this equals conductorResistivityOhmMeters(conductor).
inline double conductorResistivityOhmMeters(Conductor conductor, double temperatureK) {
  return electricalResistivityOhmMeters(conductorSubstance(conductor), temperatureK);
}

// Maps a geology ore to its wire conductor. Copper and Iron succeed; all other ores return false.
inline bool conductorForOre(OreType ore, Conductor& out) {
  if (ore == OreType::Copper) {
    out = Conductor::Copper;
    return true;
  }
  if (ore == OreType::Iron) {
    out = Conductor::Iron;
    return true;
  }
  return false;
}

// One electrical node. Only the fields used by its kind need values; all numeric fields must still be finite and
// non-negative, and a Load needs positive resistanceOhms and maxCurrentAmps. id == 0 asks addNode to assign an id;
// a non-zero id is kept for save loading and must be unique among nodes.
struct GridNode {
  uint64_t id = 0;
  uint8_t body = 0;
  GridNodeKind kind = GridNodeKind::Connector;
  D3 n;                   // unit direction from the globe middle (must be finite and non-zero)
  double height = 0;      // metres over sea
  double volts = 0;       // VoltageSource EMF in volts (finite; negative reverses polarity)
  double internalResistanceOhms = 0;  // VoltageSource series resistance (0 = ideal, must be >= 0)
  double resistanceOhms = 0;          // Load resistance (> 0 for a Load)
  double maxCurrentAmps = 0;          // Load rating (> 0) or VoltageSource rating (0 = uncapped, informational)
  bool closed = true;                 // Switch/Relay contact state; other kinds ignore it
  bool failed = false;                // Load burned open; repaired by resetFailures()
};

// One finite-resistance wire between two nodes. The span and resistance are recomputed from the world on solve.
// closed Switch/Relay nodes join all incident wire ends at one electrical net; an open contact isolates every
// incident wire end into its own net. maxCurrentAmps must be positive; current above it burns the wire open.
struct GridWire {
  uint64_t id = 0;
  uint8_t body = 0;
  uint64_t a = 0, b = 0;
  Conductor conductor = Conductor::Copper;
  double crossSectionM2 = 0;
  double maxCurrentAmps = 0;
  bool insulated = false;
  Polarity polarity = Polarity::Neutral;
  bool failed = false;  // burned open; repaired by resetFailures()
};

// Ideal transformer coupling the nets of two distinct nodes of the same body. ratio = V_secondary / V_primary.
struct IdealTransformer {
  uint64_t id = 0;
  uint8_t body = 0;
  uint64_t primary = 0, secondary = 0;
  double ratio = 0;
};

// Result for one node after a successful solve. Non-source/non-load nodes report only voltageVolts.
struct GridNodeResult {
  double voltageVolts = 0;  // net voltage for this node, or 0 when no net exists
  double currentAmps = 0;   // Load draw from net to ground, or VoltageSource current delivered into the net
  double heatWatts = 0;     // Load I^2 R; VoltageSource I^2 internalResistanceOhms
};

// Result for one wire after a successful solve. Length and resistance are reported even if the wire is burned open.
struct GridWireResult {
  double lengthMeters = 0;        // chord between the two planet-space endpoints at their heights
  double resistanceOhms = 0;      // rho * length / crossSectionM2
  double currentAmps = 0;         // signed from endpoint a to endpoint b
  double voltageDropVolts = 0;    // V_a - V_b; equals currentAmps * resistanceOhms
  double heatWatts = 0;           // I^2 R
  double conductorTemperatureK = 0;  // wire temperature used to derive resistance
  double resistivityOhmMeters = 0;   // lattice/Bloch-Grungeisen resistivity at that temperature
};

// One burnout event. Events from every re-solve pass of the latest dirty solve are kept in order.
struct GridTripEvent {
  enum class Kind : uint8_t { Wire = 0, Load = 1 };
  Kind kind = Kind::Wire;
  uint64_t id = 0;
  double currentAmps = 0;     // absolute overload current at the moment of the trip
  double maxCurrentAmps = 0;  // rating that was exceeded
  double heatWatts = 0;       // heating at the moment of the trip
  uint32_t iteration = 0;     // solve pass in which this element tripped (0 = first pass)
};

class PowerGrid {
 public:
  // Adds validated records. On success an id of 0 is replaced with a new unused id; a non-zero id is kept and must
  // not collide with an existing record of the same type. A wire or transformer must reference existing nodes of
  // the same body. Failed addition changes nothing. Every successful change marks the grid dirty.
  bool addNode(GridNode& node, std::string* error = nullptr);
  bool addWire(GridWire& wire, std::string* error = nullptr);
  bool addTransformer(IdealTransformer& transformer, std::string* error = nullptr);

  // Removes a wire/transformer, or a node not referenced by any wire or transformer.
  bool removeWire(uint64_t id, std::string* error = nullptr);
  bool removeTransformer(uint64_t id, std::string* error = nullptr);
  bool removeNode(uint64_t id, std::string* error = nullptr);

  const GridNode* findNode(uint64_t id) const;
  const GridWire* findWire(uint64_t id) const;
  const IdealTransformer* findTransformer(uint64_t id) const;
  // Copies sorted by id. The int overload keeps only records of that body (out-of-range bodies yield empty).
  std::vector<GridNode> nodes() const;
  std::vector<GridWire> wires() const;
  std::vector<IdealTransformer> transformers() const;
  std::vector<GridNode> nodes(int body) const;
  std::vector<GridWire> wires(int body) const;
  std::vector<IdealTransformer> transformers(int body) const;
  std::size_t nodeCount() const { return nodes_.size(); }
  std::size_t wireCount() const { return wires_.size(); }
  std::size_t transformerCount() const { return transformers_.size(); }

  // Validated parameter changes. Values equal to the stored values are a no-op and leave the cache clean.
  bool setSwitchClosed(uint64_t id, bool closed, std::string* error = nullptr);
  bool setRelayClosed(uint64_t id, bool closed, std::string* error = nullptr);
  bool setSource(uint64_t id, double volts, double internalResistanceOhms, double maxCurrentAmps,
                 std::string* error = nullptr);
  bool setLoad(uint64_t id, double resistanceOhms, double maxCurrentAmps, std::string* error = nullptr);
  bool setWireGeometry(uint64_t id, Conductor conductor, double crossSectionM2, std::string* error = nullptr);
  bool setWireRating(uint64_t id, double maxCurrentAmps, std::string* error = nullptr);
  bool setWireInsulation(uint64_t id, bool insulated, Polarity polarity, std::string* error = nullptr);
  bool setTransformerRatio(uint64_t id, double ratio, std::string* error = nullptr);

  // Operating temperature (kelvin) shared by every wire when deriving resistivity from material_physics. The
  // default is RoomTemperatureK, so grids that never call this reproduce the room-temperature resistivities.
  // A temperature equal to the stored value is a no-op and leaves the cache clean; any valid change marks the
  // grid dirty because every wire resistance depends on it. Rejects non-finite temperatures and temperatures at
  // which the copper or iron model has no finite positive solid/liquid resistivity.
  bool setConductorTemperatureK(double temperatureK, std::string* error = nullptr);
  double conductorTemperatureK() const { return conductorTemperatureK_; }

  // Advances every wire's ThermalBody by dtSeconds on the current world body. Each wire starts at its own stored
  // temperature, receives the Joule heat from the last solved result, and cools to ambientK through its cylindrical
  // surface area with coefficient coolingWattsPerM2K. Wire mass is the conductor density times cross section times
  // the world-derived chord length. Any temperature change marks the grid dirty so the next ensureSolved derives
  // the new resistances; a call with dtSeconds == 0 is a no-op. Rejects negative/non-finite dt, invalid ambient or
  // cooling, and leaves all wire temperatures unchanged on failure. Failed or zero-length wires are not heated.
  bool stepWireThermal(const WorldAdapter& world, double dtSeconds, double ambientK = RoomTemperatureK,
                       double coolingWattsPerM2K = DefaultWireCoolingWPerM2K, std::string* error = nullptr);
  // Current temperature stored for one wire's thermal body; false for an unknown wire.
  bool wireTemperatureK(uint64_t id, double& out) const;

  // Clears burned-open flags on every wire and load. Returns true even if nothing was failed; marks dirty only on
  // an actual change.
  bool resetFailures();

  // Solves the grid for world.body() when dirty. A clean call only checks the cache flag and performs no adapter
  // calls, allocation or math. Dirty solves split the network into connected components, solve transformer-coupled
  // groups with double-precision MNA, burn overloaded wires/loads and re-solve until stable (bounded by the number
  // of elements). On failure returns false, sets error if provided, clears cached results and leaves failure flags
  // unchanged. Solved networks without any ground/source/load reference have zero voltage and zero currents.
  bool ensureSolved(const WorldAdapter& world, std::string* error = nullptr);

  bool solved() const { return solved_; }
  bool dirty() const { return dirty_; }
  uint64_t solveCount() const { return solveCount_; }  // successful dirty solves (not internal trip passes)
  // Result pointers stay valid until the next change or solve. Return nullptr before a successful solve.
  const GridNodeResult* nodeResult(uint64_t id) const;
  const GridWireResult* wireResult(uint64_t id) const;
  const std::vector<GridTripEvent>& tripEvents() const { return tripEvents_; }

 private:
  void markDirty();
  void rebuildNodeIndex();
  void rebuildWireIndex();
  void rebuildTransformerIndex();
  bool validateNode(const GridNode& node, std::string* error) const;
  bool validateWire(const GridWire& wire, std::string* error) const;
  bool validateTransformer(const IdealTransformer& transformer, std::string* error) const;
  struct WireThermalState {
    ThermalBody body;
    Substance substance = Substance::Copper;
    double massKg = 0.0;
    double temperatureK = RoomTemperatureK;
  };
  bool solvePass(const WorldAdapter& world, const std::vector<uint8_t>& nodeFailed,
                 const std::vector<uint8_t>& wireFailed, uint32_t iteration,
                 std::vector<GridNodeResult>& nodeResults, std::vector<GridWireResult>& wireResults,
                 std::vector<GridTripEvent>& trips, std::string* error) const;

  std::vector<GridNode> nodes_;
  std::vector<GridWire> wires_;
  std::vector<WireThermalState> wireThermals_;
  std::vector<IdealTransformer> transformers_;
  std::unordered_map<uint64_t, std::size_t> nodeIndex_;
  std::unordered_map<uint64_t, std::size_t> wireIndex_;
  std::unordered_map<uint64_t, std::size_t> transformerIndex_;
  uint64_t nextNodeId_ = 1, nextWireId_ = 1, nextTransformerId_ = 1;
  std::vector<GridNodeResult> nodeResults_;
  std::vector<GridWireResult> wireResults_;
  std::vector<GridTripEvent> tripEvents_;
  double conductorTemperatureK_ = RoomTemperatureK;
  bool dirty_ = true;
  bool solved_ = false;
  uint64_t solveCount_ = 0;
};

}  // namespace sandbox
