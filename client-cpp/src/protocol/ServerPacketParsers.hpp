#pragma once

#include "protocol/Packets.hpp"

namespace morgana::protocol::inline client_wire::detail {

inline WorldPosition parsePos(const nlohmann::json& jp) {
    WorldPosition pos;
    if (!jp.is_object()) return pos;
    pos.mapId = jp.value("mapId", 0);
    pos.tileX = jp.value("tileX", 0);
    pos.tileY = jp.value("tileY", 0);
    pos.direction = directionFromString(jp.value("direction", "DOWN"));
    pos.zLevel = jp.value("zLevel", 0);
    pos.altitudePx = jp.value("altitudePx", 0.0f);
    if (jp.contains("pixelX") && jp.contains("pixelY")) {
        pos.subPixel = true;
        pos.pixelX = jp.value("pixelX", 0.0f);
        pos.pixelY = jp.value("pixelY", 0.0f);
    } else {
        pos.subPixel = false;
        pos.pixelX = static_cast<float>(pos.tileX) * 32.0f;
        pos.pixelY = static_cast<float>(pos.tileY) * 32.0f;
    }
    return pos;
}

inline PaperdollLayer parseLayer(const nlohmann::json& jl) {
    PaperdollLayer l;
    l.slot = paperdollSlotFromString(jl.value("slot", "BODY"));
    l.spriteId = jl.value("spriteId", 0);
    if (jl.contains("tintHex") && jl["tintHex"].is_string()) {
        l.tintHex = jl["tintHex"].get<std::string>();
    }
    l.glow = jl.value("glow", false);
    if (jl.contains("hidesSlots") && jl["hidesSlots"].is_array()) {
        for (const auto& hs : jl["hidesSlots"]) {
            if (hs.is_string()) l.hidesSlots.push_back(paperdollSlotFromString(hs.get<std::string>()));
        }
    }
    return l;
}

inline PublicPlayerSnapshot parsePublicPlayer(const nlohmann::json& jp) {
    PublicPlayerSnapshot pl;
    pl.characterId = jp.value("characterId", "");
    pl.name = jp.value("name", "");
    pl.level = jp.value("level", 1);
    pl.spriteId = jp.value("spriteId", 1);
    if (jp.contains("position")) pl.position = parsePos(jp["position"]);
    if (jp.contains("vitals") && jp["vitals"].is_object() && jp["vitals"].contains("hp")) {
        const auto& hpv = jp["vitals"]["hp"];
        pl.hp = hpv.value("cur", hpv.value("current", 0));
        pl.maxHp = hpv.value("max", 0);
    }
    pl.isGhost = jp.value("isGhost", false);
    if (jp.contains("castingSpellId") && jp["castingSpellId"].is_number_integer()) {
        pl.castingSpellId = jp["castingSpellId"].get<int>();
    }
    pl.castTotalTicks = jp.value("castTotalTicks", 0);
    pl.castRemainingTicks = jp.value("castRemainingTicks", 0);
    if (jp.contains("paperdollLayers") && jp["paperdollLayers"].is_array()) {
        for (const auto& jl : jp["paperdollLayers"]) pl.paperdollLayers.push_back(parseLayer(jl));
    }
    return pl;
}

inline MapNpcInstance parseNpc(const nlohmann::json& jn) {
    MapNpcInstance n;
    n.instanceId = jn.value("instanceId", "");
    n.npcId = jn.value("npcId", 0);
    n.name = jn.value("displayName", "");
    if (n.name.empty()) n.name = jn.value("name", "");
    n.spriteId = jn.value("spriteId", 0);
    n.tileX = jn.value("tileX", 0);
    n.tileY = jn.value("tileY", 0);
    n.direction = directionFromString(jn.value("direction", "DOWN"));
    n.hp = jn.value("hp", 100);
    n.maxHp = jn.value("maxHp", 100);
    if (jn.contains("vitals") && jn["vitals"].is_object() && !jn["vitals"].empty()) {
        const auto& v = jn["vitals"];
        const nlohmann::json* lifeObj = nullptr;
        if (v.contains("hp") && v["hp"].is_object()) {
            lifeObj = &v["hp"];
        } else {
            for (const auto& [_, val] : v.items()) {
                if (val.is_object()) { lifeObj = &val; break; }
            }
        }
        if (lifeObj) {
            // The server leaves out a field holding its default (VitalState.cur/max default 0), so a missing
            // "cur" is a dead monster at 0, not the legacy fallback.
            n.hp = lifeObj->value("cur", lifeObj->value("current", 0));
            n.maxHp = lifeObj->value("max", 0);
        }
    }
    const long long respawnAt = jn.value("respawnAtTick", 0LL);
    n.alive = jn.contains("alive") ? jn.value("alive", true) : (n.hp > 0 && respawnAt == 0LL);
    n.subPixel = jn.value("subPixel", false);
    n.pixelX = jn.value("pixelX", 0.0f);
    n.pixelY = jn.value("pixelY", 0.0f);
    n.altitudePx = jn.value("altitudePx", 0.0f);
    if (jn.contains("scale") && jn["scale"].is_object()) n.levelBonus = jn["scale"].value("levelBonus", 0);
    if (jn.contains("ownerId") && jn["ownerId"].is_string()) n.ownerId = jn["ownerId"].get<std::string>();
    return n;
}

inline NpcMoved parseNpcMoved(const nlohmann::json& jn) {
    NpcMoved m;
    m.instanceId = jn.value("i", "");
    m.tileX = jn.value("x", 0);
    m.tileY = jn.value("y", 0);
    m.direction = directionFromString(jn.value("d", "DOWN"));
    m.subPixel = jn.value("s", false);
    m.pixelX = jn.value("px", 0.0f);
    m.pixelY = jn.value("py", 0.0f);
    m.altitudePx = jn.value("az", 0.0f);
    m.mapId = jn.value("m", 0);
    return m;
}

inline PlayerMoved parsePlayerMoved(const nlohmann::json& jp) {
    PlayerMoved m;
    m.characterId = jp.value("c", "");
    if (jp.contains("p")) m.position = parsePos(jp["p"]);
    m.mapId = jp.value("m", 0);
    return m;
}

inline GroundItem parseGroundItem(const nlohmann::json& jg) {
    GroundItem gi;
    gi.instanceId = jg.value("instanceId", "");
    gi.tileX = jg.value("tileX", 0);
    gi.tileY = jg.value("tileY", 0);
    if (jg.contains("stack") && jg["stack"].is_object()) {
        gi.itemId = jg["stack"].value("itemId", 0);
        gi.quantity = jg["stack"].value("amount", jg["stack"].value("quantity", 1));
    } else {
        gi.itemId = jg.value("itemId", 0);
        gi.quantity = jg.value("amount", jg.value("quantity", 1));
    }
    return gi;
}

inline MapProjectile parseProjectile(const nlohmann::json& jp) {
    MapProjectile pr;
    pr.projectileId = jp.value("projectileId", "");
    pr.tileX = jp.value("currentTileX", jp.value("tileX", 0));
    pr.tileY = jp.value("currentTileY", jp.value("tileY", 0));
    pr.spriteId = jp.value("spriteId", 0);
    pr.direction = directionFromString(jp.value("direction", "DOWN"));
    pr.free = jp.value("free", false);
    pr.px = jp.value("px", 0.0f);
    pr.py = jp.value("py", 0.0f);
    pr.vx = jp.value("vx", 0.0f);
    pr.vy = jp.value("vy", 0.0f);
    pr.remainingPixels = jp.value("remainingPixels", 0.0f);
    pr.isFromPlayer = jp.value("isFromPlayer", true);
    pr.accel = jp.value("accel", 0.0f);
    pr.turnRateRad = jp.value("turnRateRad", 0.0f);
    pr.waveAmp = jp.value("waveAmp", 0.0f);
    pr.waveFreq = jp.value("waveFreq", 0.0f);
    pr.ageTicks = static_cast<float>(jp.value("ageTicks", 0.0));
    pr.hitRadiusPx = jp.value("hitRadiusPx", 0.0f);
    return pr;
}

inline MapResourceState parseResource(const nlohmann::json& jr) {
    MapResourceState r;
    r.mapId = jr.value("mapId", 0);
    r.tileX = jr.value("tileX", 0);
    r.tileY = jr.value("tileY", 0);
    r.resourceId = jr.value("resourceId", 0);
    r.currentHealth = jr.value("currentHealth", 0);
    r.depleted = jr.value("depleted", false);
    return r;
}

inline HealthOrb parseOrb(const nlohmann::json& jo) {
    HealthOrb o;
    o.id = jo.value("id", "");
    o.x = jo.value("x", 0.0f);
    o.y = jo.value("y", 0.0f);
    o.healPercent = jo.value("healPercent", 0);
    return o;
}

inline WorldObject parseWorldObject(const nlohmann::json& jw) {
    WorldObject w;
    w.id = jw.value("id", "");
    w.kind = jw.value("kind", "");
    w.mapId = jw.value("mapId", 0);
    w.tileX = jw.value("tileX", 0);
    w.tileY = jw.value("tileY", 0);
    w.hp = jw.value("hp", 0);
    if (jw.contains("createdAtTick") && jw["createdAtTick"].is_number_integer()) w.createdAtTick = jw["createdAtTick"].get<long long>();
    if (jw.contains("data") && jw["data"].is_object()) {
        for (const auto& [key, value] : jw["data"].items()) {
            if (value.is_string()) w.data[key] = value.get<std::string>();
        }
    }
    return w;
}

bool decodeExtraServerPacket(const std::string& pkt, const nlohmann::json& j, ServerPacket& out);

} // namespace morgana::protocol::inline client_wire::detail
