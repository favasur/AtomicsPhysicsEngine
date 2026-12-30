// Dedicated sandbox binary save file, stored next to saves/planet_7_5f3759df.bin.
// The container has a header ("ASBX", version, section count) and named sections. Sections: INVT (inventory and
// selected hotbar slot), BULK (bulk edits, removed-ground depth records and loose shard piles), LOGS (placed static
// logs), EXCV (shaft excavation nodes), TUNN (tunnel nodes), SUPP (support beams) and GRID (power-grid nodes,
// wires and ideal transformers). Unknown sections are skipped on load, so older version 1 or 2 files without the
// newer sections load with empty records and an unchanged grid. planet_7_5f3759df.bin is not touched.
#pragma once

#include <cstdint>
#include <string>

#include "adapter.h"
#include "edit_store.h"
#include "inventory.h"
#include "power_grid.h"

namespace sandbox {

constexpr uint32_t SandboxFileVersion = 3;

struct SandboxSaveStats {
  uint32_t inventoryStacks = 0;  // non-empty inventory stacks loaded
  bool inventoryLoaded = false;  // the file had an INVT section
  uint32_t bulk = 0;             // bulk records loaded (removed ground, deposits and loose shard piles)
  uint32_t loose = 0;            // loaded bulk records that are loose shard piles
  uint32_t logs = 0;             // static log records loaded
  uint32_t shafts = 0;           // shaft excavation records loaded
  uint32_t tunnels = 0;          // tunnel nodes loaded
  uint32_t supports = 0;         // support beams loaded
  bool gridLoaded = false;       // the file had a GRID section
  uint32_t gridNodes = 0;        // grid nodes of the world's body loaded
  uint32_t gridWires = 0;        // grid wires of the world's body loaded
  uint32_t gridTransformers = 0; // ideal transformers of the world's body loaded
};

// Writes the sandbox binary file for the world's body. The overload without inventory writes no INVT section; the
// overload without grid writes no GRID section. Every overload with a grid saves only records of world.body().
// Returns false and sets error if the file cannot be written.
bool saveSandboxFile(const std::string& path, const WorldAdapter& world, const EditStore& store,
                     std::string* error = nullptr);
bool saveSandboxFile(const std::string& path, const WorldAdapter& world, const EditStore& store,
                     const Inventory& inventory, std::string* error = nullptr);
bool saveSandboxFile(const std::string& path, const WorldAdapter& world, const EditStore& store, const PowerGrid& grid,
                     std::string* error = nullptr);
bool saveSandboxFile(const std::string& path, const WorldAdapter& world, const EditStore& store,
                     const Inventory& inventory, const PowerGrid& grid, std::string* error = nullptr);

// Reads the sandbox binary file. Sections are fully checked before any record is added. Records of another body or
// duplicates already in store are skipped. If the file has an INVT section, the overload with inventory replaces the
// inventory layout and selected hotbar slot; without an INVT section the inventory is left unchanged. If the file
// has a valid GRID section, the overload with grid replaces the whole grid with the GRID records of world.body();
// without a GRID section the grid is left unchanged. Returns false and sets error if the file is missing, is not a
// sandbox file, has a bad version, or has a corrupt or truncated section (in that case no records, inventory or grid
// changes are applied).
bool loadSandboxFile(const std::string& path, const WorldAdapter& world, EditStore& store,
                     SandboxSaveStats* stats = nullptr, std::string* error = nullptr);
bool loadSandboxFile(const std::string& path, const WorldAdapter& world, EditStore& store, Inventory& inventory,
                     SandboxSaveStats* stats = nullptr, std::string* error = nullptr);
bool loadSandboxFile(const std::string& path, const WorldAdapter& world, EditStore& store, PowerGrid& grid,
                     SandboxSaveStats* stats = nullptr, std::string* error = nullptr);
bool loadSandboxFile(const std::string& path, const WorldAdapter& world, EditStore& store, Inventory& inventory,
                     PowerGrid& grid, SandboxSaveStats* stats = nullptr, std::string* error = nullptr);

}  // namespace sandbox
