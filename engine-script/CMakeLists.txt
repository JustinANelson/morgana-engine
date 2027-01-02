FetchContent_Declare(
    lua55
    GIT_REPOSITORY https://github.com/lua/lua.git
    GIT_TAG v5.5.1
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(lua55)

file(GLOB LUA55_SOURCES CONFIGURE_DEPENDS "${lua55_SOURCE_DIR}/*.c")
# LuaSandbox explicitly opens only base, table, string, math, and utf8.
# Excluding the un-sandboxed stdlib modules (and linit.c which references them)
# omits system() (unavailable on iOS), popen(), and dlopen() at compile/link time.
list(FILTER LUA55_SOURCES EXCLUDE REGEX "/(lua|luac|onelua|ltests|linit|loslib|liolib|loadlib|ldblib|lcorolib)\\.c$")

add_library(lua55_lib STATIC ${LUA55_SOURCES})
target_include_directories(lua55_lib PUBLIC ${lua55_SOURCE_DIR})
if(NOT MSVC)
    target_compile_options(lua55_lib PRIVATE -w)
endif()

add_library(morgana_script STATIC
    src/LuaPatternLiteralCheck.cpp
    src/LuaSandbox.cpp
    src/LuaSandboxConverters.cpp
    src/LuaSandboxWorldCore.cpp
    src/LuaSandboxWorldExtended.cpp
    src/LuaSandboxTilesAndSim.cpp
    src/LuaScriptValidator.cpp
    src/LuaScriptRuntime.cpp
    src/LuaScriptExecution.cpp
    src/LuaScriptRegistrarCore.cpp
    src/LuaScriptRegistrarHooks.cpp
)

target_include_directories(morgana_script
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(morgana_script
    PUBLIC
        morgana_domain
    PRIVATE
        lua55_lib
)

if(MSVC)
    target_compile_options(morgana_script PRIVATE /W4 /bigobj)
else()
    target_compile_options(morgana_script PRIVATE -Wall -Wextra -Wpedantic)
endif()
