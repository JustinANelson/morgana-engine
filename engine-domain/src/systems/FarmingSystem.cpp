#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/sim/EventAdminOps.hpp"
#include "morgana/domain/sim/MasteryPhysicsSwarmOps.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <limits>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

const game::FarmingDefinition* farmingDef(const sim::WorldSimulation& sim) {
    const auto& f = sim.game.definition().farming;
    return f.has_value() ? &(*f) : nullptr;
}

int speedBonusOf(const game::FarmingDefinition& f, const std::map<std::string, std::string>& data) {
    auto it = data.find(game::CropGrowth::kKeyFertilizer);
    if (it == data.end()) return 0;
    const auto* fert = f.fertilizer(it->second);
    return fert ? fert->speedBonusPercent : 0;
}

bool hasTool(const entity::CharacterState& player, const std::vector<int>& itemIds) {
    if (itemIds.empty()) return false;
    for (const auto& [_, st] : player.equipment.equipped) {
        if (std::find(itemIds.begin(), itemIds.end(), st.itemId) != itemIds.end()) return true;
    }
    for (const auto& stOpt : player.inventory.slots) {
        if (stOpt.has_value() && std::find(itemIds.begin(), itemIds.end(), stOpt->itemId) != itemIds.end()) return true;
    }
    return false;
}

bool hasTileTag(const sim::WorldSimulation& sim, int mapId, int tileX, int tileY, const std::vector<std::string>& wanted) {
    if (wanted.empty()) return false;
    auto mit = sim.maps.find(mapId);
    if (mit == sim.maps.end()) return false;
    const auto* cell = mit->second.getCell(tileX, tileY);
    if (!cell) return false;
    auto git = cell->layers.find(map::MapLayer::GROUND);
    if (git == cell->layers.end()) return false;
    auto tit = sim.tilesets.find(git->second.tilesetId);
    if (tit == sim.tilesets.end()) return false;
    const auto props = tit->second.propertiesAt(git->second.srcTileX, git->second.srcTileY);
    for (const auto& tag : wanted) {
        if (props.tags.contains(tag)) return true;
    }
    return false;
}

bool isGreenhouse(const sim::WorldSimulation& sim, const game::FarmingDefinition& f, int mapId, int tileX, int tileY) {
    if (!f.greenhouseMapIds.empty() &&
        std::find(f.greenhouseMapIds.begin(), f.greenhouseMapIds.end(), sim.contentMapId(mapId)) != f.greenhouseMapIds.end()) {
        return true;
    }
    return !f.greenhouseTileTags.empty() && hasTileTag(sim, mapId, tileX, tileY, f.greenhouseTileTags);
}

bool isTillable(const sim::WorldSimulation& sim, const game::FarmingDefinition& f, int mapId, int tileX, int tileY) {
    if (!f.tillableMapIds.empty() &&
        std::find(f.tillableMapIds.begin(), f.tillableMapIds.end(), sim.contentMapId(mapId)) == f.tillableMapIds.end()) {
        return false;
    }
    auto mit = sim.maps.find(mapId);
    if (mit == sim.maps.end()) return false;
    const auto* cell = mit->second.getCell(tileX, tileY);
    if (!cell) return false;
    if (!cell->attribute.is<map::tile_attr::None>() || !cell->extraAttributes.empty()) return false;
    if (f.tillableTileTags.empty()) return true;
    return hasTileTag(sim, mapId, tileX, tileY, f.tillableTileTags);
}

void refillCan(sim::WorldSimulation& sim, const entity::CharacterState& player, const game::FarmingDefinition& f, std::vector<sim::WorldSimulationEvent>& out) {
    const int cap = f.wateringCanCapacity;
    auto updated = player;
    for (auto& [_, st] : updated.equipment.equipped) {
        if (std::find(f.waterToolItemIds.begin(), f.waterToolItemIds.end(), st.itemId) != f.waterToolItemIds.end()) {
            st.durability = cap;
            sim.players[player.id] = updated;
            out.push_back(sim::ev::CharacterUpdated{updated});
            return;
        }
    }
    for (auto& stOpt : updated.inventory.slots) {
        if (stOpt.has_value() && std::find(f.waterToolItemIds.begin(), f.waterToolItemIds.end(), stOpt->itemId) != f.waterToolItemIds.end()) {
            stOpt->durability = cap;
            sim.players[player.id] = updated;
            out.push_back(sim::ev::CharacterUpdated{updated});
            return;
        }
    }
}

bool consumeCanCharge(sim::WorldSimulation& sim, const entity::CharacterState& player, const game::FarmingDefinition& f, std::vector<sim::WorldSimulationEvent>& out) {
    const int cap = f.wateringCanCapacity;
    auto updated = player;
    for (auto& [_, st] : updated.equipment.equipped) {
        if (std::find(f.waterToolItemIds.begin(), f.waterToolItemIds.end(), st.itemId) != f.waterToolItemIds.end()) {
            const int cur = std::min(st.durability, cap);
            if (cur <= 0) return false;
            st.durability = cur - 1;
            sim.players[player.id] = updated;
            out.push_back(sim::ev::CharacterUpdated{updated});
            return true;
        }
    }
    for (auto& stOpt : updated.inventory.slots) {
        if (stOpt.has_value() && std::find(f.waterToolItemIds.begin(), f.waterToolItemIds.end(), stOpt->itemId) != f.waterToolItemIds.end()) {
            const int cur = std::min(stOpt->durability, cap);
            if (cur <= 0) return false;
            stOpt->durability = cur - 1;
            sim.players[player.id] = updated;
            out.push_back(sim::ev::CharacterUpdated{updated});
            return true;
        }
    }
    return false;
}

class FarmingSystemImpl final
    : public sim::ItemUseHandler, public sim::WorldObjectInteraction, public sim::GroundInteraction,
      public sim::TickParticipant, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::FARMING); }
    sim::TickStage stage() const noexcept override { return sim::TickStage::AFTER_EVENTS; }

    void onTick(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override {
        if (!sim.modules.isEnabled(sim::OptionalModule::FARMING)) return;
        const auto* f = farmingDef(sim);
        if (!f || !f->rainWatersSoil) return;
        const int64_t interval = std::max(1, f->rainWaterCheckIntervalTicks);
        if ((sim.currentTick % interval) != 0) return;
        const int64_t now = sim.effectiveWorldTick();
        const int64_t ticks = f->wateredTicks(sim.game.definition().clock ? &(*sim.game.definition().clock) : nullptr);
        std::optional<game::WorldClock> clk;
        if (sim.game.definition().clock.has_value()) clk.emplace(*sim.game.definition().clock);
        const game::WorldClock* clkPtr = clk.has_value() ? &(*clk) : nullptr;
        for (const auto& [mapId, _] : sim.worldObjects) {
            auto mit = sim.maps.find(mapId);
            if (mit == sim.maps.end() || mit->second.isIndoors) continue;
            if (sim.effectiveWeatherAt(mapId).first != map::WeatherType::RAIN) continue;
            for (const auto& obj : sim.worldObjectsOfKind(mapId, f->soilKind)) {
                if (isGreenhouse(sim, *f, mapId, obj.tileX, obj.tileY)) continue;
                int64_t wateredUntil = std::numeric_limits<int64_t>::min();
                if (auto wit = obj.data.find(game::CropGrowth::kKeyWateredUntil); wit != obj.data.end()) {
                    try { wateredUntil = std::stoll(wit->second); } catch (...) {}
                }
                if (wateredUntil > now) continue;
                auto cit = obj.data.find(game::CropGrowth::kKeyCrop);
                const auto* crop = cit != obj.data.end() ? f->crop(cit->second) : nullptr;
                (void)worldStateSetData(sim, obj.id, game::CropGrowth::water(crop, obj.data, now, ticks, clkPtr, false, speedBonusOf(*f, obj.data)), out);
            }
        }
    }

    bool interactGround(
        sim::WorldSimulation& sim, const entity::CharacterState& player,
        int mapId, int tileX, int tileY, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto* f = farmingDef(sim);
        if (!f) return false;
        if (f->wateringCanCapacity > 0 && !f->waterRefillTileTags.empty() &&
            hasTool(player, f->waterToolItemIds) && hasTileTag(sim, mapId, tileX, tileY, f->waterRefillTileTags)) {
            refillCan(sim, player, *f, out);
            out.push_back(sim::ev::FloatingTextEmitted{mapId, tileX, tileY, "Refilled", "RESOURCE", "#38BDF8", std::nullopt});
            return true;
        }
        if (!hasTool(player, f->tillToolItemIds)) return false;
        if (!f->tillableMapIds.empty() &&
            std::find(f->tillableMapIds.begin(), f->tillableMapIds.end(), sim.contentMapId(mapId)) == f->tillableMapIds.end()) {
            return false;
        }
        if (!isTillable(sim, *f, mapId, tileX, tileY)) {
            out.push_back(sim.tellPlayer(player, "The ground here cannot be tilled.", "WARNING"));
            return true;
        }
        const auto res = worldStatePlace(sim, f->soilKind, mapId, tileX, tileY, player.id, player.guildId, {}, out);
        if (const auto* ref = std::get_if<sim::WorldObjectRefused>(&res)) {
            out.push_back(sim.tellPlayer(player, ref->reason, "WARNING"));
        } else {
            out.push_back(sim::ev::FloatingTextEmitted{mapId, tileX, tileY, "Tilled", "RESOURCE", "#C08A52", std::nullopt});
        }
        return true;
    }

    bool use(
        sim::WorldSimulation& sim, const entity::CharacterState& player, int slotIndex,
        const item::ItemDefinition& itemDef, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto* f = farmingDef(sim);
        if (!f) return false;
        std::optional<game::WorldClock> clk;
        if (sim.game.definition().clock.has_value()) clk.emplace(*sim.game.definition().clock);
        const game::WorldClock* clkPtr = clk.has_value() ? &(*clk) : nullptr;
        const auto facing = player.position.tileCoord().step(player.position.direction);
        const int mapId = player.position.mapId;

        if (const auto* fert = f->fertilizerForItem(itemDef.id)) {
            const auto* soil = sim.worldObjectAt(mapId, facing.x, facing.y);
            if (!soil || soil->kind != f->soilKind) {
                out.push_back(sim.tellPlayer(player, "Apply fertilizer to tilled soil.", "WARNING"));
                return true;
            }
            if (soil->data.contains(game::CropGrowth::kKeyFertilizer)) {
                out.push_back(sim.tellPlayer(player, "That soil is already fertilized.", "WARNING"));
                return true;
            }
            if (auto ref = sim.tileWorkRefusal(player.id, mapId, facing.x, facing.y)) {
                out.push_back(sim.tellPlayer(player, *ref, "WARNING"));
                return true;
            }
            auto rem = player.inventory.removeFromSlot(slotIndex, 1);
            if (!rem.has_value()) return true;
            auto updated = player; updated.inventory = std::move(rem->first);
            sim.players[player.id] = updated;
            out.push_back(sim::ev::CharacterUpdated{updated});
            out.push_back(sim::ev::ItemUsed{player.id, itemDef.id, slotIndex});
            auto cit = soil->data.find(game::CropGrowth::kKeyCrop);
            const auto* crop = cit != soil->data.end() ? f->crop(cit->second) : nullptr;
            (void)worldStateSetData(sim, soil->id, game::CropGrowth::fertilize(
                crop, soil->data, fert->id, fert->speedBonusPercent, sim.effectiveWorldTick(), clkPtr,
                isGreenhouse(sim, *f, mapId, facing.x, facing.y), speedBonusOf(*f, soil->data)
            ), out);
            out.push_back(sim::ev::FloatingTextEmitted{mapId, facing.x, facing.y, "Fertilized", "RESOURCE", "#FACC15", std::nullopt});
            return true;
        }

        const auto* crop = f->cropForSeed(itemDef.id);
        if (!crop) return false;
        const auto* soil = sim.worldObjectAt(mapId, facing.x, facing.y);
        const int64_t now = sim.effectiveWorldTick();
        const bool gh = isGreenhouse(sim, *f, mapId, facing.x, facing.y);
        std::optional<std::string> refusal;
        if (!soil || soil->kind != f->soilKind) refusal = "Sow seeds in tilled soil.";
        else if (soil->data.contains(game::CropGrowth::kKeyCrop)) refusal = "Something is already growing there.";
        else if (!gh && !game::CropGrowth::inSeason(*crop, now, clkPtr)) refusal = crop->displayName() + " cannot be planted in this season.";
        else refusal = sim.tileWorkRefusal(player.id, mapId, facing.x, facing.y);
        if (refusal.has_value() || !soil) {
            out.push_back(sim.tellPlayer(player, refusal.value_or("Sow seeds in tilled soil."), "WARNING"));
            return true;
        }
        auto rem = player.inventory.removeFromSlot(slotIndex, 1);
        if (!rem.has_value()) return true;
        auto updated = player; updated.inventory = std::move(rem->first);
        sim.players[player.id] = updated;
        out.push_back(sim::ev::CharacterUpdated{updated});
        out.push_back(sim::ev::ItemUsed{player.id, itemDef.id, slotIndex});
        (void)worldStateSetData(sim, soil->id, game::CropGrowth::plant(*crop, soil->data, now, clkPtr, gh, speedBonusOf(*f, soil->data)), out);
        out.push_back(sim::ev::FloatingTextEmitted{mapId, facing.x, facing.y, "Planted " + crop->displayName(), "RESOURCE", "#A3E635", std::nullopt});
        return true;
    }

    bool interact(
        sim::WorldSimulation& sim, const entity::CharacterState& player,
        const entity::WorldObject& obj, const game::WorldObjectKind&,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto* f = farmingDef(sim);
        if (!f || obj.kind != f->soilKind) return false;
        const int64_t now = sim.effectiveWorldTick();
        std::optional<game::WorldClock> clk;
        if (sim.game.definition().clock.has_value()) clk.emplace(*sim.game.definition().clock);
        const game::WorldClock* clkPtr = clk.has_value() ? &(*clk) : nullptr;
        auto cit = obj.data.find(game::CropGrowth::kKeyCrop);
        const auto* crop = cit != obj.data.end() ? f->crop(cit->second) : nullptr;
        const bool canWater = hasTool(player, f->waterToolItemIds);

        auto doClear = [&]() {
            if (auto ref = sim.tileWorkRefusal(player.id, obj.mapId, obj.tileX, obj.tileY)) {
                out.push_back(sim.tellPlayer(player, *ref, "WARNING"));
                return true;
            }
            (void)worldStateSetData(sim, obj.id, game::CropGrowth::cleared(obj.data), out);
            out.push_back(sim::ev::FloatingTextEmitted{obj.mapId, obj.tileX, obj.tileY, "Cleared", "RESOURCE", "#A8A29E", std::nullopt});
            return true;
        };
        auto doWater = [&](const game::CropDefinition* c) {
            if (!f->anyoneMayWater) {
                if (auto ref = sim.tileWorkRefusal(player.id, obj.mapId, obj.tileX, obj.tileY)) {
                    out.push_back(sim.tellPlayer(player, *ref, "WARNING"));
                    return true;
                }
            }
            if (f->wateringCanCapacity > 0 && !consumeCanCharge(sim, player, *f, out)) {
                out.push_back(sim.tellPlayer(player, "Your watering can is empty. Refill it at water.", "WARNING"));
                return true;
            }
            const int64_t wt = f->wateredTicks(sim.game.definition().clock ? &(*sim.game.definition().clock) : nullptr);
            (void)worldStateSetData(sim, obj.id, game::CropGrowth::water(
                c, obj.data, now, wt, clkPtr, isGreenhouse(sim, *f, obj.mapId, obj.tileX, obj.tileY), speedBonusOf(*f, obj.data)
            ), out);
            out.push_back(sim::ev::FloatingTextEmitted{obj.mapId, obj.tileX, obj.tileY, "Watered", "RESOURCE", "#60A5FA", std::nullopt});
            return true;
        };

        if (!crop) {
            if (cit != obj.data.end()) return doClear();
            int64_t wu = std::numeric_limits<int64_t>::min();
            if (auto wit = obj.data.find(game::CropGrowth::kKeyWateredUntil); wit != obj.data.end()) {
                try { wu = std::stoll(wit->second); } catch (...) {}
            }
            const bool watered = wu > now;
            if (canWater && !watered) return doWater(nullptr);
            out.push_back(sim.tellPlayer(player, watered ? "Watered soil, ready for seeds." : "Tilled soil, ready for seeds.", "INFO"));
            return true;
        }

        const auto st = game::CropGrowth::state(*crop, obj.data, now);
        if (st.withered) return doClear();
        if (st.ripe) {
            if (auto ref = sim.tileWorkRefusal(player.id, obj.mapId, obj.tileX, obj.tileY)) {
                out.push_back(sim.tellPlayer(player, *ref, "WARNING"));
                return true;
            }
            const auto* fert = obj.data.contains(game::CropGrowth::kKeyFertilizer) ? f->fertilizer(obj.data.at(game::CropGrowth::kKeyFertilizer)) : nullptr;
            const int qBonus = fert ? fert->qualityBonusPercent : 0;
            int produceId = crop->produceItemId;
            if (crop->goldProduceItemId > 0 || crop->silverProduceItemId > 0) {
                const int roll = sim.rng->nextIntInclusive(1, 100);
                const int gc = std::clamp(crop->goldChancePercent + qBonus, 0, 100);
                const int sc = std::clamp(crop->silverChancePercent + qBonus, 0, 100);
                if (crop->goldProduceItemId > 0 && roll <= gc) produceId = crop->goldProduceItemId;
                else if (crop->silverProduceItemId > 0 && roll <= gc + sc) produceId = crop->silverProduceItemId;
            }
            auto pit = sim.items.find(produceId);
            if (pit == sim.items.end()) pit = sim.items.find(crop->produceItemId);
            const int baseAmt = sim.rng->nextIntInclusive(crop->minYield, crop->maxYield) + (fert ? fert->yieldBonus : 0);
            if (pit != sim.items.end() && baseAmt > 0 && player.inventory.addItem(pit->second, baseAmt).overflowAmount > 0) {
                out.push_back(sim.tellPlayer(player, "Your bag is too full to harvest " + crop->displayName() + ".", "WARNING"));
                return true;
            }
            int lsBonus = 0;
            if (!f->lifeskillId.empty()) {
                if (const auto* lsCfg = sim::lifeskillConfig(sim)) {
                    if (const auto* ls = lsCfg->findLifeskill(f->lifeskillId)) {
                        lsBonus = sim::onLifeskillActionCompleted(sim, player.id, *ls, "", out);
                    }
                }
            }
            int bonusQty = (lsBonus > 0 && baseAmt > 0 && sim.rng->rollBasisPoints(lsBonus * 100)) ? 1 : 0;
            auto curPlayer = sim.players.contains(player.id) ? sim.players[player.id] : player;
            if (pit != sim.items.end() && baseAmt > 0) {
                int totalAmt = baseAmt + bonusQty;
                auto added = curPlayer.inventory.addItem(pit->second, totalAmt);
                if (added.overflowAmount > 0 && bonusQty > 0) { bonusQty = 0; totalAmt = baseAmt; added = curPlayer.inventory.addItem(pit->second, totalAmt); }
                curPlayer.inventory = added.updatedInventory;
                sim.players[player.id] = curPlayer;
                out.push_back(sim::ev::CharacterUpdated{curPlayer});
                out.push_back(sim::ev::FloatingTextEmitted{
                    obj.mapId, obj.tileX, obj.tileY,
                    bonusQty > 0 ? ("+" + std::to_string(totalAmt) + " " + pit->second.name + " (Bonus!)") : ("+" + std::to_string(totalAmt) + " " + pit->second.name),
                    "RESOURCE", bonusQty > 0 ? "#FACC15" : "#A3E635", std::nullopt
                });
                sim::advanceQuestProgress(sim, player.id, event::QuestObjectiveType::COLLECT_ITEM, pit->second.id, totalAmt, out);
            }
            (void)worldStateSetData(sim, obj.id, game::CropGrowth::harvested(
                *crop, obj.data, now, clkPtr, isGreenhouse(sim, *f, obj.mapId, obj.tileX, obj.tileY), speedBonusOf(*f, obj.data)
            ), out);
            if (crop->xpReward > 0 && sim.delegates.advanceQuestProgress) {
                auto p = sim.players[player.id];
                auto [gained, lvls] = p.gainExperience(sim.game.toCore(), crop->xpReward, 3, sim.items, {}, sim.game.definition().gearRules());
                (void)lvls;
                sim.players[player.id] = gained;
                out.push_back(sim::ev::CharacterUpdated{gained});
            }
            return true;
        }
        if (canWater && !st.wateredNow) return doWater(crop);
        out.push_back(sim.tellPlayer(player, crop->displayName() + (st.wateredNow ? ": watered" : ": dry"), "INFO"));
        return true;
    }
};

} // namespace

bool farmingWaterTile(sim::WorldSimulation& sim, int mapId, int tileX, int tileY, int64_t ticksOverride, std::vector<sim::WorldSimulationEvent>& out) {
    const auto* f = farmingDef(sim);
    if (!f) return false;
    const auto* obj = sim.worldObjectAt(mapId, tileX, tileY);
    if (!obj || obj->kind != f->soilKind) return false;
    auto cit = obj->data.find(game::CropGrowth::kKeyCrop);
    const auto* crop = cit != obj->data.end() ? f->crop(cit->second) : nullptr;
    const int64_t ticks = ticksOverride > 0 ? ticksOverride : f->wateredTicks(sim.game.definition().clock ? &(*sim.game.definition().clock) : nullptr);
    std::optional<game::WorldClock> clk;
    if (sim.game.definition().clock.has_value()) clk.emplace(*sim.game.definition().clock);
    const game::WorldClock* clkPtr = clk.has_value() ? &(*clk) : nullptr;
    (void)worldStateSetData(sim, obj->id, game::CropGrowth::water(
        crop, obj->data, sim.effectiveWorldTick(), ticks, clkPtr, isGreenhouse(sim, *f, mapId, tileX, tileY), speedBonusOf(*f, obj->data)
    ), out);
    return true;
}

std::shared_ptr<sim::SystemObject> makeFarmingSystem() {
    static auto inst = std::make_shared<FarmingSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
