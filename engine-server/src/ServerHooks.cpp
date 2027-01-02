#include "morgana/server/ServerHooks.hpp"

#include <algorithm>

namespace morgana::server {

void EventHookRegistry::registerHook(std::shared_ptr<MorganaServerHook> hook) {
    if (!hook) return;
    std::lock_guard<std::mutex> lock(mu_);
    const std::string_view id = hook->pluginId();
    hooks_.erase(
        std::remove_if(hooks_.begin(), hooks_.end(), [id](const auto& h) { return h->pluginId() == id; }),
        hooks_.end()
    );
    hooks_.push_back(std::move(hook));
}

bool EventHookRegistry::unregisterHook(const MorganaServerHook* hook) {
    if (!hook) return false;
    std::lock_guard<std::mutex> lock(mu_);
    const size_t before = hooks_.size();
    hooks_.erase(
        std::remove_if(hooks_.begin(), hooks_.end(), [hook](const auto& h) { return h.get() == hook; }),
        hooks_.end()
    );
    return hooks_.size() != before;
}

std::vector<std::string> EventHookRegistry::pluginIds() const {
    auto list = snapshot();
    std::vector<std::string> out;
    out.reserve(list.size());
    for (const auto& h : list) out.emplace_back(h->pluginId());
    return out;
}

std::vector<std::shared_ptr<MorganaServerHook>> EventHookRegistry::snapshot() const {
    std::lock_guard<std::mutex> lock(mu_);
    return hooks_;
}

HookDecision EventHookRegistry::dispatchBeforeAction(
    const domain::entity::CharacterState& character,
    const PlayerAction& action,
    domain::sim::WorldSimulation& sim
) const {
    for (const auto& h : snapshot()) {
        try {
            auto d = h->onBeforeAction(character, action, sim);
            if (std::holds_alternative<HookDeny>(d)) return d;
        } catch (...) {
            // Skip throwing hooks so actions stay allowed.
        }
    }
    return HookAllow{};
}

void EventHookRegistry::dispatchLogin(const domain::entity::CharacterState& c, domain::sim::WorldSimulation& sim) const {
    forEachHook([&](MorganaServerHook& h) { h.onPlayerLogin(c, sim); });
}

void EventHookRegistry::dispatchLogout(const domain::entity::CharacterState& c, domain::sim::WorldSimulation& sim) const {
    forEachHook([&](MorganaServerHook& h) { h.onPlayerLogout(c, sim); });
}

void EventHookRegistry::dispatchCustomHook(
    const domain::entity::CharacterState& c,
    std::string_view hookId,
    const std::map<std::string, std::string>& payload,
    domain::sim::WorldSimulation& sim
) const {
    forEachHook([&](MorganaServerHook& h) { h.onCustomEventHook(c, hookId, payload, sim); });
}

void EventHookRegistry::dispatchItemUsed(const domain::entity::CharacterState& c, int itemId, domain::sim::WorldSimulation& sim) const {
    forEachHook([&](MorganaServerHook& h) { h.onItemUsed(c, itemId, sim); });
}

void EventHookRegistry::dispatchSpellCast(const domain::entity::CharacterState& c, int spellId, domain::sim::WorldSimulation& sim) const {
    forEachHook([&](MorganaServerHook& h) { h.onSpellCast(c, spellId, sim); });
}

void EventHookRegistry::dispatchNpcKilled(
    std::string_view npcInstanceId,
    int npcId,
    int mapId,
    const domain::entity::CharacterState* killer,
    domain::sim::WorldSimulation& sim
) const {
    forEachHook([&](MorganaServerHook& h) { h.onNpcKilled(npcInstanceId, npcId, mapId, killer, sim); });
}

void EventHookRegistry::dispatchPlayerDeath(const domain::entity::CharacterState& c, domain::sim::WorldSimulation& sim) const {
    forEachHook([&](MorganaServerHook& h) { h.onPlayerDeath(c, sim); });
}

void EventHookRegistry::dispatchPluginMessage(
    const domain::entity::CharacterState& c,
    std::string_view channel,
    const std::map<std::string, std::string>& payload,
    domain::sim::WorldSimulation& sim
) const {
    forEachHook([&](MorganaServerHook& h) { h.onPluginMessage(c, channel, payload, sim); });
}

void EventHookRegistry::dispatchPluginAction(
    const domain::entity::CharacterState& c,
    std::string_view windowId,
    std::string_view buttonId,
    const std::map<std::string, std::string>& values,
    domain::sim::WorldSimulation& sim
) const {
    forEachHook([&](MorganaServerHook& h) { h.onPluginAction(c, windowId, buttonId, values, sim); });
}

void EventHookRegistry::dispatchPluginWindowClosed(
    const domain::entity::CharacterState& c,
    std::string_view windowId,
    domain::sim::WorldSimulation& sim
) const {
    forEachHook([&](MorganaServerHook& h) { h.onPluginWindowClosed(c, windowId, sim); });
}

void EventHookRegistry::dispatchPlayerChat(
    const domain::entity::CharacterState& c,
    protocol::ChatChannel channel,
    std::string_view message,
    domain::sim::WorldSimulation& sim
) const {
    forEachHook([&](MorganaServerHook& h) { h.onPlayerChat(c, channel, message, sim); });
}

} // namespace morgana::server
