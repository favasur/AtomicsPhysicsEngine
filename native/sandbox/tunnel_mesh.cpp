#include "tunnel_mesh.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace sandbox {
namespace {

constexpr double Pi = 3.14159265358979323846;

struct NodeLocal {
  ExcavationRecord rec;
  ChartFrame chart;
  double x = 0, z = 0;  // local chart metres
  double h = 0;         // centreline height over the sea
  std::vector<int> link;
  TunnelMeshVertex ring[TunnelMeshSides];
};

double linkReach(const ExcavationRecord& a, const ExcavationRecord& b) {
  // Consecutive drift nodes are one small dig step apart (a few centimetres). Parallel drifts of radius 1 m are a metre
  // or more apart and must not be joined. The reach stays far below a node radius.
  const double ra = a.radius > 0.0 ? a.radius : 0.0, rb = b.radius > 0.0 ? b.radius : 0.0;
  return std::max(0.30, 0.25 * (ra + rb));
}

void mix64(uint64_t& h, uint64_t v) {
  h ^= v;
  h *= 1099511628211ull;
}

void mixDouble(uint64_t& h, double v) {
  uint64_t b = 0;
  std::memcpy(&b, &v, sizeof b);
  mix64(h, b);
}

// Tunnel nodes of the world's body that sit on chartId, in store order.
std::vector<ExcavationRecord> chartNodes(const WorldAdapter& world, const EditStore& store, uint64_t chartId) {
  std::vector<ExcavationRecord> out;
  for (const ExcavationRecord& n : store.tunnelNodes(world)) {
    if (n.kind != static_cast<uint8_t>(ExcavationKind::Tunnel)) continue;
    if (!(n.radius > 0.0) || !std::isfinite(n.radius) || !std::isfinite(n.height) || !std::isfinite(n.collapse)) continue;
    const PlanetAnchor a{ n.nx, n.ny, n.nz, n.height };
    if (world.chartOf(a).id != chartId) continue;
    out.push_back(n);
  }
  return out;
}

}  // namespace

void tunnelColour(const GeologySample& sample, float rgb[3]) {
  float r = 0.62f, g = 0.53f, b = 0.40f;  // sedimentary: sandstone
  switch (sample.rock) {
    case RockType::Sedimentary: r = 0.62f, g = 0.53f, b = 0.40f; break;
    case RockType::Metamorphic: r = 0.42f, g = 0.44f, b = 0.47f; break;
    case RockType::Igneous: r = 0.52f, g = 0.50f, b = 0.48f; break;
    case RockType::DeepBasalt: r = 0.20f, g = 0.20f, b = 0.22f; break;
  }
  float or_ = 0, og = 0, ob = 0;
  bool ore = false;
  switch (sample.ore) {
    case OreType::Copper: or_ = 0.74f, og = 0.43f, ob = 0.22f, ore = true; break;
    case OreType::Tin: or_ = 0.69f, og = 0.71f, ob = 0.73f, ore = true; break;
    case OreType::Iron: or_ = 0.62f, og = 0.35f, ob = 0.26f, ore = true; break;
    case OreType::None: break;
  }
  const float k = ore ? float(std::clamp(sample.richness, 0.0, 1.0) * 0.85) : 0.0f;
  rgb[0] = r + (or_ - r) * k;
  rgb[1] = g + (og - g) * k;
  rgb[2] = b + (ob - b) * k;
}

uint64_t tunnelMeshSignature(const WorldAdapter& world, const EditStore& store, uint64_t chartId) {
  uint64_t h = 1469598103934665603ull;
  mix64(h, chartId);
  const std::vector<ExcavationRecord> nodes = chartNodes(world, store, chartId);
  mix64(h, nodes.size());
  for (const ExcavationRecord& n : nodes) {
    mix64(h, n.id);
    mix64(h, n.revision);
    mix64(h, static_cast<uint64_t>(n.kind));
    mix64(h, static_cast<uint64_t>(n.ore));
    mixDouble(h, n.nx);
    mixDouble(h, n.ny);
    mixDouble(h, n.nz);
    mixDouble(h, n.height);
    mixDouble(h, n.radius);
    mixDouble(h, n.collapse);
  }
  return h;
}

void buildTunnelMesh(const WorldAdapter& world, const EditStore& store, uint64_t chartId, TunnelMesh& out) {
  out.vertices.clear();
  out.signature = tunnelMeshSignature(world, store, chartId);
  out.chart = chartId;
  out.nodes = 0;
  out.segments = 0;
  out.truncated = false;

  const std::vector<ExcavationRecord> recs = chartNodes(world, store, chartId);
  std::vector<NodeLocal> nodes;
  nodes.reserve(recs.size());
  for (const ExcavationRecord& n : recs) {
    NodeLocal nl;
    nl.rec = n;
    nl.chart = world.chartOf(PlanetAnchor{ n.nx, n.ny, n.nz, n.height });
    const LocalPoint l = world.toLocal(PlanetAnchor{ n.nx, n.ny, n.nz, n.height });
    nl.x = l.x;
    nl.z = l.z;
    nl.h = n.height;
    nodes.push_back(nl);
  }
  out.nodes = static_cast<uint32_t>(nodes.size());
  if (nodes.size() < 2) return;

  // Link consecutive drift nodes of the same chart.
  for (std::size_t i = 0; i < nodes.size(); i++) {
    for (std::size_t j = i + 1; j < nodes.size(); j++) {
      const double dx = nodes[j].x - nodes[i].x, dz = nodes[j].z - nodes[i].z, dh = nodes[j].h - nodes[i].h;
      const double d = std::sqrt(dx * dx + dz * dz + dh * dh);
      if (d <= linkReach(nodes[i].rec, nodes[j].rec)) {
        nodes[i].link.push_back(static_cast<int>(j));
        nodes[j].link.push_back(static_cast<int>(i));
      }
    }
  }

  // Ring of each linked node: tangent from its neighbours (or the level chart axis for a single node), ten sides at
  // the node's own radius and height.
  for (std::size_t i = 0; i < nodes.size(); i++) {
    NodeLocal& nl = nodes[i];
    if (nl.link.empty()) continue;
    double tx = 0, ty = 0, tz = 0;
    if (nl.link.size() == 1) {
      const NodeLocal& o = nodes[static_cast<std::size_t>(nl.link[0])];
      tx = o.x - nl.x;
      ty = o.h - nl.h;
      tz = o.z - nl.z;
    } else {
      const NodeLocal& a = nodes[static_cast<std::size_t>(nl.link[0])];
      const NodeLocal& b = nodes[static_cast<std::size_t>(nl.link[1])];
      tx = b.x - a.x;
      ty = b.h - a.h;
      tz = b.z - a.z;
    }
    double tl = std::sqrt(tx * tx + ty * ty + tz * tz);
    if (!(tl > 1e-12)) {
      const PlanetAnchor a{ nl.rec.nx, nl.rec.ny, nl.rec.nz, nl.rec.height };
      double cx[3] = {}, cz[3] = {};
      world.axesAt(a, cx, cz);
      // level tangent at this place, as a chart-local direction
      const LocalPoint l0 = world.toLocal(a);
      const PlanetAnchor p1 = world.anchorAt(nl.chart, l0.x + 1.0, l0.z, nl.rec.height);
      const LocalPoint l1 = world.toLocal(p1);
      tx = l1.x - l0.x;
      ty = 0;
      tz = l1.z - l0.z;
      tl = std::sqrt(tx * tx + tz * tz);
      if (!(tl > 1e-12)) {
        tx = cx[0];
        ty = 0;
        tz = cz[0];
        tl = std::sqrt(tx * tx + tz * tz);
      }
    }
    tx /= tl;
    ty /= tl;
    tz /= tl;
    // side = up x tangent (horizontal), up2 = tangent x side; both unit and perpendicular to tangent
    double sx = -tz, sy = 0.0, sz = tx;  // (0,1,0) x (tx,ty,tz)
    double sl = std::sqrt(sx * sx + sz * sz);
    if (!(sl > 1e-9)) {
      sx = 1, sy = 0, sz = 0;
      sl = 1;
    }
    sx /= sl;
    sy /= sl;
    sz /= sl;
    double ux = ty * sz - tz * sy, uy = tz * sx - tx * sz, uz = tx * sy - ty * sx;
    double ul = std::sqrt(ux * ux + uy * uy + uz * uz);
    if (!(ul > 1e-9)) {
      ux = 0, uy = 1, uz = 0;
      ul = 1;
    }
    ux /= ul;
    uy /= ul;
    uz /= ul;
    const double R = nl.rec.radius;
    for (int k = 0; k < TunnelMeshSides; k++) {
      const double a = 2.0 * Pi * static_cast<double>(k) / static_cast<double>(TunnelMeshSides);
      const double ca = std::cos(a), sa = std::sin(a);
      const double ox = sx * ca + ux * sa, oy = sy * ca + uy * sa, oz = sz * ca + uz * sa;
      TunnelMeshVertex& v = nl.ring[k];
      v.x = nl.x + ox * R;
      v.y = nl.h + oy * R;
      v.z = nl.z + oz * R;
      // Inward normal: towards the node centreline, so dot(normal, vertex - centre) = -R < 0.
      v.nx = static_cast<float>(-ox);
      v.ny = static_cast<float>(-oy);
      v.nz = static_cast<float>(-oz);
      const PlanetAnchor vertexAnchor = world.anchorAt(nl.chart, v.x, v.z, v.y);
      PlanetAnchor flat = vertexAnchor;
      flat.height = 0.0;
      const double ground = world.groundHeight(flat);
      const double depth = std::isfinite(ground) ? std::max(0.0, ground - v.y) : 0.0;
      const double ln = std::sqrt(vertexAnchor.nx * vertexAnchor.nx + vertexAnchor.ny * vertexAnchor.ny +
                                  vertexAnchor.nz * vertexAnchor.nz);
      const D3 dir = ln > 1e-12 ? D3{ vertexAnchor.nx / ln, vertexAnchor.ny / ln, vertexAnchor.nz / ln } : D3{ 0, 1, 0 };
      const GeologySample sample = sampleAt(world, dir, depth);
      float rgb[3] = {};
      tunnelColour(sample, rgb);
      v.r = rgb[0];
      v.g = rgb[1];
      v.b = rgb[2];
    }
  }

  // Quads between linked nodes, each pair once. The vertex budget caps the mesh; the rest is left out.
  for (std::size_t i = 0; i < nodes.size(); i++) {
    for (int j : nodes[i].link) {
      if (static_cast<std::size_t>(j) <= i) continue;
      if (out.vertices.size() + TunnelMeshVerticesPerSegment > MaxTunnelMeshVertices) {
        out.truncated = true;
        return;
      }
      const NodeLocal& a = nodes[i];
      const NodeLocal& b = nodes[static_cast<std::size_t>(j)];
      for (int k = 0; k < TunnelMeshSides; k++) {
        const int k2 = (k + 1) % TunnelMeshSides;
        const TunnelMeshVertex& a0 = a.ring[k];
        const TunnelMeshVertex& a1 = a.ring[k2];
        const TunnelMeshVertex& b0 = b.ring[k];
        const TunnelMeshVertex& b1 = b.ring[k2];
        out.vertices.push_back(a0);
        out.vertices.push_back(b0);
        out.vertices.push_back(b1);
        out.vertices.push_back(a0);
        out.vertices.push_back(b1);
        out.vertices.push_back(a1);
      }
      out.segments++;
    }
  }
}

}  // namespace sandbox
