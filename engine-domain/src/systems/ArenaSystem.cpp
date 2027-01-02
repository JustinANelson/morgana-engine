#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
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

const char* arenaActionCommand(event::ArenaQueueAction a) noexcept {
    switch (a) {
        case event::ArenaQueueAction::JOIN: return "join";
        case event::ArenaQueueAction::LEAVE: return "leave";
        case event::ArenaQueueAction::RATING: return "rating";
        case event::ArenaQueueAction::STANDINGS: return "standings";
    }
    return "join";
}

const game::ArenaDefinition* arenaDef(const sim::WorldSimulation& sim) {
    const auto& a = sim.game.definition().arena;
    return (a.has_value() && a->enabled) ? &(*a) : nullptr;
}

int ratingOf(const entity::CharacterState& p, const game::ArenaDefinition& def) noexcept {
    return p.arenaRating > 0 ? p.arenaRating : def.startRating;
}

sim::ArenaMatch* arenaMatchOf(sim::WorldSimulation& sim, std::string_view cid) {
    for (auto& [_, m] : sim.arenaMatches) {
        if (m.eliminated.contains(std::string(cid))) continue;
        if (m.teamOf(cid) >= 0) return &m;
    }
    return nullptr;
}

entity::CharacterState sendOutOfArena(
    sim::WorldSimulation& sim, const entity::CharacterState& player,
    const sim::ArenaMatch& match, std::vector<sim::WorldSimulationEvent>& out
) {
    if (player.position.mapId != match.mapId) return player;
    spatial::WorldPosition back = player.position;
    auto rit = match.returns.find(player.id);
    if (rit != match.returns.end()) {
        back = rit->second;
    } else if (auto cit = sim.classes.find(player.classId); cit != sim.classes.end()) {
        back = spatial::WorldPosition::fromTile(cit->second.startMapId, cit->second.startX, cit->second.startY, spatial::Direction::DOWN);
    }
    auto moved = player;
    moved.position = back;
    moved.instanceReturn = std::nullopt;
    moved.statusEffects.clear();
    moved.castingSpellId = std::nullopt;
    moved.castFinishTick = 0;
    moved.castTotalTicks = 0;
    moved.isGhost = false;
    moved.ghostSinceTick = 0;
    moved = moved.recalculateVitals(sim.game.toCore(), sim.items, true, sim.game.definition().gearRules());
    out.push_back(sim::ev::PlayerMoved{moved, player.position.mapId, back.mapId});
    return moved;
}

entity::CharacterState eliminateFromArena(
    sim::WorldSimulation& sim, const entity::CharacterState& player,
    sim::ArenaMatch& match, std::vector<sim::WorldSimulationEvent>& out
) {
    match.eliminated.insert(player.id);
    out.push_back(sim.tellPlayer(player, "You are out of the fight.", "WARN"));
    return sendOutOfArena(sim, player, match, out);
}

void startMatch(
    sim::WorldSimulation& sim, const game::ArenaDefinition& def, int size,
    const std::vector<std::string>& teamAIds, const std::vector<std::string>& teamBIds,
    std::vector<sim::WorldSimulationEvent>& out
) {
    auto tmit = sim.maps.find(def.mapId);
    if (tmit == sim.maps.end() || def.teamASpawns.empty() || def.teamBSpawns.empty()) {
        for (const auto& id : teamAIds) {
            if (auto pit = sim.players.find(id); pit != sim.players.end()) {
                out.push_back(sim.tellPlayer(pit->second, "The arena is closed right now.", "WARN"));
            }
            sim.arenaQueue.erase(id);
        }
        for (const auto& id : teamBIds) {
            if (auto pit = sim.players.find(id); pit != sim.players.end()) {
                out.push_back(sim.tellPlayer(pit->second, "The arena is closed right now.", "WARN"));
            }
            sim.arenaQueue.erase(id);
        }
        return;
    }
    const int instId = sim.nextInstanceId++;
    auto copy = tmit->second;
    copy.id = instId;
    sim.registerMap(copy);
    const int matchId = sim.nextArenaMatchId++;
    std::set<std::string> members(teamAIds.begin(), teamAIds.end());
    members.insert(teamBIds.begin(), teamBIds.end());
    sim.instances[instId] = sim::MapInstance{
        instId, tmit->second.id, "arena:" + std::to_string(matchId), sim.currentTick,
        std::move(members), std::nullopt, std::nullopt, std::nullopt, 0, 0
    };

    std::map<std::string, spatial::WorldPosition> returns;
    auto place = [&](const std::vector<std::string>& team, const std::vector<game::ArenaSpawn>& spawns, spatial::Direction facing) {
        for (size_t i = 0; i < team.size(); ++i) {
            auto pit = sim.players.find(team[i]);
            if (pit == sim.players.end()) continue;
            auto p = pit->second;
            const auto& spot = spawns[i % spawns.size()];
            returns[p.id] = p.position;
            sim.arenaQueue.erase(p.id);
            sim.interruptActivities(p.id, out);
            const int prevMap = p.position.mapId;
            p.instanceReturn = p.position;
            p.position = spatial::WorldPosition::fromTile(
                instId, std::clamp(spot.x, 0, copy.width - 1), std::clamp(spot.y, 0, copy.height - 1), facing, copy.tileSize
            );
            p.statusEffects.clear();
            p.castingSpellId = std::nullopt;
            p.castFinishTick = 0;
            p.castTotalTicks = 0;
            p = p.recalculateVitals(sim.game.toCore(), sim.items, true, sim.game.definition().gearRules());
            sim.players[p.id] = p;
            out.push_back(sim::ev::PlayerMoved{p, prevMap, instId});
            out.push_back(sim::ev::CharacterUpdated{p});
            out.push_back(sim.tellPlayer(
                p,
                "Arena match found: " + std::to_string(size) + "v" + std::to_string(size) +
                ". The fight starts in " + std::to_string(def.countdownTicks / std::max(1, sim.game.definition().tickRateHz())) + " seconds.",
                "INFO"
            ));
        }
    };
    place(teamAIds, def.teamASpawns, spatial::Direction::RIGHT);
    place(teamBIds, def.teamBSpawns, spatial::Direction::LEFT);
    const int64_t start = sim.currentTick + def.countdownTicks;
    sim.arenaMatches[matchId] = sim::ArenaMatch{
        matchId, instId, size, teamAIds, teamBIds, start, start + def.matchTicks, std::move(returns), {}
    };
}

void pairQueued(sim::WorldSimulation& sim, const game::ArenaDefinition& def, int size, std::vector<sim::WorldSimulationEvent>& out) {
    struct Entry { sim::ArenaTicket ticket; int rating; };
    std::vector<Entry> waiting;
    for (const auto& [_, t] : sim.arenaQueue) {
        if (t.size != size) continue;
        auto pit = sim.players.find(t.characterId);
        if (pit != sim.players.end()) waiting.push_back(Entry{t, ratingOf(pit->second, def)});
    }
    const size_t needed = static_cast<size_t>(size * 2);
    if (waiting.size() < needed) return;
    std::sort(waiting.begin(), waiting.end(), [](const Entry& a, const Entry& b) {
        if (a.rating != b.rating) return a.rating < b.rating;
        if (a.ticket.queuedTick != b.ticket.queuedTick) return a.ticket.queuedTick < b.ticket.queuedTick;
        return a.ticket.characterId < b.ticket.characterId;
    });
    int64_t oldest = waiting[0].ticket.queuedTick;
    for (const auto& e : waiting) oldest = std::min(oldest, e.ticket.queuedTick);
    const int gap = def.maxRatingGap + def.gapGrowth * static_cast<int>((sim.currentTick - oldest) / std::max(1, def.gapGrowthTicks));
    for (size_t start = 0; start + needed <= waiting.size(); ++start) {
        if (waiting[start + needed - 1].rating - waiting[start].rating > gap) continue;
        std::vector<std::string> a, b;
        for (size_t i = 0; i < needed; ++i) {
            if (i % 4 == 0 || i % 4 == 3) a.push_back(waiting[start + i].ticket.characterId);
            else b.push_back(waiting[start + i].ticket.characterId);
        }
        startMatch(sim, def, size, a, b, out);
        return;
    }
}

void finishMatch(
    sim::WorldSimulation& sim, const game::ArenaDefinition& def,
    const sim::ArenaMatch& m, int winner, std::vector<sim::WorldSimulationEvent>& out
) {
    sim.arenaMatches.erase(m.id);
    std::vector<std::string> everyone = m.teamA;
    everyone.insert(everyone.end(), m.teamB.begin(), m.teamB.end());
    std::map<std::string, int> ratings;
    for (const auto& id : everyone) {
        auto pit = sim.players.find(id);
        ratings[id] = pit != sim.players.end() ? ratingOf(pit->second, def) : def.startRating;
    }
    auto avg = [&](const std::vector<std::string>& team) {
        double sum = 0.0;
        for (const auto& id : team) sum += ratings[id];
        return team.empty() ? 0.0 : sum / static_cast<double>(team.size());
    };
    const double expectedA = 1.0 / (1.0 + std::pow(10.0, (avg(m.teamB) - avg(m.teamA)) / 400.0));
    const double scoreA = (winner == 0) ? 1.0 : (winner == 1 ? 0.0 : 0.5);
    const int deltaA = static_cast<int>(std::llround(def.ratingK * (scoreA - expectedA)));

    for (const auto& id : everyone) {
        auto pit = sim.players.find(id);
        if (pit == sim.players.end()) continue;
        auto updated = pit->second;
        const int team = m.teamOf(id);
        const bool won = (winner == team);
        const bool draw = (winner < 0);
        if (!draw) {
            const int delta = (team == 0) ? deltaA : -deltaA;
            updated.arenaRating = std::max(1, ratings[id] + delta);
            if (won) ++updated.arenaWins;
            else ++updated.arenaLosses;
            const auto& rewards = won ? def.winnerRewards : def.loserRewards;
            for (const auto& [itemId, amount] : rewards) {
                auto iit = sim.items.find(itemId);
                if (iit != sim.items.end()) updated.inventory = updated.inventory.addItem(iit->second, amount).updatedInventory;
            }
        }
        if (!m.eliminated.contains(id) || updated.position.mapId == m.mapId) {
            updated = sendOutOfArena(sim, updated, m, out);
        }
        sim.players[id] = updated;
        out.push_back(sim::ev::CharacterUpdated{updated});
        const int diff = std::abs(updated.arenaRating - ratings[id]);
        std::string msg = draw ? "A draw." : (won
            ? ("Victory! Rating " + std::to_string(updated.arenaRating) + " (+" + std::to_string(diff) + ").")
            : ("Defeat. Rating " + std::to_string(updated.arenaRating) + " (-" + std::to_string(diff) + ")."));
        out.push_back(sim.tellPlayer(updated, msg, won ? "GOOD" : "INFO"));
    }
}

void runMatch(sim::WorldSimulation& sim, const game::ArenaDefinition& def, sim::ArenaMatch m, std::vector<sim::WorldSimulationEvent>& out) {
    auto checkGone = [&](const std::vector<std::string>& team) {
        for (const auto& id : team) {
            if (m.eliminated.contains(id)) continue;
            auto pit = sim.players.find(id);
            if (pit == sim.players.end() || pit->second.position.mapId != m.mapId) m.eliminated.insert(id);
        }
    };
    checkGone(m.teamA);
    checkGone(m.teamB);
    sim.arenaMatches[m.id] = m;

    if (sim.currentTick == m.startTick) {
        auto announce = [&](const std::vector<std::string>& team) {
            for (const auto& id : team) {
                if (auto pit = sim.players.find(id); pit != sim.players.end()) {
                    out.push_back(sim.tellPlayer(pit->second, "Fight!", "WARN"));
                }
            }
        };
        announce(m.teamA);
        announce(m.teamB);
    }

    const auto aAlive = m.alive(0);
    const auto bAlive = m.alive(1);
    auto lifeLeft = [&](const std::vector<std::string>& ids) {
        int64_t sum = 0;
        const auto& lifeId = sim.game.lifeVitalId();
        for (const auto& id : ids) {
            auto pit = sim.players.find(id);
            if (pit == sim.players.end()) continue;
            auto vit = pit->second.vitals.find(lifeId);
            if (vit != pit->second.vitals.end()) sum += vit->second.cur;
        }
        return sum;
    };

    int winner = -2;
    if (aAlive.empty() && bAlive.empty()) winner = -1;
    else if (aAlive.empty()) winner = 1;
    else if (bAlive.empty()) winner = 0;
    else if (sim.currentTick >= m.endTick) {
        const int64_t a = lifeLeft(aAlive);
        const int64_t b = lifeLeft(bAlive);
        winner = (a > b) ? 0 : (b > a ? 1 : -1);
    }
    if (winner >= -1) finishMatch(sim, def, m, winner, out);
}

void arenaCommand(
    sim::WorldSimulation& sim, const entity::CharacterState& player,
    const std::vector<std::string>& parts, std::vector<sim::WorldSimulationEvent>& out
) {
    const auto* def = arenaDef(sim);
    if (!def) { out.push_back(sim.tellPlayer(player, "There is no arena here.", "WARN")); return; }
    const std::string sub = parts.size() >= 2 ? lowerCopy(parts[1]) : "";
    if (sub == "join") {
        const int defaultSize = def->teamSizes.empty() ? 1 : def->teamSizes.front();
        const int size = parts.size() >= 3 ? parseIntStrict(parts[2]).value_or(defaultSize) : defaultSize;
        if (std::find(def->teamSizes.begin(), def->teamSizes.end(), size) == def->teamSizes.end()) {
            std::string list;
            for (size_t i = 0; i < def->teamSizes.size(); ++i) {
                if (i > 0) list += ", ";
                list += std::to_string(def->teamSizes[i]);
            }
            out.push_back(sim.tellPlayer(player, "Arena team sizes: " + list + ".", "WARN"));
        } else if (arenaMatchOf(sim, player.id) != nullptr) {
            out.push_back(sim.tellPlayer(player, "You are already in a fight.", "WARN"));
        } else if (sim.arenaQueue.contains(player.id)) {
            out.push_back(sim.tellPlayer(player, "You are already queued; /arena leave to cancel.", "WARN"));
        } else if (player.isGhost || !player.isAlive(sim.game.lifeVitalId())) {
            out.push_back(sim.tellPlayer(player, "You cannot queue while dead.", "WARN"));
        } else if (sim::MapInstances::isInstanceId(player.position.mapId)) {
            out.push_back(sim.tellPlayer(player, "Leave this place before you queue for the arena.", "WARN"));
        } else {
            sim.arenaQueue[player.id] = sim::ArenaTicket{player.id, size, sim.currentTick};
            out.push_back(sim.tellPlayer(player, "Queued for the arena, " + std::to_string(size) + "v" + std::to_string(size) + ". /arena leave cancels.", "INFO"));
        }
    } else if (sub == "leave") {
        if (sim.arenaQueue.erase(player.id) > 0) out.push_back(sim.tellPlayer(player, "You left the arena queue.", "INFO"));
        else out.push_back(sim.tellPlayer(player, "You are not in the arena queue.", "WARN"));
    } else if (sub == "rating") {
        out.push_back(sim.tellPlayer(
            player, "Arena rating " + std::to_string(ratingOf(player, *def)) + ": " +
            std::to_string(player.arenaWins) + " wins, " + std::to_string(player.arenaLosses) + " losses.", "INFO"
        ));
    } else if (sub == "top") {
        std::vector<const entity::CharacterState*> ranked;
        for (const auto& [_, p] : sim.players) {
            if (p.arenaWins + p.arenaLosses > 0) ranked.push_back(&p);
        }
        std::sort(ranked.begin(), ranked.end(), [&](const auto* a, const auto* b) {
            const int ra = ratingOf(*a, *def), rb = ratingOf(*b, *def);
            return ra != rb ? ra > rb : a->name < b->name;
        });
        if (ranked.empty()) {
            out.push_back(sim.tellPlayer(player, "Nobody online has fought in the arena yet.", "INFO"));
        } else {
            out.push_back(sim.tellPlayer(player, "Arena standings (players online):", "INFO"));
            const size_t limit = std::min<size_t>(5, ranked.size());
            for (size_t i = 0; i < limit; ++i) {
                const auto* p = ranked[i];
                out.push_back(sim.tellPlayer(
                    player, std::to_string(i + 1) + ". " + p->name + " " + std::to_string(ratingOf(*p, *def)) +
                    " (" + std::to_string(p->arenaWins) + "W " + std::to_string(p->arenaLosses) + "L)", "INFO"
                ));
            }
        }
    } else {
        out.push_back(sim.tellPlayer(player, "Usage: /arena join [size] | leave | rating | top", "WARN"));
    }
}

class ArenaSystemImpl final
    : public sim::TickParticipant, public sim::CombatArbiter, public sim::ChatCommandHandler,
      public sim::EventCommandHandler, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::ARENA); }
    sim::TickStage stage() const noexcept override { return sim::TickStage::AFTER_EVENTS; }

    void onTick(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override {
        const auto* def = arenaDef(sim);
        if (!def) return;
        std::vector<std::string> dropIds;
        for (const auto& [id, _] : sim.arenaQueue) {
            auto pit = sim.players.find(id);
            if (pit == sim.players.end() || !pit->second.isAlive(sim.game.lifeVitalId()) || arenaMatchOf(sim, id) != nullptr) {
                dropIds.push_back(id);
            }
        }
        for (const auto& id : dropIds) sim.arenaQueue.erase(id);
        if ((sim.currentTick % 20) == 0) {
            for (const int size : def->teamSizes) pairQueued(sim, *def, size, out);
        }
        std::vector<sim::ArenaMatch> snapshot;
        for (const auto& [_, m] : sim.arenaMatches) snapshot.push_back(m);
        for (const auto& m : snapshot) {
            if (sim.arenaMatches.contains(m.id)) runMatch(sim, *def, m, out);
        }
    }

    std::optional<bool> mayFight(
        sim::WorldSimulation& sim, const entity::CharacterState& attacker, const entity::CharacterState& defender
    ) override {
        auto* m = arenaMatchOf(sim, attacker.id);
        if (!m) return std::nullopt;
        return m->canFight(attacker.id, defender.id, sim.currentTick);
    }

    std::optional<entity::CharacterState> deathOutcome(
        sim::WorldSimulation& sim, const entity::CharacterState& player, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        auto* m = arenaMatchOf(sim, player.id);
        if (!m) return std::nullopt;
        return eliminateFromArena(sim, player, *m, out);
    }

    bool handle(
        sim::WorldSimulation& sim, const entity::CharacterState& player,
        const std::vector<std::string>& parts, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (parts.empty() || lowerCopy(parts[0]) != "arena") return false;
        arenaCommand(sim, player, parts, out);
        return true;
    }

    bool handle(
        sim::WorldSimulation& sim, std::string_view characterId, const event::EventCommand& cmd,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto* aq = std::get_if<event::cmd::ArenaQueue>(&cmd.data);
        if (!aq) return false;
        auto pit = sim.players.find(std::string(characterId));
        if (pit == sim.players.end()) return true;
        std::vector<std::string> parts = {"arena", arenaActionCommand(aq->action)};
        if (aq->size > 0) parts.push_back(std::to_string(aq->size));
        arenaCommand(sim, pit->second, parts, out);
        return true;
    }
};

} // namespace

std::shared_ptr<sim::SystemObject> makeArenaSystem() {
    static auto inst = std::make_shared<ArenaSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
