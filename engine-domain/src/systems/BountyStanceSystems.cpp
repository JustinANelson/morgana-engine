#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cctype>
#include <limits>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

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

std::optional<int> parseIntStrict(std::string_view s) {
    if (s.empty()) return std::nullopt;
    size_t i = 0;
    bool neg = false;
    if (s[0] == '-') { neg = true; i = 1; }
    else if (s[0] == '+') { i = 1; }
    if (i >= s.size()) return std::nullopt;
    int64_t val = 0;
    for (; i < s.size(); ++i) {
        if (s[i] < '0' || s[i] > '9') return std::nullopt;
        val = val * 10 + (s[i] - '0');
        if (val > static_cast<int64_t>(std::numeric_limits<int>::max()) + (neg ? 1LL : 0LL)) return std::nullopt;
    }
    return static_cast<int>(neg ? -val : val);
}

int bountyCurrencyItemId(const sim::WorldSimulation& sim) {
    for (const auto& [id, def] : sim.items) {
        if (def.type == item::ItemType::CURRENCY) return id;
    }
    return 5;
}

class BountySystemImpl final : public sim::ChatCommandHandler, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::BOUNTIES); }

    bool handle(
        sim::WorldSimulation& sim, const entity::CharacterState& player,
        const std::vector<std::string>& parts, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (parts.empty() || lowerCopy(parts[0]) != "bounty") return false;
        if (!sim.isOn(this)) return false;
        const std::string sub = parts.size() >= 2 ? lowerCopy(parts[1]) : "board";
        const int curId = bountyCurrencyItemId(sim);
        auto cit = sim.items.find(curId);
        const std::string label = cit != sim.items.end() ? cit->second.name : "Gold";

        if (sub == "board" || sub == "list") {
            if (sim.bounties.empty()) {
                out.push_back(sim.tellPlayer(player, "The bounty board is currently empty.", std::nullopt));
            } else {
                std::vector<std::pair<std::string, int64_t>> rows(sim.bounties.begin(), sim.bounties.end());
                std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) {
                    return a.second != b.second ? a.second > b.second : a.first < b.first;
                });
                std::string entries;
                for (size_t i = 0; i < rows.size(); ++i) {
                    if (i > 0) entries += ", ";
                    auto pit = sim.players.find(rows[i].first);
                    entries += (pit != sim.players.end() ? pit->second.name : rows[i].first) +
                               ": " + std::to_string(rows[i].second) + " " + label;
                }
                out.push_back(sim.tellPlayer(player, "Active bounties: " + entries, std::nullopt));
            }
        } else if (sub == "check") {
            if (parts.size() < 3 || parts[2].empty()) {
                out.push_back(sim.tellPlayer(player, "Usage: /bounty check <player>", "WARNING"));
            } else {
                const entity::CharacterState* target = nullptr;
                for (const auto& [_, p] : sim.players) {
                    if (equalsIgnoreCase(p.name, parts[2])) { target = &p; break; }
                }
                const int64_t amt = (target && sim.bounties.contains(target->id)) ? sim.bounties[target->id] : 0;
                out.push_back(sim.tellPlayer(
                    player, "Bounty on " + (target ? target->name : parts[2]) + ": " + std::to_string(amt) + " " + label + ".", std::nullopt
                ));
            }
        } else if (sub == "set" || sub == "place") {
            const auto amount = parts.size() >= 4 ? parseIntStrict(parts[3]) : std::nullopt;
            if (parts.size() < 3 || parts[2].empty() || !amount.has_value()) {
                out.push_back(sim.tellPlayer(player, "Usage: /bounty set <player> <amount>", "WARNING"));
            } else if (*amount <= 0) {
                out.push_back(sim.tellPlayer(player, "Bounty amount must be greater than zero.", "WARNING"));
            } else {
                const entity::CharacterState* target = nullptr;
                for (const auto& [_, p] : sim.players) {
                    if (equalsIgnoreCase(p.name, parts[2])) { target = &p; break; }
                }
                if (!target) {
                    out.push_back(sim.tellPlayer(player, "Player '" + parts[2] + "' is not online.", "WARNING"));
                } else if (target->id == player.id) {
                    out.push_back(sim.tellPlayer(player, "You cannot place a bounty on yourself.", "WARNING"));
                } else {
                    const int available = player.inventory.totalCountOf(curId);
                    if (available < *amount) {
                        out.push_back(sim.tellPlayer(
                            player, "Need " + std::to_string(*amount) + " " + label + " (you have " + std::to_string(available) + ").", "WARNING"
                        ));
                    } else {
                        auto nextInv = player.inventory.removeByItemId(curId, *amount);
                        if (!nextInv.has_value()) {
                            out.push_back(sim.tellPlayer(player, "Could not deduct bounty currency.", "WARNING"));
                        } else {
                            auto updatedPlacer = player;
                            updatedPlacer.inventory = std::move(*nextInv);
                            sim.players[player.id] = updatedPlacer;
                            out.push_back(sim::ev::CharacterUpdated{updatedPlacer});
                            const int64_t total = sim.bounties[target->id] + *amount;
                            sim.bounties[target->id] = total;
                            out.push_back(sim::ev::ChatEmitted{
                                "SYSTEM", player.position.mapId, "", "Server", std::nullopt,
                                player.name + " placed a " + std::to_string(*amount) + " " + label +
                                " bounty on " + target->name + " (total: " + std::to_string(total) + ").",
                                false, "#E2E8F0", "WARNING"
                            });
                        }
                    }
                }
            }
        } else {
            out.push_back(sim.tellPlayer(player, "Usage: /bounty [board | check <player> | set <player> <amount>]", "WARNING"));
        }
        return true;
    }
};

class CombatStanceSystemImpl final
    : public sim::CombatArbiter, public sim::CombatObserver, public sim::TickParticipant,
      public sim::ChatCommandHandler, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::COMBAT_STANCE); }
    sim::TickStage stage() const noexcept override { return sim::TickStage::AFTER_NPCS; }

    static game::StancePermission permissionOn(const sim::WorldSimulation& sim, int mapId) {
        const auto& def = sim.game.definition().combatStance;
        return def.has_value() ? def->permissionOn(mapId) : game::StancePermission::NONE;
    }

    static bool isForced(sim::WorldSimulation& sim, const entity::CharacterState& player) {
        if (permissionOn(sim, player.position.mapId) == game::StancePermission::FORCED) return true;
        for (auto* f : sim.stanceForcers) {
            if (sim.isOn(f) && f->forcesPvp(sim, player)) return true;
        }
        return false;
    }

    static entity::Stance effectiveStance(sim::WorldSimulation& sim, const entity::CharacterState& player) {
        if (!sim.game.definition().combatStance.has_value()) return entity::Stance::PVP;
        if (isForced(sim, player)) return entity::Stance::PVP;
        if (player.stance == entity::Stance::PVP && permissionOn(sim, player.position.mapId) == game::StancePermission::NONE) {
            return entity::Stance::PVE;
        }
        return player.stance;
    }

    static std::optional<int64_t> ticksSinceCombat(const sim::WorldSimulation& sim, std::string_view cid) {
        auto it = sim.players.find(std::string(cid));
        if (it == sim.players.end() || it->second.lastCombatTick < 0) return std::nullopt;
        return sim.effectiveWorldTick() - it->second.lastCombatTick;
    }

    static const char* stanceLabel(entity::Stance s) noexcept {
        switch (s) {
            case entity::Stance::SAFE: return "Safe";
            case entity::Stance::PVE: return "PvE";
            case entity::Stance::PVP: return "PvP";
        }
        return "PvE";
    }

    std::optional<bool> mayFight(
        sim::WorldSimulation& sim, const entity::CharacterState& attacker, const entity::CharacterState& defender
    ) override {
        if (!sim.game.definition().combatStance.has_value()) return std::nullopt;
        if (effectiveStance(sim, attacker) == entity::Stance::PVP && effectiveStance(sim, defender) == entity::Stance::PVP) {
            return std::nullopt;
        }
        return false;
    }

    void afterAttack(sim::WorldSimulation& sim, std::string_view attackerId, std::vector<sim::WorldSimulationEvent>& out) override {
        if (!sim.game.definition().combatStance.has_value()) return;
        const std::string cid(attackerId);
        auto it = sim.players.find(cid);
        if (it == sim.players.end()) return;
        it->second.lastCombatTick = sim.effectiveWorldTick();
        if (it->second.stance == entity::Stance::SAFE) {
            it->second.stance = entity::Stance::PVE;
            out.push_back(sim.tellPlayer(it->second, "You are no longer in the Safe stance.", "INFO"));
        }
    }

    entity::CharacterState afterStruck(
        sim::WorldSimulation& sim, const entity::CharacterState& victim, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (!sim.game.definition().combatStance.has_value()) return victim;
        auto updated = victim;
        updated.lastCombatTick = sim.effectiveWorldTick();
        if (updated.stanceArmsAtTick >= 0) {
            updated.stanceArmsAtTick = -1;
            out.push_back(sim.tellPlayer(updated, "Taking a hit stopped the PvP stance arming.", "WARNING"));
        }
        return updated;
    }

    void onTick(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override {
        if (!sim.game.definition().combatStance.has_value()) return;
        const int64_t now = sim.effectiveWorldTick();
        for (auto& [_, p] : sim.players) {
            if (p.stanceArmsAtTick < 0 || now < p.stanceArmsAtTick) continue;
            p.stance = entity::Stance::PVP;
            p.stanceArmsAtTick = -1;
            out.push_back(sim::ev::CharacterUpdated{p});
            out.push_back(sim.tellPlayer(p, "You are now in the PvP stance.", "WARNING"));
        }
    }

    bool handle(
        sim::WorldSimulation& sim, const entity::CharacterState& player,
        const std::vector<std::string>& parts, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (parts.empty() || lowerCopy(parts[0]) != "stance") return false;
        auto say = [&](std::string text, std::string kind = "INFO") {
            out.push_back(sim.tellPlayer(player, std::move(text), std::move(kind)));
        };
        const auto& rulesOpt = sim.game.definition().combatStance;
        if (!rulesOpt.has_value()) {
            say("There are no stances in this game.", "WARNING");
            return true;
        }
        const auto& rules = *rulesOpt;
        std::optional<entity::Stance> wanted;
        if (parts.size() >= 2 && !parts[1].empty()) {
            const std::string arg = lowerCopy(parts[1]);
            if (arg == "safe") wanted = entity::Stance::SAFE;
            else if (arg == "pve") wanted = entity::Stance::PVE;
            else if (arg == "pvp") wanted = entity::Stance::PVP;
            else { say("Usage: /stance [safe|pve|pvp]", "WARNING"); return true; }
        }
        const auto effective = effectiveStance(sim, player);
        if (!wanted.has_value()) {
            const std::string arming = player.stanceArmsAtTick >= 0 ? " (PvP arming)" : "";
            const std::string forced = isForced(sim, player) ? " (forced here)" : "";
            const auto perm = permissionOn(sim, player.position.mapId);
            const char* permStr = perm == game::StancePermission::FORCED ? "forced" : (perm == game::StancePermission::OPTIONAL ? "optional" : "none");
            say(std::string("Stance: ") + stanceLabel(effective) + forced + arming + ". Here PvP is " + permStr + ".");
            return true;
        }
        const int64_t now = sim.effectiveWorldTick();
        if (isForced(sim, player)) { say("You cannot change your stance here.", "WARNING"); return true; }
        if (*wanted == entity::Stance::PVP) {
            if (permissionOn(sim, player.position.mapId) == game::StancePermission::NONE) { say("PvP is not allowed here.", "WARNING"); return true; }
            if (player.stance == entity::Stance::PVP) { say("You are already in the PvP stance."); return true; }
            auto next = player;
            if (rules.armTicks <= 0) {
                next.stance = entity::Stance::PVP;
                next.stanceArmsAtTick = -1;
                sim.players[player.id] = next;
                out.push_back(sim::ev::CharacterUpdated{next});
                say("You are now in the PvP stance.", "WARNING");
            } else {
                next.stanceArmsAtTick = now + rules.armTicks;
                sim.players[player.id] = next;
                out.push_back(sim::ev::CharacterUpdated{next});
                say("The PvP stance arms in " + std::to_string(rules.armTicks / std::max(1, sim.game.definition().tickRateHz())) +
                    " seconds. Taking a hit cancels it.", "WARNING");
            }
            return true;
        }
        const int64_t wait = player.stance == entity::Stance::PVP ? rules.disarmTicks : rules.switchTicks;
        const auto since = ticksSinceCombat(sim, player.id);
        if (since.has_value() && *since < wait) {
            say("You are still in combat. Try again in " + std::to_string((wait - *since + 19) / 20) + " seconds.", "WARNING");
            return true;
        }
        auto next = player;
        next.stance = *wanted;
        next.stanceArmsAtTick = -1;
        sim.players[player.id] = next;
        out.push_back(sim::ev::CharacterUpdated{next});
        say(std::string("Stance: ") + stanceLabel(*wanted) + ".");
        return true;
    }
};

} // namespace

void bountyOnPlayerKilled(
    sim::WorldSimulation& sim, std::string_view killerId, const entity::CharacterState& victim,
    std::vector<sim::WorldSimulationEvent>& out
) {
    if (!sim.systemOn(sim::optionalModuleKey(sim::OptionalModule::BOUNTIES)) || killerId == victim.id) return;
    auto bit = sim.bounties.find(victim.id);
    if (bit == sim.bounties.end()) return;
    const int64_t reward = bit->second;
    sim.bounties.erase(bit);
    if (reward <= 0) return;
    const std::string kid(killerId);
    auto kit = sim.players.find(kid);
    if (kit == sim.players.end()) return;
    const int curId = bountyCurrencyItemId(sim);
    auto cit = sim.items.find(curId);
    if (cit != sim.items.end()) {
        const int clamped = static_cast<int>(std::min<int64_t>(reward, std::numeric_limits<int>::max()));
        kit->second.inventory = kit->second.inventory.addItem(cit->second, clamped).updatedInventory;
        out.push_back(sim::ev::CharacterUpdated{kit->second});
    }
    const std::string label = cit != sim.items.end() ? cit->second.name : "Gold";
    out.push_back(sim::ev::ChatEmitted{
        "SYSTEM", victim.position.mapId, "", "Server", std::nullopt,
        kit->second.name + " claimed the " + std::to_string(reward) + " " + label + " bounty on " + victim.name + "!",
        false, "#E2E8F0", "GOOD"
    });
}

std::shared_ptr<sim::SystemObject> makeBountySystem() {
    static auto inst = std::make_shared<BountySystemImpl>();
    return inst;
}

std::shared_ptr<sim::SystemObject> makeCombatStanceSystem() {
    static auto inst = std::make_shared<CombatStanceSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
