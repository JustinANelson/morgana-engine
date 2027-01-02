#include "LuaBindingHelpers.hpp"
#include "morgana/domain/spatial/GridPathfinder.hpp"
#include "morgana/domain/spatial/GridVisibility.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <algorithm>
#include <cctype>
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

std::optional<domain::spatial::Direction> parseOptionalDir(std::string_view s) noexcept {
    if (s.empty()) return std::nullopt;
    for (auto d : domain::spatial::kAllDirections) {
        if (equalsIgnoreCase(domain::spatial::directionName(d), s)) return d;
    }
    return std::nullopt;
}

int wGetTile(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1) ||
            detail::isNilOrNone(L, 2) || detail::isNilOrNone(L, 3)) {
            lua_pushnil(L);
            return 1;
        }
        auto tile = ctx->worldView->getTile(
            detail::checkInt(L, 1), detail::checkInt(L, 2), detail::checkInt(L, 3)
        );
        if (!tile.has_value()) { lua_pushnil(L); return 1; }
        pushTileTable(L, *tile);
        return 1;
    });
}

int wIsWalkable(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1) ||
            detail::isNilOrNone(L, 2) || detail::isNilOrNone(L, 3)) {
            lua_pushboolean(L, 0);
            return 1;
        }
        const bool ok = ctx->worldView->isWalkable(
            detail::checkInt(L, 1), detail::checkInt(L, 2), detail::checkInt(L, 3)
        );
        lua_pushboolean(L, ok ? 1 : 0);
        return 1;
    });
}

std::optional<std::vector<domain::spatial::TileCoord>> queryPath(
    lua_State* L, ScriptWorldView& view, int arg6DefaultMaxNodes, bool alwaysEx
) {
    const int mapId = detail::checkInt(L, 1);
    const int fx = detail::checkInt(L, 2);
    const int fy = detail::checkInt(L, 3);
    const int tx = detail::checkInt(L, 4);
    const int ty = detail::checkInt(L, 5);
    if (lua_istable(L, 6)) {
        return view.findPathEx(
            mapId, fx, fy, tx, ty,
            detail::fieldInt(L, 6, "max_nodes", domain::spatial::GridPathfinder::kDefaultMaxNodes),
            detail::fieldBool(L, 6, "diagonal", false),
            detail::fieldBool(L, 6, "ignore_entities", false),
            detail::fieldBool(L, 6, "ignore_objects", false),
            detail::fieldInt(L, 6, "stop_distance", 0),
            detail::fieldInt(L, 6, "max_climb", 8),
            detail::fieldInt(L, 6, "max_drop", 8),
            detail::fieldBool(L, 6, "use_terrain_cost", false),
            parseTerrainCosts(L, 6)
        );
    }
    const int maxNodes = detail::optInt(L, 6, arg6DefaultMaxNodes);
    if (alwaysEx) {
        return view.findPathEx(mapId, fx, fy, tx, ty, maxNodes);
    }
    return view.findPath(mapId, fx, fy, tx, ty, maxNodes);
}

int wFindPath(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView) { lua_pushnil(L); return 1; }
        auto path = queryPath(L, *ctx->worldView, ScriptTileQueries::kDefaultPathNodes, false);
        if (!path.has_value()) { lua_pushnil(L); return 1; }
        lua_createtable(L, static_cast<int>(path->size()), 0);
        for (size_t i = 0; i < path->size(); ++i) {
            lua_newtable(L);
            detail::setInt(L, "x", (*path)[i].x);
            detail::setInt(L, "y", (*path)[i].y);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        return 1;
    });
}

int wNextStep(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView) { lua_pushnil(L); return 1; }
        const int fx = detail::checkInt(L, 2);
        const int fy = detail::checkInt(L, 3);
        auto path = queryPath(L, *ctx->worldView, domain::spatial::GridPathfinder::kDefaultMaxNodes, true);
        if (!path.has_value() || path->empty()) { lua_pushnil(L); return 1; }
        const auto& first = path->front();
        const auto dir = domain::spatial::directionFromDelta(
            std::clamp(first.x - fx, -1, 1),
            std::clamp(first.y - fy, -1, 1)
        );
        if (!dir.has_value()) { lua_pushnil(L); return 1; }
        lua_newtable(L);
        detail::setInt(L, "x", first.x);
        detail::setInt(L, "y", first.y);
        detail::setStr(L, "dir", domain::spatial::directionName(*dir));
        return 1;
    });
}

int wFlowStep(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || !lua_istable(L, 4)) { lua_pushnil(L); return 1; }
        const int mapId = detail::checkInt(L, 1);
        const int fx = detail::checkInt(L, 2);
        const int fy = detail::checkInt(L, 3);
        std::vector<domain::spatial::TileCoord> goals;
        const lua_Unsigned len = lua_rawlen(L, 4);
        for (lua_Unsigned i = 1; i <= len; ++i) {
            lua_rawgeti(L, 4, static_cast<lua_Integer>(i));
            if (lua_istable(L, -1)) {
                lua_getfield(L, -1, "x");
                lua_getfield(L, -2, "y");
                if (lua_type(L, -2) == LUA_TNUMBER && lua_type(L, -1) == LUA_TNUMBER) {
                    goals.push_back(domain::spatial::TileCoord{
                        detail::toIntSafe(L, -2), detail::toIntSafe(L, -1)
                    });
                }
                lua_pop(L, 2);
            }
            lua_pop(L, 1);
        }
        const int maxRange = detail::optInt(L, 5, domain::spatial::GridPathfinder::kDefaultFlowMaxRange);
        auto res = ctx->worldView->flowStep(mapId, fx, fy, goals, maxRange);
        if (!res.has_value()) { lua_pushnil(L); return 1; }
        const auto [dir, dist] = *res;
        lua_newtable(L);
        detail::setInt(L, "x", fx + domain::spatial::directionDx(dir));
        detail::setInt(L, "y", fy + domain::spatial::directionDy(dir));
        detail::setStr(L, "dir", domain::spatial::directionName(dir));
        detail::setInt(L, "dist", dist);
        return 1;
    });
}

int wLineOfSight(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView) { lua_pushboolean(L, 0); return 1; }
        const bool ok = ctx->worldView->lineOfSight(
            detail::checkInt(L, 1), detail::checkInt(L, 2), detail::checkInt(L, 3),
            detail::checkInt(L, 4), detail::checkInt(L, 5)
        );
        lua_pushboolean(L, ok ? 1 : 0);
        return 1;
    });
}

int wRaycast(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView) { lua_pushnil(L); return 1; }
        const int maxSteps = detail::optInt(L, 6, domain::spatial::GridVisibility::kDefaultMaxRaySteps);
        auto res = ctx->worldView->raycast(
            detail::checkInt(L, 1), detail::checkInt(L, 2), detail::checkInt(L, 3),
            detail::checkInt(L, 4), detail::checkInt(L, 5), maxSteps
        );
        if (!res.has_value()) { lua_pushnil(L); return 1; }
        lua_newtable(L);
        detail::setBool(L, "hit", res->hit);
        detail::setInt(L, "x", res->tileX);
        detail::setInt(L, "y", res->tileY);
        detail::setInt(L, "last_open_x", res->lastOpenX);
        detail::setInt(L, "last_open_y", res->lastOpenY);
        detail::setInt(L, "steps", res->steps);
        return 1;
    });
}

int wVisibleTiles(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView) { lua_newtable(L); return 1; }
        std::optional<domain::spatial::Direction> facing = std::nullopt;
        if (!detail::isNilOrNone(L, 5)) {
            facing = parseOptionalDir(detail::checkStr(L, 5));
        }
        const int coneDeg = detail::optInt(L, 6, 180);
        const auto tiles = ctx->worldView->visibleTiles(
            detail::checkInt(L, 1), detail::checkInt(L, 2), detail::checkInt(L, 3),
            detail::checkInt(L, 4), facing, coneDeg
        );
        lua_createtable(L, static_cast<int>(tiles.size()), 0);
        for (size_t i = 0; i < tiles.size(); ++i) {
            lua_newtable(L);
            detail::setInt(L, "x", tiles[i].x);
            detail::setInt(L, "y", tiles[i].y);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        return 1;
    });
}

int wSetTile(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        const int mapId = detail::checkInt(L, 1);
        const int x = detail::checkInt(L, 2);
        const int y = detail::checkInt(L, 3);
        const auto layer = luaLayerOf(L, detail::checkStr(L, 4));
        std::optional<domain::map::TilePlacement> placement = std::nullopt;
        if (!detail::isNilOrNone(L, 5)) {
            placement = luaPlacementOf(L, 5);
        }
        ctx->effectsOut->emplace_back(se::SetTileLayer{mapId, x, y, layer, std::move(placement)});
        return 0;
    });
}

int wSetTileAttribute(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        domain::map::TileAttribute attr;
        try {
            attr = ScriptTileAttributes::fromTree(luaToTree(L, 4));
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string("world.set_tile_attribute: ") + e.what());
        }
        const std::string_view type = ScriptTileAttributes::typeOf(attr);
        if (ScriptTileAttributes::isNotSettable(type)) {
            throw std::runtime_error(
                "world.set_tile_attribute: " + std::string(type) +
                " tiles are laid out when a map loads and cannot be set by a script"
            );
        }
        ctx->effectsOut->emplace_back(se::SetTileAttribute{
            detail::checkInt(L, 1), detail::checkInt(L, 2), detail::checkInt(L, 3), std::move(attr)
        });
        return 0;
    });
}

int wRestoreTile(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1) ||
            detail::isNilOrNone(L, 2) || detail::isNilOrNone(L, 3)) return 0;
        ctx->effectsOut->emplace_back(se::RestoreTile{
            detail::checkInt(L, 1), detail::checkInt(L, 2), detail::checkInt(L, 3)
        });
        return 0;
    });
}

int wTurnState(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || detail::isNilOrNone(L, 1)) { lua_pushnil(L); return 1; }
        auto st = ctx->worldView->turnState(detail::checkInt(L, 1));
        if (!st.has_value()) { lua_pushnil(L); return 1; }
        lua_newtable(L);
        detail::setInt(L, "round", st->round);
        detail::setInt(L, "phase_index", st->phaseIndex);
        detail::setStr(L, "phase", st->phase);
        detail::setStr(L, "active_id", st->activeParticipantId);
        detail::setInt(L, "ticks_remaining", st->ticksRemaining);
        lua_createtable(L, static_cast<int>(st->participants.size()), 0);
        for (size_t i = 0; i < st->participants.size(); ++i) {
            lua_pushlstring(L, st->participants[i].data(), st->participants[i].size());
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        lua_setfield(L, -2, "participants");
        return 1;
    });
}

int wStartTurns(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        const int mapId = detail::checkInt(L, 1);
        std::vector<std::string> ids;
        if (lua_istable(L, 2)) {
            const lua_Unsigned len = lua_rawlen(L, 2);
            for (lua_Unsigned i = 1; i <= len; ++i) {
                lua_rawgeti(L, 2, static_cast<lua_Integer>(i));
                ids.push_back(detail::isNilOrNone(L, -1) ? std::string{} : detail::luaValueToText(L, -1));
                lua_pop(L, 1);
            }
        }
        ctx->effectsOut->emplace_back(se::StartTurns{mapId, std::move(ids), detail::optStr(L, 3, "")});
        return 0;
    });
}

int wAdvanceTurn(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1)) return 0;
        ctx->effectsOut->emplace_back(se::AdvanceTurn{detail::checkInt(L, 1)});
        return 0;
    });
}

int wEndTurns(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1)) return 0;
        ctx->effectsOut->emplace_back(se::EndTurns{detail::checkInt(L, 1)});
        return 0;
    });
}

int wSetTileHighlights(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut) return 0;
        const std::string charId = detail::checkStr(L, 1);
        const int mapId = detail::checkInt(L, 2);
        const std::string group = detail::optStr(L, 3, "default");
        std::vector<domain::game::TileHighlight> tiles;
        if (lua_istable(L, 4)) {
            const lua_Unsigned count = std::min<lua_Unsigned>(lua_rawlen(L, 4), 256);
            tiles.reserve(static_cast<size_t>(count));
            for (lua_Unsigned i = 1; i <= count; ++i) {
                lua_rawgeti(L, 4, static_cast<lua_Integer>(i));
                if (lua_istable(L, -1)) {
                    const int eIdx = lua_gettop(L);
                    domain::game::TileHighlight th;
                    th.x = detail::fieldInt(L, eIdx, "x", 0);
                    th.y = detail::fieldInt(L, eIdx, "y", 0);
                    th.colorHex = detail::fieldExactStr(L, eIdx, "color", "#38bdf8");
                    th.alpha = std::clamp(static_cast<float>(detail::fieldDouble(L, eIdx, "alpha", 0.35)), 0.0f, 1.0f);
                    th.label = detail::fieldExactStr(L, eIdx, "label", "");
                    tiles.push_back(std::move(th));
                }
                lua_pop(L, 1);
            }
        }
        ctx->effectsOut->emplace_back(se::SetTileHighlights{charId, mapId, group, std::move(tiles)});
        return 0;
    });
}

int wClearTileHighlights(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1)) return 0;
        ctx->effectsOut->emplace_back(se::ClearTileHighlights{
            detail::checkStr(L, 1), detail::optStr(L, 2, "")
        });
        return 0;
    });
}

int wSpawnSwarm(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1)) return 0;
        const int mapId = detail::checkInt(L, 1);
        std::string kind = "swarm";
        int spriteId = 0;
        float x = 0.0f;
        float y = 0.0f;
        int count = 1;
        float spread = 0.0f;
        int hp = 10;
        float speed = 0.0f;
        int damage = 5;
        float radius = 0.35f;
        if (lua_istable(L, 2)) {
            kind = detail::fieldExactStr(L, 2, "kind", "swarm");
            spriteId = detail::fieldInt(L, 2, "sprite_id", 0);
            x = static_cast<float>(detail::fieldDouble(L, 2, "x", 0.0));
            y = static_cast<float>(detail::fieldDouble(L, 2, "y", 0.0));
            count = detail::fieldInt(L, 2, "count", 1);
            spread = static_cast<float>(detail::fieldDouble(L, 2, "spread", 0.0));
            hp = detail::fieldInt(L, 2, "hp", 10);
            speed = static_cast<float>(detail::fieldDouble(L, 2, "speed", 0.0));
            damage = detail::fieldInt(L, 2, "damage", 5);
            radius = static_cast<float>(detail::fieldDouble(L, 2, "radius", 0.35));
        }
        ctx->effectsOut->emplace_back(se::SpawnSwarm{
            mapId, std::move(kind), spriteId, x, y,
            std::clamp(count, 1, 512),
            std::clamp(spread, 0.0f, 64.0f),
            std::max(1, hp),
            std::max(0.0f, speed),
            std::max(0, damage),
            std::clamp(radius, 0.15f, 1.5f)
        });
        return 0;
    });
}

int wClearSwarm(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1)) return 0;
        const int mapId = detail::checkInt(L, 1);
        const std::string kind = detail::isExactString(L, 2) ? detail::checkStr(L, 2) : std::string{};
        ctx->effectsOut->emplace_back(se::ClearSwarm{mapId, kind});
        return 0;
    });
}

int wSwarmCount(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView) { lua_pushinteger(L, 0); return 1; }
        const int mapId = detail::checkInt(L, 1);
        const std::string raw = detail::optStr(L, 2, "");
        bool blank = true;
        for (char c : raw) {
            if (!std::isspace(static_cast<unsigned char>(c))) { blank = false; break; }
        }
        std::optional<std::string_view> kind = blank ? std::nullopt : std::optional<std::string_view>(raw);
        lua_pushinteger(L, ctx->worldView->swarmCount(mapId, kind));
        return 1;
    });
}

int wPhysicsImpulse(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || !detail::isExactString(L, 1)) return 0;
        const std::string entityId = detail::checkStr(L, 1);
        const float vx = (lua_type(L, 2) == LUA_TNUMBER) ? static_cast<float>(detail::toDoubleSafe(L, 2)) : 0.0f;
        const float vy = (lua_type(L, 3) == LUA_TNUMBER) ? static_cast<float>(detail::toDoubleSafe(L, 3)) : 0.0f;
        ctx->effectsOut->emplace_back(se::PhysicsImpulse{entityId, vx, vy});
        return 0;
    });
}

int wPhysicsState(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView || !detail::isExactString(L, 1)) { lua_pushnil(L); return 1; }
        auto body = ctx->worldView->physicsState(detail::checkStr(L, 1));
        if (!body.has_value()) { lua_pushnil(L); return 1; }
        lua_newtable(L);
        detail::setNum(L, "vx", static_cast<double>(body->vx));
        detail::setNum(L, "vy", static_cast<double>(body->vy));
        detail::setNum(L, "altitude_px", static_cast<double>(body->altitudePx));
        detail::setBool(L, "grounded", body->grounded);
        detail::setBool(L, "on_ladder", body->onLadder);
        return 1;
    });
}

int wReachableTiles(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->worldView) { lua_newtable(L); return 1; }
        const int mapId = detail::checkInt(L, 1);
        const int fx = detail::checkInt(L, 2);
        const int fy = detail::checkInt(L, 3);
        const int range = std::clamp(detail::checkInt(L, 4), 0, 64);
        const bool hasOpts = lua_istable(L, 5);
        const auto reached = ctx->worldView->reachableTiles(
            mapId, fx, fy, range,
            hasOpts ? detail::fieldBool(L, 5, "diagonal", false) : false,
            hasOpts ? detail::fieldBool(L, 5, "ignore_entities", false) : false,
            hasOpts ? detail::fieldBool(L, 5, "ignore_objects", false) : false,
            hasOpts ? detail::fieldInt(L, 5, "max_climb", 8) : 8,
            hasOpts ? detail::fieldInt(L, 5, "max_drop", 8) : 8,
            hasOpts ? detail::fieldBool(L, 5, "use_terrain_cost", false) : false,
            hasOpts ? parseTerrainCosts(L, 5) : std::map<std::string, int>{}
        );
        lua_createtable(L, static_cast<int>(reached.size()), 0);
        int idx = 1;
        for (const auto& [coord, cost] : reached) {
            lua_newtable(L);
            detail::setInt(L, "x", coord.x);
            detail::setInt(L, "y", coord.y);
            detail::setInt(L, "cost", cost);
            lua_rawseti(L, -2, idx++);
        }
        return 1;
    });
}

int wSpawnBulletPattern(lua_State* L) {
    return detail::guardedLuaCall(L, [&]() -> int {
        auto* ctx = detail::getCtx(L);
        if (!ctx || !ctx->effectsOut || detail::isNilOrNone(L, 1) || !lua_istable(L, 2)) return 0;
        const int mapId = detail::checkInt(L, 1);
        se::SpawnBulletPattern eff;
        eff.mapId = mapId;
        eff.sourceEntityId = detail::fieldExactStr(L, 2, "source_id", "world");
        eff.isFromPlayer = detail::fieldBool(L, 2, "is_player", false);
        eff.tileX = detail::fieldInt(L, 2, "x", 0);
        eff.tileY = detail::fieldInt(L, 2, "y", 0);
        eff.originPx = static_cast<float>(detail::fieldDouble(L, 2, "px", -1.0));
        eff.originPy = static_cast<float>(detail::fieldDouble(L, 2, "py", -1.0));
        eff.pattern = detail::fieldExactStr(L, 2, "pattern", "radial");
        eff.count = detail::fieldInt(L, 2, "count", 8);
        eff.angleDeg = static_cast<float>(detail::fieldDouble(L, 2, "angle_deg", 0.0));
        eff.spreadDeg = static_cast<float>(detail::fieldDouble(L, 2, "spread_deg", 60.0));
        eff.arms = detail::fieldInt(L, 2, "arms", 1);
        eff.spiralStepDeg = static_cast<float>(detail::fieldDouble(L, 2, "spiral_step_deg", 15.0));
        eff.speedPxPerTick = static_cast<float>(detail::fieldDouble(L, 2, "speed", 6.0));
        eff.speedStep = static_cast<float>(detail::fieldDouble(L, 2, "speed_step", 0.0));
        eff.rangePx = static_cast<float>(detail::fieldDouble(L, 2, "range_px", 320.0));
        eff.spriteId = detail::fieldInt(L, 2, "sprite_id", 1);
        eff.damage = detail::fieldInt(L, 2, "damage", 1);
        eff.pierce = detail::fieldBool(L, 2, "pierce", false);
        eff.accel = static_cast<float>(detail::fieldDouble(L, 2, "accel", 0.0));
        eff.turnRateDegPerTick = static_cast<float>(detail::fieldDouble(L, 2, "turn_rate_deg", 0.0));
        eff.waveAmp = static_cast<float>(detail::fieldDouble(L, 2, "wave_amp", 0.0));
        eff.waveFreqRad = static_cast<float>(detail::fieldDouble(L, 2, "wave_freq", 0.0));
        eff.homingTargetId = detail::fieldExactStr(L, 2, "homing_target_id", "");
        eff.homingTurnDegPerTick = static_cast<float>(detail::fieldDouble(L, 2, "homing_turn_deg", 0.0));
        eff.hitRadiusPx = static_cast<float>(detail::fieldDouble(L, 2, "hit_radius_px", 0.0));
        eff.targetId = detail::fieldExactStr(L, 2, "target_id", "");
        eff.scaleWithSource = detail::fieldBool(L, 2, "scale_with_source", false);
        ctx->effectsOut->emplace_back(std::move(eff));
        return 0;
    });
}

} // namespace

void bindWorldTiles(lua_State* L, int worldIdx, WorldBindingContext* ctx) {
    detail::setWorldFn(L, worldIdx, "get_tile", &wGetTile, ctx);
    detail::setWorldFn(L, worldIdx, "is_walkable", &wIsWalkable, ctx);
    detail::setWorldFn(L, worldIdx, "find_path", &wFindPath, ctx);
    detail::setWorldFn(L, worldIdx, "next_step", &wNextStep, ctx);
    detail::setWorldFn(L, worldIdx, "flow_step", &wFlowStep, ctx);
    detail::setWorldFn(L, worldIdx, "line_of_sight", &wLineOfSight, ctx);
    detail::setWorldFn(L, worldIdx, "raycast", &wRaycast, ctx);
    detail::setWorldFn(L, worldIdx, "visible_tiles", &wVisibleTiles, ctx);
    detail::setWorldFn(L, worldIdx, "set_tile", &wSetTile, ctx);
    detail::setWorldFn(L, worldIdx, "set_tile_attribute", &wSetTileAttribute, ctx);
    detail::setWorldFn(L, worldIdx, "restore_tile", &wRestoreTile, ctx);
    detail::setWorldFn(L, worldIdx, "turn_state", &wTurnState, ctx);
    detail::setWorldFn(L, worldIdx, "start_turns", &wStartTurns, ctx);
    detail::setWorldFn(L, worldIdx, "advance_turn", &wAdvanceTurn, ctx);
    detail::setWorldFn(L, worldIdx, "end_turns", &wEndTurns, ctx);
    detail::setWorldFn(L, worldIdx, "set_tile_highlights", &wSetTileHighlights, ctx);
    detail::setWorldFn(L, worldIdx, "clear_tile_highlights", &wClearTileHighlights, ctx);
}

void bindWorldSwarm(lua_State* L, int worldIdx, WorldBindingContext* ctx) {
    detail::setWorldFn(L, worldIdx, "spawn_swarm", &wSpawnSwarm, ctx);
    detail::setWorldFn(L, worldIdx, "clear_swarm", &wClearSwarm, ctx);
    detail::setWorldFn(L, worldIdx, "swarm_count", &wSwarmCount, ctx);
}

void bindWorldPhysics(lua_State* L, int worldIdx, WorldBindingContext* ctx) {
    detail::setWorldFn(L, worldIdx, "physics_impulse", &wPhysicsImpulse, ctx);
    detail::setWorldFn(L, worldIdx, "physics_state", &wPhysicsState, ctx);
    detail::setWorldFn(L, worldIdx, "reachable_tiles", &wReachableTiles, ctx);
    detail::setWorldFn(L, worldIdx, "spawn_bullet_pattern", &wSpawnBulletPattern, ctx);
}

} // namespace morgana::script
