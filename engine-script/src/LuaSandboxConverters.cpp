#include "LuaBindingHelpers.hpp"
#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <set>
#include <stdexcept>

namespace morgana::script {

namespace {

std::string lowerAscii(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string winStr(lua_State* L, int idx, const char* k1, const char* k2 = "", std::string_view def = "") {
    idx = detail::absIdx(L, idx);
    lua_getfield(L, idx, k1);
    if (detail::isNilOrNone(L, -1) && k2 && k2[0] != '\0') {
        lua_pop(L, 1);
        lua_getfield(L, idx, k2);
    }
    std::string out = detail::isNilOrNone(L, -1) ? std::string(def) : detail::luaValueToText(L, -1);
    lua_pop(L, 1);
    return out;
}

std::string winStrFallback(lua_State* L, int idx, const char* k1, const char* k2) {
    std::string s = winStr(L, idx, k1, "", "");
    return s.empty() ? winStr(L, idx, k2, "", "") : s;
}

int winInt(lua_State* L, int idx, const char* k1, const char* k2 = "", int def = 0) {
    idx = detail::absIdx(L, idx);
    lua_getfield(L, idx, k1);
    if (detail::isNilOrNone(L, -1) && k2 && k2[0] != '\0') {
        lua_pop(L, 1);
        lua_getfield(L, idx, k2);
    }
    int out = def;
    if (!detail::isNilOrNone(L, -1)) {
        if (lua_type(L, -1) == LUA_TNUMBER) {
            out = static_cast<int>(static_cast<int64_t>(std::trunc(detail::toDoubleSafe(L, -1))));
        } else if (lua_type(L, -1) == LUA_TSTRING) {
            const std::string s = detail::luaValueToText(L, -1);
            char* endp = nullptr;
            const double d = std::strtod(s.c_str(), &endp);
            if (endp && endp != s.c_str() && *endp == '\0' && std::isfinite(d)) {
                out = static_cast<int>(static_cast<int64_t>(std::trunc(d)));
            }
        }
    }
    lua_pop(L, 1);
    return out;
}

float winFloat(lua_State* L, int idx, const char* k1, const char* k2 = "", float def = 0.0f) {
    idx = detail::absIdx(L, idx);
    lua_getfield(L, idx, k1);
    if (detail::isNilOrNone(L, -1) && k2 && k2[0] != '\0') {
        lua_pop(L, 1);
        lua_getfield(L, idx, k2);
    }
    float out = def;
    if (!detail::isNilOrNone(L, -1)) {
        if (lua_type(L, -1) == LUA_TNUMBER) {
            out = static_cast<float>(detail::toDoubleSafe(L, -1));
        } else if (lua_type(L, -1) == LUA_TSTRING) {
            const std::string s = detail::luaValueToText(L, -1);
            char* endp = nullptr;
            const float f = std::strtof(s.c_str(), &endp);
            if (endp && endp != s.c_str() && *endp == '\0' && std::isfinite(f)) {
                out = f;
            }
        }
    }
    lua_pop(L, 1);
    return out;
}

bool winBool(lua_State* L, int idx, const char* k1, const char* k2 = "", bool def = false) {
    idx = detail::absIdx(L, idx);
    lua_getfield(L, idx, k1);
    if (detail::isNilOrNone(L, -1) && k2 && k2[0] != '\0') {
        lua_pop(L, 1);
        lua_getfield(L, idx, k2);
    }
    const bool out = detail::isNilOrNone(L, -1) ? def : (lua_toboolean(L, -1) != 0);
    lua_pop(L, 1);
    return out;
}

void pushPlacementFields(lua_State* L, const domain::map::TilePlacement& p) {
    lua_newtable(L);
    detail::setInt(L, "tileset", p.tilesetId);
    detail::setInt(L, "x", p.srcTileX);
    detail::setInt(L, "y", p.srcTileY);
    detail::setInt(L, "frames", p.animationFrames);
    detail::setInt(L, "speed_ms", p.animationSpeedMs);
    detail::setInt(L, "frame_step", p.animationFrameStep);
    detail::setInt(L, "roof_group", p.roofGroupId);
    detail::setBool(L, "flip_x", p.flipX);
    detail::setBool(L, "flip_y", p.flipY);
    detail::setInt(L, "rotation", p.rotation);
}

std::string mapLayerLowerName(domain::map::MapLayer layer) {
    switch (layer) {
        case domain::map::MapLayer::GROUND: return "ground";
        case domain::map::MapLayer::MASK_1: return "mask_1";
        case domain::map::MapLayer::MASK_2: return "mask_2";
        case domain::map::MapLayer::FRINGE_1: return "fringe_1";
        case domain::map::MapLayer::FRINGE_2: return "fringe_2";
        case domain::map::MapLayer::ROOF: return "roof";
    }
    return "ground";
}

} // namespace

const std::vector<EventCommandShorthand>& eventCommandShorthands() {
    static const std::vector<EventCommandShorthand> kShorthands = {
        {"show_dialogue", "dialogue", {"speakerName", "text", "portraitId", "choices"}},
        {"set_switch", "set_switch", {"switchId", "value", "scope"}},
        {"add_variable", "add_variable", {"variableId", "delta", "scope"}},
        {"start_quest", "start_quest", {"questId"}},
        {"complete_quest", "complete_quest", {"questId"}},
        {"open_bank", "open_bank", {}},
        {"open_crafting", "open_crafting", {"stationType"}},
        {"rebirth", "rebirth", {"classId"}},
        {"guild_donate", "guild_donate", {"itemId", "amount"}},
        {"guild_contributions", "guild_contributions", {}},
        {"promote", "promote", {}},
        {"repair_gear", "repair_gear", {"currencyItemId"}},
        {"respec_attributes", "respec_attributes", {"currencyItemId", "pricePerPoint"}},
        {"change_class", "change_class", {"classId", "currencyItemId", "cost"}},
        {"arena_queue", "arena_queue", {"action", "size"}},
        {"teach_spell", "teach_spell", {"spellId"}},
        {"run_common_event", "run_common_event", {"commonEventId"}},
        {"show_picture", "show_picture", {"pictureId", "title", "durationTicks"}},
        {"screen_effect", "screen_effect", {"kind", "colorHex", "alpha", "durationTicks", "intensity", "hold"}},
        {"camera_control", "camera_control", {"mode", "tileX", "tileY", "targetNpcId", "zoom", "durationTicks", "rail"}},
        {"move_npc", "move_npc", {"npcId", "direction", "steps", "faceOnly"}},
        {"text_input", "text_input", {"prompt", "variableId", "scope", "isNumeric", "defaultValue", "maxLength"}},
        {"show_message", "message", {"text"}},
        {"wait_ticks", "wait", {"ticks"}},
    };
    return kShorthands;
}

[[noreturn]] void raiseLuaError(lua_State* L, const char* msg) {
    luaL_error(L, "%s", msg ? msg : "Lua error");
    std::abort();
}

domain::map::MapLayer luaLayerOf(lua_State* /*L*/, std::string_view name) {
    const std::string lower = lowerAscii(name);
    for (auto layer : domain::map::kAllMapLayers) {
        if (mapLayerLowerName(layer) == lower) return layer;
    }
    throw std::runtime_error(
        "unknown layer '" + std::string(name) + "' (use ground, mask_1, mask_2, fringe_1, fringe_2, roof)"
    );
}

domain::map::TilePlacement luaPlacementOf(lua_State* L, int idx) {
    idx = detail::absIdx(L, idx);
    if (!lua_istable(L, idx)) {
        throw std::runtime_error("world.set_tile: give a tile table or nil");
    }
    domain::map::TilePlacement p;
    p.tilesetId = detail::fieldInt(L, idx, "tileset", 0);
    p.srcTileX = detail::fieldInt(L, idx, "x", -1);
    p.srcTileY = detail::fieldInt(L, idx, "y", -1);
    p.animationFrames = detail::fieldInt(L, idx, "frames", 1);
    p.animationSpeedMs = detail::fieldInt(L, idx, "speed_ms", 250);
    p.animationFrameStep = detail::fieldInt(L, idx, "frame_step", 1);
    p.roofGroupId = detail::fieldInt(L, idx, "roof_group", 0);
    p.flipX = detail::fieldBool(L, idx, "flip_x", false);
    p.flipY = detail::fieldBool(L, idx, "flip_y", false);
    p.rotation = detail::fieldInt(L, idx, "rotation", 0);

    if (p.tilesetId < 1) {
        throw std::runtime_error("world.set_tile: tileset must be a tileset id (1 or more)");
    }
    if (p.srcTileX < 0 || p.srcTileY < 0) {
        throw std::runtime_error("world.set_tile: give the tile's x and y on the sheet (0 or more)");
    }
    auto animProblems = domain::map::TileAnimation::problems(p);
    if (!animProblems.empty()) {
        throw std::runtime_error("world.set_tile: " + animProblems.front().second);
    }
    auto tfProblems = domain::map::TileTransform::problems(p);
    if (!tfProblems.empty()) {
        throw std::runtime_error("world.set_tile: " + tfProblems.front().second);
    }
    return p;
}

void pushTileTable(lua_State* L, const domain::script::ScriptTileSnapshot& tile) {
    lua_newtable(L);
    detail::setInt(L, "map_id", tile.mapId);
    detail::setInt(L, "x", tile.x);
    detail::setInt(L, "y", tile.y);

    lua_newtable(L);
    for (const auto& [layer, placement] : tile.layers) {
        pushPlacementFields(L, placement);
        const std::string lname = mapLayerLowerName(layer);
        lua_setfield(L, -2, lname.c_str());
    }
    lua_setfield(L, -2, "layers");

    pushJsonTree(L, domain::script::ScriptTileAttributes::toTree(tile.attribute));
    lua_setfield(L, -2, "attribute");

    lua_newtable(L);
    int n = 1;
    if (!std::holds_alternative<domain::map::tile_attr::None>(tile.attribute.data)) {
        pushJsonTree(L, domain::script::ScriptTileAttributes::toTree(tile.attribute));
        lua_rawseti(L, -2, n++);
    }
    for (const auto& extra : tile.extraAttributes) {
        if (std::holds_alternative<domain::map::tile_attr::None>(extra.data)) continue;
        pushJsonTree(L, domain::script::ScriptTileAttributes::toTree(extra));
        lua_rawseti(L, -2, n++);
    }
    lua_setfield(L, -2, "attributes");

    lua_newtable(L);
    for (const auto& tag : tile.tags) {
        lua_pushboolean(L, 1);
        lua_setfield(L, -2, tag.c_str());
    }
    lua_setfield(L, -2, "tags");

    detail::setStr(L, "material", tile.material);
    detail::setBool(L, "blocks", tile.blocks);
    detail::setBool(L, "edited", tile.edited);
}

nlohmann::json luaToTree(lua_State* L, int idx, int depth) {
    idx = detail::absIdx(L, idx);
    const int t = lua_type(L, idx);
    if (t == LUA_TNIL || t == LUA_TNONE) return nullptr;
    if (t == LUA_TBOOLEAN) return lua_toboolean(L, idx) != 0;
    if (t == LUA_TNUMBER) {
        const double d = detail::toDoubleSafe(L, idx);
        if (std::isfinite(d) && d == std::floor(d) &&
            std::fabs(d) <= static_cast<double>(std::numeric_limits<int>::max())) {
            return static_cast<int>(d);
        }
        return d;
    }
    if (t == LUA_TSTRING) {
        size_t len = 0;
        const char* s = lua_tolstring(L, idx, &len);
        return s ? std::string(s, len) : std::string{};
    }
    if (t == LUA_TTABLE && depth < 8) {
        nlohmann::json out = nlohmann::json::object();
        lua_pushnil(L);
        while (lua_next(L, idx) != 0) {
            const std::string key = detail::luaKeyToString(L, -2);
            out[key] = luaToTree(L, -1, depth + 1);
            lua_pop(L, 1);
        }
        return out;
    }
    return detail::luaValueToText(L, idx);
}

void pushJsonTree(lua_State* L, const nlohmann::json& tree) {
    if (tree.is_null()) {
        lua_pushnil(L);
    } else if (tree.is_boolean()) {
        lua_pushboolean(L, tree.get<bool>() ? 1 : 0);
    } else if (tree.is_number_integer()) {
        const int64_t v = tree.get<int64_t>();
        if (v >= std::numeric_limits<int>::min() && v <= std::numeric_limits<int>::max()) {
            lua_pushinteger(L, static_cast<lua_Integer>(v));
        } else {
            lua_pushnumber(L, static_cast<lua_Number>(v));
        }
    } else if (tree.is_number_unsigned()) {
        const uint64_t u = tree.get<uint64_t>();
        if (u <= static_cast<uint64_t>(std::numeric_limits<int>::max())) {
            lua_pushinteger(L, static_cast<lua_Integer>(u));
        } else {
            lua_pushnumber(L, static_cast<lua_Number>(u));
        }
    } else if (tree.is_number_float()) {
        lua_pushnumber(L, static_cast<lua_Number>(tree.get<double>()));
    } else if (tree.is_string()) {
        const auto& s = tree.get_ref<const std::string&>();
        lua_pushlstring(L, s.data(), s.size());
    } else if (tree.is_array()) {
        lua_createtable(L, static_cast<int>(tree.size()), 0);
        int i = 1;
        for (const auto& elem : tree) {
            pushJsonTree(L, elem);
            lua_rawseti(L, -2, i++);
        }
    } else if (tree.is_object()) {
        lua_newtable(L);
        for (auto it = tree.begin(); it != tree.end(); ++it) {
            pushJsonTree(L, it.value());
            lua_setfield(L, -2, it.key().c_str());
        }
    } else {
        lua_pushnil(L);
    }
}

nlohmann::json luaToJson(lua_State* L, int idx) {
    idx = detail::absIdx(L, idx);
    const int t = lua_type(L, idx);
    if (t == LUA_TNIL || t == LUA_TNONE) return nullptr;
    if (t == LUA_TBOOLEAN) return lua_toboolean(L, idx) != 0;
    if (t == LUA_TNUMBER) {
        if (lua_isinteger(L, idx)) {
            return static_cast<int64_t>(lua_tointeger(L, idx));
        }
        const double d = detail::toDoubleSafe(L, idx);
        if (std::isfinite(d) && d == std::floor(d) && std::fabs(d) < 9e15) {
            return static_cast<int64_t>(d);
        }
        return d;
    }
    if (t == LUA_TTABLE) {
        const lua_Unsigned n = lua_rawlen(L, idx);
        std::map<std::string, nlohmann::json> entries;
        size_t totalKeys = 0;
        lua_pushnil(L);
        while (lua_next(L, idx) != 0) {
            ++totalKeys;
            const std::string key = detail::luaKeyToString(L, -2);
            entries[key] = luaToJson(L, -1);
            lua_pop(L, 1);
        }
        if (n > 0 && totalKeys == static_cast<size_t>(n)) {
            nlohmann::json arr = nlohmann::json::array();
            for (lua_Unsigned i = 1; i <= n; ++i) {
                lua_rawgeti(L, idx, static_cast<lua_Integer>(i));
                arr.push_back(luaToJson(L, -1));
                lua_pop(L, 1);
            }
            return arr;
        }
        nlohmann::json obj = nlohmann::json::object();
        for (auto& [k, v] : entries) {
            obj[k] = std::move(v);
        }
        return obj;
    }
    return detail::luaValueToText(L, idx);
}

domain::event::EventCommand decodeEventCommand(lua_State* /*L*/, const nlohmann::json& j) {
    try {
        return domain::schema::fromJson<domain::event::EventCommand>(j);
    } catch (const std::exception& e) {
        std::string msg = e.what();
        const size_t nl = msg.find('\n');
        if (nl != std::string::npos) msg.resize(nl);
        if (msg.size() > 160) msg.resize(160);
        throw std::runtime_error("not a valid event command: " + msg);
    }
}

std::vector<domain::event::EventCommand> eventCommandsOf(lua_State* L, int idx) {
    const nlohmann::json j = luaToJson(L, idx);
    std::vector<domain::event::EventCommand> out;
    if (j.is_array()) {
        out.reserve(j.size());
        for (const auto& elem : j) {
            out.push_back(decodeEventCommand(L, elem));
        }
    } else {
        out.push_back(decodeEventCommand(L, j));
    }
    return out;
}

std::map<std::string, std::string> tableToStringMap(lua_State* L, int idx) {
    std::map<std::string, std::string> out;
    idx = detail::absIdx(L, idx);
    if (!lua_istable(L, idx)) return out;
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        const std::string key = detail::luaKeyToString(L, -2);
        const int vt = lua_type(L, -1);
        std::string val;
        if (vt == LUA_TBOOLEAN) {
            val = lua_toboolean(L, -1) ? "1" : "0";
        } else if (vt == LUA_TNUMBER) {
            const double d = detail::toDoubleSafe(L, -1);
            if (std::isfinite(d) && d == std::floor(d) && std::fabs(d) < 1e15) {
                val = std::to_string(static_cast<int64_t>(d));
            } else {
                val = detail::luaValueToText(L, -1);
            }
        } else {
            val = detail::luaValueToText(L, -1);
        }
        out[key] = std::move(val);
        lua_pop(L, 1);
    }
    return out;
}

void pushScheduleTable(lua_State* L, const domain::script::ScriptScheduleTrigger& s) {
    lua_newtable(L);
    detail::setStr(L, "id", s.scheduleId);
    detail::setStr(L, "name", s.name);
    detail::setStr(L, "phase", s.phase);
    detail::setInt(L, "seconds_before", s.secondsBefore);
    detail::setNum(L, "occurrence_ms", static_cast<double>(s.occurrenceMillis));
    detail::setBool(L, "recurring", s.recurring);
    lua_newtable(L);
    for (const auto& [k, v] : s.data) {
        detail::setStr(L, k.c_str(), v);
    }
    lua_setfield(L, -2, "data");
}

void pushObjectTable(lua_State* L, const domain::script::ScriptObjectSnapshot& o) {
    lua_newtable(L);
    detail::setStr(L, "id", o.id);
    detail::setStr(L, "kind", o.kind);
    detail::setInt(L, "map_id", o.mapId);
    detail::setInt(L, "x", o.x);
    detail::setInt(L, "y", o.y);
    detail::setInt(L, "width", o.width);
    detail::setInt(L, "height", o.height);
    if (o.ownerId.has_value()) detail::setStr(L, "owner_id", *o.ownerId);
    if (o.guildId.has_value()) detail::setStr(L, "guild_id", *o.guildId);
    detail::setInt(L, "hp", o.hp);
    detail::setInt(L, "max_hp", o.maxHp);
    lua_newtable(L);
    for (const auto& [k, v] : o.data) {
        detail::setStr(L, k.c_str(), v);
    }
    lua_setfield(L, -2, "data");
}

void pushSkillHitTable(lua_State* L, const domain::script::ScriptSkillHit& h) {
    lua_newtable(L);
    detail::setInt(L, "skill_id", h.skillId);
    detail::setStr(L, "reaction", h.reaction);
    detail::setInt(L, "map_id", h.mapId);
    detail::setStr(L, "instance_id", h.instanceId);
    detail::setInt(L, "npc_id", h.npcId);
    detail::setInt(L, "x", h.tileX);
    detail::setInt(L, "y", h.tileY);
    detail::setInt(L, "damage", h.damage);
    detail::setBool(L, "crit", h.crit);
    detail::setBool(L, "killed", h.killed);
}

void pushPlayerTable(lua_State* L, const domain::script::ScriptPlayerSnapshot& p) {
    lua_newtable(L);
    detail::setInt(L, "px", p.pixelX);
    detail::setInt(L, "py", p.pixelY);
    detail::setStr(L, "id", p.id);
    detail::setStr(L, "name", p.name);
    detail::setInt(L, "map_id", p.mapId);
    detail::setInt(L, "x", p.x);
    detail::setInt(L, "y", p.y);
    detail::setStr(L, "direction", domain::spatial::directionName(p.direction));
    detail::setInt(L, "level", p.level);
    detail::setInt(L, "class_id", p.classId);
    detail::setInt(L, "last_attack_tick", p.lastAttackTick);
    if (p.weaponItemId.has_value()) detail::setInt(L, "weapon_item_id", *p.weaponItemId);
    else { lua_pushnil(L); lua_setfield(L, -2, "weapon_item_id"); }
    if (p.ammoItemId.has_value()) detail::setInt(L, "ammo_item_id", *p.ammoItemId);
    else { lua_pushnil(L); lua_setfield(L, -2, "ammo_item_id"); }
    detail::setInt(L, "access_level", p.accessLevel);

    lua_newtable(L);
    for (const auto& [k, v] : p.variables) detail::setInt(L, k.c_str(), v);
    lua_setfield(L, -2, "variables");

    lua_createtable(L, static_cast<int>(p.companionNpcIds.size()), 0);
    for (size_t i = 0; i < p.companionNpcIds.size(); ++i) {
        lua_pushinteger(L, static_cast<lua_Integer>(p.companionNpcIds[i]));
        lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
    }
    lua_setfield(L, -2, "companions");
    detail::setInt(L, "party_size", p.partySize);

    lua_newtable(L);
    for (const auto& [k, v] : p.attributes) detail::setInt(L, k.c_str(), v);
    lua_setfield(L, -2, "attributes");

    lua_newtable(L);
    for (const auto& [k, v] : p.effectiveAttributes) detail::setInt(L, k.c_str(), v);
    lua_setfield(L, -2, "effective_attributes");

    lua_newtable(L);
    for (const auto& [k, v] : p.vitals) {
        lua_newtable(L);
        detail::setInt(L, "cur", v.cur);
        detail::setInt(L, "max", v.max);
        lua_setfield(L, -2, k.c_str());
    }
    lua_setfield(L, -2, "vitals");
}

void pushNpcTable(lua_State* L, const domain::script::ScriptNpcSnapshot& n) {
    lua_newtable(L);
    detail::setInt(L, "px", n.pixelX);
    detail::setInt(L, "py", n.pixelY);
    detail::setStr(L, "instance_id", n.instanceId);
    detail::setInt(L, "npc_id", n.npcId);
    detail::setStr(L, "name", n.name);
    detail::setInt(L, "map_id", n.mapId);
    detail::setInt(L, "x", n.x);
    detail::setInt(L, "y", n.y);
    detail::setStr(L, "direction", domain::spatial::directionName(n.direction));
    detail::setBool(L, "is_alive", n.isAlive);
    if (n.targetId.has_value()) detail::setStr(L, "target_id", *n.targetId);
    else { lua_pushnil(L); lua_setfield(L, -2, "target_id"); }
    if (n.variant.has_value()) detail::setStr(L, "variant", *n.variant);
    else { lua_pushnil(L); lua_setfield(L, -2, "variant"); }

    lua_newtable(L);
    for (const auto& [k, v] : n.threat) detail::setInt(L, k.c_str(), v);
    lua_setfield(L, -2, "threat");

    lua_newtable(L);
    for (const auto& [k, v] : n.attributes) detail::setInt(L, k.c_str(), v);
    lua_setfield(L, -2, "attributes");

    lua_newtable(L);
    for (const auto& [k, v] : n.vitals) {
        lua_newtable(L);
        detail::setInt(L, "cur", v.cur);
        detail::setInt(L, "max", v.max);
        lua_setfield(L, -2, k.c_str());
    }
    lua_setfield(L, -2, "vitals");
}

void pushEntityTable(lua_State* L, const domain::script::ScriptEntitySnapshot& e) {
    lua_newtable(L);
    detail::setInt(L, "px", e.pixelX);
    detail::setInt(L, "py", e.pixelY);
    detail::setBool(L, "is_player", e.isPlayer);
    detail::setStr(L, "id", e.id);
    detail::setInt(L, "map_id", e.mapId);
    detail::setInt(L, "x", e.x);
    detail::setInt(L, "y", e.y);
    detail::setStr(L, "name", e.name);
}

domain::script::ScriptWindow parseWindowTable(lua_State* L, int idx) {
    using namespace domain::script;
    idx = detail::absIdx(L, idx);
    if (!lua_istable(L, idx)) {
        throw std::runtime_error("world.open_window: expected window table");
    }

    ScriptWindow w;
    w.name = winStr(L, idx, "name", "", "window");
    w.title = winStr(L, idx, "title");
    w.hook = winStr(L, idx, "hook");
    w.layout = winStr(L, idx, "layout", "", "modal");
    w.closable = winBool(L, idx, "closable", "", true);
    w.cardColumns = winInt(L, idx, "card_columns", "cardColumns", 0);
    w.canvasWidth = winInt(L, idx, "canvas_width", "canvasWidth", ScriptWindow::kDefaultCanvasWidth);
    w.canvasHeight = winInt(L, idx, "canvas_height", "canvasHeight", ScriptWindow::kDefaultCanvasHeight);
    w.backdrop = winStr(L, idx, "backdrop", "", "window");

    auto forEachArr = [&](const char* k1, const char* k2, auto&& fn) {
        lua_getfield(L, idx, k1);
        if (detail::isNilOrNone(L, -1) && k2 && k2[0] != '\0') {
            lua_pop(L, 1);
            lua_getfield(L, idx, k2);
        }
        if (lua_istable(L, -1)) {
            const int arrIdx = lua_gettop(L);
            const lua_Unsigned len = lua_rawlen(L, arrIdx);
            for (lua_Unsigned i = 1; i <= len; ++i) {
                lua_rawgeti(L, arrIdx, static_cast<lua_Integer>(i));
                if (!detail::isNilOrNone(L, -1)) {
                    fn(lua_gettop(L));
                }
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
    };

    forEachArr("lines", "", [&](int elem) {
        w.lines.push_back(detail::luaValueToText(L, elem));
    });
    forEachArr("rows", "", [&](int elem) {
        if (!lua_istable(L, elem)) return;
        ScriptWindowRow r;
        r.label = winStr(L, elem, "label");
        r.value = winStr(L, elem, "value");
        r.action = winStr(L, elem, "action");
        r.iconId = winInt(L, elem, "icon_id", "iconId");
        r.spriteId = winInt(L, elem, "sprite_id", "spriteId");
        r.barValue = winInt(L, elem, "bar_value", "barValue", -1);
        r.barMax = winInt(L, elem, "bar_max", "barMax");
        r.barColor = winStrFallback(L, elem, "bar_color", "barColor");
        r.badge = winStr(L, elem, "badge");
        r.badgeColor = winStrFallback(L, elem, "badge_color", "badgeColor");
        r.color = winStr(L, elem, "color");
        w.rows.push_back(std::move(r));
    });
    forEachArr("buttons", "", [&](int elem) {
        if (!lua_istable(L, elem)) return;
        ScriptWindowButton b;
        b.id = winStr(L, elem, "id");
        b.label = winStr(L, elem, "label");
        b.enabled = winBool(L, elem, "enabled", "", true);
        b.color = winStr(L, elem, "color");
        b.iconId = winInt(L, elem, "icon_id", "iconId");
        w.buttons.push_back(std::move(b));
    });
    forEachArr("inputs", "", [&](int elem) {
        if (!lua_istable(L, elem)) return;
        ScriptWindowInput inp;
        inp.id = winStr(L, elem, "id");
        inp.label = winStr(L, elem, "label");
        inp.hint = winStr(L, elem, "hint");
        inp.initial = winStr(L, elem, "initial");
        inp.maxLength = winInt(L, elem, "max", "maxLength", 100);
        w.inputs.push_back(std::move(inp));
    });
    forEachArr("tabs", "", [&](int elem) {
        if (!lua_istable(L, elem)) return;
        ScriptWindowTab t;
        t.id = winStr(L, elem, "id");
        t.label = winStr(L, elem, "label");
        t.active = winBool(L, elem, "active", "", false);
        w.tabs.push_back(std::move(t));
    });
    forEachArr("bars", "", [&](int elem) {
        if (!lua_istable(L, elem)) return;
        ScriptWindowBar bar;
        bar.label = winStr(L, elem, "label");
        bar.value = winInt(L, elem, "value");
        bar.max = winInt(L, elem, "max", "", 100);
        bar.color = winStr(L, elem, "color");
        bar.text = winStr(L, elem, "text");
        w.bars.push_back(std::move(bar));
    });
    forEachArr("cards", "", [&](int elem) {
        if (!lua_istable(L, elem)) return;
        ScriptWindowCard c;
        c.id = winStr(L, elem, "id");
        c.title = winStr(L, elem, "title");
        c.subtitle = winStr(L, elem, "subtitle");
        c.badge = winStr(L, elem, "badge");
        c.badgeColor = winStrFallback(L, elem, "badge_color", "badgeColor");
        c.iconId = winInt(L, elem, "icon_id", "iconId");
        c.spriteId = winInt(L, elem, "sprite_id", "spriteId");
        c.barValue = winInt(L, elem, "bar_value", "barValue", -1);
        c.barMax = winInt(L, elem, "bar_max", "barMax");
        c.barColor = winStrFallback(L, elem, "bar_color", "barColor");
        c.color = winStr(L, elem, "color");
        c.action = winStr(L, elem, "action");
        c.selected = winBool(L, elem, "selected", "", false);
        c.enabled = winBool(L, elem, "enabled", "", true);
        w.cards.push_back(std::move(c));
    });
    forEachArr("canvas_nodes", "canvasNodes", [&](int elem) {
        if (!lua_istable(L, elem)) return;
        ScriptWindowCanvasNode n;
        n.id = winStr(L, elem, "id");
        n.kind = winStr(L, elem, "kind", "", "panel");
        n.x = winFloat(L, elem, "x", "", 0.0f);
        n.y = winFloat(L, elem, "y", "", 0.0f);
        n.w = winFloat(L, elem, "w", "width", 120.0f);
        n.h = winFloat(L, elem, "h", "height", 80.0f);
        n.zIndex = winInt(L, elem, "z_index", "zIndex", 0);
        n.alpha = winFloat(L, elem, "alpha", "", 1.0f);
        n.rotationDeg = winFloat(L, elem, "rotation_deg", "rotationDeg", 0.0f);
        n.text = winStr(L, elem, "text");
        n.subtitle = winStr(L, elem, "subtitle");
        n.color = winStr(L, elem, "color");
        n.bgColor = winStr(L, elem, "bg_color", "bgColor");
        n.picture = winStr(L, elem, "picture");
        n.iconId = winInt(L, elem, "icon_id", "iconId", 0);
        n.spriteId = winInt(L, elem, "sprite_id", "spriteId", 0);
        n.barValue = winInt(L, elem, "bar_value", "barValue", -1);
        n.barMax = winInt(L, elem, "bar_max", "barMax", 0);
        n.badge = winStr(L, elem, "badge");
        n.badgeColor = winStr(L, elem, "badge_color", "badgeColor");
        n.action = winStr(L, elem, "action");
        n.draggable = winBool(L, elem, "draggable", "", false);
        n.dragGroup = winStr(L, elem, "drag_group", "dragGroup");
        n.dropTarget = winBool(L, elem, "drop_target", "dropTarget", false);
        n.acceptGroup = winStr(L, elem, "accept_group", "acceptGroup");
        n.dropAction = winStr(L, elem, "drop_action", "dropAction");
        n.tweenMs = winInt(L, elem, "tween_ms", "tweenMs", 0);
        n.easing = winStr(L, elem, "easing", "", "ease_out");
        n.hoverScale = winFloat(L, elem, "hover_scale", "hoverScale", 1.0f);
        n.enabled = winBool(L, elem, "enabled", "", true);
        n.selected = winBool(L, elem, "selected", "", false);
        w.canvasNodes.push_back(std::move(n));
    });

    return w;
}

std::map<std::string, int> parseTerrainCosts(lua_State* L, int optsIdx) {
    std::map<std::string, int> out;
    optsIdx = detail::absIdx(L, optsIdx);
    if (!lua_istable(L, optsIdx)) return out;
    lua_getfield(L, optsIdx, "terrain_costs");
    if (lua_istable(L, -1)) {
        const int tblIdx = lua_gettop(L);
        lua_pushnil(L);
        while (lua_next(L, tblIdx) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING && lua_type(L, -1) == LUA_TNUMBER) {
                const std::string key = detail::luaKeyToString(L, -2);
                const int val = std::clamp(detail::toIntSafe(L, -1), 1, 16);
                out[key] = val;
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    return out;
}

} // namespace morgana::script
