#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/social/GuildRules.hpp"
#include "morgana/domain/social/SocialRules.hpp"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

struct BankAccess {
    entity::CharacterState player;
    entity::GuildDocument guild;
    std::string rank;
    game::GuildBankDefinition config;
};

std::optional<BankAccess> bankAccess(
    sim::WorldSimulation& sim, std::string_view characterId, std::vector<sim::WorldSimulationEvent>& out
) {
    const auto& cfgOpt = sim.game.definition().guildBank;
    if (!cfgOpt.has_value() || !cfgOpt->enabled) return std::nullopt;
    auto pit = sim.players.find(std::string(characterId));
    if (pit == sim.players.end()) return std::nullopt;
    const auto& player = pit->second;
    if (!player.guildId.has_value()) {
        out.push_back(sim::warningNotice(player, "The vault is for guild members only."));
        return std::nullopt;
    }
    auto git = sim.guilds.find(*player.guildId);
    if (git == sim.guilds.end()) {
        out.push_back(sim::warningNotice(player, "The vault is for guild members only."));
        return std::nullopt;
    }
    const auto* rit = git->second.memberRanks.find(player.id);
    if (!rit) {
        out.push_back(sim::warningNotice(player, "The vault is for guild members only."));
        return std::nullopt;
    }
    bool near = false;
    auto mit = sim.mapNpcs.find(player.position.mapId);
    if (mit != sim.mapNpcs.end()) {
        for (const auto& npc : mit->second) {
            auto nit = sim.npcs.find(npc.npcId);
            if (nit != sim.npcs.end() && nit->second.behavior == content::NpcBehavior::GUILD_BANKER &&
                std::max(std::abs(npc.tileX - player.position.tileX), std::abs(npc.tileY - player.position.tileY)) <= cfgOpt->reachTiles) {
                near = true;
                break;
            }
        }
    }
    if (!near) {
        out.push_back(sim::warningNotice(player, "Step up to the Quartermaster to use the vault."));
        return std::nullopt;
    }
    return BankAccess{player, git->second, *rit, *cfgOpt};
}

std::vector<std::string> withLog(const sim::WorldSimulation& sim, const entity::GuildDocument& guild, const std::string& text, int keep) {
    auto log = guild.bankLog;
    log.push_back(social::GuildBankLog::line(sim.effectiveWorldTick(), text));
    if (keep > 0 && static_cast<int>(log.size()) > keep) {
        log.erase(log.begin(), log.begin() + static_cast<ptrdiff_t>(log.size() - static_cast<size_t>(keep)));
    }
    return log;
}

void saveBank(sim::WorldSimulation& sim, const entity::GuildDocument& guild, const entity::CharacterState& player, std::vector<sim::WorldSimulationEvent>& out) {
    sim.guilds[guild.id] = guild;
    sim.players[player.id] = player;
    out.push_back(sim::ev::CharacterUpdated{player});
    out.push_back(sim::ev::GuildBankChanged{guild.id});
}

std::optional<item::Inventory> placeInVault(
    const item::Inventory& bank, const item::ItemDefinition& def, const item::ItemStack& stack, int tab, int tabSlots
) {
    if (tab < 0) {
        const auto res = bank.addStack(def, stack);
        return res.overflowAmount == 0 ? std::optional<item::Inventory>(res.updatedInventory) : std::nullopt;
    }
    const int start = tab * tabSlots;
    if (start >= bank.maxSlots || tabSlots <= 0) return std::nullopt;
    const int end = std::min(start + tabSlots, bank.maxSlots);
    std::vector<std::optional<item::ItemStack>> slice(bank.slots.begin() + start, bank.slots.begin() + end);
    item::Inventory part(end - start, std::move(slice));
    const auto res = part.addStack(def, stack);
    if (res.overflowAmount > 0) return std::nullopt;
    auto merged = bank;
    for (int i = 0; i < end - start; ++i) merged.slots[static_cast<size_t>(start + i)] = res.updatedInventory.slots[static_cast<size_t>(i)];
    return merged;
}

} // namespace

std::vector<sim::WorldSimulationEvent> guildBankDepositImpl(
    sim::WorldSimulation& sim, std::string_view characterId, int inventorySlotIndex, int amount, int tab
) {
    std::vector<sim::WorldSimulationEvent> out;
    auto a = bankAccess(sim, characterId, out);
    if (!a.has_value()) return out;
    const auto stackOpt = a->player.inventory.getSlot(inventorySlotIndex);
    if (!stackOpt.has_value()) return out;
    auto dit = sim.items.find(stackOpt->itemId);
    if (dit == sim.items.end()) return out;
    const auto& def = dit->second;
    if (def.boundOnPickup) {
        out.push_back(sim::warningNotice(a->player, def.name + " is bound to you and cannot go in the vault."));
        return out;
    }
    const int qty = std::clamp(amount, 1, stackOpt->amount);
    auto rem = a->player.inventory.removeFromSlot(inventorySlotIndex, qty);
    if (!rem.has_value()) return out;
    const auto placed = placeInVault(a->guild.bank, def, rem->second, tab, a->config.tabSlots);
    if (!placed.has_value()) {
        out.push_back(sim::warningNotice(a->player, tab >= 0 ? "That vault tab is full." : "The vault is full."));
        return out;
    }
    a->guild.bank = *placed;
    a->guild.bankLog = withLog(sim, a->guild, a->player.name + " deposited " + std::to_string(rem->second.amount) + " x " + def.name, a->config.logEntries);
    a->player.inventory = std::move(rem->first);
    saveBank(sim, a->guild, a->player, out);
    return out;
}

std::vector<sim::WorldSimulationEvent> guildBankWithdrawImpl(
    sim::WorldSimulation& sim, std::string_view characterId, int bankSlotIndex, int amount
) {
    std::vector<sim::WorldSimulationEvent> out;
    auto a = bankAccess(sim, characterId, out);
    if (!a.has_value()) return out;
    const std::string need = a->guild.bankWithdrawRank.empty() ? a->config.defaultWithdrawRank : a->guild.bankWithdrawRank;
    if (!social::GuildRules::atLeast(a->rank, need)) {
        const std::string who = (need == social::GuildRules::kFounder) ? "the founder" : (need + " rank and above");
        out.push_back(sim::warningNotice(a->player, "Only " + who + " may withdraw from the vault."));
        return out;
    }
    const auto stackOpt = a->guild.bank.getSlot(bankSlotIndex);
    if (!stackOpt.has_value()) return out;
    auto dit = sim.items.find(stackOpt->itemId);
    if (dit == sim.items.end()) return out;
    const auto& def = dit->second;
    const int limit = (a->rank == social::GuildRules::kFounder || !a->config.withdrawLimits.contains(a->rank))
        ? 0 : a->config.withdrawLimits.at(a->rank);
    const int64_t day = sim.effectiveWorldTick() / std::max<int64_t>(1, a->config.limitDayTicks);
    int taken = 0;
    auto wit = a->guild.bankWithdrawn.find(a->player.id);
    if (wit != a->guild.bankWithdrawn.end() && wit->second.day == day) taken = wit->second.count;
    int qty = std::clamp(amount, 1, stackOpt->amount);
    if (limit > 0) {
        if (taken >= limit) {
            out.push_back(sim::warningNotice(a->player, "You have reached today's vault limit of " + std::to_string(limit) + " items."));
            return out;
        }
        qty = std::min(qty, limit - taken);
    }
    auto rem = a->guild.bank.removeFromSlot(bankSlotIndex, qty);
    if (!rem.has_value()) return out;
    const auto res = a->player.inventory.addStack(def, rem->second);
    if (res.overflowAmount > 0) {
        out.push_back(sim::warningNotice(a->player, "Your bag is full."));
        return out;
    }
    a->guild.bank = std::move(rem->first);
    if (limit > 0) a->guild.bankWithdrawn[a->player.id] = entity::BankWithdrawal{day, taken + rem->second.amount};
    a->guild.bankLog = withLog(sim, a->guild, a->player.name + " withdrew " + std::to_string(rem->second.amount) + " x " + def.name, a->config.logEntries);
    a->player.inventory = res.updatedInventory;
    saveBank(sim, a->guild, a->player, out);
    return out;
}

std::vector<sim::WorldSimulationEvent> setGuildBankAccessImpl(
    sim::WorldSimulation& sim, std::string_view characterId, std::string_view rank
) {
    std::vector<sim::WorldSimulationEvent> out;
    auto a = bankAccess(sim, characterId, out);
    if (!a.has_value()) return out;
    if (a->rank != social::GuildRules::kFounder) {
        out.push_back(sim::warningNotice(a->player, "Only the founder sets who may withdraw."));
        return out;
    }
    if (rank != social::GuildRules::kFounder && rank != social::GuildRules::kOfficer && rank != social::GuildRules::kMember) return out;
    a->guild.bankWithdrawRank = std::string(rank);
    a->guild.bankLog = withLog(sim, a->guild, a->player.name + " set withdrawals to " + a->guild.bankWithdrawRank + " and above", a->config.logEntries);
    saveBank(sim, a->guild, a->player, out);
    return out;
}

std::vector<sim::WorldSimulationEvent> upgradeGuildBankImpl(sim::WorldSimulation& sim, std::string_view characterId) {
    std::vector<sim::WorldSimulationEvent> out;
    auto a = bankAccess(sim, characterId, out);
    if (!a.has_value()) return out;
    if (a->rank != social::GuildRules::kFounder) {
        out.push_back(sim::warningNotice(a->player, "Only the founder may upgrade the vault."));
        return out;
    }
    if (a->guild.bankLevel < 0 || static_cast<size_t>(a->guild.bankLevel) >= a->config.upgrades.size()) {
        out.push_back(sim::warningNotice(a->player, "The vault is fully upgraded."));
        return out;
    }
    const auto& next = a->config.upgrades[static_cast<size_t>(a->guild.bankLevel)];
    const int have = a->guild.bank.totalCountOf(a->config.currencyItemId);
    if (have < next.cost) {
        out.push_back(sim::warningNotice(
            a->player, "The next upgrade costs " + std::to_string(next.cost) + " Marks in the vault (it holds " + std::to_string(have) + ")."
        ));
        return out;
    }
    auto paid = a->guild.bank;
    if (next.cost > 0) {
        auto rem = paid.removeByItemId(a->config.currencyItemId, next.cost);
        if (!rem.has_value()) return out;
        paid = std::move(*rem);
    }
    a->guild.bank = paid.grownTo(paid.maxSlots + next.extraSlots);
    ++a->guild.bankLevel;
    a->guild.bankLog = withLog(
        sim, a->guild,
        a->player.name + " upgraded the vault to " + std::to_string(a->guild.bank.maxSlots) + " slots for " + std::to_string(next.cost) + " Marks",
        a->config.logEntries
    );
    saveBank(sim, a->guild, a->player, out);
    return out;
}

} // namespace morgana::domain::systems
