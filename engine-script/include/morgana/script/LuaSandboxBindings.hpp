#pragma once

#include "morgana/domain/event/EventCommand.hpp"
#include "morgana/domain/map/TileModels.hpp"
#include "morgana/domain/script/ScriptEffect.hpp"
#include "morgana/domain/script/ScriptSystemHooks.hpp"
#include "morgana/domain/script/ScriptTiles.hpp"
#include "morgana/domain/script/ScriptWindow.hpp"
#include "morgana/domain/script/ScriptWorldView.hpp"

#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

struct lua_State;

namespace morgana::script {

struct WorldBindingContext {
    domain::script::ScriptWorldView* worldView = nullptr;
    std::vector<domain::script::ScriptEffect>* effectsOut = nullptr;
    int spawnCounter = 0;
};

struct EventCommandShorthand {
    const char* luaName;
    const char* eventType;
    std::vector<const char*> argFields;
};

// All 24 Lua event-command shorthands matching LuakSandboxConverters.kt::EVENT_COMMAND_SHORTHANDS.
const std::vector<EventCommandShorthand>& eventCommandShorthands();

// Safe C Lua error helper: formats into a stack buffer inside caller with NO live non-trivial locals.
[[noreturn]] void raiseLuaError(lua_State* L, const char* msg);

// Converters (engine-script/src/LuaSandboxConverters.cpp)
domain::map::MapLayer luaLayerOf(lua_State* L, std::string_view name);
domain::map::TilePlacement luaPlacementOf(lua_State* L, int idx);
void pushTileTable(lua_State* L, const domain::script::ScriptTileSnapshot& tile);
nlohmann::json luaToTree(lua_State* L, int idx, int depth = 0);
void pushJsonTree(lua_State* L, const nlohmann::json& tree);
nlohmann::json luaToJson(lua_State* L, int idx);
domain::event::EventCommand decodeEventCommand(lua_State* L, const nlohmann::json& j);
std::vector<domain::event::EventCommand> eventCommandsOf(lua_State* L, int idx);
std::map<std::string, std::string> tableToStringMap(lua_State* L, int idx);
void pushScheduleTable(lua_State* L, const domain::script::ScriptScheduleTrigger& s);
void pushObjectTable(lua_State* L, const domain::script::ScriptObjectSnapshot& o);
void pushSkillHitTable(lua_State* L, const domain::script::ScriptSkillHit& h);
void pushPlayerTable(lua_State* L, const domain::script::ScriptPlayerSnapshot& p);
void pushNpcTable(lua_State* L, const domain::script::ScriptNpcSnapshot& n);
void pushEntityTable(lua_State* L, const domain::script::ScriptEntitySnapshot& e);
domain::script::ScriptWindow parseWindowTable(lua_State* L, int idx);

// Terrain cost option parser shared by tiles & physics bindings.
std::map<std::string, int> parseTerrainCosts(lua_State* L, int optsIdx);

// World binding installers
void bindWorldTable(lua_State* L, WorldBindingContext* ctx);
void bindWorldExtended(lua_State* L, int worldIdx, WorldBindingContext* ctx);
void bindWorldTiles(lua_State* L, int worldIdx, WorldBindingContext* ctx);
void bindWorldSwarm(lua_State* L, int worldIdx, WorldBindingContext* ctx);
void bindWorldPhysics(lua_State* L, int worldIdx, WorldBindingContext* ctx);

} // namespace morgana::script
