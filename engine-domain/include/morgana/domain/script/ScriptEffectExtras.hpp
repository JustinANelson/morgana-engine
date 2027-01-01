#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/event/EventCommand.hpp"
#include "morgana/domain/game/GameCoreRules.hpp"
#include "morgana/domain/map/TileModels.hpp"

#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace morgana::domain::script::effect {

struct DespawnNpcs {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.DespawnNpcs";
    int mapId = 0;
    int npcId = 0;
    bool operator==(const DespawnNpcs&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &DespawnNpcs::mapId),
            schema::field("npcId", &DespawnNpcs::npcId)
        );
    }
};

struct SpawnNpc {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.SpawnNpc";
    int mapId = 0;
    int npcId = 0;
    int x = 0;
    int y = 0;
    std::string instanceId;
    std::optional<std::string> variant = std::nullopt;
    bool operator==(const SpawnNpc&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &SpawnNpc::mapId),
            schema::field("npcId", &SpawnNpc::npcId),
            schema::field("x", &SpawnNpc::x),
            schema::field("y", &SpawnNpc::y),
            schema::field("instanceId", &SpawnNpc::instanceId),
            schema::field("variant", &SpawnNpc::variant)
        );
    }
};

struct GiveGift {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.GiveGift";
    std::string playerId;
    int npcId = 0;
    int itemId = 0;
    bool operator==(const GiveGift&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &GiveGift::playerId),
            schema::field("npcId", &GiveGift::npcId),
            schema::field("itemId", &GiveGift::itemId)
        );
    }
};

struct AddFriendship {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.AddFriendship";
    std::string playerId;
    int npcId = 0;
    int delta = 0;
    bool operator==(const AddFriendship&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &AddFriendship::playerId),
            schema::field("npcId", &AddFriendship::npcId),
            schema::field("delta", &AddFriendship::delta)
        );
    }
};

struct SetWorldFlag {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.SetWorldFlag";
    std::string id;
    bool on = false;
    bool operator==(const SetWorldFlag&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &SetWorldFlag::id),
            schema::field("on", &SetWorldFlag::on)
        );
    }
};

struct RunEventCommands {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.RunEventCommands";
    std::string playerId;
    std::vector<event::EventCommand> commands;
    bool operator==(const RunEventCommands&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &RunEventCommands::playerId),
            schema::field("commands", &RunEventCommands::commands)
        );
    }
};

struct OpenShop {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.OpenShop";
    std::string playerId;
    int shopId = 0;
    bool operator==(const OpenShop&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &OpenShop::playerId),
            schema::field("shopId", &OpenShop::shopId)
        );
    }
};

struct RemoveNpc {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.RemoveNpc";
    int mapId = 0;
    std::string instanceId;
    bool operator==(const RemoveNpc&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &RemoveNpc::mapId),
            schema::field("instanceId", &RemoveNpc::instanceId)
        );
    }
};

struct ResetMap {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.ResetMap";
    int mapId = 0;
    bool operator==(const ResetMap&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &ResetMap::mapId)
        );
    }
};

struct CancelSchedule {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.CancelSchedule";
    std::string id;
    bool operator==(const CancelSchedule&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &CancelSchedule::id)
        );
    }
};

struct SetTileLayer {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.SetTileLayer";
    int mapId = 0;
    int x = 0;
    int y = 0;
    map::MapLayer layer = map::MapLayer::GROUND;
    std::optional<map::TilePlacement> placement = std::nullopt;
    bool operator==(const SetTileLayer&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &SetTileLayer::mapId),
            schema::field("x", &SetTileLayer::x),
            schema::field("y", &SetTileLayer::y),
            schema::field("layer", &SetTileLayer::layer),
            schema::field("placement", &SetTileLayer::placement)
        );
    }
};

struct SetTileAttribute {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.SetTileAttribute";
    int mapId = 0;
    int x = 0;
    int y = 0;
    map::TileAttribute attribute;
    bool operator==(const SetTileAttribute&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &SetTileAttribute::mapId),
            schema::field("x", &SetTileAttribute::x),
            schema::field("y", &SetTileAttribute::y),
            schema::field("attribute", &SetTileAttribute::attribute)
        );
    }
};

struct RestoreTile {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.RestoreTile";
    int mapId = 0;
    int x = 0;
    int y = 0;
    bool operator==(const RestoreTile&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &RestoreTile::mapId),
            schema::field("x", &RestoreTile::x),
            schema::field("y", &RestoreTile::y)
        );
    }
};

struct SetState {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.SetState";
    std::string key;
    std::map<std::string, std::string> values;
    bool operator==(const SetState&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("key", &SetState::key),
            schema::field("values", &SetState::values)
        );
    }
};

struct UpgradeGear {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.UpgradeGear";
    std::string playerId;
    std::string kind;
    std::string slot;
    bool operator==(const UpgradeGear&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &UpgradeGear::playerId),
            schema::field("kind", &UpgradeGear::kind),
            schema::field("slot", &UpgradeGear::slot)
        );
    }
};

struct EnsureHome {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.EnsureHome";
    std::string ownerId;
    int tier = 1;
    bool operator==(const EnsureHome&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("ownerId", &EnsureHome::ownerId),
            schema::field("tier", &EnsureHome::tier)
        );
    }
};

struct EnterHome {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.EnterHome";
    std::string playerId;
    std::string ownerId;
    bool operator==(const EnterHome&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &EnterHome::playerId),
            schema::field("ownerId", &EnterHome::ownerId)
        );
    }
};

struct LeaveHome {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.LeaveHome";
    std::string playerId;
    bool operator==(const LeaveHome&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("playerId", &LeaveHome::playerId));
    }
};

struct SetHomeAccess {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.SetHomeAccess";
    std::string ownerId;
    std::string policy;
    bool operator==(const SetHomeAccess&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("ownerId", &SetHomeAccess::ownerId),
            schema::field("policy", &SetHomeAccess::policy)
        );
    }
};

struct InviteToHome {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.InviteToHome";
    std::string ownerId;
    std::string targetId;
    bool operator==(const InviteToHome&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("ownerId", &InviteToHome::ownerId),
            schema::field("targetId", &InviteToHome::targetId)
        );
    }
};

struct UninviteFromHome {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.UninviteFromHome";
    std::string ownerId;
    std::string targetId;
    bool operator==(const UninviteFromHome&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("ownerId", &UninviteFromHome::ownerId),
            schema::field("targetId", &UninviteFromHome::targetId)
        );
    }
};

struct PlaySound {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.PlaySound";
    std::string playerId;
    std::string soundId;
    bool operator==(const PlaySound&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &PlaySound::playerId),
            schema::field("soundId", &PlaySound::soundId)
        );
    }
};

struct PlayMusic {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.PlayMusic";
    std::string playerId;
    std::string trackId;
    int fadeMs = 1200;
    bool restoreDefault = false;
    bool operator==(const PlayMusic&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &PlayMusic::playerId),
            schema::field("trackId", &PlayMusic::trackId),
            schema::field("fadeMs", &PlayMusic::fadeMs),
            schema::field("restoreDefault", &PlayMusic::restoreDefault)
        );
    }
};

struct PlayAmbient {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.PlayAmbient";
    std::string playerId;
    std::string trackId;
    int fadeMs = 1200;
    bool restoreDefault = false;
    bool operator==(const PlayAmbient&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("playerId", &PlayAmbient::playerId),
            schema::field("trackId", &PlayAmbient::trackId),
            schema::field("fadeMs", &PlayAmbient::fadeMs),
            schema::field("restoreDefault", &PlayAmbient::restoreDefault)
        );
    }
};

struct UpgradeHome {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.UpgradeHome";
    std::string ownerId;
    int newTier = 0;
    bool operator==(const UpgradeHome&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("ownerId", &UpgradeHome::ownerId),
            schema::field("newTier", &UpgradeHome::newTier)
        );
    }
};

struct StartTurns {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.StartTurns";
    int mapId = 0;
    std::vector<std::string> participants;
    std::string phase;
    bool operator==(const StartTurns&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &StartTurns::mapId),
            schema::field("participants", &StartTurns::participants),
            schema::field("phase", &StartTurns::phase)
        );
    }
};

struct AdvanceTurn {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.AdvanceTurn";
    int mapId = 0;
    bool operator==(const AdvanceTurn&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("mapId", &AdvanceTurn::mapId));
    }
};

struct EndTurns {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.EndTurns";
    int mapId = 0;
    bool operator==(const EndTurns&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("mapId", &EndTurns::mapId));
    }
};

struct SetTileHighlights {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.SetTileHighlights";
    std::string characterId;
    int mapId = 0;
    std::string group = "default";
    std::vector<game::TileHighlight> tiles;
    bool operator==(const SetTileHighlights&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &SetTileHighlights::characterId),
            schema::field("mapId", &SetTileHighlights::mapId),
            schema::field("group", &SetTileHighlights::group),
            schema::field("tiles", &SetTileHighlights::tiles)
        );
    }
};

struct ClearTileHighlights {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.ClearTileHighlights";
    std::string characterId;
    std::string group;
    bool operator==(const ClearTileHighlights&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("characterId", &ClearTileHighlights::characterId),
            schema::field("group", &ClearTileHighlights::group)
        );
    }
};

struct SpawnSwarm {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.SpawnSwarm";
    int mapId = 0;
    std::string kind = "swarm";
    int spriteId = 0;
    float x = 0.0f;
    float y = 0.0f;
    int count = 1;
    float spreadTiles = 0.0f;
    int hp = 10;
    float speed = 0.0f;
    int damage = 5;
    float radiusTiles = 0.35f;
    bool operator==(const SpawnSwarm&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &SpawnSwarm::mapId),
            schema::field("kind", &SpawnSwarm::kind),
            schema::field("spriteId", &SpawnSwarm::spriteId),
            schema::field("x", &SpawnSwarm::x),
            schema::field("y", &SpawnSwarm::y),
            schema::field("count", &SpawnSwarm::count),
            schema::field("spreadTiles", &SpawnSwarm::spreadTiles),
            schema::field("hp", &SpawnSwarm::hp),
            schema::field("speed", &SpawnSwarm::speed),
            schema::field("damage", &SpawnSwarm::damage),
            schema::field("radiusTiles", &SpawnSwarm::radiusTiles)
        );
    }
};

struct ClearSwarm {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.ClearSwarm";
    int mapId = 0;
    std::string kind;
    bool operator==(const ClearSwarm&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &ClearSwarm::mapId),
            schema::field("kind", &ClearSwarm::kind)
        );
    }
};

struct PhysicsImpulse {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.PhysicsImpulse";
    std::string entityId;
    float vx = 0.0f;
    float vy = 0.0f;
    bool operator==(const PhysicsImpulse&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("entityId", &PhysicsImpulse::entityId),
            schema::field("vx", &PhysicsImpulse::vx),
            schema::field("vy", &PhysicsImpulse::vy)
        );
    }
};

struct SpawnBulletPattern {
    static constexpr const char* kType = "com.morgana.domain.script.ScriptEffect.SpawnBulletPattern";
    int mapId = 0;
    std::string sourceEntityId = "world";
    bool isFromPlayer = false;
    int tileX = 0;
    int tileY = 0;
    float originPx = -1.0f;
    float originPy = -1.0f;
    std::string pattern = "radial";
    int count = 8;
    float angleDeg = 0.0f;
    float spreadDeg = 60.0f;
    int arms = 1;
    float spiralStepDeg = 15.0f;
    float speedPxPerTick = 6.0f;
    float speedStep = 0.0f;
    float rangePx = 320.0f;
    int spriteId = 1;
    int damage = 1;
    bool pierce = false;
    float accel = 0.0f;
    float turnRateDegPerTick = 0.0f;
    float waveAmp = 0.0f;
    float waveFreqRad = 0.0f;
    std::string homingTargetId;
    float homingTurnDegPerTick = 0.0f;
    float hitRadiusPx = 0.0f;
    std::string targetId;
    bool scaleWithSource = false;
    bool operator==(const SpawnBulletPattern&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("mapId", &SpawnBulletPattern::mapId),
            schema::field("sourceEntityId", &SpawnBulletPattern::sourceEntityId),
            schema::field("isFromPlayer", &SpawnBulletPattern::isFromPlayer),
            schema::field("tileX", &SpawnBulletPattern::tileX),
            schema::field("tileY", &SpawnBulletPattern::tileY),
            schema::field("originPx", &SpawnBulletPattern::originPx),
            schema::field("originPy", &SpawnBulletPattern::originPy),
            schema::field("pattern", &SpawnBulletPattern::pattern),
            schema::field("count", &SpawnBulletPattern::count),
            schema::field("angleDeg", &SpawnBulletPattern::angleDeg),
            schema::field("spreadDeg", &SpawnBulletPattern::spreadDeg),
            schema::field("arms", &SpawnBulletPattern::arms),
            schema::field("spiralStepDeg", &SpawnBulletPattern::spiralStepDeg),
            schema::field("speedPxPerTick", &SpawnBulletPattern::speedPxPerTick),
            schema::field("speedStep", &SpawnBulletPattern::speedStep),
            schema::field("rangePx", &SpawnBulletPattern::rangePx),
            schema::field("spriteId", &SpawnBulletPattern::spriteId),
            schema::field("damage", &SpawnBulletPattern::damage),
            schema::field("pierce", &SpawnBulletPattern::pierce),
            schema::field("accel", &SpawnBulletPattern::accel),
            schema::field("turnRateDegPerTick", &SpawnBulletPattern::turnRateDegPerTick),
            schema::field("waveAmp", &SpawnBulletPattern::waveAmp),
            schema::field("waveFreqRad", &SpawnBulletPattern::waveFreqRad),
            schema::field("homingTargetId", &SpawnBulletPattern::homingTargetId),
            schema::field("homingTurnDegPerTick", &SpawnBulletPattern::homingTurnDegPerTick),
            schema::field("hitRadiusPx", &SpawnBulletPattern::hitRadiusPx),
            schema::field("targetId", &SpawnBulletPattern::targetId),
            schema::field("scaleWithSource", &SpawnBulletPattern::scaleWithSource)
        );
    }
};

} // namespace morgana::domain::script::effect
