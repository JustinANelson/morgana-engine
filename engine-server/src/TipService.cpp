#include "morgana/server/TipService.hpp"

#include <vector>

namespace morgana::server {

using namespace morgana::domain;

TipService::TipService(
    persistence::AccountRepository& accounts,
    const sim::WorldSimulation& simulation,
    SendFn send
) : accounts_(accounts), sim_(simulation), send_(std::move(send)) {}

void TipService::quietAccount(const std::string& accountId) {
    quiet_.insert(accountId);
}

TipService::AccountTips* TipService::stateOf(const std::string& accountId) const {
    if (auto it = byAccount_.find(accountId); it != byAccount_.end()) return &it->second;
    auto acc = accounts_.findById(accountId);
    if (!acc.has_value()) return nullptr;
    auto [ins, _] = byAccount_.emplace(accountId, AccountTips{acc->tipsSeen, acc->tipsOff});
    return &ins->second;
}

void TipService::persist(const std::string& accountId, const AccountTips& state) {
    auto acc = accounts_.findById(accountId);
    if (!acc.has_value()) return;
    acc->tipsSeen = state.seen;
    acc->tipsOff = state.off;
    accounts_.save(*acc);
}

void TipService::onLogin(const std::string& characterId) {
    lastTipTick_.erase(characterId);
    lastCheckTick_.erase(characterId);
    offer(characterId, {onboarding::TipTrigger::WELCOME}, true);
}

void TipService::onCharacterUpdated(const std::string& characterId) {
    const int64_t now = sim_.currentTick;
    if (auto it = lastCheckTick_.find(characterId); it != lastCheckTick_.end() && now - it->second < kCheckEveryTicks) {
        return;
    }
    lastCheckTick_[characterId] = now;
    offer(characterId, {}, false);
}

void TipService::onDeath(const std::string& characterId) {
    offer(characterId, {onboarding::TipTrigger::DEATH}, true);
}

void TipService::forget(const std::string& characterId) {
    lastTipTick_.erase(characterId);
    lastCheckTick_.erase(characterId);
}

std::string TipService::control(const std::string& characterId, protocol::TipsAction action) {
    auto pit = sim_.players.find(characterId);
    if (pit == sim_.players.end()) return "";
    auto* state = stateOf(pit->second.accountId);
    if (!state) return "";
    switch (action) {
        case protocol::TipsAction::OFF: state->off = true; break;
        case protocol::TipsAction::ON: state->off = false; break;
        case protocol::TipsAction::RESET:
            state->off = false;
            state->seen.clear();
            break;
    }
    persist(pit->second.accountId, *state);
    lastTipTick_.erase(characterId);
    switch (action) {
        case protocol::TipsAction::OFF: return "Tips are off. Type /tips on to turn them back on.";
        case protocol::TipsAction::ON: return "Tips are on.";
        case protocol::TipsAction::RESET: return "Tips are on and every tip will be shown again.";
    }
    return "";
}

void TipService::offer(
    const std::string& characterId,
    const std::set<onboarding::TipTrigger>& oneOff,
    bool force
) {
    const auto& gameDef = sim_.game.definition();
    if (!onboarding::OnboardingRules::enabled(gameDef)) return;
    auto pit = sim_.players.find(characterId);
    if (pit == sim_.players.end()) return;
    const auto& player = pit->second;
    if (quiet_.contains(player.accountId)) return;
    auto* state = stateOf(player.accountId);
    if (!state || state->off) return;

    const auto tips = onboarding::OnboardingRules::tips(gameDef);
    if (tips.empty()) return;
    bool allSeen = true;
    for (const auto& t : tips) {
        if (!state->seen.contains(t.id)) { allSeen = false; break; }
    }
    if (allSeen) return;

    std::vector<content::SpellDefinition> spellList;
    spellList.reserve(sim_.spells.size());
    for (const auto& [_, sp] : sim_.spells) spellList.push_back(sp);

    std::set<onboarding::TipTrigger> raised = oneOff;
    for (auto tr : onboarding::OnboardingRules::triggersFor(player, gameDef, sim_.items, spellList)) {
        raised.insert(tr);
    }
    const auto tip = onboarding::OnboardingRules::next(player, tips, raised, state->seen);
    if (!tip.has_value()) return;

    const int64_t now = sim_.currentTick;
    if (!force) {
        if (auto lit = lastTipTick_.find(characterId); lit != lastTipTick_.end()) {
            const int64_t gap = onboarding::tipTriggerIsUrgent(tip->trigger) ? kUrgentGapTicks : kTipGapTicks;
            if (now - lit->second < gap) return;
        }
    }

    if (!send_ || !send_(characterId, protocol::server_pkt::Tip{tip->id, tip->title, tip->text})) return;
    state->seen.insert(tip->id);
    persist(player.accountId, *state);
    lastTipTick_[characterId] = now;
}

std::set<std::string> TipService::seen(const std::string& characterId) const {
    auto pit = sim_.players.find(characterId);
    if (pit == sim_.players.end()) return {};
    const auto* state = stateOf(pit->second.accountId);
    return state ? state->seen : std::set<std::string>{};
}

} // namespace morgana::server
