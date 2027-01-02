#include "morgana/protocol/ServerPackets.hpp"
#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/protocol/PackedMap.hpp"

#include <stdexcept>
#include <string>
#include <variant>

namespace morgana::protocol {

namespace {

using namespace morgana::domain;
using nlohmann::json;

template <typename T>
json encVal(const T& v, bool omit) {
    return omit ? schema::toJsonOmitDefaults(v) : schema::toJson(v);
}

template <typename T>
void putF(json& o, const char* k, const T& v, const T& def, bool omit) {
    if (!omit || !(v == def)) o[k] = encVal(v, omit);
}

// Handles structs containing types without operator== (e.g. WorldContentCatalogDto -> ItemDefinition).
template <typename T>
void putFJsonEq(json& o, const char* k, const T& v, const T& def, bool omit) {
    if (!omit) {
        o[k] = schema::toJson(v);
        return;
    }
    json vj = schema::toJson(v);
    if (!(vj == schema::toJson(def))) o[k] = std::move(vj);
}

json encodeBuybackEntries(const std::vector<sim::ShopBuybackEntry>& entries, bool omit) {
    json arr = json::array();
    for (const auto& e : entries) {
        json item = json::object();
        item["stack"] = omit ? schema::toJsonOmitDefaults(e.stack) : schema::toJson(e.stack);
        if (!omit || e.price != 0) item["price"] = e.price;
        arr.push_back(std::move(item));
    }
    return arr;
}

std::vector<sim::ShopBuybackEntry> decodeBuybackEntries(const json& j) {
    if (!j.is_array()) throw std::runtime_error("Expected array for ShopBuyback.entries");
    std::vector<sim::ShopBuybackEntry> out;
    out.reserve(j.size());
    for (const auto& el : j) {
        sim::ShopBuybackEntry e;
        if (auto it = el.find("stack"); it != el.end()) e.stack = schema::fromJson<item::ItemStack>(*it);
        if (auto it = el.find("price"); it != el.end()) e.price = schema::fromJson<int>(*it);
        out.push_back(std::move(e));
    }
    return out;
}

template <typename T>
void putReq(json& o, const char* k, const T& v, bool omit) {
    o[k] = encVal(v, omit);
}

template <typename T>
void readReq(const json& j, const char* key, T& out) {
    auto it = j.find(key);
    if (it == j.end()) throw std::runtime_error(std::string("Missing required server packet field '") + key + "'");
    out = schema::fromJson<T>(*it);
}

template <typename T>
void readOpt(const json& j, const char* key, T& out) {
    auto it = j.find(key);
    if (it != j.end()) out = schema::fromJson<T>(*it);
}

template <typename T>
void readNullable(const json& j, const char* key, std::optional<T>& out) {
    auto it = j.find(key);
    if (it == j.end()) return;
    out = it->is_null() ? std::nullopt : std::optional<T>(schema::fromJson<T>(*it));
}

json encNpcMoved(const server_pkt::NpcMoved& p, bool omit) {
    server_pkt::NpcMoved d;
    json o = json::object();
    putReq(o, "i", p.instanceId, omit);
    putReq(o, "x", p.tileX, omit);
    putReq(o, "y", p.tileY, omit);
    putReq(o, "d", p.direction, omit);
    putF(o, "t", p.lastMoveTick, d.lastMoveTick, omit);
    putF(o, "s", p.subPixel, d.subPixel, omit);
    putF(o, "px", p.pixelX, d.pixelX, omit);
    putF(o, "py", p.pixelY, d.pixelY, omit);
    putF(o, "wx", p.wanderX, d.wanderX, omit);
    putF(o, "wy", p.wanderY, d.wanderY, omit);
    putF(o, "m", p.mapId, d.mapId, omit);
    putF(o, "az", p.altitudePx, d.altitudePx, omit);
    return o;
}

server_pkt::NpcMoved decNpcMoved(const json& j) {
    server_pkt::NpcMoved p;
    readReq(j, "i", p.instanceId); readReq(j, "x", p.tileX); readReq(j, "y", p.tileY); readReq(j, "d", p.direction);
    readOpt(j, "t", p.lastMoveTick); readOpt(j, "s", p.subPixel); readOpt(j, "px", p.pixelX); readOpt(j, "py", p.pixelY);
    readOpt(j, "wx", p.wanderX); readOpt(j, "wy", p.wanderY); readOpt(j, "m", p.mapId); readOpt(j, "az", p.altitudePx);
    return p;
}

json encPlayerMoved(const server_pkt::PlayerMoved& p, bool omit) {
    server_pkt::PlayerMoved d;
    json o = json::object();
    putReq(o, "c", p.characterId, omit);
    putReq(o, "p", p.position, omit);
    putF(o, "m", p.mapId, d.mapId, omit);
    return o;
}

server_pkt::PlayerMoved decPlayerMoved(const json& j) {
    server_pkt::PlayerMoved p;
    readReq(j, "c", p.characterId); readReq(j, "p", p.position); readOpt(j, "m", p.mapId);
    return p;
}

namespace sp = server_pkt;

json encodeServer(const sp::Unknown& p, bool omit) { json o = {{"pkt", p.kWireType}}; sp::Unknown d; putF(o, "rawType", p.rawType, d.rawType, omit); putF(o, "rawPayload", p.rawPayload, d.rawPayload, omit); return o; }
json encodeServer(const sp::AuthResult& p, bool omit) {
    sp::AuthResult d; json o = {{"pkt", p.kWireType}};
    putReq(o, "success", p.success, omit); putReq(o, "message", p.message, omit);
    putF(o, "character", p.character, d.character, omit); putFJsonEq(o, "catalog", p.catalog, d.catalog, omit);
    putF(o, "gameDefinition", p.gameDefinition, d.gameDefinition, omit);
    putF(o, "serverProtocolVersion", p.serverProtocolVersion, d.serverProtocolVersion, omit);
    putF(o, "disabledModules", p.disabledModules, d.disabledModules, omit);
    putF(o, "assetManifest", p.assetManifest, d.assetManifest, omit);
    putF(o, "assetBaseUrl", p.assetBaseUrl, d.assetBaseUrl, omit);
    putF(o, "resumeToken", p.resumeToken, d.resumeToken, omit);
    putF(o, "serverTick", p.serverTick, d.serverTick, omit);
    putF(o, "capabilities", p.capabilities, d.capabilities, omit);
    return o;
}
json encodeServer(const sp::SessionEnded& p, bool omit) { sp::SessionEnded d; json o = {{"pkt", p.kWireType}}; putReq(o, "reason", p.reason, omit); putF(o, "resumable", p.resumable, d.resumable, omit); return o; }
json encodeServer(const sp::Pong& p, bool omit) {
    sp::Pong d; json o = {{"pkt", p.kWireType}};
    putReq(o, "clientTimestampMs", p.clientTimestampMs, omit); putReq(o, "serverTick", p.serverTick, omit);
    putF(o, "healthy", p.healthy, d.healthy, omit); putF(o, "degradedSystems", p.degradedSystems, d.degradedSystems, omit);
    return o;
}
json encodeServer(const sp::RealmInfo& p, bool omit) { sp::RealmInfo d; json o = {{"pkt", p.kWireType}}; putReq(o, "gameId", p.gameId, omit); putReq(o, "gameName", p.gameName, omit); putF(o, "classes", p.classes, d.classes, omit); return o; }
json encodeServer(const sp::MapStateSnapshot& p, bool omit) {
    sp::MapStateSnapshot d; json o = {{"pkt", p.kWireType}};
    if (!omit || p.activeMap.has_value()) o["activeMap"] = p.activeMap.has_value() ? PackedMap::pack(*p.activeMap) : json(nullptr);
    if (!omit || !p.neighborMaps.empty()) {
        json nm = json::object();
        for (const auto& [id, m] : p.neighborMaps) nm[std::to_string(id)] = PackedMap::pack(m);
        o["neighborMaps"] = std::move(nm);
    }
    if (!omit || !p.mapRefs.empty()) o["mapRefs"] = schema::toJson(p.mapRefs);
    if (!omit || !p.neighborOffsets.empty()) o["neighborOffsets"] = schema::toJson(p.neighborOffsets);
    if (!omit || !p.players.empty()) o["players"] = schema::toJson(p.players);
    if (!omit || !p.npcs.empty()) o["npcs"] = schema::toJson(p.npcs);
    if (!omit || !p.groundItems.empty()) o["groundItems"] = schema::toJson(p.groundItems);
    if (!omit || !p.projectiles.empty()) o["projectiles"] = schema::toJson(p.projectiles);
    if (!omit || !p.resources.empty()) o["resources"] = schema::toJson(p.resources);
    if (!omit || !p.worldObjects.empty()) o["worldObjects"] = schema::toJson(p.worldObjects);
    putF(o, "serverTick", p.serverTick, d.serverTick, omit);
    return o;
}
json encodeServer(const sp::SeamView& p, bool omit) { json o = {{"pkt", p.kWireType}}; if (!omit || !p.maps.empty()) o["maps"] = schema::toJson(p.maps); return o; }
json encodeServer(const sp::CharacterSync& p, bool omit) { sp::CharacterSync d; json o = {{"pkt", p.kWireType}}; o["character"] = schema::toJson(p.character); putF(o, "ackMoveSeq", p.ackMoveSeq, d.ackMoveSeq, omit); putF(o, "xpToNext", p.xpToNext, d.xpToNext, omit); return o; }
json encodeServer(const sp::PlayerUpdated& p, bool /*omit*/) { json o = {{"pkt", p.kWireType}}; o["player"] = schema::toJson(p.player); return o; }
json encodeServer(const sp::PlayerLeftMap& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "characterId", p.characterId, omit); putReq(o, "mapId", p.mapId, omit); return o; }
json encodeServer(const sp::SpectateTarget& p, bool omit) { sp::SpectateTarget d; json o = {{"pkt", p.kWireType}}; putF(o, "characterId", p.characterId, d.characterId, omit); return o; }
json encodeServer(const sp::ScreenEffect& p, bool omit) {
    sp::ScreenEffect d; json o = {{"pkt", p.kWireType}};
    putReq(o, "kind", p.kind, omit); putF(o, "colorHex", p.colorHex, d.colorHex, omit);
    putF(o, "alpha", p.alpha, d.alpha, omit); putF(o, "durationTicks", p.durationTicks, d.durationTicks, omit);
    putF(o, "intensity", p.intensity, d.intensity, omit); putF(o, "hold", p.hold, d.hold, omit); return o;
}
json encodeServer(const sp::CameraCommand& p, bool omit) {
    sp::CameraCommand d; json o = {{"pkt", p.kWireType}};
    putReq(o, "mode", p.mode, omit); putF(o, "tileX", p.tileX, d.tileX, omit); putF(o, "tileY", p.tileY, d.tileY, omit);
    putF(o, "targetEntityId", p.targetEntityId, d.targetEntityId, omit); putF(o, "zoom", p.zoom, d.zoom, omit);
    putF(o, "durationTicks", p.durationTicks, d.durationTicks, omit); putF(o, "rail", p.rail, d.rail, omit); return o;
}
json encodeServer(const sp::TurnStateUpdate& p, bool omit) {
    sp::TurnStateUpdate d; json o = {{"pkt", p.kWireType}};
    putReq(o, "mapId", p.mapId, omit); putF(o, "active", p.active, d.active, omit); putF(o, "round", p.round, d.round, omit);
    putF(o, "phase", p.phase, d.phase, omit); putF(o, "activeParticipantId", p.activeParticipantId, d.activeParticipantId, omit);
    putF(o, "ticksRemaining", p.ticksRemaining, d.ticksRemaining, omit); return o;
}
json encodeServer(const sp::TileHighlights& p, bool omit) { sp::TileHighlights d; json o = {{"pkt", p.kWireType}}; putReq(o, "mapId", p.mapId, omit); putF(o, "group", p.group, d.group, omit); putF(o, "tiles", p.tiles, d.tiles, omit); return o; }
json encodeServer(const sp::NpcUpdated& p, bool /*omit*/) { json o = {{"pkt", p.kWireType}}; o["npc"] = schema::toJson(p.npc); return o; }
json encodeServer(const sp::NpcMoved& p, bool omit) { json o = encNpcMoved(p, omit); o["pkt"] = p.kWireType; return o; }
json encodeServer(const sp::PlayerMoved& p, bool omit) { json o = encPlayerMoved(p, omit); o["pkt"] = p.kWireType; return o; }
json encodeServer(const sp::EntityMoves& p, bool omit) {
    json o = {{"pkt", p.kWireType}};
    if (!omit || !p.npcs.empty()) {
        json arr = json::array();
        for (const auto& n : p.npcs) arr.push_back(encNpcMoved(n, omit));
        o["n"] = std::move(arr);
    }
    if (!omit || !p.players.empty()) {
        json arr = json::array();
        for (const auto& pl : p.players) arr.push_back(encPlayerMoved(pl, omit));
        o["p"] = std::move(arr);
    }
    return o;
}
json encodeServer(const sp::GroundItemsUpdated& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "mapId", p.mapId, omit); putReq(o, "items", p.items, omit); return o; }
json encodeServer(const sp::HealthOrbsUpdated& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "mapId", p.mapId, omit); putReq(o, "orbs", p.orbs, omit); return o; }
json encodeServer(const sp::ProjectilesDelta& p, bool omit) { sp::ProjectilesDelta d; json o = {{"pkt", p.kWireType}}; putReq(o, "mapId", p.mapId, omit); putF(o, "upserted", p.upserted, d.upserted, omit); putF(o, "removedIds", p.removedIds, d.removedIds, omit); return o; }
json encodeServer(const sp::ProjectilesUpdated& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "mapId", p.mapId, omit); putReq(o, "projectiles", p.projectiles, omit); return o; }
json encodeServer(const sp::WorldObjectsUpdated& p, bool omit) { sp::WorldObjectsUpdated d; json o = {{"pkt", p.kWireType}}; putReq(o, "mapId", p.mapId, omit); putF(o, "upserted", p.upserted, d.upserted, omit); putF(o, "removedIds", p.removedIds, d.removedIds, omit); return o; }
json encodeServer(const sp::MapTilesChanged& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "mapId", p.mapId, omit); putReq(o, "changes", p.changes, omit); return o; }
json encodeServer(const sp::ResourceNodeUpdated& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "resource", p.resource, omit); return o; }
json encodeServer(const sp::ChatBroadcast& p, bool omit) {
    sp::ChatBroadcast d; json o = {{"pkt", p.kWireType}};
    putReq(o, "channel", p.channel, omit); putF(o, "senderEntityId", p.senderEntityId, d.senderEntityId, omit);
    putReq(o, "senderName", p.senderName, omit); putReq(o, "message", p.message, omit);
    putF(o, "showOverheadBubble", p.showOverheadBubble, d.showOverheadBubble, omit);
    putF(o, "colorHex", p.colorHex, std::string(chatChannelColorHex(p.channel)), omit);
    putF(o, "style", p.style, d.style, omit); putF(o, "notice", p.notice, d.notice, omit);
    return o;
}
json encodeServer(const sp::FloatingText& p, bool omit) {
    sp::FloatingText d; json o = {{"pkt", p.kWireType}};
    putReq(o, "mapId", p.mapId, omit); putReq(o, "tileX", p.tileX, omit); putReq(o, "tileY", p.tileY, omit);
    putReq(o, "text", p.text, omit); putF(o, "category", p.category, d.category, omit);
    putF(o, "colorHex", p.colorHex, std::string(floatingTextColorHex(p.category)), omit);
    return o;
}
json encodeServer(const sp::Momentum& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "momentum", p.momentum, omit); putReq(o, "empoweredTicks", p.empoweredTicks, omit); return o; }
json encodeServer(const sp::SkillEffect& p, bool omit) {
    sp::SkillEffect d; json o = {{"pkt", p.kWireType}};
    putReq(o, "mapId", p.mapId, omit); putReq(o, "effect", p.effect, omit);
    putReq(o, "fromX", p.fromX, omit); putReq(o, "fromY", p.fromY, omit); putReq(o, "toX", p.toX, omit); putReq(o, "toY", p.toY, omit);
    putF(o, "radius", p.radius, d.radius, omit); putF(o, "delayTicks", p.delayTicks, d.delayTicks, omit);
    putF(o, "spanTicks", p.spanTicks, d.spanTicks, omit); putF(o, "sourceId", p.sourceId, d.sourceId, omit); return o;
}
json encodeServer(const sp::TriggerAnimation& p, bool omit) {
    sp::TriggerAnimation d; json o = {{"pkt", p.kWireType}};
    putReq(o, "mapId", p.mapId, omit); putReq(o, "tileX", p.tileX, omit); putReq(o, "tileY", p.tileY, omit);
    putReq(o, "animationId", p.animationId, omit); putF(o, "soundId", p.soundId, d.soundId, omit);
    putF(o, "casterEntityId", p.casterEntityId, d.casterEntityId, omit); putF(o, "spellId", p.spellId, d.spellId, omit); return o;
}
json encodeServer(const sp::OpenUiWindow& p, bool omit) {
    sp::OpenUiWindow d; json o = {{"pkt", p.kWireType}};
    putReq(o, "windowType", p.windowType, omit); putF(o, "shopId", p.shopId, d.shopId, omit);
    putF(o, "stationType", p.stationType, d.stationType, omit); putF(o, "eventId", p.eventId, d.eventId, omit);
    putF(o, "speakerName", p.speakerName, d.speakerName, omit); putF(o, "dialogueText", p.dialogueText, d.dialogueText, omit);
    putF(o, "choiceLabels", p.choiceLabels, d.choiceLabels, omit); return o;
}
json encodeServer(const sp::CharacterList& p, bool omit) {
    sp::CharacterList d; json o = {{"pkt", p.kWireType}};
    putReq(o, "characters", p.characters, omit); putReq(o, "maxCharacters", p.maxCharacters, omit);
    putF(o, "classes", p.classes, d.classes, omit); putF(o, "message", p.message, d.message, omit);
    putF(o, "appearance", p.appearance, d.appearance, omit); putF(o, "gameName", p.gameName, d.gameName, omit);
    putF(o, "sprites", p.sprites, d.sprites, omit); putF(o, "assetManifest", p.assetManifest, d.assetManifest, omit);
    putF(o, "assetBaseUrl", p.assetBaseUrl, d.assetBaseUrl, omit); putF(o, "assetBatch", p.assetBatch, d.assetBatch, omit);
    putF(o, "uiSkin", p.uiSkin, d.uiSkin, omit); return o;
}
json encodeServer(const sp::Tip& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "id", p.id, omit); putReq(o, "title", p.title, omit); putReq(o, "text", p.text, omit); return o; }
json encodeServer(const sp::PluginMessage& p, bool omit) { sp::PluginMessage d; json o = {{"pkt", p.kWireType}}; putReq(o, "channel", p.channel, omit); putF(o, "payload", p.payload, d.payload, omit); return o; }
json encodeServer(const sp::PluginWindow& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "window", p.window, omit); return o; }
json encodeServer(const sp::PluginWindowClose& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "windowId", p.windowId, omit); return o; }
json encodeServer(const sp::PlaySound& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "soundId", p.soundId, omit); return o; }
json encodeServer(const sp::PlayMusic& p, bool omit) { sp::PlayMusic d; json o = {{"pkt", p.kWireType}}; putReq(o, "trackId", p.trackId, omit); putF(o, "fadeMs", p.fadeMs, d.fadeMs, omit); putF(o, "restoreDefault", p.restoreDefault, d.restoreDefault, omit); return o; }
json encodeServer(const sp::PlayAmbient& p, bool omit) { sp::PlayAmbient d; json o = {{"pkt", p.kWireType}}; putReq(o, "trackId", p.trackId, omit); putF(o, "fadeMs", p.fadeMs, d.fadeMs, omit); putF(o, "restoreDefault", p.restoreDefault, d.restoreDefault, omit); return o; }
json encodeServer(const sp::SpellCooldown& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "spellId", p.spellId, omit); putReq(o, "durationTicks", p.durationTicks, omit); return o; }
json encodeServer(const sp::ActionSkillCooldown& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "skillId", p.skillId, omit); putReq(o, "durationTicks", p.durationTicks, omit); return o; }
json encodeServer(const sp::OfflineTrainingReport& p, bool omit) {
    json o = {{"pkt", p.kWireType}};
    putReq(o, "minutesTrained", p.minutesTrained, omit); putReq(o, "focusKind", p.focusKind, omit);
    putReq(o, "focusId", p.focusId, omit); putReq(o, "focusName", p.focusName, omit);
    putReq(o, "hitsAwarded", p.hitsAwarded, omit); putReq(o, "startLevel", p.startLevel, omit);
    putReq(o, "endLevel", p.endLevel, omit); putReq(o, "remainingFuelSeconds", p.remainingFuelSeconds, omit); return o;
}
json encodeServer(const sp::ShowPicture& p, bool omit) { sp::ShowPicture d; json o = {{"pkt", p.kWireType}}; putReq(o, "pictureId", p.pictureId, omit); putF(o, "title", p.title, d.title, omit); putF(o, "durationTicks", p.durationTicks, d.durationTicks, omit); return o; }
json encodeServer(const sp::TextInputPrompt& p, bool omit) {
    sp::TextInputPrompt d; json o = {{"pkt", p.kWireType}};
    putReq(o, "eventId", p.eventId, omit); putReq(o, "prompt", p.prompt, omit);
    putF(o, "isNumeric", p.isNumeric, d.isNumeric, omit); putF(o, "defaultValue", p.defaultValue, d.defaultValue, omit);
    putF(o, "maxLength", p.maxLength, d.maxLength, omit); return o;
}
json encodeServer(const sp::TradeUpdated& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "session", p.session, omit); return o; }
json encodeServer(const sp::PartyUpdated& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "party", p.party, omit); return o; }
json encodeServer(const sp::GuildUpdated& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "guild", p.guild, omit); return o; }
json encodeServer(const sp::BossTelegraph& p, bool omit) {
    sp::BossTelegraph d; json o = {{"pkt", p.kWireType}};
    putReq(o, "mapId", p.mapId, omit); putReq(o, "centerX", p.centerX, omit); putReq(o, "centerY", p.centerY, omit);
    putReq(o, "radius", p.radius, omit); putReq(o, "windUpTicks", p.windUpTicks, omit); putF(o, "label", p.label, d.label, omit); return o;
}
json encodeServer(const sp::StallViewed& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "view", p.view, omit); return o; }
json encodeServer(const sp::QuestGuides& p, bool omit) { sp::QuestGuides d; json o = {{"pkt", p.kWireType}}; putReq(o, "guides", p.guides, omit); putF(o, "npcMarkers", p.npcMarkers, d.npcMarkers, omit); return o; }
json encodeServer(const sp::Exploration& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "maps", p.maps, omit); return o; }
json encodeServer(const sp::WorldMapDetail& p, bool omit) { sp::WorldMapDetail d; json o = {{"pkt", p.kWireType}}; putReq(o, "maps", p.maps, omit); putF(o, "overview", p.overview, d.overview, omit); return o; }
json encodeServer(const sp::ExplorationUpdate& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "map", p.map, omit); return o; }
json encodeServer(const sp::GuildRoster& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "members", p.members, omit); return o; }
json encodeServer(const sp::ShopBuyback& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "shopId", p.shopId, omit); o["entries"] = encodeBuybackEntries(p.entries, omit); return o; }
json encodeServer(const sp::IgnoreList& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "names", p.names, omit); return o; }
json encodeServer(const sp::MarketListings& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "listings", p.listings, omit); return o; }
json encodeServer(const sp::FriendList& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "friends", p.friends, omit); return o; }
json encodeServer(const sp::MailInbox& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "messages", p.messages, omit); return o; }
json encodeServer(const sp::MapDefinitionUpdated& p, bool) { return {{"pkt", p.kWireType}, {"map", PackedMap::pack(p.map)}}; }
json encodeServer(const sp::ContentCatalogUpdated& p, bool omit) {
    sp::ContentCatalogUpdated d; json o = {{"pkt", p.kWireType}};
    o["catalog"] = schema::toJson(p.catalog); putF(o, "summaryMessage", p.summaryMessage, d.summaryMessage, omit); return o;
}
json encodeServer(const sp::GameArtUpdated& p, bool omit) {
    sp::GameArtUpdated d; json o = {{"pkt", p.kWireType}};
    putReq(o, "entry", p.entry, omit); putReq(o, "manifest", p.manifest, omit); putF(o, "pngBase64", p.pngBase64, d.pngBase64, omit); return o;
}
json encodeServer(const sp::SwarmSnapshotPacket& p, bool omit) { json o = {{"pkt", p.kWireType}}; putReq(o, "mapId", p.mapId, omit); putReq(o, "entities", p.entities, omit); return o; }

} // namespace

json serverPacketToJson(const ServerPacket& packet, bool omitDefaults) {
    return std::visit([omitDefaults](const auto& p) { return encodeServer(p, omitDefaults); }, packet);
}

ServerPacket serverPacketFromJson(const json& j) {
    if (!j.is_object()) throw std::runtime_error("Expected JSON object for ServerPacket");
    auto it = j.find("pkt");
    if (it == j.end() || !it->is_string()) {
        return sp::Unknown{"unknown", j.dump()};
    }
    const std::string t = it->get<std::string>();

    if (t == sp::Unknown::kWireType) { sp::Unknown p; readOpt(j, "rawType", p.rawType); readOpt(j, "rawPayload", p.rawPayload); return p; }
    if (t == sp::AuthResult::kWireType) {
        sp::AuthResult p; readReq(j, "success", p.success); readReq(j, "message", p.message);
        readNullable(j, "character", p.character); readNullable(j, "catalog", p.catalog);
        readNullable(j, "gameDefinition", p.gameDefinition); readOpt(j, "serverProtocolVersion", p.serverProtocolVersion);
        readOpt(j, "disabledModules", p.disabledModules); readNullable(j, "assetManifest", p.assetManifest);
        readNullable(j, "assetBaseUrl", p.assetBaseUrl); readNullable(j, "resumeToken", p.resumeToken);
        readOpt(j, "serverTick", p.serverTick); readOpt(j, "capabilities", p.capabilities); return p;
    }
    if (t == sp::SessionEnded::kWireType) { sp::SessionEnded p; readReq(j, "reason", p.reason); readOpt(j, "resumable", p.resumable); return p; }
    if (t == sp::Pong::kWireType) { sp::Pong p; readReq(j, "clientTimestampMs", p.clientTimestampMs); readReq(j, "serverTick", p.serverTick); readOpt(j, "healthy", p.healthy); readOpt(j, "degradedSystems", p.degradedSystems); return p; }
    if (t == sp::RealmInfo::kWireType) { sp::RealmInfo p; readReq(j, "gameId", p.gameId); readReq(j, "gameName", p.gameName); readOpt(j, "classes", p.classes); return p; }
    if (t == sp::MapStateSnapshot::kWireType) {
        sp::MapStateSnapshot p;
        auto amit = j.find("activeMap");
        if (amit != j.end() && !amit->is_null()) p.activeMap = PackedMap::unpack(*amit);
        auto nmit = j.find("neighborMaps");
        if (nmit != j.end() && nmit->is_object()) {
            for (auto kv = nmit->begin(); kv != nmit->end(); ++kv) {
                p.neighborMaps.emplace(std::stoi(kv.key()), PackedMap::unpack(kv.value()));
            }
        }
        readOpt(j, "mapRefs", p.mapRefs); readOpt(j, "neighborOffsets", p.neighborOffsets);
        readOpt(j, "players", p.players); readOpt(j, "npcs", p.npcs); readOpt(j, "groundItems", p.groundItems);
        readOpt(j, "projectiles", p.projectiles); readOpt(j, "resources", p.resources);
        readOpt(j, "worldObjects", p.worldObjects); readOpt(j, "serverTick", p.serverTick); return p;
    }
    if (t == sp::SeamView::kWireType) { sp::SeamView p; readOpt(j, "maps", p.maps); return p; }
    if (t == sp::CharacterSync::kWireType) { sp::CharacterSync p; readReq(j, "character", p.character); readOpt(j, "ackMoveSeq", p.ackMoveSeq); readNullable(j, "xpToNext", p.xpToNext); return p; }
    if (t == sp::PlayerUpdated::kWireType) { sp::PlayerUpdated p; readReq(j, "player", p.player); return p; }
    if (t == sp::PlayerLeftMap::kWireType) { sp::PlayerLeftMap p; readReq(j, "characterId", p.characterId); readReq(j, "mapId", p.mapId); return p; }
    if (t == sp::SpectateTarget::kWireType) { sp::SpectateTarget p; readNullable(j, "characterId", p.characterId); return p; }
    if (t == sp::ScreenEffect::kWireType) {
        sp::ScreenEffect p; readReq(j, "kind", p.kind); readOpt(j, "colorHex", p.colorHex);
        readOpt(j, "alpha", p.alpha); readOpt(j, "durationTicks", p.durationTicks);
        readOpt(j, "intensity", p.intensity); readOpt(j, "hold", p.hold); return p;
    }
    if (t == sp::CameraCommand::kWireType) {
        sp::CameraCommand p; readReq(j, "mode", p.mode); readOpt(j, "tileX", p.tileX); readOpt(j, "tileY", p.tileY);
        readOpt(j, "targetEntityId", p.targetEntityId); readOpt(j, "zoom", p.zoom);
        readOpt(j, "durationTicks", p.durationTicks); readOpt(j, "rail", p.rail); return p;
    }
    if (t == sp::TurnStateUpdate::kWireType) {
        sp::TurnStateUpdate p; readReq(j, "mapId", p.mapId); readOpt(j, "active", p.active); readOpt(j, "round", p.round);
        readOpt(j, "phase", p.phase); readOpt(j, "activeParticipantId", p.activeParticipantId);
        readOpt(j, "ticksRemaining", p.ticksRemaining); return p;
    }
    if (t == sp::TileHighlights::kWireType) { sp::TileHighlights p; readReq(j, "mapId", p.mapId); readOpt(j, "group", p.group); readOpt(j, "tiles", p.tiles); return p; }
    if (t == sp::NpcUpdated::kWireType) { sp::NpcUpdated p; readReq(j, "npc", p.npc); return p; }
    if (t == sp::NpcMoved::kWireType) return decNpcMoved(j);
    if (t == sp::PlayerMoved::kWireType) return decPlayerMoved(j);
    if (t == sp::EntityMoves::kWireType) {
        sp::EntityMoves p;
        auto nit = j.find("n");
        if (nit != j.end() && nit->is_array()) { for (const auto& el : *nit) p.npcs.push_back(decNpcMoved(el)); }
        auto pit = j.find("p");
        if (pit != j.end() && pit->is_array()) { for (const auto& el : *pit) p.players.push_back(decPlayerMoved(el)); }
        return p;
    }
    if (t == sp::GroundItemsUpdated::kWireType) { sp::GroundItemsUpdated p; readReq(j, "mapId", p.mapId); readReq(j, "items", p.items); return p; }
    if (t == sp::HealthOrbsUpdated::kWireType) { sp::HealthOrbsUpdated p; readReq(j, "mapId", p.mapId); readReq(j, "orbs", p.orbs); return p; }
    if (t == sp::ProjectilesDelta::kWireType) { sp::ProjectilesDelta p; readReq(j, "mapId", p.mapId); readOpt(j, "upserted", p.upserted); readOpt(j, "removedIds", p.removedIds); return p; }
    if (t == sp::ProjectilesUpdated::kWireType) { sp::ProjectilesUpdated p; readReq(j, "mapId", p.mapId); readReq(j, "projectiles", p.projectiles); return p; }
    if (t == sp::WorldObjectsUpdated::kWireType) { sp::WorldObjectsUpdated p; readReq(j, "mapId", p.mapId); readOpt(j, "upserted", p.upserted); readOpt(j, "removedIds", p.removedIds); return p; }
    if (t == sp::MapTilesChanged::kWireType) { sp::MapTilesChanged p; readReq(j, "mapId", p.mapId); readReq(j, "changes", p.changes); return p; }
    if (t == sp::ResourceNodeUpdated::kWireType) { sp::ResourceNodeUpdated p; readReq(j, "resource", p.resource); return p; }
    if (t == sp::ChatBroadcast::kWireType) {
        sp::ChatBroadcast p; readReq(j, "channel", p.channel); readOpt(j, "senderEntityId", p.senderEntityId);
        readReq(j, "senderName", p.senderName); readReq(j, "message", p.message);
        readOpt(j, "showOverheadBubble", p.showOverheadBubble);
        p.colorHex = std::string(chatChannelColorHex(p.channel));
        readOpt(j, "colorHex", p.colorHex);
        readOpt(j, "style", p.style); readNullable(j, "notice", p.notice); return p;
    }
    if (t == sp::FloatingText::kWireType) {
        sp::FloatingText p; readReq(j, "mapId", p.mapId); readReq(j, "tileX", p.tileX); readReq(j, "tileY", p.tileY);
        readReq(j, "text", p.text); readOpt(j, "category", p.category);
        p.colorHex = std::string(floatingTextColorHex(p.category));
        readOpt(j, "colorHex", p.colorHex); return p;
    }
    if (t == sp::Momentum::kWireType) { sp::Momentum p; readReq(j, "momentum", p.momentum); readReq(j, "empoweredTicks", p.empoweredTicks); return p; }
    if (t == sp::SkillEffect::kWireType) {
        sp::SkillEffect p; readReq(j, "mapId", p.mapId); readReq(j, "effect", p.effect);
        readReq(j, "fromX", p.fromX); readReq(j, "fromY", p.fromY); readReq(j, "toX", p.toX); readReq(j, "toY", p.toY);
        readOpt(j, "radius", p.radius); readOpt(j, "delayTicks", p.delayTicks);
        readOpt(j, "spanTicks", p.spanTicks); readOpt(j, "sourceId", p.sourceId); return p;
    }
    if (t == sp::TriggerAnimation::kWireType) {
        sp::TriggerAnimation p; readReq(j, "mapId", p.mapId); readReq(j, "tileX", p.tileX); readReq(j, "tileY", p.tileY);
        readReq(j, "animationId", p.animationId); readOpt(j, "soundId", p.soundId);
        readOpt(j, "casterEntityId", p.casterEntityId); readOpt(j, "spellId", p.spellId); return p;
    }
    if (t == sp::OpenUiWindow::kWireType) {
        sp::OpenUiWindow p; readReq(j, "windowType", p.windowType); readOpt(j, "shopId", p.shopId);
        readOpt(j, "stationType", p.stationType); readOpt(j, "eventId", p.eventId);
        readOpt(j, "speakerName", p.speakerName); readOpt(j, "dialogueText", p.dialogueText);
        readOpt(j, "choiceLabels", p.choiceLabels); return p;
    }
    if (t == sp::CharacterList::kWireType) {
        sp::CharacterList p; readReq(j, "characters", p.characters); readReq(j, "maxCharacters", p.maxCharacters);
        readOpt(j, "classes", p.classes); readOpt(j, "message", p.message); readNullable(j, "appearance", p.appearance);
        readOpt(j, "gameName", p.gameName); readNullable(j, "sprites", p.sprites);
        readNullable(j, "assetManifest", p.assetManifest); readNullable(j, "assetBaseUrl", p.assetBaseUrl);
        readOpt(j, "assetBatch", p.assetBatch); readOpt(j, "uiSkin", p.uiSkin); return p;
    }
    if (t == sp::Tip::kWireType) { sp::Tip p; readReq(j, "id", p.id); readReq(j, "title", p.title); readReq(j, "text", p.text); return p; }
    if (t == sp::PluginMessage::kWireType) { sp::PluginMessage p; readReq(j, "channel", p.channel); readOpt(j, "payload", p.payload); return p; }
    if (t == sp::PluginWindow::kWireType) { sp::PluginWindow p; readReq(j, "window", p.window); return p; }
    if (t == sp::PluginWindowClose::kWireType) { sp::PluginWindowClose p; readReq(j, "windowId", p.windowId); return p; }
    if (t == sp::PlaySound::kWireType) { sp::PlaySound p; readReq(j, "soundId", p.soundId); return p; }
    if (t == sp::PlayMusic::kWireType) { sp::PlayMusic p; readReq(j, "trackId", p.trackId); readOpt(j, "fadeMs", p.fadeMs); readOpt(j, "restoreDefault", p.restoreDefault); return p; }
    if (t == sp::PlayAmbient::kWireType) { sp::PlayAmbient p; readReq(j, "trackId", p.trackId); readOpt(j, "fadeMs", p.fadeMs); readOpt(j, "restoreDefault", p.restoreDefault); return p; }
    if (t == sp::SpellCooldown::kWireType) { sp::SpellCooldown p; readReq(j, "spellId", p.spellId); readReq(j, "durationTicks", p.durationTicks); return p; }
    if (t == sp::ActionSkillCooldown::kWireType) { sp::ActionSkillCooldown p; readReq(j, "skillId", p.skillId); readReq(j, "durationTicks", p.durationTicks); return p; }
    if (t == sp::OfflineTrainingReport::kWireType) {
        sp::OfflineTrainingReport p; readReq(j, "minutesTrained", p.minutesTrained); readReq(j, "focusKind", p.focusKind);
        readReq(j, "focusId", p.focusId); readReq(j, "focusName", p.focusName); readReq(j, "hitsAwarded", p.hitsAwarded);
        readReq(j, "startLevel", p.startLevel); readReq(j, "endLevel", p.endLevel);
        readReq(j, "remainingFuelSeconds", p.remainingFuelSeconds); return p;
    }
    if (t == sp::ShowPicture::kWireType) { sp::ShowPicture p; readReq(j, "pictureId", p.pictureId); readOpt(j, "title", p.title); readOpt(j, "durationTicks", p.durationTicks); return p; }
    if (t == sp::TextInputPrompt::kWireType) {
        sp::TextInputPrompt p; readReq(j, "eventId", p.eventId); readReq(j, "prompt", p.prompt);
        readOpt(j, "isNumeric", p.isNumeric); readOpt(j, "defaultValue", p.defaultValue);
        readOpt(j, "maxLength", p.maxLength); return p;
    }
    if (t == sp::TradeUpdated::kWireType) { sp::TradeUpdated p; readNullable(j, "session", p.session); return p; }
    if (t == sp::PartyUpdated::kWireType) { sp::PartyUpdated p; readNullable(j, "party", p.party); return p; }
    if (t == sp::GuildUpdated::kWireType) { sp::GuildUpdated p; readNullable(j, "guild", p.guild); return p; }
    if (t == sp::BossTelegraph::kWireType) {
        sp::BossTelegraph p; readReq(j, "mapId", p.mapId); readReq(j, "centerX", p.centerX); readReq(j, "centerY", p.centerY);
        readReq(j, "radius", p.radius); readReq(j, "windUpTicks", p.windUpTicks); readOpt(j, "label", p.label); return p;
    }
    if (t == sp::StallViewed::kWireType) { sp::StallViewed p; readReq(j, "view", p.view); return p; }
    if (t == sp::QuestGuides::kWireType) { sp::QuestGuides p; readReq(j, "guides", p.guides); readOpt(j, "npcMarkers", p.npcMarkers); return p; }
    if (t == sp::Exploration::kWireType) { sp::Exploration p; readReq(j, "maps", p.maps); return p; }
    if (t == sp::WorldMapDetail::kWireType) { sp::WorldMapDetail p; readReq(j, "maps", p.maps); readOpt(j, "overview", p.overview); return p; }
    if (t == sp::ExplorationUpdate::kWireType) { sp::ExplorationUpdate p; readReq(j, "map", p.map); return p; }
    if (t == sp::GuildRoster::kWireType) { sp::GuildRoster p; readReq(j, "members", p.members); return p; }
    if (t == sp::ShopBuyback::kWireType) {
        sp::ShopBuyback p; readReq(j, "shopId", p.shopId);
        auto eit = j.find("entries");
        if (eit == j.end()) throw std::runtime_error("Missing required server packet field 'entries'");
        p.entries = decodeBuybackEntries(*eit);
        return p;
    }
    if (t == sp::IgnoreList::kWireType) { sp::IgnoreList p; readReq(j, "names", p.names); return p; }
    if (t == sp::MarketListings::kWireType) { sp::MarketListings p; readReq(j, "listings", p.listings); return p; }
    if (t == sp::FriendList::kWireType) { sp::FriendList p; readReq(j, "friends", p.friends); return p; }
    if (t == sp::MailInbox::kWireType) { sp::MailInbox p; readReq(j, "messages", p.messages); return p; }
    if (t == sp::MapDefinitionUpdated::kWireType) {
        auto mit = j.find("map");
        if (mit == j.end()) throw std::runtime_error("Missing required server packet field 'map'");
        return sp::MapDefinitionUpdated{PackedMap::unpack(*mit)};
    }
    if (t == sp::ContentCatalogUpdated::kWireType) { sp::ContentCatalogUpdated p; readReq(j, "catalog", p.catalog); readOpt(j, "summaryMessage", p.summaryMessage); return p; }
    if (t == sp::GameArtUpdated::kWireType) { sp::GameArtUpdated p; readReq(j, "entry", p.entry); readReq(j, "manifest", p.manifest); readOpt(j, "pngBase64", p.pngBase64); return p; }
    if (t == sp::SwarmSnapshotPacket::kWireType) { sp::SwarmSnapshotPacket p; readReq(j, "mapId", p.mapId); readReq(j, "entities", p.entities); return p; }

    return sp::Unknown{t, j.dump()};
}

} // namespace morgana::protocol
