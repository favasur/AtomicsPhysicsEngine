// Underground horizontal digging for the headless sandbox: drift tunnels with variable radius, roof support beams,
// cave-ins, portal cells at the surface, and collision inside the tunnel volume.
// Tunnel nodes are planet-anchored ExcavationRecords (full double direction n + height over sea + radius). Nothing
// here changes the surface heightfield; portal cells only mark the heightfield cells at a tunnel mouth.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "adapter.h"
#include "edit_store.h"
#include "geology.h"
#include "interaction.h"
#include "material.h"

namespace sandbox {

constexpr double MinTunnelRadius = 1.0;       // metres; default drift radius (2.0 m tall, a 1.6 m eye fits)
constexpr double MaxTunnelRadius = 2.5;       // metres; widest hall a single node can grow to
constexpr double TunnelRadiusStep = 0.25;     // metres; widening step per dig
constexpr double SelfSupportRadius = 1.25;    // metres; nodes up to this radius are self-supporting in solid rock
constexpr double SupportReach = 2.0;          // metres; a wide node needs a support beam segment within this distance
constexpr double TunnelDigVolume = 0.25;      // cubic metres removed by one dig
constexpr double TunnelShardVolume = 0.0625;  // cubic metres per loose shard (4 shards per dig)
constexpr int TunnelShards = 4;               // loose shards per dig
constexpr double MaxTunnelAimSlope = 0.6;     // level aim limit: |heading . up| above this is a vertical dig
constexpr double CaveInCeilingRaise = 0.15;   // metres; ceiling opened by one cave-in
constexpr double MaxCaveInCeiling = 0.75;     // metres; total cave-in ceiling rise at one node
constexpr double PortalCellSize = 0.05;       // metres; heightfield cell size (DX in the engine)
constexpr int PortalGrid = 768;               // cells along a side of the simulated heightfield

// Rounds a tunnel radius to the 0.25 m step inside [MinTunnelRadius, MaxTunnelRadius].
double quantizeTunnelRadius(double radius);

// One heightfield cell at a tunnel mouth, in chart cell coordinates: cell (x, z) covers
// [x * PortalCellSize, (x + 1) * PortalCellSize) on the local chart.
struct PortalCell {
  uint64_t chart = 0;
  int64_t x = 0, z = 0;
  bool operator==(const PortalCell& o) const = default;
  bool operator<(const PortalCell& o) const {
    if (chart != o.chart) return chart < o.chart;
    if (x != o.x) return x < o.x;
    return z < o.z;
  }
};

// Sparse sorted list of marked portal cells. Only doorway cells of a tunnel mouth are marked; every other cell is
// untouched, so the surface heightfield, water and craters outside tunnel mouths are unchanged.
class PortalMask {
 public:
  void clear() { cells_.clear(); }
  void set(uint64_t chart, int64_t x, int64_t z);
  bool test(uint64_t chart, int64_t x, int64_t z) const;
  bool erase(uint64_t chart, int64_t x, int64_t z);
  std::size_t count() const { return cells_.size(); }
  bool empty() const { return cells_.empty(); }
  const std::vector<PortalCell>& cells() const { return cells_; }

 private:
  std::vector<PortalCell> cells_;
};

// Marks the heightfield cells where the bore of one tunnel node reaches the effective ground (the untouched surface
// or the lowered floor of a dug pit) and the node's own radius. Returns the number of newly marked cells.
std::size_t portalCellsForNode(const WorldAdapter& world, const EditStore& store, const ExcavationRecord& node,
                               PortalMask& mask);

// Clears mask and recomputes it from all tunnel nodes of the store's body. Returns the number of marked cells.
std::size_t buildPortalMask(const WorldAdapter& world, const EditStore& store, PortalMask& mask);

// True if the tunnel node is supported. Nodes with radius <= SelfSupportRadius are self-supporting in solid rock.
// Wider nodes need a support beam endpoint or segment within SupportReach, or intact rock separation (rock cover
// above the roof at least one node radius thick). Returns false for an unknown or non-tunnel id.
bool isNodeSupported(const WorldAdapter& world, const EditStore& store, uint64_t nodeId);

// Result of one horizontal dig (advance or widen). amount is always TunnelDigVolume (0.25 m3). The dig gives 4 loose
// shards of 0.0625 m3 in stone or ore, or one 0.25 m3 drop in loose sedimentary ground. A cave-in replaces the normal
// product with 4 loose 0.0625 m3 StoneShard shards on the tunnel floor (volume conserved) and raises the local
// ceiling slightly.
struct TunnelDigResult {
  bool ok = false;
  bool widened = false;  // true: an existing node grew; false: a new node was added along the heading
  bool caveIn = false;   // true: an unsupported wide node gave way
  uint64_t nodeId = 0;
  double radius = 0;      // node radius after the dig
  double step = 0;        // metres the face advanced along the level heading (0 for a widen dig)
  double amount = 0;      // cubic metres removed by this dig (0.25)
  double ceilingRaise = 0;  // metres the local ceiling rose on a cave-in
  std::size_t rubble = 0;   // loose shard records placed on the tunnel floor
  std::vector<BulkEdit> rubbleEdits;
  std::vector<Drop> drops;
  PlanetAnchor face;
};

// Digs one horizontal drift step: face is the current tunnel face anchor (a tunnel node) or the wall/surface hit
// anchor for a new drift. heading is the aim direction in planet space; its level projection is used and a too steep
// aim (|heading . up| > MaxTunnelAimSlope) is rejected. A new drift starts at MinTunnelRadius; a continued drift keeps
// the radius of the node it starts from and advances by TunnelDigVolume / (pi * radius^2) metres at the same height
// over sea, at the planet radius reported by the world adapter. With widenNodeId != 0 the call widens that node by
// one 0.25 m step instead (clamped to [MinTunnelRadius, MaxTunnelRadius]).
TunnelDigResult mineTunnel(const WorldAdapter& world, EditStore& store, const PlanetAnchor& face,
                           const double heading[3], uint64_t widenNodeId = 0);

// Widens one existing tunnel node by one 0.25 m radius step. Fails at MaxTunnelRadius. If the node becomes wider
// than SelfSupportRadius and is not supported, a cave-in happens: loose StoneShard rubble fills the tunnel floor
// (0.25 m3 in total) and the local ceiling rises slightly.
TunnelDigResult widenTunnelNode(const WorldAdapter& world, EditStore& store, uint64_t nodeId);

// The tunnel volume around a planet anchor: nearest tunnel node whose sphere of its own radius contains the point.
struct TunnelSpace {
  bool inside = false;
  uint64_t nodeId = 0;
  PlanetAnchor anchor;
  double radius = 0;
  double floorHeight = 0;    // metres over sea: node.height - radius
  double ceilingHeight = 0;  // metres over sea: node.height + radius + collapse
  double depthBelowSurface = 0;
};

// Nearest tunnel node to point whose sphere contains point (or lies within margin of it).
TunnelSpace tunnelAt(const WorldAdapter& world, const EditStore& store, const PlanetAnchor& point,
                     double margin = 0.0);

// A walking player in tunnel space: vertical capsule with bottom centre feet and an eye height above the feet.
struct TunnelPlayerState {
  PlanetAnchor feet;
  double eyeHeight = 1.6;
  double radius = 0.35;
};

// Result of one movement step inside the tunnel space. When insideTunnel is false the caller keeps the surface
// heightfield collision; when true the caller must bypass the heightfield push and use feet/eye from here.
struct TunnelPlayerStep {
  bool insideTunnel = false;
  bool onFloor = false;
  bool hitRoof = false;
  bool hitWall = false;
  double headroom = 0;  // metres from the resolved feet to the ceiling above
  uint64_t nodeId = 0;
  PlanetAnchor feet;
  PlanetAnchor eye;
};

// One movement step for a player near or inside a tunnel. wishX and wishZ are the wished horizontal move in metres
// along the local chart axes of the current feet chart; fall is the vertical move this step (negative falls).
// If neither the start nor the moved point is in a tunnel node sphere or a portal cell, insideTunnel is false and
// feet is returned at the moved position. Otherwise the player collides with the tunnel: the feet stand on the
// tunnel floor, the walls push inward (never past node.radius - player.radius from the node axis), and the roof
// pushes the eye down under the ceiling. The heightfield is never used for the height while inside.
TunnelPlayerStep stepTunnel(const WorldAdapter& world, const EditStore& store, const PortalMask& portals,
                            const TunnelPlayerState& player, double wishX, double wishZ, double fall = 0.0);

}  // namespace sandbox
