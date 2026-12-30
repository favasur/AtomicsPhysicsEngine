// Headless tree felling: cuts a standing tapered trunk into planet-anchored log segments (LogRecord).
// Each segment carries full double endpoints, length and radius, and the sum of segment volumes equals the
// felled trunk volume (pi * r^2 * length for every log). The segments are added to EditStore with the Loose state
// by default, matching falling logs that still use a live physics body slot. Once a log has settled, setLogState
// moves it to Static; the existing LOGS save section persists Static logs only.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "adapter.h"
#include "edit_store.h"

namespace sandbox {

constexpr double TreeLogLength = 1.2;       // metres; default length of one cut log segment
constexpr std::size_t TreeMaxLogSegments = 64;  // rejects absurdly small log lengths before building records

// A standing tree trunk, straight along local radial up from its base. Radius tapers linearly from baseRadius at
// height 0 to topRadius at height (metres). base is the point where the trunk meets the ground (unit direction n
// plus height over sea, both double).
struct Tree {
  PlanetAnchor base;
  double height = 0;
  double baseRadius = 0;
  double topRadius = 0;
};

enum class TreeCutError : uint8_t {
  None = 0,
  InvalidTree,
  InvalidDirection,
  InvalidLogLength,
  CutHeightOutOfRange,
  TooManySegments,
  StoreRejected,
};

struct TreeCutResult {
  bool ok = false;
  TreeCutError error = TreeCutError::InvalidTree;
  std::size_t segments = 0;
  std::vector<LogRecord> logs;  // stored logs in order from the stump towards the crown (ids and revisions set)
  PlanetAnchor stumpTop;        // anchor of the stump cut plane
  double trunkVolume = 0;       // whole standing trunk volume (m3)
  double cutVolume = 0;         // felled trunk volume above cutHeight (m3)
  double stumpVolume = 0;       // volume left on the stump (m3)
  double logVolume = 0;         // sum of pi * radius^2 * length over the produced logs (equals cutVolume)
};

// Linear trunk radius at heightAboveBase metres above the base (0..height).
double treeTrunkRadius(const Tree& tree, double heightAboveBase);

// Volume of the trunk segment between fromHeight and toHeight (metres above the base). Returns 0 for invalid input
// or an empty/inverted interval. treeTrunkVolume(tree) is the whole trunk.
double treeTrunkVolume(const Tree& tree, double fromHeight, double toHeight);
double treeTrunkVolume(const Tree& tree);

// Volume of one log segment from its stored radius and length: pi * radius^2 * length (0 for invalid records).
double logSegmentVolume(const LogRecord& log);

// Fells the part of the trunk above cutHeight and lays it on the ground along the local chart direction
// (fallDirX, fallDirZ), split into segments no longer than logLength. All segment records are first built and
// validated, then added to store; if any add fails every added record is removed again so the store is unchanged.
// state defaults to Loose (a falling log); pass Static to place an already-settled log directly. logVolume equals
// cutVolume by construction (up to floating-point rounding) because each segment radius is derived from the actual
// endpoint distance. If any store add fails, every record added by this call is removed again.
TreeCutResult cutTreeToLogs(const WorldAdapter& world, EditStore& store, const Tree& tree, double fallDirX,
                            double fallDirZ, double logLength = TreeLogLength, double cutHeight = 0.0,
                            LogState state = LogState::Loose);

}  // namespace sandbox
