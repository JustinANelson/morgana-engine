#pragma once

#include "morgana/script/LuaSandboxBindings.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
}

namespace morgana::script::detail {

inline WorldBindingContext* getCtx(lua_State* L) {
    return static_cast<WorldBindingContext*>(lua_touserdata(L, lua_upvalueindex(1)));
}

inline int absIdx(lua_State* L, int idx) {
    return lua_absindex(L, idx);
}

inline std::string luaValueToText(lua_State* L, int idx) {
    idx = absIdx(L, idx);
    const int t = lua_type(L, idx);
    if (t == LUA_TSTRING) {
        size_t len = 0;
        const char* s = lua_tolstring(L, idx, &len);
        return s ? std::string(s, len) : std::string{};
    }
    if (t == LUA_TNUMBER) {
        if (lua_isinteger(L, idx)) {
            return std::to_string(static_cast<int64_t>(lua_tointeger(L, idx)));
        }
        const double d = static_cast<double>(lua_tonumber(L, idx));
        if (std::isfinite(d) && d == std::floor(d) && std::fabs(d) < 1e15) {
            return std::to_string(static_cast<int64_t>(d));
        }
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.17g", d);
        return std::string(buf);
    }
    if (t == LUA_TBOOLEAN) {
        return lua_toboolean(L, idx) ? "true" : "false";
    }
    if (t == LUA_TNIL || t == LUA_TNONE) {
        return "nil";
    }
    return lua_typename(L, t);
}

inline std::string luaKeyToString(lua_State* L, int keyIdx) {
    // Never mutate the key slot at keyIdx while iterating with lua_next.
    return luaValueToText(L, keyIdx);
}

inline bool isNilOrNone(lua_State* L, int idx) {
    return lua_isnoneornil(L, idx) != 0;
}

inline bool isExactString(lua_State* L, int idx) {
    return lua_type(L, idx) == LUA_TSTRING;
}

inline bool isExactNumber(lua_State* L, int idx) {
    return lua_type(L, idx) == LUA_TNUMBER;
}

inline bool isExactBool(lua_State* L, int idx) {
    return lua_type(L, idx) == LUA_TBOOLEAN;
}

inline bool isExactInt(lua_State* L, int idx) {
    if (lua_type(L, idx) != LUA_TNUMBER) return false;
    if (lua_isinteger(L, idx)) return true;
    const double d = static_cast<double>(lua_tonumber(L, idx));
    return std::isfinite(d) && d == std::floor(d) &&
           d >= static_cast<double>(std::numeric_limits<int>::min()) &&
           d <= static_cast<double>(std::numeric_limits<int>::max());
}

inline int toIntSafe(lua_State* L, int idx) {
    if (lua_isinteger(L, idx)) {
        return static_cast<int>(lua_tointeger(L, idx));
    }
    return static_cast<int>(static_cast<int64_t>(std::trunc(static_cast<double>(lua_tonumber(L, idx)))));
}

inline int64_t toLongSafe(lua_State* L, int idx) {
    if (lua_isinteger(L, idx)) {
        return static_cast<int64_t>(lua_tointeger(L, idx));
    }
    return static_cast<int64_t>(std::trunc(static_cast<double>(lua_tonumber(L, idx))));
}

inline double toDoubleSafe(lua_State* L, int idx) {
    return static_cast<double>(lua_tonumber(L, idx));
}

inline std::string checkStr(lua_State* L, int idx) {
    const int t = lua_type(L, idx);
    if (t == LUA_TSTRING) {
        size_t len = 0;
        const char* s = lua_tolstring(L, idx, &len);
        return s ? std::string(s, len) : std::string{};
    }
    if (t == LUA_TNUMBER) {
        return luaValueToText(L, idx);
    }
    throw std::runtime_error("bad argument #" + std::to_string(idx) + " (string expected, got " + luaL_typename(L, idx) + ")");
}

inline int checkInt(lua_State* L, int idx) {
    int isnum = 0;
    const lua_Integer v = lua_tointegerx(L, idx, &isnum);
    if (isnum) return static_cast<int>(v);
    int isflt = 0;
    const lua_Number d = lua_tonumberx(L, idx, &isflt);
    if (isflt) return static_cast<int>(static_cast<int64_t>(std::trunc(static_cast<double>(d))));
    throw std::runtime_error("bad argument #" + std::to_string(idx) + " (number expected, got " + luaL_typename(L, idx) + ")");
}

inline int64_t checkLong(lua_State* L, int idx) {
    int isnum = 0;
    const lua_Integer v = lua_tointegerx(L, idx, &isnum);
    if (isnum) return static_cast<int64_t>(v);
    int isflt = 0;
    const lua_Number d = lua_tonumberx(L, idx, &isflt);
    if (isflt) return static_cast<int64_t>(std::trunc(static_cast<double>(d)));
    throw std::runtime_error("bad argument #" + std::to_string(idx) + " (number expected, got " + luaL_typename(L, idx) + ")");
}

inline double checkDouble(lua_State* L, int idx) {
    int isnum = 0;
    const lua_Number v = lua_tonumberx(L, idx, &isnum);
    if (isnum) return static_cast<double>(v);
    throw std::runtime_error("bad argument #" + std::to_string(idx) + " (number expected, got " + luaL_typename(L, idx) + ")");
}

inline std::string optStr(lua_State* L, int idx, std::string_view def = "") {
    if (isNilOrNone(L, idx)) return std::string(def);
    return checkStr(L, idx);
}

inline std::optional<std::string> optStrNullable(lua_State* L, int idx) {
    if (isNilOrNone(L, idx)) return std::nullopt;
    return checkStr(L, idx);
}

inline int optInt(lua_State* L, int idx, int def) {
    if (isNilOrNone(L, idx)) return def;
    return checkInt(L, idx);
}

inline int64_t optLong(lua_State* L, int idx, int64_t def) {
    if (isNilOrNone(L, idx)) return def;
    return checkLong(L, idx);
}

inline double optDouble(lua_State* L, int idx, double def) {
    if (isNilOrNone(L, idx)) return def;
    return checkDouble(L, idx);
}

inline bool optBool(lua_State* L, int idx, bool def) {
    if (isNilOrNone(L, idx)) return def;
    return lua_toboolean(L, idx) != 0;
}

inline std::string fieldStr(lua_State* L, int tblIdx, const char* key, std::string_view def = "") {
    tblIdx = absIdx(L, tblIdx);
    lua_getfield(L, tblIdx, key);
    std::string out = isNilOrNone(L, -1) ? std::string(def) : luaValueToText(L, -1);
    lua_pop(L, 1);
    return out;
}

inline std::string fieldExactStr(lua_State* L, int tblIdx, const char* key, std::string_view def = "") {
    tblIdx = absIdx(L, tblIdx);
    lua_getfield(L, tblIdx, key);
    std::string out(def);
    if (lua_type(L, -1) == LUA_TSTRING) {
        size_t len = 0;
        const char* s = lua_tolstring(L, -1, &len);
        if (s) out.assign(s, len);
    }
    lua_pop(L, 1);
    return out;
}

inline int fieldInt(lua_State* L, int tblIdx, const char* key, int def) {
    tblIdx = absIdx(L, tblIdx);
    lua_getfield(L, tblIdx, key);
    int out = def;
    if (lua_type(L, -1) == LUA_TNUMBER) {
        out = toIntSafe(L, -1);
    }
    lua_pop(L, 1);
    return out;
}

inline double fieldDouble(lua_State* L, int tblIdx, const char* key, double def) {
    tblIdx = absIdx(L, tblIdx);
    lua_getfield(L, tblIdx, key);
    double out = def;
    if (lua_type(L, -1) == LUA_TNUMBER) {
        out = toDoubleSafe(L, -1);
    }
    lua_pop(L, 1);
    return out;
}

inline bool fieldBool(lua_State* L, int tblIdx, const char* key, bool def) {
    tblIdx = absIdx(L, tblIdx);
    lua_getfield(L, tblIdx, key);
    bool out = def;
    if (lua_type(L, -1) == LUA_TBOOLEAN) {
        out = lua_toboolean(L, -1) != 0;
    }
    lua_pop(L, 1);
    return out;
}

inline void setStr(lua_State* L, const char* key, std::string_view val) {
    lua_pushlstring(L, val.data(), val.size());
    lua_setfield(L, -2, key);
}

inline void setInt(lua_State* L, const char* key, int64_t val) {
    lua_pushinteger(L, static_cast<lua_Integer>(val));
    lua_setfield(L, -2, key);
}

inline void setNum(lua_State* L, const char* key, double val) {
    lua_pushnumber(L, static_cast<lua_Number>(val));
    lua_setfield(L, -2, key);
}

inline void setBool(lua_State* L, const char* key, bool val) {
    lua_pushboolean(L, val ? 1 : 0);
    lua_setfield(L, -2, key);
}

inline void setWorldFn(lua_State* L, int worldIdx, const char* name, lua_CFunction fn, WorldBindingContext* ctx) {
    lua_pushlightuserdata(L, ctx);
    lua_pushcclosure(L, fn, 1);
    lua_setfield(L, worldIdx, name);
}

// Wraps a C++ body that returns the number of pushed Lua results and may throw std::exception.
// Guarantees no non-trivial C++ local is alive if luaL_error performs a longjmp.
template <typename Fn>
int guardedLuaCall(lua_State* L, Fn&& fn) {
    char errBuf[512];
    errBuf[0] = '\0';
    int nres = 0;
    {
        try {
            nres = fn();
        } catch (const std::exception& e) {
            std::snprintf(errBuf, sizeof(errBuf), "%s", e.what());
        }
    }
    if (errBuf[0] != '\0') {
        return luaL_error(L, "%s", errBuf);
    }
    return nres;
}

} // namespace morgana::script::detail
