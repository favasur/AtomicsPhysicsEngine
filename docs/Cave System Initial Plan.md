The cleanest way to build realistic cave systems in Atomic Physics Engine is a hybrid multi-scale layer on top of the existing ExcavationRecord tunnel network (native/sandbox/tunnel.h), rather than replacing the 768 × 768 (DX = 0.05 m) live heightfield or the 600 km planet formula with a global 3D column grid. Natural caves then share the exact same portal mask, collision handoff, inward-normal mesh builder, geology.h strata/ore sampler, and timber-support rules as player-dug horizontal drifts—while costing almost zero RAM until the player walks within ~80 m of an entrance.

1. Generate natural caves deterministically from (D3 n, depth)

Instead of storing millions of cave cells across a 600 km planet, evaluate natural cave skeletons lazily inside sparse angular cells on unit direction n (matching geology.h so cave geometry stays invariant across R = 600,000 m and RMOON = 31,700 m):
• Blend three passage types (inspired by Minecraft 1.18+ noise caves and karst geology):
	• Narrow fissures / noodle passages (radius = 1.0–1.25 m, self-supporting under your stability rule) winding along rock joints and dipping bedding planes.
	• Winding conduit tubes / spaghetti tunnels (radius = 1.25–1.8 m) that follow the slope of sedimentary or metamorphic contacts from strataAt(D3 n, depth).
	• Dissolution chambers / cheese caverns (radius = 1.8–2.5+ m) with unmined rock pillars left between bays so natural ceilings stay mostly stable until the player widens them or removes a pillar.
• Convert nearby cave segments into ExcavationRecord chains on demand: Only materialize nodes inside the active streaming bubble (~80 m around the camera), and only write nodes to the TUNN save section once the player alters, widens, mines, or shores them up. Untouched natural caves take zero disk space.

2. Tie cave entrances and rock shapes to real geology

• Small, believable mouths: Following the YUNG's Better Caves approach, pinch cave radius down near the surface (depth < 3 m) so entrances open under rocky outcrops or pit walls rather than giant flat holes across every beach. Those mouth nodes feed straight into your existing 1-bit portal mask (surface_vert.glsl / surface.frag).
• Strata-controlled cross-sections: Instead of drawing every cave as an identical round 10-sided pipe, modulate each ring's vertex offsets using strataAt(D3 n, depth):
	• Sedimentary: Flat bedded ceilings and stepped ledges (limestone/karst look).
	• Metamorphic: Tilted, angular slot walls aligned with the dip normal.
	• Igneous and DeepBasalt: Rough, blocky walls and domed cooling pockets where copper, tin, and iron discs (sampleAt(D3 n, depth)) visibly cut across the wall.
• Natural instability as a gameplay hook: Because natural chambers wider than 1.25 m follow the same isNodeSupported(nodeId) rule as player halls, entering a wide cavern without placing timber support beams or preserving natural rock pillars creates real cave-in risk that drops 0.0625 m³ StoneShard and ore rubble onto the floor.

3. Perched groundwater and cave atmosphere

• Local perched pools (like Minecraft 1.18+ aquifers): Assign each angular cave region an independent water elevation waterHeight over sea (stored as double). Any node whose floor dips below its region's waterHeight floods partially or completely—creating dry upper galleries, underground pools, and flooded sumps without touching sea level or the surface U grid.
• Cheap underground atmosphere for a 4-core CPU (Intel Core i5-6500):
	• Rebuild a cave group's mesh only when a player edit changes its revision (never per frame) and skip draws beyond ~80 m.
	• Keep the single local player light in tunnel.frag, tint distance fog darker as depth increases, and scale echo/drip interval using the local node radius (narrow 1.0 m fissure vs. 2.5 m chamber).

Use the cave feature specification below as constraints for our fork.
First, locate every listed file and symbol in the repo and report any signature or behavior mismatches before editing code.
Do not change behavior outside the stated runtime and save cost bounds.

```json
[
  {
    "id": "winding_passages_chambers",
    "cave_feature": "Winding passages & chambers",
    "fork_mapping": {
      "summary": "Lazy angular-cell generator emitting ExcavationRecord nodes",
      "symbols": ["ExcavationRecord"],
      "files": []
    },
    "runtime_and_save_cost": {
      "summary": "Active within ~80 m only; untouched caves cost 0 bytes on disk",
      "active_radius_m": 80,
      "active_radius_approximate": true,
      "untouched_disk_bytes": 0
    }
  },
  {
    "id": "surface_cave_mouths",
    "cave_feature": "Surface cave mouths",
    "fork_mapping": {
      "summary": "Existing 1-bit heightfield portal mask (surface_vert.glsl / surface.frag)",
      "symbols": [],
      "files": ["surface_vert.glsl", "surface.frag"]
    },
    "runtime_and_save_cost": {
      "summary": "Zero change outside mouth cells"
    }
  },
  {
    "id": "wall_shape_exposed_ores",
    "cave_feature": "Wall shape & exposed ores",
    "fork_mapping": {
      "summary": "Ring vertex modulation from strataAt() and sampleAt() in geology.h",
      "symbols": ["strataAt()", "sampleAt()"],
      "files": ["geology.h"]
    },
    "runtime_and_save_cost": {
      "summary": "Built once per dirty group on CPU"
    }
  },
  {
    "id": "wide_chamber_cave_ins",
    "cave_feature": "Wide-chamber cave-ins",
    "fork_mapping": {
      "summary": "Existing isNodeSupported() (radius > 1.25 m) + 0.0625 m³ shard drops",
      "symbols": ["isNodeSupported()"],
      "files": [],
      "conditions": {
        "radius_gt_m": 1.25,
        "shard_drop_volume_m3": 0.0625
      }
    },
    "runtime_and_save_cost": {
      "summary": "Reuses existing volume-conserved rubble rules"
    }
  },
  {
    "id": "perched_underground_pools",
    "cave_feature": "Perched underground pools",
    "fork_mapping": {
      "summary": "Per-region double waterHeight plane inside tunnel.frag",
      "symbols": ["waterHeight"],
      "files": ["tunnel.frag"]
    },
    "runtime_and_save_cost": {
      "summary": "Single flat height check per tunnel vertex"
    }
  }
]

3. Perched groundwater and cave atmosphereExport to Sheets
If you want to prototype this right after PR E turns green, I can write a /plan prompt for DeepSeek to add a headless native/sandbox/cave_gen.h/.cpp generator that feeds deterministic fissures, chambers, and perched water tables straight into your existing ExcavationRecord and tunnel_mesh pipeline.
