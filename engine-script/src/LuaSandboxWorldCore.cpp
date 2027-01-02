#include "LuaBindingHelpers.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <vector>

namespace morgana::script {

namespace {

using namespace domain::script;
namespace se = domain::script::effect;

const char* dayPhaseLower(domain::game::DayPhase p) noexcept {
    switch (p) {
        case domain::game::DayPhase::NIGHT: return "night";
        case domain::game::DayPhase::DAWN: return "dawn";
        case domain::game::DayPhase::DAY: return "day";
        case domain::game::DayPhase::DUSK: return "dusk";
    }
    return "night";
}

const char* itemTypeUpper(domain::item::ItemType t) noexcept {
    using T = domain::item::ItemType;
    switch (t) {
        case T::WEAPON: return "WEAPON";
        case T::SHIELD: return "SHIELD";
        case T::HELMET: return "HELMET";
        case T::ARMOR: return "ARMOR";
        case T::BOOTS: return "BOOTS";
        case T::RING: return "RING";
        case T::AMULET: return "AMULET";
        case T::TOOL: return "TOOL";
        case T::AMMO: return "AMMO";
        case T::CONSUMABLE: return "CONSUMABLE";
        case T::SPELL_SCROLL: return "SPELL_SCROLL";
        case T::KEY: return "KEY";
        case T::CURRENCY: return "CURRENCY";
        case T::MATERIAL: return "MATERIAL";
        case T::QUEST: return "QUEST";
    }
    return "MATERIAL";
}

int wScheduleOnce(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        const std::string id = detail::checkStr(L, 1);
        const int64_t atMs = static_cast<int64_t>(detail::checkDouble(L, 2));
        std::string name;
        std::vector<int> warnings;
        std::map<std::string, std::string> data;
        std::string warningMessage = domain::game::ScheduleDefinition::kDefaultWarningMessage;
        std::string fireMessage = domain::game::ScheduleDefinition::kDefaultFireMessage;
        if (lua_istable(L, 3)) {
            name = detail::fieldExactStr(L, 3, "name", "");
            warningMessage = detail::fieldExactStr(L, 3, "warning_message", warningMessage);
            fireMessage = detail::fieldExactStr(L, 3, "fire_message", fireMessage);
            lua_getfield(L, 3, "warnings");
            if (lua_istable(L, -1)) {
                const int wIdx = lua_gettop(L);
                const lua_Unsigned len = lua_rawlen(L, wIdx);
                for (lua_Unsigned i = 1; i <= len; ++i) {
                    lua_rawgeti(L, wIdx, static_cast<lua_Integer>(i));
                    if (lua_type(L, -1) == LUA_TNUMBER) {
                        warnings.push_back(detail::toIntSafe(L, -1));
                    }
                    lua_pop(L, 1);
                }
            }
            lua_pop(L, 1);
            lua_getfield(L, 3, "data");
            if (lua_istable(L, -1)) {
                data = tableToStringMap(L, -1);
            }
            lua_pop(L, 1);
        }
        ctx->effectsOut->emplace_back(se::ScheduleOnce{
            id, atMs, std::move(name), std::move(warnings), std::move(data),
            std::move(warningMessage), std::move(fireMessage)
        });
        return 0;
    });
}

int wCancelSchedule(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1)) return 0;
        ctx->effectsOut->emplace_back(se::CancelSchedule{detail::checkStr(L, 1)});
        return 0;
    });
}

int wGetObject(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        auto obj = ctx->worldView->getWorldObject(detail::checkStr(L, 1));
        if (!obj.has_value()) { lua_pushnil(L); return 1; }
        pushObjectTable(L, *obj);
        return 1;
    });
}

int wObjectsOnMap(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        const auto list = ctx->worldView->worldObjectsOnMap(detail::checkInt(L, 1));
        lua_createtable(L, static_cast<int>(list.size()), 0);
        for (size_t i = 0; i < list.size(); ++i) {
            pushObjectTable(L, list[i]);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        return 1;
    });
}

int wObjectsNear(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView) { lua_pushnil(L); return 1; }
        const int radius = std::clamp(detail::optInt(L, 4, 1), 0, 64);
        const auto list = ctx->worldView->worldObjectsNear(
            detail::checkInt(L, 1), detail::checkInt(L, 2), detail::checkInt(L, 3), radius
        );
        lua_createtable(L, static_cast<int>(list.size()), 0);
        for (size_t i = 0; i < list.size(); ++i) {
            pushObjectTable(L, list[i]);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        return 1;
    });
}

int wPlaceObject(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        std::optional<std::string> owner = std::nullopt;
        if (detail::isExactString(L, 5)) owner = detail::checkStr(L, 5);
        std::map<std::string, std::string> data;
        if (lua_istable(L, 6)) data = tableToStringMap(L, 6);
        ctx->effectsOut->emplace_back(se::PlaceObject{
            detail::checkStr(L, 1), detail::checkInt(L, 2), detail::checkInt(L, 3), detail::checkInt(L, 4),
            std::move(owner), std::move(data)
        });
        return 0;
    });
}

int wRemoveObject(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::RemoveObject{
            detail::checkStr(L, 1), detail::optStr(L, 2, "removed")
        });
        return 0;
    });
}

int wDamageObject(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::DamageObject{detail::checkStr(L, 1), detail::checkInt(L, 2)});
        return 0;
    });
}

int wHealObject(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::HealObject{detail::checkStr(L, 1), detail::checkInt(L, 2)});
        return 0;
    });
}

int wSetObjectData(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        std::map<std::string, std::string> data;
        if (lua_istable(L, 2)) data = tableToStringMap(L, 2);
        ctx->effectsOut->emplace_back(se::SetObjectData{detail::checkStr(L, 1), std::move(data)});
        return 0;
    });
}

int wWaterSoil(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::WaterSoil{
            detail::checkInt(L, 1), detail::checkInt(L, 2), detail::checkInt(L, 3), detail::optLong(L, 4, 0)
        });
        return 0;
    });
}

int wRandom(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView) return 0;
        const int minVal = detail::optInt(L, 1, 1);
        const int maxVal = detail::optInt(L, 2, 100);
        lua_pushinteger(L, static_cast<lua_Integer>(ctx->worldView->random(minVal, maxVal)));
        return 1;
    });
}

int wGetPlayer(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        auto p = ctx->worldView->getPlayer(detail::checkStr(L, 1));
        if (!p.has_value()) { lua_pushnil(L); return 1; }
        pushPlayerTable(L, *p);
        return 1;
    });
}

int wGetNpc(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1) || detail::isNilOrNone(L, 2)) {
            lua_pushnil(L);
            return 1;
        }
        auto n = ctx->worldView->getNpc(detail::checkInt(L, 1), detail::checkStr(L, 2));
        if (!n.has_value()) { lua_pushnil(L); return 1; }
        pushNpcTable(L, *n);
        return 1;
    });
}

int wPlayers(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView) { lua_newtable(L); return 1; }
        const auto list = ctx->worldView->allPlayers();
        lua_createtable(L, static_cast<int>(list.size()), 0);
        for (size_t i = 0; i < list.size(); ++i) {
            pushPlayerTable(L, list[i]);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        return 1;
    });
}

int wPlayersOnMap(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        const auto list = ctx->worldView->playersOnMap(detail::checkInt(L, 1));
        lua_createtable(L, static_cast<int>(list.size()), 0);
        for (size_t i = 0; i < list.size(); ++i) {
            pushPlayerTable(L, list[i]);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        return 1;
    });
}

int wNpcsOnMap(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        const auto list = ctx->worldView->npcsOnMap(detail::checkInt(L, 1));
        lua_createtable(L, static_cast<int>(list.size()), 0);
        for (size_t i = 0; i < list.size(); ++i) {
            pushNpcTable(L, list[i]);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        return 1;
    });
}

int wItemCount(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1) || detail::isNilOrNone(L, 2)) {
            lua_pushnil(L);
            return 1;
        }
        lua_pushinteger(L, ctx->worldView->itemCount(detail::checkStr(L, 1), detail::checkInt(L, 2)));
        return 1;
    });
}

int wGetItem(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        auto item = ctx->worldView->getItem(detail::checkInt(L, 1));
        if (!item.has_value()) { lua_pushnil(L); return 1; }
        lua_newtable(L);
        detail::setInt(L, "id", item->id);
        detail::setStr(L, "name", item->name);
        detail::setStr(L, "description", item->description);
        detail::setStr(L, "type", itemTypeUpper(item->type));
        detail::setInt(L, "price", item->price);
        detail::setBool(L, "stackable", item->stackable);
        detail::setInt(L, "max_stack", item->maxStack);
        detail::setInt(L, "level_req", item->levelReq);
        detail::setInt(L, "icon_id", item->iconId);
        const auto roles = ctx->worldView->itemCropRoles(item->id);
        if (roles.seedOf.has_value()) detail::setStr(L, "seed_of", *roles.seedOf);
        if (roles.harvestOf.has_value()) detail::setStr(L, "harvest_of", *roles.harvestOf);
        return 1;
    });
}

int wBag(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        const auto slots = ctx->worldView->bag(detail::checkStr(L, 1));
        lua_createtable(L, static_cast<int>(slots.size()), 0);
        for (size_t i = 0; i < slots.size(); ++i) {
            lua_newtable(L);
            detail::setInt(L, "slot", slots[i].slot + 1);
            detail::setInt(L, "item_id", slots[i].itemId);
            detail::setInt(L, "amount", slots[i].amount);
            detail::setInt(L, "plus", slots[i].plus);
            detail::setStr(L, "rarity", slots[i].rarity);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        return 1;
    });
}

int wPopulationPercent(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        lua_pushinteger(L, ctx->worldView->populationPercent(detail::checkInt(L, 1)));
        return 1;
    });
}

int wGetMap(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        auto m = ctx->worldView->getMap(detail::checkInt(L, 1));
        if (!m.has_value()) { lua_pushnil(L); return 1; }
        lua_newtable(L);
        detail::setInt(L, "id", m->id);
        detail::setStr(L, "name", m->name);
        detail::setInt(L, "width", m->width);
        detail::setInt(L, "height", m->height);
        detail::setStr(L, "moral", m->moral);
        detail::setInt(L, "template_id", m->templateId);
        detail::setInt(L, "tier", m->tier);
        if (m->instanceTick >= 0 && m->instanceTick <= std::numeric_limits<int>::max()) {
            detail::setInt(L, "instance_tick", m->instanceTick);
        } else {
            detail::setNum(L, "instance_tick", static_cast<double>(m->instanceTick));
        }
        return 1;
    });
}

int wGetEntitiesInRange(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView) { lua_pushnil(L); return 1; }
        const auto entities = ctx->worldView->getEntitiesInRange(
            detail::checkInt(L, 1), detail::checkInt(L, 2), detail::checkInt(L, 3), detail::optInt(L, 4, 5)
        );
        lua_createtable(L, static_cast<int>(entities.size()), 0);
        for (size_t i = 0; i < entities.size(); ++i) {
            pushEntityTable(L, entities[i]);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        return 1;
    });
}

int wGetActionSkill(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        auto c = ctx->worldView->getContent("action_skill", detail::checkInt(L, 1));
        if (!c.has_value()) { lua_pushnil(L); return 1; }
        pushJsonTree(L, *c);
        return 1;
    });
}

int wGetWeaponSet(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        auto c = ctx->worldView->getContent("weapon_set", detail::checkInt(L, 1));
        if (!c.has_value()) { lua_pushnil(L); return 1; }
        pushJsonTree(L, *c);
        return 1;
    });
}

int wEquippedGear(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        const auto gear = ctx->worldView->equippedGear(detail::checkStr(L, 1));
        lua_newtable(L);
        for (const auto& [k, v] : gear) {
            pushJsonTree(L, v);
            lua_setfield(L, -2, k.c_str());
        }
        return 1;
    });
}

int wGetState(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        auto values = ctx->worldView->getState(detail::checkStr(L, 1));
        if (!values.has_value()) { lua_pushnil(L); return 1; }
        lua_newtable(L);
        for (const auto& [k, v] : *values) {
            detail::setStr(L, k.c_str(), v);
        }
        return 1;
    });
}

int wStateKeys(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        const auto keys = ctx->worldView->stateKeys(detail::checkStr(L, 1));
        lua_createtable(L, static_cast<int>(keys.size()), 0);
        for (size_t i = 0; i < keys.size(); ++i) {
            lua_pushlstring(L, keys[i].data(), keys[i].size());
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        return 1;
    });
}

int wGetWorldText(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        auto v = ctx->worldView->getWorldText(detail::checkStr(L, 1));
        if (!v.has_value()) { lua_pushnil(L); return 1; }
        lua_pushlstring(L, v->data(), v->size());
        return 1;
    });
}

int wWorldTextKeys(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        const auto keys = ctx->worldView->worldTextKeys(detail::checkStr(L, 1));
        lua_createtable(L, static_cast<int>(keys.size()), 0);
        for (size_t i = 0; i < keys.size(); ++i) {
            lua_pushlstring(L, keys[i].data(), keys[i].size());
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        return 1;
    });
}

int wSetWorldText(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1)) return 0;
        const std::string key = detail::checkStr(L, 1);
        const std::string value = detail::isNilOrNone(L, 2) ? std::string{} : detail::luaValueToText(L, 2);
        ctx->effectsOut->emplace_back(se::SetWorldText{key, value});
        return 0;
    });
}

int wOpenWindow(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1) || detail::isNilOrNone(L, 2)) return 0;
        const std::string playerId = detail::checkStr(L, 1);
        ScriptWindow win = parseWindowTable(L, 2);
        ctx->effectsOut->emplace_back(se::OpenWindow{playerId, std::move(win)});
        return 0;
    });
}

int wCloseWindow(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1) || detail::isNilOrNone(L, 2)) return 0;
        ctx->effectsOut->emplace_back(se::CloseWindow{detail::checkStr(L, 1), detail::checkStr(L, 2)});
        return 0;
    });
}

int wSetState(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1)) return 0;
        const std::string key = detail::checkStr(L, 1);
        std::map<std::string, std::string> values;
        if (lua_istable(L, 2)) values = tableToStringMap(L, 2);
        ctx->effectsOut->emplace_back(se::SetState{key, std::move(values)});
        return 0;
    });
}

int wDamagePlayer(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::DamagePlayer{
            detail::checkStr(L, 1), detail::checkInt(L, 2),
            detail::optStr(L, 3, "hp"), detail::optStrNullable(L, 4)
        });
        return 0;
    });
}

int wDamageNpc(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::DamageNpc{
            detail::checkInt(L, 1), detail::checkStr(L, 2), detail::checkInt(L, 3),
            detail::optStr(L, 4, "hp"), detail::optStrNullable(L, 5)
        });
        return 0;
    });
}

int wHealPlayer(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::HealPlayer{
            detail::checkStr(L, 1), detail::checkInt(L, 2), detail::optStr(L, 3, "hp")
        });
        return 0;
    });
}

int wHealNpc(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::HealNpc{
            detail::checkInt(L, 1), detail::checkStr(L, 2), detail::checkInt(L, 3), detail::optStr(L, 4, "hp")
        });
        return 0;
    });
}

int wStunNpc(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::StunNpc{
            detail::checkInt(L, 1), detail::checkStr(L, 2), detail::checkInt(L, 3)
        });
        return 0;
    });
}

int wGiveItem(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::GiveItem{
            detail::checkStr(L, 1), detail::checkInt(L, 2), detail::optInt(L, 3, 1)
        });
        return 0;
    });
}

int wRemoveItem(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        std::optional<int> slot = std::nullopt;
        if (!detail::isNilOrNone(L, 4)) slot = detail::checkInt(L, 4) - 1;
        ctx->effectsOut->emplace_back(se::RemoveItem{
            detail::checkStr(L, 1), detail::checkInt(L, 2), detail::optInt(L, 3, 1), slot
        });
        return 0;
    });
}

int wWarpPlayer(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::WarpPlayer{
            detail::checkStr(L, 1), detail::checkInt(L, 2), detail::checkInt(L, 3), detail::checkInt(L, 4)
        });
        return 0;
    });
}

int wGrapple(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        ctx->effectsOut->emplace_back(se::GrapplePlayer{
            detail::checkStr(L, 1), detail::optInt(L, 2, 6)
        });
        return 0;
    });
}

} // namespace

void bindWorldTable(lua_State* L, WorldBindingContext* ctx) {
    lua_newtable(L);
    const int worldIdx = lua_gettop(L);

    detail::setInt(L, "tick", ctx->worldView ? ctx->worldView->currentTick() : 0);
    detail::setNum(L, "now_ms", ctx->worldView ? static_cast<double>(ctx->worldView->wallClockMillis()) : 0.0);

    if (ctx->worldView) {
        if (auto c = ctx->worldView->clock(); c.has_value()) {
            lua_newtable(L);
            detail::setInt(L, "day", std::min<int64_t>(c->day, std::numeric_limits<int>::max()));
            detail::setInt(L, "day_of_season", c->dayOfSeason);
            detail::setStr(L, "season", c->seasonName);
            detail::setInt(L, "season_index", c->seasonIndex + 1);
            detail::setInt(L, "year", std::min<int64_t>(c->year, std::numeric_limits<int>::max()));
            detail::setInt(L, "time_of_day", c->timeOfDayPermille);
            detail::setStr(L, "phase", dayPhaseLower(c->phase));
            detail::setInt(L, "light", c->light);
            detail::setStr(L, "text", c->clockText());
            lua_setfield(L, worldIdx, "clock");
        }
    }

    detail::setWorldFn(L, worldIdx, "schedule_once", &wScheduleOnce, ctx);
    detail::setWorldFn(L, worldIdx, "cancel_schedule", &wCancelSchedule, ctx);
    detail::setWorldFn(L, worldIdx, "get_object", &wGetObject, ctx);
    detail::setWorldFn(L, worldIdx, "objects_on_map", &wObjectsOnMap, ctx);
    detail::setWorldFn(L, worldIdx, "objects_near", &wObjectsNear, ctx);
    detail::setWorldFn(L, worldIdx, "place_object", &wPlaceObject, ctx);
    detail::setWorldFn(L, worldIdx, "remove_object", &wRemoveObject, ctx);
    detail::setWorldFn(L, worldIdx, "damage_object", &wDamageObject, ctx);
    detail::setWorldFn(L, worldIdx, "heal_object", &wHealObject, ctx);
    detail::setWorldFn(L, worldIdx, "set_object_data", &wSetObjectData, ctx);
    detail::setWorldFn(L, worldIdx, "water_soil", &wWaterSoil, ctx);
    detail::setWorldFn(L, worldIdx, "random", &wRandom, ctx);
    detail::setWorldFn(L, worldIdx, "get_player", &wGetPlayer, ctx);
    detail::setWorldFn(L, worldIdx, "get_npc", &wGetNpc, ctx);
    detail::setWorldFn(L, worldIdx, "players", &wPlayers, ctx);
    detail::setWorldFn(L, worldIdx, "players_on_map", &wPlayersOnMap, ctx);
    detail::setWorldFn(L, worldIdx, "npcs_on_map", &wNpcsOnMap, ctx);
    detail::setWorldFn(L, worldIdx, "item_count", &wItemCount, ctx);
    detail::setWorldFn(L, worldIdx, "get_item", &wGetItem, ctx);
    detail::setWorldFn(L, worldIdx, "bag", &wBag, ctx);
    detail::setWorldFn(L, worldIdx, "population_percent", &wPopulationPercent, ctx);
    detail::setWorldFn(L, worldIdx, "get_map", &wGetMap, ctx);
    detail::setWorldFn(L, worldIdx, "get_entities_in_range", &wGetEntitiesInRange, ctx);
    detail::setWorldFn(L, worldIdx, "get_action_skill", &wGetActionSkill, ctx);
    detail::setWorldFn(L, worldIdx, "get_weapon_set", &wGetWeaponSet, ctx);
    detail::setWorldFn(L, worldIdx, "equipped_gear", &wEquippedGear, ctx);
    detail::setWorldFn(L, worldIdx, "get_state", &wGetState, ctx);
    detail::setWorldFn(L, worldIdx, "state_keys", &wStateKeys, ctx);
    detail::setWorldFn(L, worldIdx, "get_world_text", &wGetWorldText, ctx);
    detail::setWorldFn(L, worldIdx, "world_text_keys", &wWorldTextKeys, ctx);
    detail::setWorldFn(L, worldIdx, "set_world_text", &wSetWorldText, ctx);
    detail::setWorldFn(L, worldIdx, "open_window", &wOpenWindow, ctx);
    detail::setWorldFn(L, worldIdx, "close_window", &wCloseWindow, ctx);
    detail::setWorldFn(L, worldIdx, "set_state", &wSetState, ctx);
    detail::setWorldFn(L, worldIdx, "damage_player", &wDamagePlayer, ctx);
    detail::setWorldFn(L, worldIdx, "damage_npc", &wDamageNpc, ctx);
    detail::setWorldFn(L, worldIdx, "heal_player", &wHealPlayer, ctx);
    detail::setWorldFn(L, worldIdx, "heal_npc", &wHealNpc, ctx);
    detail::setWorldFn(L, worldIdx, "stun_npc", &wStunNpc, ctx);
    detail::setWorldFn(L, worldIdx, "give_item", &wGiveItem, ctx);
    detail::setWorldFn(L, worldIdx, "remove_item", &wRemoveItem, ctx);
    detail::setWorldFn(L, worldIdx, "warp_player", &wWarpPlayer, ctx);
    detail::setWorldFn(L, worldIdx, "grapple", &wGrapple, ctx);

    bindWorldTiles(L, worldIdx, ctx);
    bindWorldExtended(L, worldIdx, ctx);

    lua_setglobal(L, "world");
}

} // namespace morgana::script
