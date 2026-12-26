// Headless tool and process data for the sandbox: stone-shard knapping, clay forming, pit-kiln firing and
// crucible/bloomery smelting. RecipeBook stays bulk-material only; this module carries the non-bulk CraftItems,
// their recipes and the staged process rules used by the engine bridge later.
// Everything is deterministic, metric and free of engine/GPU dependencies. Failed operations leave the ledger and
// process state unchanged.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "material.h"
#include "material_physics.h"

namespace sandbox {

// Non-bulk items made or used by the crafting processes. Bulk terrain materials (stone shards, ores, wood) stay
// Material values and live beside these in ItemLedger.
enum class CraftItem : uint8_t {
  None = 0,
  Clay,                 // raw clay for forming
  StoneAxe,
  StoneKnife,
  StoneShovel,
  StoneProspectingPick,
  ClayBowl,             // unfired formed clay
  ClayCrucible,
  ClayToolMold,
  ClayIngotMold,
  FiredBowl,            // pit-kiln fired clay
  FiredCrucible,
  FiredToolMold,
  FiredIngotMold,
  CopperBar,            // smelted metal
  TinBar,
  IronBar,
  Count,
};
constexpr std::size_t CraftItemCount = static_cast<std::size_t>(CraftItem::Count);

const char* craftItemName(CraftItem item);

// Counts of both existing Material items and new CraftItems.
class ItemLedger {
 public:
  uint32_t count(Material material) const;
  uint32_t count(CraftItem item) const;
  void add(Material material, uint32_t amount = 1);
  void add(CraftItem item, uint32_t amount = 1);
  // Removes exactly amount items. Returns false and changes nothing when fewer are held.
  bool remove(Material material, uint32_t amount = 1);
  bool remove(CraftItem item, uint32_t amount = 1);

 private:
  static constexpr std::size_t MaterialCount = static_cast<std::size_t>(Material::IronOre) + 1;
  std::array<uint32_t, MaterialCount> materials_{};
  std::array<uint32_t, CraftItemCount> items_{};
};

// ---- Stone-shard knapping ----
enum class KnapTool : uint8_t { Axe = 0, Knife, Shovel, ProspectingPick, Count };
constexpr std::size_t KnapToolCount = static_cast<std::size_t>(KnapTool::Count);

struct KnappingRecipe {
  KnapTool tool = KnapTool::Axe;
  CraftItem output = CraftItem::None;
  uint32_t stoneShards = 0;  // Material::StoneShard consumed
  uint32_t strikes = 0;      // knapping blows for the UI/audio stage
  const char* id = "";
  const char* what = "";
};

constexpr KnappingRecipe KnappingRules[KnapToolCount] = {
  { KnapTool::Axe, CraftItem::StoneAxe, 2, 6, "stone_axe", "Knapped stone axe" },
  { KnapTool::Knife, CraftItem::StoneKnife, 1, 3, "stone_knife", "Knapped stone knife" },
  { KnapTool::Shovel, CraftItem::StoneShovel, 2, 5, "stone_shovel", "Knapped stone shovel" },
  { KnapTool::ProspectingPick, CraftItem::StoneProspectingPick, 2, 6, "stone_prospecting_pick",
    "Knapped stone prospecting pick" },
};

const KnappingRecipe* knappingRecipe(KnapTool tool);
const char* knapToolName(KnapTool tool);

enum class KnapError : uint8_t { None = 0, UnknownTool, MissingShards };
struct KnapResult {
  bool ok = false;
  KnapError error = KnapError::UnknownTool;
  CraftItem output = CraftItem::None;
  uint32_t outputCount = 0;
  uint32_t shardsUsed = 0;
  uint32_t strikes = 0;
};

// Knaps one stone tool from Material::StoneShard in ledger. A failed knap leaves the ledger unchanged.
KnapResult knapStoneTool(KnapTool tool, ItemLedger& ledger);

// ---- Clay forming ----
enum class ClayForm : uint8_t { Bowl = 0, Crucible, ToolMold, IngotMold, Count };
constexpr std::size_t ClayFormCount = static_cast<std::size_t>(ClayForm::Count);
constexpr uint32_t ClayFormMaxBatch = 8;
constexpr uint32_t PitKilnCapacity = 8;
constexpr uint32_t PitKilnWoodPerItem = 1;  // Material::Wood consumed per unfired item when lighting the kiln

struct ClayFormRecipe {
  ClayForm form = ClayForm::Bowl;
  CraftItem unfired = CraftItem::None;
  CraftItem fired = CraftItem::None;
  uint32_t clay = 0;          // CraftItem::Clay consumed per item
  uint32_t strokes = 0;       // forming work per item
  double fireSeconds = 0.0;   // pit-kiln firing duration per batch
  const char* id = "";
  const char* what = "";
};

constexpr ClayFormRecipe ClayFormRules[ClayFormCount] = {
  { ClayForm::Bowl, CraftItem::ClayBowl, CraftItem::FiredBowl, 2, 4, 12.0, "clay_bowl", "Clay bowl" },
  { ClayForm::Crucible, CraftItem::ClayCrucible, CraftItem::FiredCrucible, 4, 8, 20.0, "clay_crucible", "Clay crucible" },
  { ClayForm::ToolMold, CraftItem::ClayToolMold, CraftItem::FiredToolMold, 3, 6, 16.0, "clay_tool_mold",
    "Clay tool mold" },
  { ClayForm::IngotMold, CraftItem::ClayIngotMold, CraftItem::FiredIngotMold, 3, 6, 16.0, "clay_ingot_mold",
    "Clay ingot mold" },
};

const ClayFormRecipe* clayFormRecipe(ClayForm form);
const char* clayFormName(ClayForm form);

enum class ClayFormError : uint8_t { None = 0, UnknownForm, BadCount, MissingClay };
struct ClayFormResult {
  bool ok = false;
  ClayFormError error = ClayFormError::UnknownForm;
  CraftItem unfired = CraftItem::None;
  uint32_t count = 0;
  uint32_t clayUsed = 0;
  uint32_t strokes = 0;
};

// Forms count unfired ClayForm items from CraftItem::Clay. count must be 1..ClayFormMaxBatch.
ClayFormResult formClay(ClayForm form, uint32_t count, ItemLedger& ledger);

// ---- Pit kiln ----
enum class PitKilnPhase : uint8_t { Empty = 0, Loaded = 1, Firing = 2, Done = 3 };

struct PitKilnState {
  ClayForm form = ClayForm::Bowl;
  uint32_t count = 0;
  PitKilnPhase phase = PitKilnPhase::Empty;
  double elapsed = 0.0;
  double duration = 0.0;
  bool loaded() const { return phase != PitKilnPhase::Empty; }
  bool firing() const { return phase == PitKilnPhase::Firing; }
  bool done() const { return phase == PitKilnPhase::Done; }
};

enum class PitKilnError : uint8_t {
  None = 0,
  UnknownForm,
  BadCount,
  AlreadyLoaded,
  EmptyKiln,
  MissingItems,
  MissingFuel,
  NotReady,
  AlreadyLit,
  InvalidPhase,
};

// Loads count unfired items of one form into an empty kiln, consuming them from ledger.
PitKilnError loadPitKiln(PitKilnState& kiln, ClayForm form, uint32_t count, ItemLedger& ledger);
// Lights a loaded kiln, consuming count * PitKilnWoodPerItem Material::Wood from ledger.
PitKilnError lightPitKiln(PitKilnState& kiln, ItemLedger& ledger);
// Advances firing by dt seconds; clamps at the recipe duration and moves to Done.
void advancePitKiln(PitKilnState& kiln, double dt);
// Collects the fired items once Done and resets the kiln to Empty.
PitKilnError collectPitKiln(PitKilnState& kiln, ItemLedger& ledger);

// ---- Crucible / bloomery smelting ----
enum class SmeltMethod : uint8_t { Crucible = 0, Bloomery, Count };
constexpr std::size_t SmeltMethodCount = static_cast<std::size_t>(SmeltMethod::Count);

struct SmeltRecipe {
  SmeltMethod method = SmeltMethod::Crucible;
  Material ore = Material::None;
  uint32_t oreCount = 0;
  uint32_t fuelWood = 0;          // Material::Wood consumed
  CraftItem vessel = CraftItem::None;  // required present (not consumed); FiredCrucible for crucible smelting
  CraftItem output = CraftItem::None;
  uint32_t outputCount = 0;
  double seconds = 0.0;
  double temperatureC = 0.0;
  const char* id = "";
  const char* what = "";
};

inline constexpr SmeltRecipe SmeltRules[] = {
  { SmeltMethod::Crucible, Material::CopperOre, 2, 1, CraftItem::FiredCrucible, CraftItem::CopperBar, 1, 18.0, 1085.0,
    "crucible_copper", "Smelt copper ore in a fired crucible" },
  { SmeltMethod::Crucible, Material::TinOre, 2, 1, CraftItem::FiredCrucible, CraftItem::TinBar, 1, 15.0, 232.0,
    "crucible_tin", "Smelt tin ore in a fired crucible" },
  { SmeltMethod::Bloomery, Material::IronOre, 2, 2, CraftItem::None, CraftItem::IronBar, 1, 25.0, 1538.0,
    "bloomery_iron", "Smelt iron ore in a bloomery" },
};
constexpr std::size_t SmeltRecipeCount = sizeof(SmeltRules) / sizeof(SmeltRules[0]);

const SmeltRecipe* smeltRecipe(SmeltMethod method, Material ore);
const char* smeltMethodName(SmeltMethod method);

enum class SmeltError : uint8_t {
  None = 0,
  UnknownRecipe,
  MissingOre,
  MissingFuel,
  MissingVessel,
  AlreadyActive,
  NotActive,
  NotReady,
};

struct SmeltState {
  bool active = false;
  SmeltRecipe recipe;
  double elapsed = 0.0;
  // The smelt charge is a real thermal body: sensible heat first, then latent heat while it melts.
  ThermalBody charge;
  double powerWatts = 0.0;  // furnace power calibrated so a full melt takes recipe.seconds
  double temperatureK() const { return charge.temperatureK(); }
  double meltedFraction() const { return charge.meltedFraction(); }
  bool done() const { return active && elapsed + 1e-12 >= recipe.seconds; }
};

// Validates and consumes the ore and fuel for one smelt, keeping the required vessel in the ledger.
SmeltError startSmelting(SmeltMethod method, Material ore, ItemLedger& ledger, SmeltState& state);
// Advances the active smelt by dt seconds, clamped at recipe.seconds.
void advanceSmelting(SmeltState& state, double dt);
// Adds the recipe output once the smelt is done and clears the active state.
SmeltError finishSmelting(SmeltState& state, ItemLedger& ledger);
// Convenience one-call rule: start, run to completion and finish.
SmeltError smeltOre(SmeltMethod method, Material ore, ItemLedger& ledger);

}  // namespace sandbox
