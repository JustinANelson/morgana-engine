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

const entity::GuildDocument* donorGuild(
    const sim::WorldSimulation& sim, const entity::CharacterState& player, std::vector<sim::WorldSimulationEvent>& out
) {
    if (!player.guildId.has_value()) {
        out.push_back(sim::warningNotice(player, "Only guild members can donate to a guild."));
        return nullptr;
    }
    auto git = sim.guilds.find(*player.guildId);
    if (git == sim.guilds.end() || !git->second.memberRanks.contains(player.id)) {
        out.push_back(sim::warningNotice(player, "Only guild members can donate to a guild."));
        return nullptr;
    }
    return &git->second;
}

std::string perkText(const game::GuildLevelDefinition& lv) {
    std::string parts;
    if (lv.xpPercent > 0) parts += "+" + std::to_string(lv.xpPercent) + "% kill XP";
    if (lv.masteryPercent > 0) {
        if (!parts.empty()) parts += ", ";
        parts += "+" + std::to_string(lv.masteryPercent) + "% mastery";
    }
    return parts.empty() ? "" : ("Perks: " + parts + ".");
}

void donateToGuild(sim::WorldSimulation& sim, std::string_view characterId, int itemId, int amount, std::vector<sim::WorldSimulationEvent>& out) {
    const auto& rulesOpt = sim.game.definition().guildDonations;
    if (!rulesOpt.has_value() || !rulesOpt->enabled) return;
    const auto& rules = *rulesOpt;
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return;
    auto player = pit->second;
    const auto* gPtr = donorGuild(sim, player, out);
    if (!gPtr) return;
    auto guild = *gPtr;

    auto inv = player.inventory;
    int64_t points = 0;
    std::map<std::string, int> given;
    int budget = (itemId > 0 && amount > 0) ? amount : std::numeric_limits<int>::max();
    for (int idx = 0; idx < inv.maxSlots && budget > 0; ++idx) {
        const auto stackOpt = inv.getSlot(idx);
        if (!stackOpt.has_value()) continue;
        if (itemId > 0 && stackOpt->itemId != itemId) continue;
        auto iit = sim.items.find(stackOpt->itemId);
        if (iit == sim.items.end()) continue;
        const int each = rules.pointsFor(iit->second);
        if (each <= 0) continue;
        const int qty = std::min(stackOpt->amount, budget);
        auto rem = inv.removeFromSlot(idx, qty);
        if (!rem.has_value()) continue;
        inv = std::move(rem->first);
        budget -= rem->second.amount;
        points += static_cast<int64_t>(each) * rem->second.amount;
        given[iit->second.name] += rem->second.amount;
    }
    if (points <= 0) {
        out.push_back(sim::warningNotice(player, itemId > 0 ? "The guild does not accept that." : "You carry nothing the guild accepts."));
        return;
    }

    const int oldLevel = rules.levelFor(guild.contributionPoints);
    const int64_t oldMine = guild.memberContributions.contains(player.id) ? guild.memberContributions[player.id] : 0;
    const int64_t mine = oldMine + points;
    const int64_t total = guild.contributionPoints + points;
    guild.contributionPoints = total;
    guild.memberContributions[player.id] = mine;
    guild.contributorNames[player.id] = player.name;
    sim.guilds[guild.id] = guild;

    player.inventory = std::move(inv);
    auto rit = sim.items.find(rules.rewardItemId);
    if (rit != sim.items.end() && rules.pointsPerReward > 0) {
        const int earned = static_cast<int>(mine / rules.pointsPerReward - oldMine / rules.pointsPerReward);
        if (earned > 0) {
            const auto res = player.inventory.addItem(rit->second, earned);
            player.inventory = res.updatedInventory;
            if (res.overflowAmount > 0) {
                out.push_back(sim::warningNotice(player, "Your bag is full: " + std::to_string(res.overflowAmount) + " x " + rit->second.name + " could not be given."));
            }
            out.push_back(sim.tellPlayer(player, "The guild rewards you with " + std::to_string(earned) + " x " + rit->second.name + ".", "GOOD"));
        }
    }
    sim.players[cid] = player;
    out.push_back(sim::ev::CharacterUpdated{player});
    out.push_back(sim::ev::GuildBankChanged{guild.id});

    std::string summary;
    for (const auto& [k, v] : given) {
        if (!summary.empty()) summary += ", ";
        summary += std::to_string(v) + " x " + k;
    }
    out.push_back(sim.tellPlayer(
        player, "Donated " + summary + " to " + guild.name + " for " + std::to_string(points) +
        " contribution (your total: " + std::to_string(mine) + ").", "GOOD"
    ));

    const int newLevel = rules.levelFor(total);
    if (newLevel > oldLevel) {
        const auto* lv = rules.level(newLevel);
        const std::string title = (lv && !lv->name.empty()) ? (" (" + lv->name + ")") : "";
        const std::string perks = lv ? perkText(*lv) : "";
        for (const auto& [mid, _] : guild.memberRanks.entries) {
            auto mit = sim.players.find(mid);
            if (mit == sim.players.end()) continue;
            std::string msg = guild.name + " reached guild level " + std::to_string(newLevel) + title +
                              " thanks to " + player.name + "'s donation!";
            if (!perks.empty()) msg += " " + perks;
            out.push_back(sim.tellPlayer(mit->second, msg, "GOOD"));
        }
    }
}

void reportGuildContributions(sim::WorldSimulation& sim, std::string_view characterId, std::vector<sim::WorldSimulationEvent>& out) {
    const auto& rulesOpt = sim.game.definition().guildDonations;
    if (!rulesOpt.has_value() || !rulesOpt->enabled) return;
    const auto& rules = *rulesOpt;
    auto pit = sim.players.find(std::string(characterId));
    if (pit == sim.players.end()) return;
    const auto& player = pit->second;
    const auto* gPtr = donorGuild(sim, player, out);
    if (!gPtr) return;
    const auto& guild = *gPtr;

    const int level = rules.levelFor(guild.contributionPoints);
    const auto* next = rules.level(level + 1);
    const std::string progress = !next ? "max level"
        : (std::to_string(guild.contributionPoints) + " / " + std::to_string(next->points) + " to level " + std::to_string(level + 1));
    const auto* curLv = rules.level(level);
    std::string header = guild.name + ": guild level " + std::to_string(level) + " (" + progress + ").";
    if (curLv) {
        const std::string pt = perkText(*curLv);
        if (!pt.empty()) header += " " + pt;
    }
    out.push_back(sim.tellPlayer(player, header, "INFO"));

    std::vector<std::pair<std::string, int64_t>> top;
    for (const auto& [id, pts] : guild.memberContributions) {
        if (guild.memberRanks.contains(id)) top.push_back({id, pts});
    }
    std::sort(top.begin(), top.end(), [](const auto& a, const auto& b) {
        return a.second != b.second ? a.second > b.second : a.first < b.first;
    });
    if (top.empty()) {
        out.push_back(sim.tellPlayer(player, "No one has donated yet.", "INFO"));
        return;
    }
    const size_t limit = std::min<size_t>(top.size(), static_cast<size_t>(std::max(1, rules.leaderboardSize)));
    for (size_t i = 0; i < limit; ++i) {
        const auto& [id, pts] = top[i];
        std::string name;
        if (auto mit = sim.players.find(id); mit != sim.players.end()) name = mit->second.name;
        else if (auto cit = guild.contributorNames.find(id); cit != guild.contributorNames.end()) name = cit->second;
        else name = id.substr(0, 8);
        out.push_back(sim.tellPlayer(player, std::to_string(i + 1) + ". " + name + ": " + std::to_string(pts), "INFO"));
    }
    const int64_t mine = guild.memberContributions.contains(player.id) ? guild.memberContributions.at(player.id) : 0;
    out.push_back(sim.tellPlayer(player, "Your contribution: " + std::to_string(mine) + ".", "INFO"));
}

sim::WorldSimulationEvent guildWarAnnouncement(std::string text) {
    return sim::ev::ChatEmitted{"BROADCAST", 0, "server", "Guild War", std::nullopt, std::move(text), false, "#FACC15", std::nullopt};
}

void resetGuildWarGates(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) {
    const auto& lifeId = sim.game.lifeVitalId();
    for (auto& [_, list] : sim.mapNpcs) {
        for (auto& npc : list) {
            auto nit = sim.npcs.find(npc.npcId);
            if (nit == sim.npcs.end() || nit->second.guildWarRole != "GATE") continue;
            auto vit = nit->second.vitals.find(lifeId);
            if (vit == nit->second.vitals.end()) continue;
            npc.vitals[lifeId] = stats::VitalState{vit->second, vit->second};
            npc.respawnAtTick = 0;
            npc.targetEntityId = std::nullopt;
            out.push_back(sim::ev::NpcUpdated{npc});
        }
    }
}

bool startGuildWar(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) {
    const auto& rules = sim.game.definition().guildWar;
    if (!rules.has_value() || !rules->enabled || sim.guildWar.active) return false;
    sim.guildWar.active = true;
    sim.guildWar.startedTick = sim.currentTick;
    sim.guildWar.damage.clear();
    resetGuildWarGates(sim, out);
    auto mit = sim.maps.find(rules->mapId);
    const std::string mapName = mit != sim.maps.end() ? mit->second.name : "the guild area";
    out.push_back(guildWarAnnouncement("Guild War has begun at " + mapName + "! Break the gates and strike the pole."));
    return true;
}

bool endGuildWar(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) {
    const auto& rules = sim.game.definition().guildWar;
    if (!rules.has_value() || !sim.guildWar.active) return false;
    sim.guildWar.active = false;
    resetGuildWarGates(sim, out);

    std::vector<std::pair<std::string, int64_t>> ranked;
    for (const auto& [gid, dmg] : sim.guildWar.damage) {
        if (sim.guilds.contains(gid)) ranked.push_back({gid, dmg});
    }
    std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) {
        return a.second != b.second ? a.second > b.second : a.first < b.first;
    });
    const bool hasTop = !ranked.empty() && ranked[0].second >= rules->minDamage;
    const bool tied = hasTop && ranked.size() > 1 && ranked[1].second == ranked[0].second;
    const std::string holderId(guildAreaHolderId(sim));
    if (!hasTop || tied) {
        const std::string text = !holderId.empty()
            ? ("Guild War is over. " + sim.guilds.at(holderId).name + " keeps the guild area.")
            : "Guild War is over. Nobody took the guild area.";
        out.push_back(guildWarAnnouncement(text));
        sim.guildWar.damage.clear();
        return true;
    }

    const std::string winnerId = ranked[0].first;
    std::vector<entity::GuildDocument> changed;
    if (!holderId.empty() && holderId != winnerId) {
        auto& prev = sim.guilds.at(holderId);
        prev.holdsGuildArea = false;
        changed.push_back(prev);
    }
    auto& win = sim.guilds.at(winnerId);
    win.holdsGuildArea = true;
    ++win.warWins;
    changed.push_back(win);
    out.push_back(sim::ev::GuildWarResult{changed});
    const std::string verdict = (winnerId == holderId)
        ? (win.name + " defended the guild area!")
        : (win.name + " has taken the guild area!");
    out.push_back(guildWarAnnouncement("Guild War is over. " + verdict));

    if (!rules->rewardItems.empty()) {
        for (auto& [_, member] : sim.players) {
            if (member.guildId != winnerId) continue;
            for (const auto& [itemId, amount] : rules->rewardItems) {
                auto iit = sim.items.find(itemId);
                if (iit != sim.items.end()) member.inventory = member.inventory.addItem(iit->second, amount).updatedInventory;
            }
            out.push_back(sim::ev::CharacterUpdated{member});
            out.push_back(sim.tellPlayer(member, "Your guild's war prize has been added to your bag.", "INFO"));
        }
    }
    sim.guildWar.damage.clear();
    return true;
}

class GuildDonationSystemImpl final : public sim::EventCommandHandler, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::GUILD_DONATIONS); }

    bool handle(
        sim::WorldSimulation& sim, std::string_view characterId, const event::EventCommand& cmd,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (const auto* gd = std::get_if<event::cmd::GuildDonate>(&cmd.data)) {
            donateToGuild(sim, characterId, gd->itemId, gd->amount, out);
            return true;
        }
        if (std::holds_alternative<event::cmd::GuildContributions>(cmd.data)) {
            reportGuildContributions(sim, characterId, out);
            return true;
        }
        return false;
    }
};

class GuildWarSystemImpl final
    : public sim::TickParticipant, public sim::CombatArbiter, public sim::ChatCommandHandler,
      public sim::MonsterBehavior, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::GUILD_WAR); }
    sim::TickStage stage() const noexcept override { return sim::TickStage::AFTER_NPCS; }

    bool holdsStill(sim::WorldSimulation&, const entity::MapNpcInstance&, const content::NpcDefinition& def) override {
        return !def.guildWarRole.empty();
    }

    void onTick(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override {
        const auto& rules = sim.game.definition().guildWar;
        if (!rules.has_value() || !rules->enabled) return;
        if (sim.guildWar.active) {
            if (sim.currentTick - sim.guildWar.startedTick >= rules->durationTicks) endGuildWar(sim, out);
        } else if (rules->intervalTicks > 0 && (sim.currentTick % rules->intervalTicks) == 0) {
            startGuildWar(sim, out);
        }
    }

    bool takesHitOnNpc(
        sim::WorldSimulation& sim, const entity::CharacterState& attacker, const entity::MapNpcInstance& npc,
        const content::NpcDefinition& def, int damage, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (!game::GuildWarDefinition::isValidRole(def.guildWarRole)) return false;
        std::string refusal;
        if (!sim.guildWar.active) refusal = "The " + def.name + " cannot be harmed outside a Guild War.";
        else if (!attacker.guildId.has_value()) refusal = "Only guild members may fight in the Guild War.";
        else if (*attacker.guildId == guildAreaHolderId(sim)) refusal = "Your guild holds this area; defend it instead.";
        if (!refusal.empty()) {
            out.push_back(sim.tellPlayer(attacker, refusal, "WARN"));
            return true;
        }
        if (def.guildWarRole == "GATE") return false;
        sim.guildWar.damage[*attacker.guildId] += damage;
        out.push_back(sim::ev::FloatingTextEmitted{
            npc.mapId, npc.tileX, npc.tileY, "-" + std::to_string(damage), "DAMAGE", "#FACC15", std::nullopt
        });
        return true;
    }

    bool handle(
        sim::WorldSimulation& sim, const entity::CharacterState& player,
        const std::vector<std::string>& parts, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (parts.empty() || lowerCopy(parts[0]) != "guildwar") return false;
        if (!access::hasPermission(player.accessLevel, access::PermissionFlag::SERVER_MAINTENANCE)) return true;
        const std::string sub = parts.size() >= 2 ? lowerCopy(parts[1]) : "";
        if (sub == "start") {
            if (!startGuildWar(sim, out)) out.push_back(sim.tellPlayer(player, "No Guild War can start (none configured, or one is already on).", "WARN"));
        } else if (sub == "end" || sub == "stop") {
            if (!endGuildWar(sim, out)) out.push_back(sim.tellPlayer(player, "No Guild War is running.", "WARN"));
        } else {
            out.push_back(sim.tellPlayer(player, "Usage: /guildwar start|end", "WARN"));
        }
        return true;
    }
};

} // namespace

std::string_view guildAreaHolderId(const sim::WorldSimulation& sim) {
    for (const auto& [_, g] : sim.guilds) {
        if (g.holdsGuildArea) return g.id;
    }
    return {};
}

std::shared_ptr<sim::SystemObject> makeGuildDonationSystem() {
    static auto inst = std::make_shared<GuildDonationSystemImpl>();
    return inst;
}

std::shared_ptr<sim::SystemObject> makeGuildWarSystem() {
    static auto inst = std::make_shared<GuildWarSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
