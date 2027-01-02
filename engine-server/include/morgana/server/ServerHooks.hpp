#pragma once

#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/protocol/ProtocolDtos.hpp"

#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../KotlinHookApi.kt.
namespace player_action {

struct Chat {
    protocol::ChatChannel channel = protocol::ChatChannel::MAP;
    std::string message;
};
struct UseItem {
    int slotIndex = 0;
    std::optional<int> itemId = std::nullopt;
};
struct DropItem {
    int slotIndex = 0;
    std::optional<int> itemId = std::nullopt;
    int amount = 1;
};
struct CastSpell {
    int spellId = 0;
};
struct Attack {};
struct ShopBuy {
    int shopId = 0;
    int entryIndex = 0;
    int quantity = 1;
};
struct ShopSell {
    int shopId = 0;
    int slotIndex = 0;
    std::optional<int> itemId = std::nullopt;
    int quantity = 1;
};
struct Craft {
    int recipeId = 0;
};
struct Custom {
    std::string actionId;
    std::map<std::string, std::string> params;
};

} // namespace player_action

using PlayerAction = std::variant<
    player_action::Chat,
    player_action::UseItem,
    player_action::DropItem,
    player_action::CastSpell,
    player_action::Attack,
    player_action::ShopBuy,
    player_action::ShopSell,
    player_action::Craft,
    player_action::Custom
>;

struct HookAllow {};
struct HookDeny {
    std::string reason;
};
using HookDecision = std::variant<HookAllow, HookDeny>;

class MorganaServerHook {
public:
    virtual ~MorganaServerHook() = default;
    virtual std::string_view pluginId() const noexcept = 0;

    virtual HookDecision onBeforeAction(
        const domain::entity::CharacterState& /*character*/,
        const PlayerAction& /*action*/,
        domain::sim::WorldSimulation& /*sim*/
    ) { return HookAllow{}; }

    virtual void onPlayerLogin(const domain::entity::CharacterState&, domain::sim::WorldSimulation&) {}
    virtual void onPlayerLogout(const domain::entity::CharacterState&, domain::sim::WorldSimulation&) {}
    virtual void onCustomEventHook(
        const domain::entity::CharacterState&,
        std::string_view /*hookId*/,
        const std::map<std::string, std::string>& /*payload*/,
        domain::sim::WorldSimulation&
    ) {}
    virtual void onItemUsed(const domain::entity::CharacterState&, int /*itemId*/, domain::sim::WorldSimulation&) {}
    virtual void onSpellCast(const domain::entity::CharacterState&, int /*spellId*/, domain::sim::WorldSimulation&) {}
    virtual void onNpcKilled(
        std::string_view /*npcInstanceId*/,
        int /*npcId*/,
        int /*mapId*/,
        const domain::entity::CharacterState* /*killer*/,
        domain::sim::WorldSimulation&
    ) {}
    virtual void onPlayerDeath(const domain::entity::CharacterState&, domain::sim::WorldSimulation&) {}
    virtual void onPluginMessage(
        const domain::entity::CharacterState&,
        std::string_view /*channel*/,
        const std::map<std::string, std::string>& /*payload*/,
        domain::sim::WorldSimulation&
    ) {}
    virtual void onPluginAction(
        const domain::entity::CharacterState&,
        std::string_view /*windowId*/,
        std::string_view /*buttonId*/,
        const std::map<std::string, std::string>& /*values*/,
        domain::sim::WorldSimulation&
    ) {}
    virtual void onPluginWindowClosed(
        const domain::entity::CharacterState&,
        std::string_view /*windowId*/,
        domain::sim::WorldSimulation&
    ) {}
    virtual void onPlayerChat(
        const domain::entity::CharacterState&,
        protocol::ChatChannel /*channel*/,
        std::string_view /*message*/,
        domain::sim::WorldSimulation&
    ) {}
};

class EventHookRegistry {
public:
    void registerHook(std::shared_ptr<MorganaServerHook> hook);
    bool unregisterHook(const MorganaServerHook* hook);
    std::vector<std::string> pluginIds() const;

    HookDecision dispatchBeforeAction(
        const domain::entity::CharacterState& character,
        const PlayerAction& action,
        domain::sim::WorldSimulation& sim
    ) const;

    void dispatchLogin(const domain::entity::CharacterState& character, domain::sim::WorldSimulation& sim) const;
    void dispatchLogout(const domain::entity::CharacterState& character, domain::sim::WorldSimulation& sim) const;
    void dispatchCustomHook(
        const domain::entity::CharacterState& character,
        std::string_view hookId,
        const std::map<std::string, std::string>& payload,
        domain::sim::WorldSimulation& sim
    ) const;
    void dispatchItemUsed(const domain::entity::CharacterState& character, int itemId, domain::sim::WorldSimulation& sim) const;
    void dispatchSpellCast(const domain::entity::CharacterState& character, int spellId, domain::sim::WorldSimulation& sim) const;
    void dispatchNpcKilled(
        std::string_view npcInstanceId,
        int npcId,
        int mapId,
        const domain::entity::CharacterState* killer,
        domain::sim::WorldSimulation& sim
    ) const;
    void dispatchPlayerDeath(const domain::entity::CharacterState& character, domain::sim::WorldSimulation& sim) const;
    void dispatchPluginMessage(
        const domain::entity::CharacterState& character,
        std::string_view channel,
        const std::map<std::string, std::string>& payload,
        domain::sim::WorldSimulation& sim
    ) const;
    void dispatchPluginAction(
        const domain::entity::CharacterState& character,
        std::string_view windowId,
        std::string_view buttonId,
        const std::map<std::string, std::string>& values,
        domain::sim::WorldSimulation& sim
    ) const;
    void dispatchPluginWindowClosed(
        const domain::entity::CharacterState& character,
        std::string_view windowId,
        domain::sim::WorldSimulation& sim
    ) const;
    void dispatchPlayerChat(
        const domain::entity::CharacterState& character,
        protocol::ChatChannel channel,
        std::string_view message,
        domain::sim::WorldSimulation& sim
    ) const;

private:
    std::vector<std::shared_ptr<MorganaServerHook>> snapshot() const;

    template <typename Fn>
    void forEachHook(Fn&& fn) const {
        for (const auto& h : snapshot()) {
            try {
                fn(*h);
            } catch (...) {
                // Keep game tick and sibling hooks isolated from a failing hook.
            }
        }
    }

    mutable std::mutex mu_;
    std::vector<std::shared_ptr<MorganaServerHook>> hooks_;
};

} // namespace morgana::server
