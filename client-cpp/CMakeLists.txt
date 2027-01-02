cmake_minimum_required(VERSION 3.22)
project(MorganaRealmsClientpp LANGUAGES C CXX)

if(APPLE)
    enable_language(OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

if(EMSCRIPTEN)
    # Emscripten builds without exception catching by default: any throw (a bad JSON field, a missing file) then
    # aborts the whole page even inside try/catch. The client relies on catching them, so turn it on everywhere.
    add_compile_options(-fexceptions)
    add_link_options(-fexceptions)
endif()

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-3.2.8
    GIT_SHALLOW TRUE
)

set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG master
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.8
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(SDL3 nlohmann_json stb imgui)

if(NOT TARGET morgana_domain)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../engine-domain" "${CMAKE_CURRENT_BINARY_DIR}/engine-domain")
endif()
if(NOT TARGET morgana_script)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../engine-script" "${CMAKE_CURRENT_BINARY_DIR}/engine-script")
endif()
if(NOT TARGET morgana_protocol_wire)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../engine-protocol" "${CMAKE_CURRENT_BINARY_DIR}/engine-protocol")
endif()

if(UNIX AND NOT APPLE AND NOT ANDROID AND NOT EMSCRIPTEN)
    set(USE_TLS ON CACHE BOOL "" FORCE)
    set(USE_OPEN_SSL ON CACHE BOOL "" FORCE)
    set(IXWEBSOCKET_INSTALL OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        ixwebsocket
        GIT_REPOSITORY https://github.com/machinezone/IXWebSocket.git
        GIT_TAG v11.4.5
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(ixwebsocket)
endif()

add_library(imgui_sdl3 STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp
)
target_include_directories(imgui_sdl3 PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui_sdl3 PUBLIC SDL3::SDL3-static)

# Pure headless C++20 domain, protocol, paperdoll, world state, and map-loading library (zero SDL dependency).
add_library(morgana_core STATIC
    src/assets/AssetSync.cpp
    src/host/LocalWorldCatalog.cpp
    src/core/ClientLog.cpp
    src/core/ClientSettings.cpp
    src/core/GamepadProfile.cpp
    src/core/GamepadMapping.cpp
    src/core/WorldZoom.cpp
    src/editor/ContentFormSession.cpp
    src/editor/EventCommandCatalog.cpp
    src/editor/EventEditSession.cpp
    src/editor/MapEditSession.cpp
    src/editor/ModuleCatalog.cpp
    src/editor/TilesetRules.cpp
    src/offline/OfflineWorldHost.cpp
    src/i18n/Localization.cpp
    src/i18n/TextLocalization.cpp
    src/i18n/Utf8.cpp
    src/protocol/Packets.cpp
    src/protocol/ServerPacketDecode.cpp
    src/protocol/ServerPacketDecodeExtra.cpp
    src/render/Atmosphere.cpp
    src/render/LightShadow2D.cpp
    src/render/WorldFx.cpp
    src/render/PaperdollComposer.cpp
    src/render/StandingProps.cpp
    src/render/WallRoofs.cpp
    src/state/ActionPrediction.cpp
    src/state/ClientWatchdog.cpp
    src/state/CameraFxState.cpp
    src/state/TacticsState.cpp
    src/state/WorldState.cpp
    src/state/WorldStateFxPackets.cpp
    src/state/WorldStateUpdate.cpp
    src/ui/CardInk.cpp
    src/ui/CustomHud.cpp
    src/ui/NameLabels.cpp
    src/ui/PluginWindowLayout.cpp
    src/ui/TouchControlsLayout.cpp
    src/ui/SettingsLayout.cpp
    src/ui/TipText.cpp
    src/ui/UiTelemetry.cpp
    src/world/MapData.cpp
    src/world/UiRules.cpp
    src/world/MapSerialize.cpp
    src/world/ContentCatalog.cpp
    src/world/WorldObjectSprites.cpp
    src/world/TileStandees.cpp
    src/world/GameClock.cpp
    src/render/VisibilityFog.cpp
)
target_include_directories(morgana_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(morgana_core
    PUBLIC
        morgana_domain
        morgana_script
        morgana_protocol_wire
        nlohmann_json::nlohmann_json
    PRIVATE
        morgana_protocol
)
if(MSVC)
    target_compile_options(morgana_core PRIVATE /bigobj)
endif()

set(MORGANA_GIT_SHA "dev")
find_package(Git QUIET)
if(GIT_FOUND)
    execute_process(
        COMMAND ${GIT_EXECUTABLE} rev-parse --short HEAD
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        OUTPUT_VARIABLE MORGANA_GIT_SHA_OUT
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if(MORGANA_GIT_SHA_OUT)
        set(MORGANA_GIT_SHA "${MORGANA_GIT_SHA_OUT}")
    endif()
endif()

# SDL3 native client target (shared lib "main" on Android, app bundle on iOS, executable elsewhere).
set(MORGANA_CLIENT_SOURCES
    src/assets/AssetStore.cpp
    src/audio/stb_vorbis_impl.c
    src/audio/AudioEngine.cpp
    src/editor/ArtStudioUi.cpp
    src/editor/ContentEditorUi.cpp
    src/editor/ContentSubEditors.cpp
    src/editor/EditorPickers.cpp
    src/editor/EventEditorUi.cpp
    src/editor/EventEditorUiInspector.cpp
    src/editor/MapEditorUi.cpp
    src/editor/MapPropertiesUi.cpp
    src/host/LocalServerHost.cpp
    src/net/HttpFetcher.cpp
    src/net/WebSocketClient.cpp
    src/render/FontRenderer.cpp
    src/render/GpuShaderPass.cpp
    src/render/MapRenderer.cpp
    src/render/MapRendererProps.cpp
    src/render/MapRendererTerrainFx.cpp
    src/render/MapRendererStanding.cpp
    src/render/MapRendererAtmosphere.cpp
    src/render/MapRendererTilted.cpp
    src/render/MapRendererFlat.cpp
    src/render/MapRendererFlatGround.cpp
    src/render/MapRendererFlatEntities.cpp
    src/render/MapRendererFlatEntityUi.cpp
    src/render/MapRendererFlatFx.cpp
    src/render/MapRendererFlatLighting.cpp
    src/render/MapRendererStandees.cpp
    src/render/WorldFxDraw.cpp
    src/render/UiSkin.cpp
    src/render/UiSkinCozy.cpp
    src/app/AppCharSelect.cpp
    src/app/AppCombatSkills.cpp
    src/app/AppDebugMinimap.cpp
    src/app/AppSkillAim.cpp
    src/app/AppEditorsChatHud.cpp
    src/app/AppEmscripten.cpp
    src/app/AppInputEvents.cpp
    src/app/AppInputEventsWorld.cpp
    src/app/AppInputGamepad.cpp
    src/app/AppInputGamepadModals.cpp
    src/app/AppInputMenus.cpp
    src/app/AppInputTap.cpp
    src/app/AppInputTapModals.cpp
    src/app/AppLocalHostUi.cpp
    src/app/AppRenderBars.cpp
    src/app/AppRenderChatCustom.cpp
    src/app/AppRenderEditors.cpp
    src/app/AppRenderHud.cpp
    src/app/AppRenderInvChar.cpp
    src/app/AppRenderMenus.cpp
    src/app/AppRenderMinimap.cpp
    src/app/AppRenderModalsA.cpp
    src/app/AppRenderModalsB.cpp
    src/app/AppRenderOverlays.cpp
    src/app/AppRenderPluginRich.cpp
    src/app/AppRenderShop.cpp
    src/app/AppRenderShopBag.cpp
    src/app/AppRenderTouchUi.cpp
    src/app/AppRenderTradeStall.cpp
    src/app/AppRenderWorld.cpp
    src/app/AppSettingsI18n.cpp
    src/app/AppSimStep.cpp
    src/app/AppTick.cpp
    src/app/AppTickHelpersA.cpp
    src/app/AppTickHelpersB.cpp
    src/app/AppTickLayout.cpp
    src/app/AppGameUi.cpp
    src/app/AppItemText.cpp
    src/app/AppRenderAbilities.cpp
    src/app/AppTacticsUi.cpp
    src/app/AppTwinStickHud.cpp
    src/app/AppTacticalHud.cpp
    src/app/AppTwinStickFacing.cpp
    src/app/AppTickNetwork.cpp
    src/app/AppWorldAudio.cpp
    src/main.cpp
)
if(APPLE)
    list(APPEND MORGANA_CLIENT_SOURCES src/net/AppleNet.mm)
endif()

if(ANDROID)
    add_library(morgana_client SHARED ${MORGANA_CLIENT_SOURCES})
    set_target_properties(morgana_client PROPERTIES OUTPUT_NAME "main")
    file(COPY "${sdl3_SOURCE_DIR}/android-project/app/src/main/java/org"
         DESTINATION "${CMAKE_CURRENT_SOURCE_DIR}/android/app/build/sdl3-java")
elseif(IOS)
    file(GLOB_RECURSE MORGANA_IOS_ASSETS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/*")
    add_executable(morgana_client MACOSX_BUNDLE ${MORGANA_CLIENT_SOURCES} ${MORGANA_IOS_ASSETS})
    set_target_properties(morgana_client PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/ios/Info.plist.in"
        RESOURCE "${MORGANA_IOS_ASSETS}"
    )
else()
    add_executable(morgana_client ${MORGANA_CLIENT_SOURCES})
endif()

target_compile_definitions(morgana_client PRIVATE
    MORGANA_CLIENT_VERSION="0.57.0"
    MORGANA_BUILD_SHA="${MORGANA_GIT_SHA}"
)
target_include_directories(morgana_client PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${stb_SOURCE_DIR}
)
target_link_libraries(morgana_client PRIVATE morgana_core imgui_sdl3 SDL3::SDL3-static)
set(MORGANA_GAME_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../games/blank" CACHE PATH "Path to game assets directory")

if(WIN32 AND NOT EMSCRIPTEN)
    target_link_libraries(morgana_client PRIVATE winhttp ws2_32)
elseif(ANDROID)
    target_link_libraries(morgana_client PRIVATE log android)
elseif(APPLE)
    target_link_libraries(morgana_client PRIVATE "-framework Foundation")
elseif(UNIX AND NOT EMSCRIPTEN)
    target_link_libraries(morgana_client PRIVATE ixwebsocket)
    target_compile_definitions(morgana_client PRIVATE MORGANA_USE_IXWEBSOCKET=1)
endif()

if(EMSCRIPTEN)
    set_target_properties(morgana_client PROPERTIES SUFFIX ".js")
    target_link_options(morgana_client PRIVATE
        -lwebsocket.js
        -lidbfs.js
        -sFETCH
        -sEXPORT_ES6
        -sENVIRONMENT=web
        -sALLOW_MEMORY_GROWTH
        -sINITIAL_MEMORY=67108864
        -sSTACK_SIZE=2097152
        -sFORCE_FILESYSTEM
        -sEXPORTED_FUNCTIONS=_main,_morgana_set_touch_move,_morgana_set_touch_cam,_morgana_set_touch_aim,_morgana_set_touch_visible,_morgana_trigger_attack,_morgana_trigger_interact,_morgana_cycle_target,_morgana_hud_tap,_morgana_hud_button,_morgana_icon_path,_morgana_toggle_inventory,_morgana_toggle_character,_morgana_toggle_quests,_morgana_toggle_crafting,_morgana_toggle_mute,_morgana_toggle_settings,_morgana_toggle_world_map,_morgana_toggle_social,_morgana_toggle_market,_morgana_trigger_skill,_morgana_toggle_skills,_morgana_assign_skill_slot,_morgana_use_hotbar,_morgana_send_chat,_morgana_set_char_name,_morgana_submit_char_name,_morgana_name_box_closed,_morgana_cycle_zoom,_morgana_toggle_night,_morgana_logout,_morgana_connect,_morgana_play_offline,_morgana_run_command,_morgana_wheel_command,_morgana_probe,_morgana_is_walkable,_morgana_choose_dialogue,_morgana_plugin_click,_morgana_close_modal,_morgana_desktop_state,_morgana_mail_action,_morgana_toggle_crt,_morgana_setting_action
        -sEXPORTED_RUNTIME_METHODS=ccall,cwrap,FS
        "SHELL:--preload-file \"${MORGANA_GAME_DIR}@/game\""
        "SHELL:--preload-file \"${CMAKE_CURRENT_SOURCE_DIR}/assets@/engine_assets\""
    )
    # The preloaded files are packed at link time, but CMake does not see them: without this a build after an
    # art or data change keeps the old morgana_client.data.
    file(GLOB_RECURSE MORGANA_PRELOAD_FILES CONFIGURE_DEPENDS
        "${MORGANA_GAME_DIR}/*"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/*"
    )
    set_property(TARGET morgana_client APPEND PROPERTY LINK_DEPENDS ${MORGANA_PRELOAD_FILES})
elseif(NOT ANDROID AND NOT IOS)
    # Headless C++20 unit tests.
    enable_testing()
    add_executable(morgana_core_tests
        tests/core_tests.cpp
        tests/render_tests.cpp
        tests/ui_tests.cpp
        tests/world_state_tests.cpp
        tests/world_state_feedback_tests.cpp
        tests/editor_tests.cpp
        tests/client_misc_tests.cpp
        tests/ui_rules_tests.cpp
        tests/i18n_tests.cpp
        tests/local_host_tests.cpp
        tests/tick_rate_tests.cpp
        tests/kinematic_physics_tests.cpp
        tests/lighting_shadow_tests.cpp
        tests/bullet_pattern_tests.cpp
        tests/wall_roof_tests.cpp
        tests/standee_turn_tests.cpp
        tests/hud_space_tests.cpp
        tests/offline_sim_tests.cpp
    )
    target_link_libraries(morgana_core_tests PRIVATE morgana_core)
    add_test(NAME morgana_core_tests COMMAND morgana_core_tests)

    # Ship the engine UI font and language catalogs alongside the desktop executable.
    add_custom_command(TARGET morgana_client POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets"
            "$<TARGET_FILE_DIR:morgana_client>/assets"
        COMMENT "Copying engine assets (fonts, lang) next to morgana_client"
    )
endif()

if(MINGW)
    foreach(tgt morgana_client morgana_core_tests)
        if(TARGET ${tgt})
            target_link_options(${tgt} PRIVATE -static)
        endif()
    endforeach()
endif()
