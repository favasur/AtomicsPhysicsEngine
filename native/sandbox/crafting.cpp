#include "crafting.h"

#include <algorithm>
#include <cmath>

namespace sandbox {

namespace {

bool validMaterialIndex(Material m) {
  const uint32_t v = static_cast<uint32_t>(m);
  return v > 0 && v <= static_cast<uint32_t>(Material::IronOre);
}

bool validCraftIndex(CraftItem i) {
  const uint32_t v = static_cast<uint32_t>(i);
  return v > 0 && v < static_cast<uint32_t>(CraftItem::Count);
}

constexpr double SmeltChargeMassKg = 1.0;
constexpr double SmeltLossWPerK = 2.0;

// Finds the furnace power that melts the whole charge exactly at seconds, using the same ThermalBody step the game
// uses (sensible heat, latent heat plateau, and heat loss to the room).
double smeltPowerFor(Substance substance, double massKg, double seconds, double ambientK, double lossWPerK) {
  const BulkProperties props = bulkProperties(substance, ambientK);
  const ThermalBody cold(substance, massKg, ambientK);
  ThermalBody atMelt(substance, massKg, props.meltingPointK);
  const double sensible = atMelt.enthalpyJ() - cold.enthalpyJ();
  const double latent = massKg * props.latentHeatFusionJPerKg;
  const double target = atMelt.enthalpyJ() + latent;
  const double meanDeltaT = (sensible * 0.5 + latent) * (props.meltingPointK - ambientK) / std::max(sensible + latent, 1e-9);
  double power = (target - cold.enthalpyJ()) / seconds + lossWPerK * meanDeltaT;
  // Two corrections with the real ThermalBody step soak up the small error in the average heat loss.
  for (int i = 0; i < 2; i++) {
    ThermalBody test(substance, massKg, ambientK);
    test.step(ambientK, seconds, lossWPerK, std::max(0.0, power));
    power += (target - test.enthalpyJ()) / seconds;
  }
  return std::max(0.0, power * 1.0005);  // tiny margin so the whole charge is liquid at the recipe time
}

}  // namespace

const char* craftItemName(CraftItem item) {
  switch (item) {
    case CraftItem::Clay: return "clay";
    case CraftItem::StoneAxe: return "stone axe";
    case CraftItem::StoneKnife: return "stone knife";
    case CraftItem::StoneShovel: return "stone shovel";
    case CraftItem::StoneProspectingPick: return "stone prospecting pick";
    case CraftItem::ClayBowl: return "clay bowl";
    case CraftItem::ClayCrucible: return "clay crucible";
    case CraftItem::ClayToolMold: return "clay tool mold";
    case CraftItem::ClayIngotMold: return "clay ingot mold";
    case CraftItem::FiredBowl: return "fired bowl";
    case CraftItem::FiredCrucible: return "fired crucible";
    case CraftItem::FiredToolMold: return "fired tool mold";
    case CraftItem::FiredIngotMold: return "fired ingot mold";
    case CraftItem::CopperBar: return "copper bar";
    case CraftItem::TinBar: return "tin bar";
    case CraftItem::IronBar: return "iron bar";
    default: return "none";
  }
}

uint32_t ItemLedger::count(Material material) const {
  if (!validMaterialIndex(material)) return 0;
  return materials_[static_cast<std::size_t>(material)];
}

uint32_t ItemLedger::count(CraftItem item) const {
  if (!validCraftIndex(item)) return 0;
  return items_[static_cast<std::size_t>(item)];
}

void ItemLedger::add(Material material, uint32_t amount) {
  if (!validMaterialIndex(material) || amount == 0) return;
  materials_[static_cast<std::size_t>(material)] += amount;
}

void ItemLedger::add(CraftItem item, uint32_t amount) {
  if (!validCraftIndex(item) || amount == 0) return;
  items_[static_cast<std::size_t>(item)] += amount;
}

bool ItemLedger::remove(Material material, uint32_t amount) {
  if (!validMaterialIndex(material)) return false;
  if (amount == 0) return true;
  uint32_t& have = materials_[static_cast<std::size_t>(material)];
  if (have < amount) return false;
  have -= amount;
  return true;
}

bool ItemLedger::remove(CraftItem item, uint32_t amount) {
  if (!validCraftIndex(item)) return false;
  if (amount == 0) return true;
  uint32_t& have = items_[static_cast<std::size_t>(item)];
  if (have < amount) return false;
  have -= amount;
  return true;
}

const KnappingRecipe* knappingRecipe(KnapTool tool) {
  const std::size_t idx = static_cast<std::size_t>(tool);
  return idx < KnapToolCount ? &KnappingRules[idx] : nullptr;
}

const char* knapToolName(KnapTool tool) {
  switch (tool) {
    case KnapTool::Axe: return "axe";
    case KnapTool::Knife: return "knife";
    case KnapTool::Shovel: return "shovel";
    case KnapTool::ProspectingPick: return "prospecting pick";
    default: return "none";
  }
}

KnapResult knapStoneTool(KnapTool tool, ItemLedger& ledger) {
  KnapResult out;
  const KnappingRecipe* rule = knappingRecipe(tool);
  if (rule == nullptr || rule->output == CraftItem::None) {
    out.error = KnapError::UnknownTool;
    return out;
  }
  if (ledger.count(Material::StoneShard) < rule->stoneShards) {
    out.error = KnapError::MissingShards;
    return out;
  }
  ledger.remove(Material::StoneShard, rule->stoneShards);
  ledger.add(rule->output, 1);
  out.ok = true;
  out.error = KnapError::None;
  out.output = rule->output;
  out.outputCount = 1;
  out.shardsUsed = rule->stoneShards;
  out.strikes = rule->strikes;
  return out;
}

const ClayFormRecipe* clayFormRecipe(ClayForm form) {
  const std::size_t idx = static_cast<std::size_t>(form);
  return idx < ClayFormCount ? &ClayFormRules[idx] : nullptr;
}

const char* clayFormName(ClayForm form) {
  switch (form) {
    case ClayForm::Bowl: return "bowl";
    case ClayForm::Crucible: return "crucible";
    case ClayForm::ToolMold: return "tool mold";
    case ClayForm::IngotMold: return "ingot mold";
    default: return "none";
  }
}

ClayFormResult formClay(ClayForm form, uint32_t count, ItemLedger& ledger) {
  ClayFormResult out;
  const ClayFormRecipe* rule = clayFormRecipe(form);
  if (rule == nullptr || rule->unfired == CraftItem::None) {
    out.error = ClayFormError::UnknownForm;
    return out;
  }
  if (count == 0 || count > ClayFormMaxBatch) {
    out.error = ClayFormError::BadCount;
    return out;
  }
  const uint64_t clayNeeded = static_cast<uint64_t>(rule->clay) * count;
  if (clayNeeded > 0xffffffffull || ledger.count(CraftItem::Clay) < static_cast<uint32_t>(clayNeeded)) {
    out.error = ClayFormError::MissingClay;
    return out;
  }
  ledger.remove(CraftItem::Clay, static_cast<uint32_t>(clayNeeded));
  ledger.add(rule->unfired, count);
  out.ok = true;
  out.error = ClayFormError::None;
  out.unfired = rule->unfired;
  out.count = count;
  out.clayUsed = static_cast<uint32_t>(clayNeeded);
  out.strokes = rule->strokes * count;
  return out;
}

PitKilnError loadPitKiln(PitKilnState& kiln, ClayForm form, uint32_t count, ItemLedger& ledger) {
  if (kiln.phase != PitKilnPhase::Empty) return PitKilnError::AlreadyLoaded;
  const ClayFormRecipe* rule = clayFormRecipe(form);
  if (rule == nullptr || rule->unfired == CraftItem::None) return PitKilnError::UnknownForm;
  if (count == 0 || count > PitKilnCapacity) return PitKilnError::BadCount;
  if (ledger.count(rule->unfired) < count) return PitKilnError::MissingItems;
  ledger.remove(rule->unfired, count);
  kiln.form = form;
  kiln.count = count;
  kiln.phase = PitKilnPhase::Loaded;
  kiln.elapsed = 0.0;
  kiln.duration = rule->fireSeconds;
  return PitKilnError::None;
}

PitKilnError lightPitKiln(PitKilnState& kiln, ItemLedger& ledger) {
  if (kiln.phase == PitKilnPhase::Empty) return PitKilnError::EmptyKiln;
  if (kiln.phase == PitKilnPhase::Firing) return PitKilnError::AlreadyLit;
  if (kiln.phase != PitKilnPhase::Loaded) return PitKilnError::InvalidPhase;
  const uint32_t wood = kiln.count * PitKilnWoodPerItem;
  if (ledger.count(Material::Wood) < wood) return PitKilnError::MissingFuel;
  ledger.remove(Material::Wood, wood);
  kiln.phase = PitKilnPhase::Firing;
  kiln.elapsed = 0.0;
  return PitKilnError::None;
}

void advancePitKiln(PitKilnState& kiln, double dt) {
  if (kiln.phase != PitKilnPhase::Firing || !std::isfinite(dt) || !(dt > 0.0)) return;
  kiln.elapsed = std::min(kiln.duration, kiln.elapsed + dt);
  if (kiln.elapsed + 1e-12 >= kiln.duration) {
    kiln.elapsed = kiln.duration;
    kiln.phase = PitKilnPhase::Done;
  }
}

PitKilnError collectPitKiln(PitKilnState& kiln, ItemLedger& ledger) {
  if (kiln.phase == PitKilnPhase::Empty) return PitKilnError::EmptyKiln;
  if (kiln.phase != PitKilnPhase::Done) return PitKilnError::NotReady;
  const ClayFormRecipe* rule = clayFormRecipe(kiln.form);
  if (rule == nullptr || rule->fired == CraftItem::None) return PitKilnError::UnknownForm;
  ledger.add(rule->fired, kiln.count);
  kiln.form = ClayForm::Bowl;
  kiln.count = 0;
  kiln.phase = PitKilnPhase::Empty;
  kiln.elapsed = 0.0;
  kiln.duration = 0.0;
  return PitKilnError::None;
}

const SmeltRecipe* smeltRecipe(SmeltMethod method, Material ore) {
  for (const SmeltRecipe& r : SmeltRules) {
    if (r.method == method && r.ore == ore) return &r;
  }
  return nullptr;
}

const char* smeltMethodName(SmeltMethod method) {
  switch (method) {
    case SmeltMethod::Crucible: return "crucible";
    case SmeltMethod::Bloomery: return "bloomery";
    default: return "none";
  }
}

SmeltError startSmelting(SmeltMethod method, Material ore, ItemLedger& ledger, SmeltState& state) {
  if (state.active) return SmeltError::AlreadyActive;
  const SmeltRecipe* rule = smeltRecipe(method, ore);
  if (rule == nullptr) return SmeltError::UnknownRecipe;
  if (rule->vessel != CraftItem::None && ledger.count(rule->vessel) == 0) return SmeltError::MissingVessel;
  if (ledger.count(rule->ore) < rule->oreCount) return SmeltError::MissingOre;
  if (ledger.count(Material::Wood) < rule->fuelWood) return SmeltError::MissingFuel;
  ledger.remove(rule->ore, rule->oreCount);
  ledger.remove(Material::Wood, rule->fuelWood);
  Substance substance = Substance::Copper;
  if (!substanceForMaterial(rule->ore, substance)) substance = Substance::Copper;
  const double ambientK = RoomTemperatureK;
  state.recipe = *rule;
  state.elapsed = 0.0;
  state.charge = ThermalBody(substance, SmeltChargeMassKg, ambientK);
  state.powerWatts = smeltPowerFor(substance, SmeltChargeMassKg, rule->seconds, ambientK, SmeltLossWPerK);
  state.active = true;
  return SmeltError::None;
}

void advanceSmelting(SmeltState& state, double dt) {
  if (!state.active || !std::isfinite(dt) || !(dt > 0.0)) return;
  const double step = std::min(state.recipe.seconds - state.elapsed, dt);
  if (step > 0.0) state.charge.step(RoomTemperatureK, step, SmeltLossWPerK, state.powerWatts);
  state.elapsed = std::min(state.recipe.seconds, state.elapsed + dt);
}

SmeltError finishSmelting(SmeltState& state, ItemLedger& ledger) {
  if (!state.active) return SmeltError::NotActive;
  if (state.elapsed + 1e-12 < state.recipe.seconds) return SmeltError::NotReady;
  ledger.add(state.recipe.output, state.recipe.outputCount);
  state.active = false;
  state.elapsed = 0.0;
  state.charge = ThermalBody();
  state.powerWatts = 0.0;
  return SmeltError::None;
}

SmeltError smeltOre(SmeltMethod method, Material ore, ItemLedger& ledger) {
  SmeltState state;
  const SmeltError started = startSmelting(method, ore, ledger, state);
  if (started != SmeltError::None) return started;
  advanceSmelting(state, state.recipe.seconds);
  return finishSmelting(state, ledger);
}

}  // namespace sandbox
