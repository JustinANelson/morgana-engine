#pragma once

#include "morgana/domain/script/ScriptEffectCore.hpp"
#include "morgana/domain/script/ScriptEffectExtras.hpp"

#include <type_traits>
#include <utility>
#include <variant>

namespace morgana::domain::script {

using ScriptEffectVariant = std::variant<
    effect::DamagePlayer, effect::DamageNpc, effect::HealPlayer, effect::HealNpc, effect::StunNpc,
    effect::GiveItem, effect::RemoveItem, effect::WarpPlayer, effect::ApplyStatus, effect::RemoveStatus,
    effect::BroadcastMessage, effect::SetWorldText, effect::OpenWindow, effect::CloseWindow, effect::NpcSay,
    effect::SendPlayerMessage, effect::EmitFloatingText, effect::TriggerAnimation, effect::EmitSkillEffect,
    effect::GrapplePlayer, effect::SpawnProjectile, effect::AwardExperience, effect::ConsumeVital,
    effect::ScheduleOnce, effect::PlaceObject, effect::SetPlayerVariable, effect::SetRunSeed,
    effect::SendMail, effect::SetCompanions, effect::RemoveObject, effect::DamageObject, effect::HealObject,
    effect::SetObjectData, effect::WaterSoil, effect::DespawnNpcs, effect::SpawnNpc, effect::GiveGift,
    effect::AddFriendship, effect::SetWorldFlag, effect::RunEventCommands, effect::OpenShop,
    effect::RemoveNpc, effect::ResetMap, effect::CancelSchedule, effect::SetTileLayer,
    effect::SetTileAttribute, effect::RestoreTile, effect::SetState, effect::UpgradeGear,
    effect::EnsureHome, effect::EnterHome, effect::LeaveHome, effect::SetHomeAccess, effect::InviteToHome,
    effect::UninviteFromHome, effect::PlaySound, effect::PlayMusic, effect::PlayAmbient, effect::UpgradeHome,
    effect::StartTurns, effect::AdvanceTurn, effect::EndTurns, effect::SetTileHighlights,
    effect::ClearTileHighlights, effect::SpawnSwarm, effect::ClearSwarm, effect::PhysicsImpulse,
    effect::SpawnBulletPattern
>;

struct ScriptEffect {
    static constexpr const char* kDiscriminator = "type";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.script.ScriptEffect"; }

    ScriptEffectVariant data;

    ScriptEffect() : data(effect::ResetMap{}) {}
    template <typename T>
        requires (!std::is_same_v<std::decay_t<T>, ScriptEffect>)
    ScriptEffect(T&& value) : data(std::forward<T>(value)) {}

    const char* typeName() const noexcept;
    bool operator==(const ScriptEffect& other) const = default;
};

} // namespace morgana::domain::script

namespace morgana::domain::schema {

template <>
struct CustomJsonTraits<morgana::domain::script::ScriptEffect> {
    static Json toJson(const morgana::domain::script::ScriptEffect& value);
    static morgana::domain::script::ScriptEffect fromJson(const Json& j);
    static void emitSchema(Json& out, Json& defs);
};

} // namespace morgana::domain::schema
