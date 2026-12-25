// Tunnel render mesh for the headless sandbox and the live engine bridge.
// Each tunnel node (ExcavationRecord with kind == Tunnel) becomes a ring of ten sides whose vertices use that node's own
// radius, at its own centreline height. Connected nodes (a drift) are joined by quads; every vertex carries an inward
// normal (towards the segment centreline) and the rock or ore colour from sampleAt at its direction and depth.
// The mesh is rebuilt only when the tunnel signature changes (node added, widened, collapsed or removed), never per frame.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "adapter.h"
#include "edit_store.h"
#include "geology.h"

namespace sandbox {

constexpr int TunnelMeshSides = 10;                 // sides of each ring
constexpr std::size_t MaxTunnelMeshVertices = 32768;  // vertex budget for one chart mesh (non-indexed triangle list)
constexpr std::size_t TunnelMeshVerticesPerSegment = TunnelMeshSides * 2 * 3;

// One triangle-list vertex: local chart x and z in metres, y in metres over the sea (double precision), inward normal
// and rock/ore colour (0..1).
struct TunnelMeshVertex {
  double x = 0, y = 0, z = 0;
  float nx = 0, ny = 0, nz = 0;
  float r = 0, g = 0, b = 0;
};

struct TunnelMesh {
  std::vector<TunnelMeshVertex> vertices;  // triangle list ready to draw
  uint64_t signature = 0;                  // changes when any tunnel node of the chart changes
  uint64_t chart = 0;
  uint32_t nodes = 0;     // tunnel nodes in this chart
  uint32_t segments = 0;  // connected node pairs that were meshed
  bool truncated = false; // vertex budget was reached; the rest of the drift is not in this mesh
};

// Rock and ore colour for a geology sample: rock base colour mixed with the ore colour by richness.
void tunnelColour(const GeologySample& sample, float rgb[3]);

// Signature of the tunnel nodes of one chart (id, revision, radius, collapse, height and direction). A different
// signature means the mesh and the portal mask must be rebuilt. It does not depend on the player's position.
uint64_t tunnelMeshSignature(const WorldAdapter& world, const EditStore& store, uint64_t chartId);

// Builds the triangle-list mesh of all tunnel nodes in chartId. Rings use each node's own radius and the node's own
// height; normals point inward towards the node centreline. The result never has more than MaxTunnelMeshVertices
// vertices. Nodes without a connected neighbour in the same chart add no triangles.
void buildTunnelMesh(const WorldAdapter& world, const EditStore& store, uint64_t chartId, TunnelMesh& out);

}  // namespace sandbox
