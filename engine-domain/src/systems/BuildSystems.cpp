#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/game/GameProgressionRules.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cctype>
#include <limits>
#include <set>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

std::string lowerCopy(std::string_view s) {
    std::string out(s);
    for (auto& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

std::optional<int> parseIntStrict(std::string_view s) {
    if (s.empty()) return std::nullopt;
    size_t i = 0;
    if (s[0] == '-' || s[0] == '+') { if (s.size() == 1) return std::nullopt; i = 1; }
    int64_t val = 0;
    for (; i < s.size(); ++i) {
        if (s[i] < '0' || s[i] > '9') return std::nullopt;
        val = val * 10 + (s[i] - '0');
        if (val > static_cast<int64_t>(std::numeric_limits<int>::max()) + 1) return std::nullopt;
    }
    if (s[0] == '-') val = -val;
    return static_cast<int>(val);
}

class BoonSystemImpl final : public sim::GameSystem, public sim::ChatCommandHandler {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::BOONS); }

    bool handle(
        sim::WorldSimulation& sim, const entity::CharacterState& player,
        const std::vector<std::string>& parts, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (parts.empty() || lowerCopy(parts[0]) != "boon") return false;
        const auto& boons = sim.game.definition().boons;
        if (boons.empty()) {
            out.push_back(sim.tellPlayer(player, "This realm has no boons defined.", "INFO"));
            return true;
        }
        const std::string sub = parts.size() >= 2 ? lowerCopy(parts[1]) : "";
        if (sub.empty() || sub == "list") {
            std::string active;
            for (const auto& b : boons) {
                const int s = game::BuildBonuses::boonStacks(player, b.id);
                if (s > 0) {
                    if (!active.empty()) active += ", ";
                    active += b.name + " (" + std::to_string(s) + "/" + std::to_string(b.maxStacks) + ")";
                }
            }
            const std::string msg = active.empty()
                ? "No active boons. Use /boon offer to roll upgrades."
                : ("Active boons: " + active);
            out.push_back(sim.tellPlayer(player, msg, "INFO"));
        } else if (sub == "offer") {
            std::vector<const game::BoonDefinition*> pool;
            for (const auto& b : boons) {
                if (game::BuildBonuses::boonStacks(player, b.id) < b.maxStacks && b.weight > 0) {
                    pool.push_back(&b);
                }
            }
            if (pool.empty()) {
                out.push_back(sim.tellPlayer(player, "No more boons available to offer.", "INFO"));
                return true;
            }
            std::vector<const game::BoonDefinition*> offered;
            const size_t take = std::min<size_t>(3, pool.size());
            for (size_t k = 0; k < take; ++k) {
                int total = 0;
                for (const auto* b : pool) total += b->weight;
                int roll = sim.rng->nextInt(total);
                size_t pickedIdx = pool.size() - 1;
                for (size_t i = 0; i < pool.size(); ++i) {
                    roll -= pool[i]->weight;
                    if (roll < 0) { pickedIdx = i; break; }
                }
                offered.push_back(pool[pickedIdx]);
                pool.erase(pool.begin() + static_cast<ptrdiff_t>(pickedIdx));
            }
            std::vector<std::string> ids;
            std::string lines;
            for (size_t i = 0; i < offered.size(); ++i) {
                ids.push_back(offered[i]->id);
                if (i > 0) lines += " | ";
                lines += std::to_string(i + 1) + ") " + offered[i]->name;
                if (!offered[i]->description.empty()) lines += " — " + offered[i]->description;
            }
            sim.pendingBoonOffers[player.id] = std::move(ids);
            out.push_back(sim.tellPlayer(player, "Choose a boon with /boon pick <1-" + std::to_string(offered.size()) + ">: " + lines, "INFO"));
        } else if (sub == "pick") {
            auto oit = sim.pendingBoonOffers.find(player.id);
            if (oit == sim.pendingBoonOffers.end() || oit->second.empty()) {
                out.push_back(sim::warningNotice(player, "No active boon offer. Use /boon offer first."));
                return true;
            }
            const auto& offer = oit->second;
            const int idx = (parts.size() >= 3 ? parseIntStrict(parts[2]).value_or(0) : 0) - 1;
            if (idx < 0 || static_cast<size_t>(idx) >= offer.size()) {
                out.push_back(sim::warningNotice(player, "Pick a number from 1 to " + std::to_string(offer.size()) + "."));
                return true;
            }
            const std::string boonId = offer[static_cast<size_t>(idx)];
            const game::BoonDefinition* boon = nullptr;
            for (const auto& b : boons) {
                if (b.id == boonId) { boon = &b; break; }
            }
            if (!boon) return true;
            const int cur = game::BuildBonuses::boonStacks(player, boon->id);
            if (cur >= boon->maxStacks) {
                out.push_back(sim::warningNotice(player, boon->name + " is already at max stacks."));
                return true;
            }
            sim.pendingBoonOffers.erase(oit);
            auto next = player;
            next.variables[std::string(game::BuildBonuses::kBoonVarPrefix) + boon->id] = cur + 1;
            next = sim.withBuildVitals(player, next);
            sim.players[player.id] = next;
            out.push_back(sim::ev::CharacterUpdated{next});
            out.push_back(sim.tellPlayer(
                next, "Acquired boon: " + boon->name + " (" + std::to_string(cur + 1) + "/" + std::to_string(boon->maxStacks) + ").", "INFO"
            ));
        } else {
            out.push_back(sim.tellPlayer(player, "Usage: /boon [list | offer | pick <1-3>]", "INFO"));
        }
        return true;
    }
};

class SkillTreeSystemImpl final : public sim::GameSystem, public sim::ChatCommandHandler {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::SKILL_TREES); }

    bool handle(
        sim::WorldSimulation& sim, const entity::CharacterState& player,
        const std::vector<std::string>& parts, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (parts.empty() || lowerCopy(parts[0]) != "skills") return false;
        const auto& treeOpt = sim.game.definition().skillTree;
        if (!treeOpt.has_value() || !treeOpt->enabled || treeOpt->nodes.empty()) {
            out.push_back(sim.tellPlayer(player, "This realm has no skill tree enabled.", "INFO"));
            return true;
        }
        const auto& tree = *treeOpt;
        const std::string sub = parts.size() >= 2 ? lowerCopy(parts[1]) : "";
        if (sub.empty() || sub == "list") {
            const int points = game::BuildBonuses::availableSkillPoints(player, tree);
            std::string summary;
            for (const auto& n : tree.nodes) {
                if (!n.classIds.empty() && !n.classIds.contains(player.classId)) continue;
                if (!summary.empty()) summary += ", ";
                summary += n.id + " (" + std::to_string(game::BuildBonuses::skillRank(player, n.id)) + "/" + std::to_string(n.maxRank) + ")";
            }
            out.push_back(sim.tellPlayer(player, "Skill points: " + std::to_string(points) + " | Nodes: " + summary + " | Use /skills learn <id>", "INFO"));
        } else if (sub == "learn") {
            const std::string nodeId = parts.size() >= 3 ? parts[2] : "";
            const game::SkillNodeDefinition* node = nullptr;
            for (const auto& n : tree.nodes) {
                if (n.id == nodeId) { node = &n; break; }
            }
            if (!node) {
                out.push_back(sim::warningNotice(player, "Unknown skill node '" + nodeId + "'."));
                return true;
            }
            if (!node->classIds.empty() && !node->classIds.contains(player.classId)) {
                out.push_back(sim::warningNotice(player, node->name + " is not available for your class."));
                return true;
            }
            if (player.level < node->minLevel) {
                out.push_back(sim::warningNotice(player, node->name + " requires level " + std::to_string(node->minLevel) + "."));
                return true;
            }
            const int curRank = game::BuildBonuses::skillRank(player, node->id);
            if (curRank >= node->maxRank) {
                out.push_back(sim::warningNotice(player, node->name + " is already at max rank (" + std::to_string(node->maxRank) + ")."));
                return true;
            }
            std::string missing;
            for (const auto& req : node->requiresNodes) {
                if (game::BuildBonuses::skillRank(player, req) < 1) {
                    if (!missing.empty()) missing += ", ";
                    missing += req;
                }
            }
            if (!missing.empty()) {
                out.push_back(sim::warningNotice(player, node->name + " requires: " + missing + "."));
                return true;
            }
            if (game::BuildBonuses::availableSkillPoints(player, tree) < 1) {
                out.push_back(sim::warningNotice(player, "You have no unspent skill points."));
                return true;
            }
            const int newRank = curRank + 1;
            auto next = player;
            next.variables[std::string(game::BuildBonuses::kSkillVarPrefix) + node->id] = newRank;
            if (node->grantsSpellId > 0 && sim.spells.contains(node->grantsSpellId) &&
                std::find(next.knownSpellIds.begin(), next.knownSpellIds.end(), node->grantsSpellId) == next.knownSpellIds.end()) {
                next.knownSpellIds.push_back(node->grantsSpellId);
            }
            next = sim.withBuildVitals(player, next);
            sim.players[player.id] = next;
            out.push_back(sim::ev::CharacterUpdated{next});
            out.push_back(sim.tellPlayer(
                next, "Learned " + node->name + " (rank " + std::to_string(newRank) + "/" + std::to_string(node->maxRank) + ").", "INFO"
            ));
        } else {
            out.push_back(sim.tellPlayer(player, "Usage: /skills [list | learn <nodeId>]", "INFO"));
        }
        return true;
    }
};

} // namespace

void clearRunOnlyBoons(sim::WorldSimulation& sim, std::string_view characterId, std::vector<sim::WorldSimulationEvent>& out) {
    const std::string cid(characterId);
    sim.pendingBoonOffers.erase(cid);
    std::set<std::string> runOnlyKeys;
    for (const auto& b : sim.game.definition().boons) {
        if (b.runOnly) runOnlyKeys.insert(std::string(game::BuildBonuses::kBoonVarPrefix) + b.id);
    }
    if (runOnlyKeys.empty()) return;
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return;
    bool hasAny = false;
    for (const auto& k : runOnlyKeys) {
        if (pit->second.variables.contains(k)) { hasAny = true; break; }
    }
    if (!hasAny) return;
    auto cleaned = pit->second;
    for (const auto& k : runOnlyKeys) cleaned.variables.erase(k);
    cleaned = sim.withBuildVitals(pit->second, cleaned);
    sim.players[cid] = cleaned;
    out.push_back(sim::ev::CharacterUpdated{cleaned});
}

std::shared_ptr<sim::SystemObject> makeBoonSystem() {
    static auto inst = std::make_shared<BoonSystemImpl>();
    return inst;
}

std::shared_ptr<sim::SystemObject> makeSkillTreeSystem() {
    static auto inst = std::make_shared<SkillTreeSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
