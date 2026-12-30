// Lazy deterministic natural caves for the headless sandbox.
// Cave features live in sparse angular cells fixed on the unit sphere (face, i, j) and depth bands.
// They are evaluated only when a streamed cache asks for cells near the viewer, and only the ExcavationRecord
// nodes inside the active bubble (CaveActiveRadius, about 80 m) are materialised. The cache is deliberately
// separate from EditStore: untouched natural caves never enter the save file and cost zero disk bytes.
// All noise and geology inputs use the unit direction and depth below the local surface, never a hardcoded
// planet radius or a planet-space metre point, so the same angular feature keeps its type and radii across worlds.
// Shallow features carry a mouth ramp; nodes under CaveMouthPinchDepth are pinched down so their doorway cells can be
// fed straight into the existing PortalMask. Each coarse angular water region also owns one perched water table
// (waterHeight over sea) used to flood the parts of its caves whose floor dips below that plane.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "adapter.h"
#include "edit_store.h"
#include "geology.h"
#include "tunnel.h"

namespace sandbox {

constexpr double CaveActiveRadius = 80.0;       // metres; active streaming bubble around the viewer
constexpr double CaveNodeSpacing = 0.40;        // metres; max centreline step between consecutive cave nodes
constexpr double CaveAngularGrid = 16384.0;     // cube-map cells per face axis, fixed in angular space
constexpr double CaveDepthBandHeight = 24.0;    // metres per depth band
constexpr double CaveMinDepth = 0.8;            // metres below the local surface; shallowest feature anchor
constexpr double CaveMaxDepth = 433.0;          // metres; one depth band below the deepest anchor
constexpr uint32_t CaveDepthBands = 18;         // (CaveMaxDepth - CaveMinDepth) / CaveDepthBandHeight
constexpr double CaveMouthPinchDepth = 3.0;     // metres; cave nodes shallower than this are pinched to a small mouth
constexpr double CaveMouthMinRadius = 0.25;     // metres; smallest pinched mouth radius
constexpr double CaveMouthShallowDepth = 0.20;  // metres; shallow end of a generated mouth ramp
constexpr double CaveWaterMaxDepthRatio = 0.72;  // deepest region water table as a fraction of the cave depth span
constexpr int CaveWaterRegionGrid = 128;        // coarse angular water regions per cube-map face axis

// The three blended passage families.
enum class CavePassageType : uint8_t { Fissure = 0, Conduit = 1, Chamber = 2 };

// One sparse angular cell (cube-map face and cell indices) plus the vertical band it is evaluated in.
struct CaveFeatureKey {
  int face = 0;
  int i = 0;
  int j = 0;
  int depthBand = 0;
  bool operator==(const CaveFeatureKey&) const = default;
};

// Descriptor of one deterministic cave feature anchored at the centre direction of its angular cell.
struct CaveFeature {
  CaveFeatureKey key;
  uint64_t seed = 0;           // deterministic descriptor seed
  CavePassageType type = CavePassageType::Fissure;
  D3 n;                        // anchor direction: the centre direction of the angular cell
  double depth = 0;            // anchor depth below the local surface (metres)
  double radius = 0;           // nominal passage radius in its family's range (metres)
  double length = 0;           // nominal centreline length (metres)
  double pillarRadius = 0;     // chamber only: unmined rock core left inside the chamber loop (metres)
  bool hasMouth = false;       // shallow band-0 feature with a rising ramp to a pinched surface mouth
};

// Angular cell and depth band that hold a direction/depth sample. Purely a lookup key; the feature anchor is the
// centre of that angular cell at a seeded depth inside that band.
CaveFeatureKey caveFeatureKeyAt(const D3& n, double depth);

// Passage family of the sample at (n, depth). It depends on the fixed angular cell, depth band and the strata at
// that depth (sedimentary/metamorphic rock favours conduits and dissolution chambers; igneous/deep basalt favours
// fissures), never on the planet radius.
CavePassageType cavePassageTypeAt(const WorldAdapter& world, const D3& n, double depth);

// True when this angular cell/depth-band carries a cave feature in this world. The feature density is fixed per
// volume: the spawn probability scales with the cell's physical area, so a 600 km planet and the 31.7 km moon
// both hold a similar number of features in an 80 m bubble. If a feature exists, its descriptor (direction,
// depth, type, radius, length) is independent of the planet radius.
bool caveFeatureInCell(const WorldAdapter& world, const CaveFeatureKey& key, CaveFeature& out);

// Convenience: looks up the cell/band of (n, depth) and returns its feature when present.
bool caveFeatureAt(const WorldAdapter& world, const D3& n, double depth, CaveFeature& out);

// True when this cache-only (natural) node id cannot belong to EditStore.
bool isNaturalCaveId(uint64_t nodeId);

// The depth-under-3.0 m pinch: a natural bore under CaveMouthPinchDepth is scaled down to a small mouth radius.
// It never enlarges a bore, and never drops below CaveMouthMinRadius.
double caveMouthPinchRadius(double radius, double depth);

// One coarse angular water region (separate from the cave feature cells) and its flat perched water plane.
struct CaveWaterRegionKey {
  int face = 0;
  int i = 0;
  int j = 0;
  bool operator==(const CaveWaterRegionKey&) const = default;
  bool operator<(const CaveWaterRegionKey& o) const {
    if (face != o.face) return face < o.face;
    if (i != o.i) return i < o.i;
    return j < o.j;
  }
};

struct CaveWaterRegion {
  CaveWaterRegionKey key;
  D3 center;           // unit direction of the region centre
  double waterHeight = 0.0;  // flat plane height over sea (double, metres)
};

CaveWaterRegionKey caveWaterRegionKeyAt(const D3& n);
CaveWaterRegion caveWaterRegionAt(const WorldAdapter& world, const D3& n);
double caveWaterHeightAt(const WorldAdapter& world, const D3& n);

// Flood state of one cave node against its region's waterHeight: Dry (floor above the plane), Partial (floor below
// the plane but ceiling above it) or Flooded (whole bore below the plane).
enum class CaveFloodState : uint8_t { Dry = 0, Partial = 1, Flooded = 2 };
CaveFloodState caveFloodState(const ExcavationRecord& node, double waterHeight);

// Counts of the last streamed-cache update.
struct CaveStreamStats {
  uint32_t cellsProbed = 0;     // angular cell centres within the reach of the active bubble
  uint32_t slotsTested = 0;     // angular cell / depth-band feature slots evaluated
  uint32_t featuresFound = 0;   // existing features in those slots
  uint32_t featuresLoaded = 0;  // features with at least one node inside the active bubble
  uint32_t nodes = 0;           // materialised nodes inside the active bubble
  uint32_t floodedNodes = 0;    // materialised nodes with their floor below the region water plane
  uint32_t waterRegions = 0;    // distinct perched-water regions touched by the active nodes
};

// Streamed natural-cave cache outside EditStore. update() keeps only ExcavationRecord nodes whose centres lie
// within activeRadius of the viewer (3D distance over the surface plus height difference). The nodes carry the
// high CaveVirtualIdBit so they cannot collide with EditStore ids; they are never added to the store and no file
// or save section is written. Cached natural nodes are deterministic for a body and a viewer/bubble.
class CaveStreamCache {
 public:
  void clear();
  void update(const WorldAdapter& world, const PlanetAnchor& viewer, double activeRadius = CaveActiveRadius);

  const std::vector<ExcavationRecord>& nodes() const { return nodes_; }
  const std::vector<CaveFeature>& features() const { return features_; }
  const std::vector<CaveWaterRegion>& waterRegions() const { return waterRegions_; }
  const CaveStreamStats& stats() const { return stats_; }
  bool empty() const { return nodes_.empty(); }
  const ExcavationRecord* findNode(uint64_t id) const;

 private:
  std::vector<ExcavationRecord> nodes_;
  std::vector<CaveFeature> features_;
  std::vector<CaveWaterRegion> waterRegions_;
  CaveStreamStats stats_;
};

// Short alias for callers that treat the streamed cave set as a cache.
using CaveCache = CaveStreamCache;

// Builds the existing portal mask for the store's tunnel nodes plus the active natural cave nodes. Only doorway
// cells at mouths (including the depth-under-3.0 m pinched natural mouths) are marked; untouched heightfield
// cells stay clear. The store-only buildPortalMask overload keeps its exact player-tunnel behaviour.
std::size_t buildPortalMask(const WorldAdapter& world, const EditStore& store,
                            const std::vector<ExcavationRecord>& extraTunnelNodes, PortalMask& mask);
std::size_t buildCavePortalMask(const WorldAdapter& world, const EditStore& store, const CaveStreamCache& caves,
                                PortalMask& mask);

// Applies the existing support and cave-in rules to one natural cave node. A node with radius <= SelfSupportRadius
// is self-supporting; a wider node needs a support beam within SupportReach or intact rock cover of at least its
// radius. Supported nodes are returned untouched and are not written to the store. If an unsupported wide chamber
// gives way, the node is adopted into EditStore (its TUNN record is saved from then on), its ceiling rises by
// CaveInCeilingRaise up to MaxCaveInCeiling and four loose 0.0625 m3 StoneShard piles are added (existing BULK save
// rules); the dug volume is conserved at 0.25 m3.
NaturalCaveInResult caveInCaveNode(const WorldAdapter& world, EditStore& store, const CaveStreamCache& caves,
                                   uint64_t nodeId);

}  // namespace sandbox
