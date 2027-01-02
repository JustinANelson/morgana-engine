#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

constexpr const char* kKeyLevel = "level";
constexpr const char* kKeyAllow = "allow";
constexpr const char* kKeyWindow = "window";
constexpr const char* kOpen = "open";
constexpr std::string_view kOpenPrefix = "territory-open-";
constexpr std::string_view kClosePrefix = "territory-close-";

std::string lowerCopy(std::string_view s) {
    std::string out(s);
    for (auto& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    }
    return true;
}

int levelOf(const entity::WorldObject& claim) {
    auto it = claim.data.find(kKeyLevel);
    if (it == claim.data.end()) return 1;
    try { return std::max(1, std::stoi(it->second)); } catch (...) { return 1; }
}

const game::ClaimKindDefinition* kindOf(const sim::WorldSimulation& sim, const entity::WorldObject& claim) {
    const auto& t = sim.game.definition().territory;
    return t.has_value() ? t->claimKind(claim.kind) : nullptr;
}

int radiusOf(const sim::WorldSimulation& sim, const entity::WorldObject& claim) {
    const auto* k = kindOf(sim, claim);
    return k ? k->level(levelOf(claim)).radiusTiles : 0;
}

bool covers(const sim::WorldSimulation& sim, const entity::WorldObject& claim, int x, int y) {
    return std::max(std::abs(claim.tileX - x), std::abs(claim.tileY - y)) <= radiusOf(sim, claim);
}

std::vector<entity::WorldObject> claimsOn(const sim::WorldSimulation& sim, int mapId) {
    const auto& t = sim.game.definition().territory;
    if (!t.has_value()) return {};
    std::vector<entity::WorldObject> out;
    for (const auto& ck : t->claimKinds) {
        auto list = sim.worldObjectsOfKind(mapId, ck.kind);
        out.insert(out.end(), list.begin(), list.end());
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
        return a.createdAtTick != b.createdAtTick ? a.createdAtTick < b.createdAtTick : a.id < b.id;
    });
    return out;
}

std::optional<entity::WorldObject> claimAt(const sim::WorldSimulation& sim, int mapId, int x, int y) {
    const auto list = claimsOn(sim, mapId);
    const entity::WorldObject* best = nullptr;
    int bestDist = 999999;
    for (const auto& c : list) {
        if (!covers(sim, c, x, y)) continue;
        const int d = std::max(std::abs(c.tileX - x), std::abs(c.tileY - y));
        if (!best || d < bestDist || (d == bestDist && c.id < best->id)) {
            best = &c;
            bestDist = d;
        }
    }
    return best ? std::optional<entity::WorldObject>(*best) : std::nullopt;
}

std::set<std::string> allowedSet(const entity::WorldObject& claim) {
    std::set<std::string> out;
    auto it = claim.data.find(kKeyAllow);
    if (it == claim.data.end() || it->second.empty()) return out;
    std::stringstream ss(it->second);
    std::string tok;
    while (std::getline(ss, tok, ',')) {
        if (!tok.empty()) out.insert(tok);
    }
    return out;
}

std::string joinSet(const std::set<std::string>& s) {
    std::string out;
    bool first = true;
    for (const auto& item : s) {
        if (!first) out.push_back(',');
        out += item;
        first = false;
    }
    return out;
}

bool mayBuildIn(const sim::WorldSimulation& sim, const entity::WorldObject& claim, std::string_view characterId) {
    if (claim.ownerCharacterId.has_value() && *claim.ownerCharacterId == characterId) return true;
    const auto* kind = kindOf(sim, claim);
    if (kind && kind->guild && claim.ownerGuildId.has_value()) {
        auto pit = sim.players.find(std::string(characterId));
        if (pit != sim.players.end() && pit->second.guildId == claim.ownerGuildId) return true;
    }
    return allowedSet(claim).contains(std::string(characterId));
}

bool isWindowOpen(const entity::WorldObject& claim) {
    auto it = claim.data.find(kKeyWindow);
    return it != claim.data.end() && it->second == kOpen;
}

int piecesIn(const sim::WorldSimulation& sim, const entity::WorldObject& claim) {
    std::set<std::string> claimIds;
    for (const auto& c : claimsOn(sim, claim.mapId)) claimIds.insert(c.id);
    int count = 0;
    for (const auto& obj : sim.worldObjectsOn(claim.mapId)) {
        if (!claimIds.contains(obj.id) && covers(sim, claim, obj.tileX, obj.tileY)) ++count;
    }
    return count;
}

bool nearResourceOrSpawn(const sim::WorldSimulation& sim, int mapId, int x, int y, int radius) {
    auto mit = sim.maps.find(mapId);
    if (mit == sim.maps.end()) return false;
    const auto& map = mit->second;
    for (const auto& s : map.npcSpawns) {
        if (std::max(std::abs(s.spawnX - x), std::abs(s.spawnY - y)) <= radius) return true;
    }
    for (int dy = -radius; dy <= radius; ++dy) {
        for (int dx = -radius; dx <= radius; ++dx) {
            const auto* cell = map.getCell(x + dx, y + dy);
            if (!cell) continue;
            if (cell->attribute.is<map::tile_attr::ResourceNode>()) return true;
            for (const auto& ex : cell->extraAttributes) {
                if (ex.is<map::tile_attr::ResourceNode>()) return true;
            }
        }
    }
    return false;
}

class TerritorySystemImpl final
    : public sim::WorldObjectGate, public sim::TileWorkGate, public sim::StanceForcer,
      public sim::WorldObjectDamageGate, public sim::CombatArbiter, public sim::ScheduleHandler,
      public sim::ChatCommandHandler, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::TERRITORY); }

    std::optional<std::string> refusal(
        sim::WorldSimulation& sim, const game::WorldObjectKind& kind, int mapId, int tileX, int tileY,
        const std::optional<std::string>& ownerCharacterId
    ) override {
        const auto& territory = sim.game.definition().territory;
        if (!territory.has_value() || !sim.maps.contains(mapId)) return std::nullopt;
        const auto* claimKind = territory->claimKind(kind.id);
        if (ownerCharacterId.has_value() && territory->noBuildRadiusTiles > 0 &&
            nearResourceOrSpawn(sim, mapId, tileX, tileY, territory->noBuildRadiusTiles)) {
            return "You cannot build this close to a resource or a monster's lair.";
        }
        if (claimKind) {
            if (!ownerCharacterId.has_value()) return std::nullopt;
            const auto lv = claimKind->level(1);
            auto pit = sim.players.find(*ownerCharacterId);
            const auto guildId = pit != sim.players.end() ? pit->second.guildId : std::nullopt;
            if (claimKind->guild && !guildId.has_value()) return "You must belong to a guild to claim land for it.";
            const auto existing = claimsOn(sim, mapId);
            int held = 0;
            for (const auto& c : existing) {
                if (c.kind != kind.id) continue;
                if (claimKind->guild ? (c.ownerGuildId == guildId) : (c.ownerCharacterId == ownerCharacterId)) ++held;
            }
            if (held >= claimKind->maxPerOwner) return "You already hold as many claims as you may here.";
            for (const auto& other : existing) {
                const int needed = lv.radiusTiles + radiusOf(sim, other) + territory->minClaimSpacingTiles;
                if (std::max(std::abs(other.tileX - tileX), std::abs(other.tileY - tileY)) <= needed) {
                    return "That is too close to another claim.";
                }
            }
            for (const auto& obj : sim.worldObjectsOn(mapId)) {
                if (obj.ownerCharacterId != ownerCharacterId &&
                    std::max(std::abs(obj.tileX - tileX), std::abs(obj.tileY - tileY)) <= lv.radiusTiles) {
                    return "Someone else has built too close to claim here.";
                }
            }
            return std::nullopt;
        }
        if (!ownerCharacterId.has_value()) return std::nullopt;
        const auto claim = claimAt(sim, mapId, tileX, tileY);
        if (!claim.has_value()) return std::nullopt;
        if (!mayBuildIn(sim, *claim, *ownerCharacterId)) {
            if (claim->ownerCharacterId.has_value()) {
                auto oit = sim.players.find(*claim->ownerCharacterId);
                if (oit != sim.players.end()) return "That land belongs to " + oit->second.name + ".";
            }
            return "That land is claimed.";
        }
        const auto* ck = kindOf(sim, *claim);
        if (ck && piecesIn(sim, *claim) >= ck->level(levelOf(*claim)).maxPieces) {
            return "This claim cannot hold anything more.";
        }
        return std::nullopt;
    }

    std::optional<std::string> workRefusal(
        sim::WorldSimulation& sim, std::string_view characterId, int mapId, int tileX, int tileY
    ) override {
        const auto claim = claimAt(sim, mapId, tileX, tileY);
        if (!claim.has_value() || mayBuildIn(sim, *claim, characterId)) return std::nullopt;
        if (claim->ownerCharacterId.has_value()) {
            auto oit = sim.players.find(*claim->ownerCharacterId);
            if (oit != sim.players.end()) return "That land belongs to " + oit->second.name + ".";
        }
        return "That land is claimed.";
    }

    bool protectedAt(const sim::WorldSimulation& sim, const entity::CharacterState& c) const {
        const auto claim = claimAt(sim, c.position.mapId, c.position.tileX, c.position.tileY);
        if (!claim.has_value()) return false;
        const auto* ck = kindOf(sim, *claim);
        return ck && ck->safeZone && !isWindowOpen(*claim);
    }

    std::optional<bool> mayFight(
        sim::WorldSimulation& sim, const entity::CharacterState& attacker, const entity::CharacterState& defender
    ) override {
        if (!sim.game.definition().territory.has_value()) return std::nullopt;
        return (protectedAt(sim, attacker) || protectedAt(sim, defender)) ? std::optional<bool>(false) : std::nullopt;
    }

    std::optional<std::string> damageRefusal(
        sim::WorldSimulation& sim, const entity::CharacterState& attacker,
        const entity::WorldObject& obj, const game::WorldObjectKind&
    ) override {
        if (!sim.game.definition().territory.has_value()) return std::nullopt;
        const auto claim = claimAt(sim, obj.mapId, obj.tileX, obj.tileY);
        if (!claim.has_value()) return std::nullopt;
        const auto* ck = kindOf(sim, *claim);
        if (!ck || !ck->safeZone || isWindowOpen(*claim) || mayBuildIn(sim, *claim, attacker.id)) return std::nullopt;
        return "This land is protected right now.";
    }

    bool forcesPvp(sim::WorldSimulation& sim, const entity::CharacterState& player) override {
        if (!sim.game.definition().territory.has_value()) return false;
        const auto claim = claimAt(sim, player.position.mapId, player.position.tileX, player.position.tileY);
        return claim.has_value() && isWindowOpen(*claim);
    }

    void onSchedule(sim::WorldSimulation& sim, const sim::ScheduleTrigger& trigger, std::vector<sim::WorldSimulationEvent>& out) override {
        if (trigger.phase != sim::SchedulePhase::FIRE) return;
        const bool opening = trigger.scheduleId.starts_with(kOpenPrefix);
        if (!opening && !trigger.scheduleId.starts_with(kClosePrefix)) return;
        auto cit = trigger.data.find("claim");
        if (cit == trigger.data.end()) return;
        const auto* claim = sim.worldObject(cit->second);
        if (!claim) return;
        auto data = claim->data;
        if (opening) data[kKeyWindow] = kOpen;
        else data.erase(kKeyWindow);
        (void)worldStateSetData(sim, claim->id, data, out);
    }

    bool handle(
        sim::WorldSimulation& sim, const entity::CharacterState& player,
        const std::vector<std::string>& parts, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (parts.empty() || lowerCopy(parts[0]) != "claim") return false;
        const auto claim = claimAt(sim, player.position.mapId, player.position.tileX, player.position.tileY);
        auto say = [&](std::string text, std::string kind = "INFO") { out.push_back(sim.tellPlayer(player, std::move(text), std::move(kind))); };
        const std::string sub = parts.size() >= 2 ? lowerCopy(parts[1]) : "";
        if (sub.empty() || sub == "info") {
            if (!claim.has_value()) { say("You are not standing on claimed land."); return true; }
            const auto* woDef = sim.game.definition().worldObjects ? sim.game.definition().worldObjects->kind(claim->kind) : nullptr;
            const std::string kindName = woDef ? woDef->displayName() : claim->kind;
            const auto* ck = kindOf(sim, *claim);
            const int lv = levelOf(*claim);
            const int maxP = ck ? ck->level(lv).maxPieces : 0;
            std::string owner = "no one";
            if (claim->ownerCharacterId.has_value()) {
                auto oit = sim.players.find(*claim->ownerCharacterId);
                owner = oit != sim.players.end() ? oit->second.name : "someone offline";
            }
            const std::string window = isWindowOpen(*claim) ? ", OPEN to attack" : "";
            say(kindName + " (level " + std::to_string(lv) + ") of " + owner + ": " +
                std::to_string(piecesIn(sim, *claim)) + "/" + std::to_string(maxP) +
                " pieces, reach " + std::to_string(radiusOf(sim, *claim)) + " tiles" + window);
        } else if (sub == "allow" || sub == "deny") {
            if (!claim.has_value() || claim->ownerCharacterId != player.id) { say("Stand on your own claim to do that.", "WARNING"); return true; }
            const std::string targetName = parts.size() >= 3 ? parts[2] : "";
            const entity::CharacterState* target = nullptr;
            for (const auto& [_, p] : sim.players) { if (equalsIgnoreCase(p.name, targetName)) { target = &p; break; } }
            if (!target) { say("Name a player who is online: /claim " + sub + " <name>", "WARNING"); return true; }
            auto set = allowedSet(*claim);
            if (sub == "allow") set.insert(target->id);
            else set.erase(target->id);
            auto data = claim->data;
            data[kKeyAllow] = joinSet(set);
            (void)worldStateSetData(sim, claim->id, data, out);
            say(sub == "allow" ? (target->name + " may build on your claim.") : (target->name + " may no longer build on your claim."));
        } else if (sub == "abandon") {
            const bool mayAbandon = claim.has_value() && (claim->ownerCharacterId == player.id || access::hasPermission(player.accessLevel, access::PermissionFlag::SERVER_MAINTENANCE));
            if (!mayAbandon) { say("Stand on your own claim to do that.", "WARNING"); return true; }
            (void)worldStateRemove(sim, claim->id, "abandoned", out);
            say("You give up the claim. What you built stays where it is.");
        } else {
            say("Usage: /claim [info] | allow <name> | deny <name> | abandon", "WARNING");
        }
        return true;
    }
};

} // namespace

bool territoryIsAllowedByOwner(const sim::WorldSimulation& sim, std::string_view ownerId, std::string_view characterId) {
    const auto& t = sim.game.definition().territory;
    if (!t.has_value()) return false;
    for (const auto& [mapId, _] : sim.worldObjects) {
        for (const auto& ck : t->claimKinds) {
            for (const auto& claim : sim.worldObjectsOfKind(mapId, ck.kind)) {
                if (claim.ownerCharacterId.has_value() && *claim.ownerCharacterId == ownerId &&
                    allowedSet(claim).contains(std::string(characterId))) {
                    return true;
                }
            }
        }
    }
    return false;
}

std::shared_ptr<sim::SystemObject> makeTerritorySystem() {
    static auto inst = std::make_shared<TerritorySystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
