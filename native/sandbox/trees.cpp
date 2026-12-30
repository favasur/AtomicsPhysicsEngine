#include "trees.h"

#include <algorithm>
#include <cmath>

namespace sandbox {
namespace {

constexpr double Pi = 3.14159265358979323846;

bool finiteAnchor(const PlanetAnchor& a) {
  return std::isfinite(a.nx) && std::isfinite(a.ny) && std::isfinite(a.nz) && std::isfinite(a.height) &&
         (a.nx * a.nx + a.ny * a.ny + a.nz * a.nz) > 1e-12;
}

bool validTree(const Tree& tree) {
  return finiteAnchor(tree.base) && std::isfinite(tree.height) && tree.height > 0.0 && std::isfinite(tree.baseRadius) &&
         tree.baseRadius > 0.0 && std::isfinite(tree.topRadius) && tree.topRadius >= 0.0 &&
         tree.topRadius <= tree.baseRadius;
}

}  // namespace

double treeTrunkRadius(const Tree& tree, double heightAboveBase) {
  if (!std::isfinite(heightAboveBase) || !std::isfinite(tree.height) || tree.height <= 0.0) return 0.0;
  const double t = std::clamp(heightAboveBase / tree.height, 0.0, 1.0);
  return tree.baseRadius + (tree.topRadius - tree.baseRadius) * t;
}

double treeTrunkVolume(const Tree& tree, double fromHeight, double toHeight) {
  if (!validTree(tree) || !std::isfinite(fromHeight) || !std::isfinite(toHeight)) return 0.0;
  const double a = std::clamp(fromHeight, 0.0, tree.height);
  const double b = std::clamp(toHeight, 0.0, tree.height);
  if (!(b > a)) return 0.0;
  const double ra = treeTrunkRadius(tree, a);
  const double rb = treeTrunkRadius(tree, b);
  return Pi * (b - a) * (ra * ra + ra * rb + rb * rb) / 3.0;
}

double treeTrunkVolume(const Tree& tree) {
  return validTree(tree) ? treeTrunkVolume(tree, 0.0, tree.height) : 0.0;
}

double logSegmentVolume(const LogRecord& log) {
  if (!std::isfinite(log.radius) || log.radius <= 0.0 || !std::isfinite(log.length) || log.length <= 0.0) return 0.0;
  return Pi * log.radius * log.radius * log.length;
}

TreeCutResult cutTreeToLogs(const WorldAdapter& world, EditStore& store, const Tree& tree, double fallDirX,
                            double fallDirZ, double logLength, double cutHeight, LogState state) {
  TreeCutResult out;
  if (!validTree(tree)) {
    out.error = TreeCutError::InvalidTree;
    return out;
  }
  out.trunkVolume = treeTrunkVolume(tree);
  if (!std::isfinite(fallDirX) || !std::isfinite(fallDirZ)) {
    out.error = TreeCutError::InvalidDirection;
    return out;
  }
  const double dirLen = std::hypot(fallDirX, fallDirZ);
  if (!(dirLen > 1e-9) || !std::isfinite(dirLen)) {
    out.error = TreeCutError::InvalidDirection;
    return out;
  }
  if (!std::isfinite(logLength) || !(logLength > 0.0)) {
    out.error = TreeCutError::InvalidLogLength;
    return out;
  }
  if (!std::isfinite(cutHeight) || cutHeight < 0.0 || !(cutHeight < tree.height)) {
    out.error = TreeCutError::CutHeightOutOfRange;
    return out;
  }
  const double cutLen = tree.height - cutHeight;
  double countD = std::ceil(cutLen / logLength - 1e-12);
  if (std::isfinite(countD) && countD < 1.0) countD = 1.0;
  if (!std::isfinite(countD) || countD > static_cast<double>(TreeMaxLogSegments)) {
    out.error = TreeCutError::TooManySegments;
    return out;
  }
  const std::size_t count = static_cast<std::size_t>(countD);
  const double ux = fallDirX / dirLen;
  const double uz = fallDirZ / dirLen;

  const ChartFrame chart = world.chartOf(tree.base);
  const LocalPoint baseLocal = world.toLocal(tree.base);
  out.stumpTop = world.anchorAt(chart, baseLocal.x, baseLocal.z, tree.base.height + cutHeight);
  out.stumpVolume = treeTrunkVolume(tree, 0.0, cutHeight);
  out.cutVolume = treeTrunkVolume(tree, cutHeight, tree.height);

  std::vector<LogRecord> built;
  built.reserve(count);
  double along = 0.0;
  double logVolumeSum = 0.0;
  for (std::size_t i = 0; i < count; i++) {
    const double s0 = cutHeight + static_cast<double>(i) * logLength;
    const double s1 = std::min(tree.height, s0 + logLength);
    if (!(s1 > s0)) continue;
    const double pieceVolume = treeTrunkVolume(tree, s0, s1);
    if (!(pieceVolume > 0.0)) {
      out.error = TreeCutError::InvalidTree;
      return out;
    }
    const double span = s1 - s0;
    // Probe endpoints on the chart sphere surface (height is irrelevant to surface distance).
    const PlanetAnchor aProbe =
        world.anchorAt(chart, baseLocal.x + ux * along, baseLocal.z + uz * along, tree.base.height);
    const PlanetAnchor bProbe =
        world.anchorAt(chart, baseLocal.x + ux * (along + span), baseLocal.z + uz * (along + span), tree.base.height);
    const double actualLength = world.distanceMeters(aProbe, bProbe);
    if (!std::isfinite(actualLength) || !(actualLength > 0.0)) {
      out.error = TreeCutError::InvalidDirection;
      return out;
    }
    const double radius = std::sqrt(pieceVolume / (Pi * actualLength));
    if (!std::isfinite(radius) || !(radius > 0.0)) {
      out.error = TreeCutError::InvalidTree;
      return out;
    }
    const double y = tree.base.height + radius;  // resting on the ground at the tree base height
    LogRecord log;
    log.a = world.anchorAt(chart, baseLocal.x + ux * along, baseLocal.z + uz * along, y);
    log.b = world.anchorAt(chart, baseLocal.x + ux * (along + span), baseLocal.z + uz * (along + span), y);
    log.length = actualLength;
    log.radius = radius;
    log.state = state;
    logVolumeSum += logSegmentVolume(log);
    built.push_back(log);
    along += span;
  }
  if (built.empty()) {
    out.error = TreeCutError::InvalidTree;
    return out;
  }

  // Validate the complete batch before touching the store, then roll back on a late duplicate rejection.
  std::vector<uint64_t> added;
  added.reserve(built.size());
  for (LogRecord& log : built) {
    if (!store.addLog(world, log)) {
      for (auto it = added.rbegin(); it != added.rend(); ++it) store.removeLog(*it);
      out.error = TreeCutError::StoreRejected;
      out.cutVolume = 0.0;
      out.stumpVolume = 0.0;
      out.trunkVolume = 0.0;
      return out;
    }
    added.push_back(log.id);
  }
  out.ok = true;
  out.error = TreeCutError::None;
  out.logs = std::move(built);
  out.segments = out.logs.size();
  out.logVolume = logVolumeSum;
  return out;
}

}  // namespace sandbox
