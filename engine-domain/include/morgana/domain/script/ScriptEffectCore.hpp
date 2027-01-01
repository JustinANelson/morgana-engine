#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/event/EventCommand.hpp"
#include "morgana/domain/game/GameSchedule.hpp"
#include "morgana/domain/map/TileModels.hpp"
#include "morgana/domain/script/ScriptWindow.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"
#include "morgana/domain/stats/StatsAndVitals.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace morgana::domain::script::effect {

struct DamagePlayer {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.DamagePlayer";
    std::string targetId;
    int amount = 0;
    std::string vitalId = "hp";
    std::optional<std::string> sourceId = std::nullopt;
    bool operator==(const DamagePlayer&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("targetId", &DamagePlayer::targetId),
            schema::field("amount", &DamagePlayer::amount),
            schema::field("vitalId", &DamagePlayer::vitalId),
            schema::field("sourceId", &DamagePlayer::sourceId)
        );
    }
};

struct DamageNpc {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.DamageNpc";
    int mapId = 0;
    std::string npcInstanceId;
    int amount = 0;
    std::string vitalId = "hp";
    std::optional<std::string> sourcePlayerId = std::nullopt;
    bool operator==(const DamageNpc&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &DamageNpc::mapId),
            schema::field("npcInstanceId", &DamageNpc::npcInstanceId),
            schema::field("amount", &DamageNpc::amount),
            schema::field("vitalId", &DamageNpc::vitalId),
            schema::field("sourcePlayerId", &DamageNpc::sourcePlayerId)
        );
    }
};

struct HealPlayer {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.HealPlayer";
    std::string targetId;
    int amount = 0;
    std::string vitalId = "hp";
    bool operator==(const HealPlayer&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("targetId", &HealPlayer::targetId),
            schema::field("amount", &HealPlayer::amount),
            schema::field("vitalId", &HealPlayer::vitalId)
        );
    }
};

struct HealNpc {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.HealNpc";
    int mapId = 0;
    std::string npcInstanceId;
    int amount = 0;
    std::string vitalId = "hp";
    bool operator==(const HealNpc&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &HealNpc::mapId),
            schema::field("npcInstanceId", &HealNpc::npcInstanceId),
            schema::field("amount", &HealNpc::amount),
            schema::field("vitalId", &HealNpc::vitalId)
        );
    }
};

struct StunNpc {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.StunNpc";
    int mapId = 0;
    std::string npcInstanceId;
    int durationTicks = 0;
    bool operator==(const StunNpc&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &StunNpc::mapId),
            schema::field("npcInstanceId", &StunNpc::npcInstanceId),
            schema::field("durationTicks", &StunNpc::durationTicks)
        );
    }
};

struct GiveItem {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.GiveItem";
    std::string playerId;
    int itemId = 0;
    int amount = 1;
    bool operator==(const GiveItem&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &GiveItem::playerId),
            schema::field("itemId", &GiveItem::itemId),
            schema::field("amount", &GiveItem::amount)
        );
    }
};

struct RemoveItem {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.RemoveItem";
    std::string playerId;
    int itemId = 0;
    int amount = 1;
    std::optional<int> slot = std::nullopt;
    bool operator==(const RemoveItem&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &RemoveItem::playerId),
            schema::field("itemId", &RemoveItem::itemId),
            schema::field("amount", &RemoveItem::amount),
            schema::field("slot", &RemoveItem::slot)
        );
    }
};

struct WarpPlayer {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.WarpPlayer";
    std::string playerId;
    int mapId = 0;
    int x = 0;
    int y = 0;
    bool operator==(const WarpPlayer&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &WarpPlayer::playerId),
            schema::field("mapId", &WarpPlayer::mapId),
            schema::field("x", &WarpPlayer::x),
            schema::field("y", &WarpPlayer::y)
        );
    }
};

struct ApplyStatus {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.ApplyStatus";
    std::string targetPlayerId;
    stats::ActiveStatusEffect effect;
    bool operator==(const ApplyStatus&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("targetPlayerId", &ApplyStatus::targetPlayerId),
            schema::field("effect", &ApplyStatus::effect)
        );
    }
};

struct RemoveStatus {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.RemoveStatus";
    std::string targetPlayerId;
    stats::StatusEffectType type = stats::StatusEffectType::STUN;
    bool operator==(const RemoveStatus&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("targetPlayerId", &RemoveStatus::targetPlayerId),
            schema::field("type", &RemoveStatus::type)
        );
    }
};

struct BroadcastMessage {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.BroadcastMessage";
    std::string message;
    std::optional<int> mapId = std::nullopt;
    std::string colorHex = "#E2E8F0";
    bool operator==(const BroadcastMessage&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("message", &BroadcastMessage::message),
            schema::field("mapId", &BroadcastMessage::mapId),
            schema::field("colorHex", &BroadcastMessage::colorHex)
        );
    }
};

struct SetWorldText {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.SetWorldText";
    static constexpr int kMaxKey = 64;
    static constexpr int kMaxValue = 2000;
    std::string key;
    std::string value;
    bool operator==(const SetWorldText&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("key", &SetWorldText::key),
            schema::field("value", &SetWorldText::value)
        );
    }
};

struct OpenWindow {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.OpenWindow";
    std::string playerId;
    ScriptWindow window;
    bool operator==(const OpenWindow&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &OpenWindow::playerId),
            schema::field("window", &OpenWindow::window)
        );
    }
};

struct CloseWindow {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.CloseWindow";
    std::string playerId;
    std::string name;
    bool operator==(const CloseWindow&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &CloseWindow::playerId),
            schema::field("name", &CloseWindow::name)
        );
    }
};

struct NpcSay {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.NpcSay";
    static constexpr int kMaxNpcSay = 200;
    int mapId = 0;
    std::string npcInstanceId;
    std::string message;
    std::string colorHex = "#E2E8F0";
    bool operator==(const NpcSay&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &NpcSay::mapId),
            schema::field("npcInstanceId", &NpcSay::npcInstanceId),
            schema::field("message", &NpcSay::message),
            schema::field("colorHex", &NpcSay::colorHex)
        );
    }
};

struct SendPlayerMessage {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.SendPlayerMessage";
    std::string playerId;
    std::string message;
    std::string colorHex = "#E2E8F0";
    bool operator==(const SendPlayerMessage&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &SendPlayerMessage::playerId),
            schema::field("message", &SendPlayerMessage::message),
            schema::field("colorHex", &SendPlayerMessage::colorHex)
        );
    }
};

struct EmitFloatingText {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.EmitFloatingText";
    int mapId = 0;
    int x = 0;
    int y = 0;
    std::string text;
    std::string category = "script";
    std::string colorHex = "#FACC15";
    bool operator==(const EmitFloatingText&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &EmitFloatingText::mapId),
            schema::field("x", &EmitFloatingText::x),
            schema::field("y", &EmitFloatingText::y),
            schema::field("text", &EmitFloatingText::text),
            schema::field("category", &EmitFloatingText::category),
            schema::field("colorHex", &EmitFloatingText::colorHex)
        );
    }
};

struct TriggerAnimation {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.TriggerAnimation";
    int mapId = 0;
    int x = 0;
    int y = 0;
    int animationId = 0;
    std::string soundId;
    bool operator==(const TriggerAnimation&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &TriggerAnimation::mapId),
            schema::field("x", &TriggerAnimation::x),
            schema::field("y", &TriggerAnimation::y),
            schema::field("animationId", &TriggerAnimation::animationId),
            schema::field("soundId", &TriggerAnimation::soundId)
        );
    }
};

struct EmitSkillEffect {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.EmitSkillEffect";
    int mapId = 0;
    std::string effect;
    float fromX = 0.0f;
    float fromY = 0.0f;
    float toX = 0.0f;
    float toY = 0.0f;
    float radius = 24.0f;
    int spanTicks = 8;
    bool operator==(const EmitSkillEffect&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &EmitSkillEffect::mapId),
            schema::field("effect", &EmitSkillEffect::effect),
            schema::field("fromX", &EmitSkillEffect::fromX),
            schema::field("fromY", &EmitSkillEffect::fromY),
            schema::field("toX", &EmitSkillEffect::toX),
            schema::field("toY", &EmitSkillEffect::toY),
            schema::field("radius", &EmitSkillEffect::radius),
            schema::field("spanTicks", &EmitSkillEffect::spanTicks)
        );
    }
};

struct GrapplePlayer {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.GrapplePlayer";
    std::string characterId;
    int maxRange = 6;
    bool operator==(const GrapplePlayer&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &GrapplePlayer::characterId),
            schema::field("maxRange", &GrapplePlayer::maxRange)
        );
    }
};

struct SpawnProjectile {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.SpawnProjectile";
    int mapId = 0;
    std::string sourceEntityId;
    bool isFromPlayer = false;
    int currentTileX = 0;
    int currentTileY = 0;
    spatial::Direction direction = spatial::Direction::DOWN;
    int remainingTiles = 0;
    int spriteId = 1;
    int damage = 1;
    int ticksPerTile = 1;
    int spellId = 0;
    bool operator==(const SpawnProjectile&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &SpawnProjectile::mapId),
            schema::field("sourceEntityId", &SpawnProjectile::sourceEntityId),
            schema::field("isFromPlayer", &SpawnProjectile::isFromPlayer),
            schema::field("currentTileX", &SpawnProjectile::currentTileX),
            schema::field("currentTileY", &SpawnProjectile::currentTileY),
            schema::field("direction", &SpawnProjectile::direction),
            schema::field("remainingTiles", &SpawnProjectile::remainingTiles),
            schema::field("spriteId", &SpawnProjectile::spriteId),
            schema::field("damage", &SpawnProjectile::damage),
            schema::field("ticksPerTile", &SpawnProjectile::ticksPerTile),
            schema::field("spellId", &SpawnProjectile::spellId)
        );
    }
};

struct AwardExperience {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.AwardExperience";
    std::string playerId;
    int64_t amount = 0;
    bool operator==(const AwardExperience&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &AwardExperience::playerId),
            schema::field("amount", &AwardExperience::amount)
        );
    }
};

struct ConsumeVital {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.ConsumeVital";
    std::string playerId;
    std::string vitalId;
    int amount = 0;
    bool operator==(const ConsumeVital&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &ConsumeVital::playerId),
            schema::field("vitalId", &ConsumeVital::vitalId),
            schema::field("amount", &ConsumeVital::amount)
        );
    }
};

struct ScheduleOnce {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.ScheduleOnce";
    std::string id;
    int64_t atMillis = 0;
    std::string name;
    std::vector<int> warningsSeconds;
    std::map<std::string, std::string> data;
    std::string warningMessage = game::ScheduleDefinition::kDefaultWarningMessage;
    std::string fireMessage = game::ScheduleDefinition::kDefaultFireMessage;
    bool operator==(const ScheduleOnce&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &ScheduleOnce::id),
            schema::field("atMillis", &ScheduleOnce::atMillis),
            schema::field("name", &ScheduleOnce::name),
            schema::field("warningsSeconds", &ScheduleOnce::warningsSeconds),
            schema::field("data", &ScheduleOnce::data),
            schema::field("warningMessage", &ScheduleOnce::warningMessage),
            schema::field("fireMessage", &ScheduleOnce::fireMessage)
        );
    }
};

struct PlaceObject {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.PlaceObject";
    std::string kind;
    int mapId = 0;
    int x = 0;
    int y = 0;
    std::optional<std::string> ownerId = std::nullopt;
    std::map<std::string, std::string> data;
    bool operator==(const PlaceObject&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("kind", &PlaceObject::kind),
            schema::field("mapId", &PlaceObject::mapId),
            schema::field("x", &PlaceObject::x),
            schema::field("y", &PlaceObject::y),
            schema::field("ownerId", &PlaceObject::ownerId),
            schema::field("data", &PlaceObject::data)
        );
    }
};

struct SetPlayerVariable {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.SetPlayerVariable";
    std::string playerId;
    std::string name;
    int value = 0;
    bool operator==(const SetPlayerVariable&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &SetPlayerVariable::playerId),
            schema::field("name", &SetPlayerVariable::name),
            schema::field("value", &SetPlayerVariable::value)
        );
    }
};

struct SetRunSeed {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.SetRunSeed";
    std::string playerId;
    int64_t seed = 0;
    bool operator==(const SetRunSeed&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &SetRunSeed::playerId),
            schema::field("seed", &SetRunSeed::seed)
        );
    }
};

struct SendMail {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.SendMail";
    std::string playerId;
    std::string senderName;
    std::string subject;
    std::string body;
    int itemId = 0;
    int amount = 0;
    bool operator==(const SendMail&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &SendMail::playerId),
            schema::field("senderName", &SendMail::senderName),
            schema::field("subject", &SendMail::subject),
            schema::field("body", &SendMail::body),
            schema::field("itemId", &SendMail::itemId),
            schema::field("amount", &SendMail::amount)
        );
    }
};

struct SetCompanions {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.SetCompanions";
    std::string playerId;
    std::vector<int> npcIds;
    bool operator==(const SetCompanions&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &SetCompanions::playerId),
            schema::field("npcIds", &SetCompanions::npcIds)
        );
    }
};

struct RemoveObject {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.RemoveObject";
    std::string id;
    std::string reason = "removed";
    bool operator==(const RemoveObject&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &RemoveObject::id),
            schema::field("reason", &RemoveObject::reason)
        );
    }
};

struct DamageObject {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.DamageObject";
    std::string id;
    int amount = 0;
    bool operator==(const DamageObject&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &DamageObject::id),
            schema::field("amount", &DamageObject::amount)
        );
    }
};

struct HealObject {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.HealObject";
    std::string id;
    int amount = 0;
    bool operator==(const HealObject&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &HealObject::id),
            schema::field("amount", &HealObject::amount)
        );
    }
};

struct SetObjectData {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.SetObjectData";
    std::string id;
    std::map<std::string, std::string> data;
    bool operator==(const SetObjectData&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &SetObjectData::id),
            schema::field("data", &SetObjectData::data)
        );
    }
};

struct WaterSoil {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.WaterSoil";
    int mapId = 0;
    int x = 0;
    int y = 0;
    int64_t ticks = 0;
    bool operator==(const WaterSoil&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &WaterSoil::mapId),
            schema::field("x", &WaterSoil::x),
            schema::field("y", &WaterSoil::y),
            schema::field("ticks", &WaterSoil::ticks)
        );
    }
};

} // namespace morgana::domain::script::effect
