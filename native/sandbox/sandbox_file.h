// Dedicated sandbox binary save file, stored next to saves/planet_7_5f3759df.bin.
// The container has a header ("ASBX", version, section count) and named sections. PR E owns the TUNN (tunnel nodes)
// and SUPP (support beams) sections; PR A's other sandbox data (inventory, bulk records, logs) joins the same file as
// more sections. Unknown sections are skipped on load, so a file without TUNN or SUPP loads with zero records.
#pragma once

#include <cstdint>
#include <string>

#include "adapter.h"
#include "edit_store.h"

namespace sandbox {

constexpr uint32_t SandboxFileVersion = 1;

struct SandboxSaveStats {
  uint32_t tunnels = 0;
  uint32_t supports = 0;
};

// Writes the sandbox binary file with the TUNN and SUPP sections for the world's body. Returns false and sets error
// if the file cannot be written.
bool saveSandboxFile(const std::string& path, const WorldAdapter& world, const EditStore& store,
                     std::string* error = nullptr);

// Reads the sandbox binary file: tunnel nodes are added to store as tunnel ExcavationRecords (full double anchor,
// radius, collapse, ore) and support beams as SupportBeam records. Records of another body or duplicates already in
// store are skipped. Returns false and sets error if the file is missing, is not a sandbox file, or has a bad section.
bool loadSandboxFile(const std::string& path, const WorldAdapter& world, EditStore& store,
                     SandboxSaveStats* stats = nullptr, std::string* error = nullptr);

}  // namespace sandbox
