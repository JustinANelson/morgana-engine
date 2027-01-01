#include "morgana/domain/script/ScriptCapability.hpp"

#include <type_traits>
#include <variant>

namespace morgana::domain::script {

std::string_view ScriptCapability::requiredCapability(const ScriptEffect& effect) noexcept {
    return std::visit([](const auto& e) noexcept -> std::string_view {
        using T = std::decay_t<decltype(e)>;
        if constexpr (std::is_same_v<T, effect::DamagePlayer> || std::is_same_v<T, effect::DamageNpc>) {
            return kDamage;
        } else if constexpr (std::is_same_v<T, effect::HealPlayer> || std::is_same_v<T, effect::HealNpc>) {
            return kHeal;
        } else if constexpr (std::is_same_v<T, effect::GiveItem> || std::is_same_v<T, effect::RemoveItem> ||
                             std::is_same_v<T, effect::UpgradeGear> || std::is_same_v<T, effect::GiveGift>) {
            return kInventory;
        } else if constexpr (std::is_same_v<T, effect::WarpPlayer> || std::is_same_v<T, effect::GrapplePlayer> ||
                             std::is_same_v<T, effect::EnterHome> || std::is_same_v<T, effect::LeaveHome>) {
            return kTeleport;
        } else if constexpr (std::is_same_v<T, effect::ApplyStatus> || std::is_same_v<T, effect::RemoveStatus> ||
                             std::is_same_v<T, effect::StunNpc>) {
            return kStatus;
        } else if constexpr (std::is_same_v<T, effect::BroadcastMessage> || std::is_same_v<T, effect::SendPlayerMessage> ||
                             std::is_same_v<T, effect::SendMail> || std::is_same_v<T, effect::NpcSay> ||
                             std::is_same_v<T, effect::OpenWindow> || std::is_same_v<T, effect::CloseWindow> ||
                             std::is_same_v<T, effect::OpenShop> || std::is_same_v<T, effect::PlaySound> ||
                             std::is_same_v<T, effect::PlayMusic> || std::is_same_v<T, effect::PlayAmbient>) {
            return kMessage;
        } else if constexpr (std::is_same_v<T, effect::EmitFloatingText> || std::is_same_v<T, effect::TriggerAnimation> ||
                             std::is_same_v<T, effect::EmitSkillEffect> || std::is_same_v<T, effect::SetTileHighlights> ||
                             std::is_same_v<T, effect::ClearTileHighlights>) {
            return kVisual;
        } else if constexpr (std::is_same_v<T, effect::SpawnProjectile> || std::is_same_v<T, effect::SpawnBulletPattern>) {
            return kProjectile;
        } else if constexpr (std::is_same_v<T, effect::AwardExperience> || std::is_same_v<T, effect::SetPlayerVariable> ||
                             std::is_same_v<T, effect::SetRunSeed> || std::is_same_v<T, effect::AddFriendship>) {
            return kProgression;
        } else if constexpr (std::is_same_v<T, effect::ConsumeVital>) {
            return kVital;
        } else if constexpr (std::is_same_v<T, effect::SetTileLayer> || std::is_same_v<T, effect::SetTileAttribute> ||
                             std::is_same_v<T, effect::RestoreTile>) {
            return kTiles;
        } else if constexpr (std::is_same_v<T, effect::RunEventCommands>) {
            return kEvents;
        } else {
            return kState;
        }
    }, effect.data);
}

} // namespace morgana::domain::script
