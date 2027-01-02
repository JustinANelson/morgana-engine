#include "LuaBindingHelpers.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace morgana::script {

namespace {

using namespace domain::script;
namespace se = domain::script::effect;

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

bool isBlank(std::string_view s) noexcept {
    for (char c : s) {
        if (!std::isspace(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

domain::spatial::Direction parseDir(std::string_view s) noexcept {
    for (auto d : domain::spatial::kAllDirections) {
        if (equalsIgnoreCase(domain::spatial::directionName(d), s)) return d;
    }
    return domain::spatial::Direction::DOWN;
}

int wFriendship(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1) || detail::isNilOrNone(L, 2)) {
            lua_pushnil(L);
            return 1;
        }
        auto f = ctx->worldView->friendship(detail::checkStr(L, 1), detail::checkInt(L, 2));
        if (!f.has_value()) { lua_pushnil(L); return 1; }
        lua_newtable(L);
        detail::setInt(L, "npc_id", f->npcId);
        detail::setInt(L, "points", f->points);
        detail::setInt(L, "hearts", f->hearts);
        detail::setInt(L, "max_hearts", f->maxHearts);
        detail::setInt(L, "points_per_heart", f->pointsPerHeart);
        detail::setBool(L, "talked_today", f->talkedToday);
        detail::setInt(L, "gifts_today", f->giftsToday);
        detail::setInt(L, "gifts_this_week", f->giftsThisWeek);
        detail::setBool(L, "can_gift", !f->giftRefusal.has_value());
        if (f->giftRefusal.has_value()) detail::setStr(L, "gift_refusal", *f->giftRefusal);
        detail::setBool(L, "birthday_today", f->birthdayToday);
        return 1;
    });
}

int wGiftPreview(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1) ||
            detail::isNilOrNone(L, 2) || detail::isNilOrNone(L, 3)) {
            lua_pushnil(L);
            return 1;
        }
        auto p = ctx->worldView->giftPreview(
            detail::checkStr(L, 1), detail::checkInt(L, 2), detail::checkInt(L, 3)
        );
        if (!p.has_value()) { lua_pushnil(L); return 1; }
        lua_newtable(L);
        detail::setBool(L, "allowed", p->allowed);
        if (!p->reason.empty()) detail::setStr(L, "reason", p->reason);
        detail::setStr(L, "taste", p->taste);
        detail::setInt(L, "points", p->points);
        detail::setBool(L, "birthday", p->birthday);
        detail::setInt(L, "hearts_before", p->heartsBefore);
        detail::setInt(L, "hearts_after", p->heartsAfter);
        return 1;
    });
}

int wNpcSchedule(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        auto s = ctx->worldView->npcSchedule(detail::checkInt(L, 1));
        if (!s.has_value()) { lua_pushnil(L); return 1; }
        lua_newtable(L);
        detail::setInt(L, "npc_id", s->npcId);
        detail::setStr(L, "at", s->stopAt);
        detail::setInt(L, "stop_map_id", s->stopMapId);
        detail::setInt(L, "stop_x", s->stopX);
        detail::setInt(L, "stop_y", s->stopY);
        if (s->instanceId.has_value()) detail::setStr(L, "instance_id", *s->instanceId);
        if (s->mapId.has_value()) detail::setInt(L, "map_id", *s->mapId);
        if (s->x.has_value()) detail::setInt(L, "x", *s->x);
        if (s->y.has_value()) detail::setInt(L, "y", *s->y);
        return 1;
    });
}

int wFlag(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        auto on = ctx->worldView->worldFlag(detail::checkStr(L, 1));
        if (!on.has_value()) { lua_pushnil(L); return 1; }
        lua_pushboolean(L, *on ? 1 : 0);
        return 1;
    });
}

int wSetFlag(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1)) return 0;
        const bool on = detail::isNilOrNone(L, 2) ? true : (lua_toboolean(L, 2) != 0);
        ctx->effectsOut->emplace_back(se::SetWorldFlag{detail::checkStr(L, 1), on});
        return 0;
    });
}

int wGiveGift(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1) ||
            detail::isNilOrNone(L, 2) || detail::isNilOrNone(L, 3)) return 0;
        ctx->effectsOut->emplace_back(se::GiveGift{
            detail::checkStr(L, 1), detail::checkInt(L, 2), detail::checkInt(L, 3)
        });
        return 0;
    });
}

int wAddFriendship(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1) ||
            detail::isNilOrNone(L, 2) || detail::isNilOrNone(L, 3)) return 0;
        ctx->effectsOut->emplace_back(se::AddFriendship{
            detail::checkStr(L, 1), detail::checkInt(L, 2), detail::checkInt(L, 3)
        });
        return 0;
    });
}

int wOpenShop(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1) || detail::isNilOrNone(L, 2)) return 0;
        ctx->effectsOut->emplace_back(se::OpenShop{detail::checkStr(L, 1), detail::checkInt(L, 2)});
        return 0;
    });
}

int wRunCommand(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1)) return 0;
        const std::string playerId = detail::checkStr(L, 1);
        auto cmds = eventCommandsOf(L, 2);
        ctx->effectsOut->emplace_back(se::RunEventCommands{playerId, std::move(cmds)});
        return 0;
    });
}

int wEventCommandShorthand(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        const auto idx = static_cast<size_t>(lua_tointeger(L, lua_upvalueindex(2)));
        const auto& shorthands = eventCommandShorthands();
        if (!ctx || !ctx->effectsOut || idx >= shorthands.size()) return 0;
        const auto& spec = shorthands[idx];
        const std::string playerId = detail::checkStr(L, 1);
        nlohmann::json obj = nlohmann::json::object();
        obj["_type"] = spec.eventType;
        for (size_t i = 0; i < spec.argFields.size(); ++i) {
            const int argPos = static_cast<int>(i + 2);
            if (!detail::isNilOrNone(L, argPos)) {
                obj[spec.argFields[i]] = luaToJson(L, argPos);
            }
        }
        auto cmd = decodeEventCommand(L, obj);
        ctx->effectsOut->emplace_back(se::RunEventCommands{playerId, {std::move(cmd)}});
        return 0;
    });
}

int wPlaySound(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1) || detail::isNilOrNone(L, 2)) return 0;
        const std::string playerId = detail::checkStr(L, 1);
        const std::string soundId = detail::checkStr(L, 2);
        if (!isBlank(soundId)) {
            ctx->effectsOut->emplace_back(se::PlaySound{playerId, soundId});
        }
        return 0;
    });
}

int wPlayMusic(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1)) return 0;
        const std::string playerId = detail::checkStr(L, 1);
        const std::string trackId = detail::isNilOrNone(L, 2) ? std::string{} : detail::checkStr(L, 2);
        const int fadeMs = detail::isNilOrNone(L, 3) ? 1200 : std::clamp(detail::checkInt(L, 3), 0, 10'000);
        ctx->effectsOut->emplace_back(se::PlayMusic{playerId, trackId, fadeMs, trackId.empty()});
        return 0;
    });
}

int wPlayAmbient(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1)) return 0;
        const std::string playerId = detail::checkStr(L, 1);
        const std::string trackId = detail::isNilOrNone(L, 2) ? std::string{} : detail::checkStr(L, 2);
        const int fadeMs = detail::isNilOrNone(L, 3) ? 1200 : std::clamp(detail::checkInt(L, 3), 0, 10'000);
        ctx->effectsOut->emplace_back(se::PlayAmbient{playerId, trackId, fadeMs, trackId.empty()});
        return 0;
    });
}

int wGetHome(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        auto h = ctx->worldView->homeOf(detail::checkStr(L, 1));
        if (!h.has_value()) { lua_pushnil(L); return 1; }
        lua_newtable(L);
        detail::setStr(L, "owner_id", h->ownerId);
        detail::setInt(L, "tier", h->tier);
        detail::setStr(L, "access", h->access);
        detail::setInt(L, "object_count", h->objectCount);
        detail::setInt(L, "max_objects", h->maxObjects);
        lua_createtable(L, static_cast<int>(h->invitedIds.size()), 0);
        for (size_t i = 0; i < h->invitedIds.size(); ++i) {
            lua_pushlstring(L, h->invitedIds[i].data(), h->invitedIds[i].size());
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        lua_setfield(L, -2, "invited");
        return 1;
    });
}

int wHomeOwner(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        auto owner = ctx->worldView->homeOwnerOnMap(detail::checkInt(L, 1));
        if (!owner.has_value()) { lua_pushnil(L); return 1; }
        lua_pushlstring(L, owner->data(), owner->size());
        return 1;
    });
}

int wEnsureHome(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1)) return 0;
        ctx->effectsOut->emplace_back(se::EnsureHome{detail::checkStr(L, 1), detail::optInt(L, 2, 1)});
        return 0;
    });
}

int wEnterHome(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1) || detail::isNilOrNone(L, 2)) return 0;
        ctx->effectsOut->emplace_back(se::EnterHome{detail::checkStr(L, 1), detail::checkStr(L, 2)});
        return 0;
    });
}

int wLeaveHome(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1)) return 0;
        ctx->effectsOut->emplace_back(se::LeaveHome{detail::checkStr(L, 1)});
        return 0;
    });
}

int wSetHomeAccess(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1) || detail::isNilOrNone(L, 2)) return 0;
        ctx->effectsOut->emplace_back(se::SetHomeAccess{detail::checkStr(L, 1), detail::checkStr(L, 2)});
        return 0;
    });
}

int wInviteToHome(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1) || detail::isNilOrNone(L, 2)) return 0;
        ctx->effectsOut->emplace_back(se::InviteToHome{detail::checkStr(L, 1), detail::checkStr(L, 2)});
        return 0;
    });
}

int wUninviteFromHome(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1) || detail::isNilOrNone(L, 2)) return 0;
        ctx->effectsOut->emplace_back(se::UninviteFromHome{detail::checkStr(L, 1), detail::checkStr(L, 2)});
        return 0;
    });
}

int wUpgradeHome(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1) || detail::isNilOrNone(L, 2)) return 0;
        ctx->effectsOut->emplace_back(se::UpgradeHome{detail::checkStr(L, 1), detail::checkInt(L, 2)});
        return 0;
    });
}

int wClaimAllows(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1) || detail::isNilOrNone(L, 2)) {
            lua_pushboolean(L, 0);
            return 1;
        }
        lua_pushboolean(L, ctx->worldView->claimAllows(detail::checkStr(L, 1), detail::checkStr(L, 2)) ? 1 : 0);
        return 1;
    });
}

int wWeather(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        const auto [type, intensity] = ctx->worldView->weatherAt(detail::checkInt(L, 1));
        lua_newtable(L);
        detail::setStr(L, "type", type);
        detail::setNum(L, "intensity", static_cast<double>(intensity));
        return 1;
    });
}

int wRegionsAt(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView) { lua_newtable(L); return 1; }
        const auto ids = ctx->worldView->regionsAt(
            detail::checkInt(L, 1), detail::checkInt(L, 2), detail::checkInt(L, 3)
        );
        lua_createtable(L, static_cast<int>(ids.size()), 0);
        for (size_t i = 0; i < ids.size(); ++i) {
            lua_pushlstring(L, ids[i].data(), ids[i].size());
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        return 1;
    });
}

int wInRegion(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView) { lua_pushboolean(L, 0); return 1; }
        const std::string pid = detail::optStr(L, 1, "");
        const std::string rid = detail::optStr(L, 2, "");
        lua_pushboolean(L, ctx->worldView->playerInRegion(pid, rid) ? 1 : 0);
        return 1;
    });
}

int wSpawnNpc(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || !ctx->effectsOut) { lua_pushnil(L); return 1; }
        const int mapId = detail::checkInt(L, 1);
        const int npcId = detail::checkInt(L, 2);
        const int x = detail::checkInt(L, 3);
        const int y = detail::checkInt(L, 4);
        std::string name;
        std::optional<std::string> variant = std::nullopt;
        if (lua_istable(L, 5)) {
            lua_getfield(L, 5, "id");
            if (!detail::isNilOrNone(L, -1)) name = detail::luaValueToText(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, 5, "variant");
            if (!detail::isNilOrNone(L, -1)) variant = detail::luaValueToText(L, -1);
            lua_pop(L, 1);
        }
        if (name.empty()) {
            name = std::to_string(ctx->worldView->currentTick()) + "-" +
                   std::to_string(ctx->spawnCounter++) + "-" +
                   std::to_string(ctx->worldView->random(1, 999'999));
        }
        const std::string instanceId = "spawn-" + std::to_string(mapId) + "-" + name;
        ctx->effectsOut->emplace_back(se::SpawnNpc{mapId, npcId, x, y, instanceId, std::move(variant)});
        lua_pushlstring(L, instanceId.data(), instanceId.size());
        return 1;
    });
}

int wRemoveNpc(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::RemoveNpc{detail::checkInt(L, 1), detail::checkStr(L, 2)});
        return 0;
    });
}

int wDespawnNpcs(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::DespawnNpcs{detail::checkInt(L, 1), detail::optInt(L, 2, 0)});
        return 0;
    });
}

int wResetMap(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1)) return 0;
        ctx->effectsOut->emplace_back(se::ResetMap{detail::checkInt(L, 1)});
        return 0;
    });
}

int wBroadcast(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        std::optional<int> mapId = std::nullopt;
        if (!detail::isNilOrNone(L, 2)) mapId = detail::checkInt(L, 2);
        ctx->effectsOut->emplace_back(se::BroadcastMessage{
            detail::checkStr(L, 1), mapId, detail::optStr(L, 3, "#E2E8F0")
        });
        return 0;
    });
}

int wNpcSay(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::NpcSay{
            detail::checkInt(L, 1), detail::checkStr(L, 2),
            detail::checkStr(L, 3), detail::optStr(L, 4, "#E2E8F0")
        });
        return 0;
    });
}

int wSendMessage(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::SendPlayerMessage{
            detail::checkStr(L, 1), detail::checkStr(L, 2), detail::optStr(L, 3, "#E2E8F0")
        });
        return 0;
    });
}

int wFloatingText(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::EmitFloatingText{
            detail::checkInt(L, 1), detail::checkInt(L, 2), detail::checkInt(L, 3),
            detail::checkStr(L, 4), detail::optStr(L, 5, "script"), detail::optStr(L, 6, "#FACC15")
        });
        return 0;
    });
}

int wAnimation(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::TriggerAnimation{
            detail::checkInt(L, 1), detail::checkInt(L, 2), detail::checkInt(L, 3),
            detail::checkInt(L, 4), detail::optStr(L, 5, "")
        });
        return 0;
    });
}

int wSkillEffect(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        const int mapId = detail::checkInt(L, 1);
        const std::string effect = detail::checkStr(L, 2);
        const float fromX = (static_cast<float>(detail::checkDouble(L, 3)) + 0.5f) * 32.0f;
        const float fromY = (static_cast<float>(detail::checkDouble(L, 4)) + 0.5f) * 32.0f;
        const float toX = (static_cast<float>(detail::checkDouble(L, 5)) + 0.5f) * 32.0f;
        const float toY = (static_cast<float>(detail::checkDouble(L, 6)) + 0.5f) * 32.0f;
        const float radius = static_cast<float>(detail::optDouble(L, 7, 24.0));
        const int spanTicks = detail::optInt(L, 8, 8);
        ctx->effectsOut->emplace_back(se::EmitSkillEffect{
            mapId, effect, fromX, fromY, toX, toY, radius, spanTicks
        });
        return 0;
    });
}

int wSpawnProjectile(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        const int mapId = detail::checkInt(L, 1);
        const std::string sourceEntityId = detail::checkStr(L, 2);
        const bool isFromPlayer = (lua_type(L, 3) == LUA_TBOOLEAN) ? (lua_toboolean(L, 3) != 0) : true;
        const int tx = detail::checkInt(L, 4);
        const int ty = detail::checkInt(L, 5);
        const auto dir = parseDir(detail::optStr(L, 6, "DOWN"));
        const int remainingTiles = detail::optInt(L, 7, 4);
        const int damage = detail::optInt(L, 8, 5);
        const int spriteId = detail::optInt(L, 9, 1);
        const int ticksPerTile = detail::optInt(L, 10, 1);
        const int spellId = detail::optInt(L, 11, 0);
        ctx->effectsOut->emplace_back(se::SpawnProjectile{
            mapId, sourceEntityId, isFromPlayer, tx, ty, dir,
            remainingTiles, spriteId, damage, ticksPerTile, spellId
        });
        return 0;
    });
}

int wSetVariable(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::SetPlayerVariable{
            detail::checkStr(L, 1), detail::checkStr(L, 2), detail::checkInt(L, 3)
        });
        return 0;
    });
}

int wSendMail(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        const int itemId = detail::optInt(L, 5, 0);
        const int defaultAmount = itemId != 0 ? 1 : 0;
        ctx->effectsOut->emplace_back(se::SendMail{
            detail::checkStr(L, 1), detail::checkStr(L, 2),
            detail::checkStr(L, 3), detail::checkStr(L, 4),
            itemId, detail::optInt(L, 6, defaultAmount)
        });
        return 0;
    });
}

int wSetCompanions(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        if (!lua_istable(L, 2)) {
            throw std::runtime_error("bad argument #2 (table expected)");
        }
        std::vector<int> ids;
        const lua_Unsigned len = lua_rawlen(L, 2);
        for (lua_Unsigned i = 1; i <= len; ++i) {
            lua_rawgeti(L, 2, static_cast<lua_Integer>(i));
            if (detail::isExactInt(L, -1)) ids.push_back(detail::toIntSafe(L, -1));
            lua_pop(L, 1);
        }
        ctx->effectsOut->emplace_back(se::SetCompanions{detail::checkStr(L, 1), std::move(ids)});
        return 0;
    });
}

int wSetRunSeed(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::SetRunSeed{detail::checkStr(L, 1), detail::checkLong(L, 2)});
        return 0;
    });
}

int wUpgradeGear(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::UpgradeGear{
            detail::checkStr(L, 1), detail::checkStr(L, 2), detail::checkStr(L, 3)
        });
        return 0;
    });
}

int wAwardXp(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::AwardExperience{detail::checkStr(L, 1), detail::checkLong(L, 2)});
        return 0;
    });
}

int wConsumeVital(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::ConsumeVital{
            detail::checkStr(L, 1), detail::checkStr(L, 2), detail::checkInt(L, 3)
        });
        return 0;
    });
}

} // namespace

void bindWorldExtended(lua_State* L, int worldIdx, WorldBindingContext* ctx) {
    detail::setWorldFn(L, worldIdx, "friendship", &wFriendship, ctx);
    detail::setWorldFn(L, worldIdx, "gift_preview", &wGiftPreview, ctx);
    detail::setWorldFn(L, worldIdx, "npc_schedule", &wNpcSchedule, ctx);
    detail::setWorldFn(L, worldIdx, "flag", &wFlag, ctx);
    detail::setWorldFn(L, worldIdx, "set_flag", &wSetFlag, ctx);
    detail::setWorldFn(L, worldIdx, "give_gift", &wGiveGift, ctx);
    detail::setWorldFn(L, worldIdx, "add_friendship", &wAddFriendship, ctx);
    detail::setWorldFn(L, worldIdx, "open_shop", &wOpenShop, ctx);
    detail::setWorldFn(L, worldIdx, "run_command", &wRunCommand, ctx);

    const auto& shorthands = eventCommandShorthands();
    for (size_t i = 0; i < shorthands.size(); ++i) {
        lua_pushlightuserdata(L, ctx);
        lua_pushinteger(L, static_cast<lua_Integer>(i));
        lua_pushcclosure(L, &wEventCommandShorthand, 2);
        lua_setfield(L, worldIdx, shorthands[i].luaName);
    }

    detail::setWorldFn(L, worldIdx, "play_sound", &wPlaySound, ctx);
    detail::setWorldFn(L, worldIdx, "play_music", &wPlayMusic, ctx);
    detail::setWorldFn(L, worldIdx, "play_ambient", &wPlayAmbient, ctx);
    detail::setWorldFn(L, worldIdx, "get_home", &wGetHome, ctx);
    detail::setWorldFn(L, worldIdx, "home_owner", &wHomeOwner, ctx);
    detail::setWorldFn(L, worldIdx, "ensure_home", &wEnsureHome, ctx);
    detail::setWorldFn(L, worldIdx, "enter_home", &wEnterHome, ctx);
    detail::setWorldFn(L, worldIdx, "leave_home", &wLeaveHome, ctx);
    detail::setWorldFn(L, worldIdx, "set_home_access", &wSetHomeAccess, ctx);
    detail::setWorldFn(L, worldIdx, "invite_to_home", &wInviteToHome, ctx);
    detail::setWorldFn(L, worldIdx, "uninvite_from_home", &wUninviteFromHome, ctx);
    detail::setWorldFn(L, worldIdx, "upgrade_home", &wUpgradeHome, ctx);
    detail::setWorldFn(L, worldIdx, "claim_allows", &wClaimAllows, ctx);
    detail::setWorldFn(L, worldIdx, "weather", &wWeather, ctx);
    detail::setWorldFn(L, worldIdx, "regions_at", &wRegionsAt, ctx);
    detail::setWorldFn(L, worldIdx, "in_region", &wInRegion, ctx);
    detail::setWorldFn(L, worldIdx, "spawn_npc", &wSpawnNpc, ctx);
    detail::setWorldFn(L, worldIdx, "remove_npc", &wRemoveNpc, ctx);
    detail::setWorldFn(L, worldIdx, "despawn_npcs", &wDespawnNpcs, ctx);
    detail::setWorldFn(L, worldIdx, "reset_map", &wResetMap, ctx);
    detail::setWorldFn(L, worldIdx, "broadcast", &wBroadcast, ctx);
    detail::setWorldFn(L, worldIdx, "npc_say", &wNpcSay, ctx);
    detail::setWorldFn(L, worldIdx, "send_message", &wSendMessage, ctx);
    detail::setWorldFn(L, worldIdx, "floating_text", &wFloatingText, ctx);
    detail::setWorldFn(L, worldIdx, "animation", &wAnimation, ctx);
    detail::setWorldFn(L, worldIdx, "skill_effect", &wSkillEffect, ctx);
    detail::setWorldFn(L, worldIdx, "spawn_projectile", &wSpawnProjectile, ctx);
    detail::setWorldFn(L, worldIdx, "set_variable", &wSetVariable, ctx);
    detail::setWorldFn(L, worldIdx, "send_mail", &wSendMail, ctx);
    detail::setWorldFn(L, worldIdx, "set_companions", &wSetCompanions, ctx);
    detail::setWorldFn(L, worldIdx, "set_run_seed", &wSetRunSeed, ctx);
    detail::setWorldFn(L, worldIdx, "upgrade_gear", &wUpgradeGear, ctx);
    detail::setWorldFn(L, worldIdx, "award_xp", &wAwardXp, ctx);
    detail::setWorldFn(L, worldIdx, "consume_vital", &wConsumeVital, ctx);

    bindWorldSwarm(L, worldIdx, ctx);
    bindWorldPhysics(L, worldIdx, ctx);
}

} // namespace morgana::script
