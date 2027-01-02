set(MORGANA_ADMIN_ASSETS_DIR "${CMAKE_SOURCE_DIR}/server-app/src/main/resources/admin")
set(MORGANA_EMBEDDED_ADMIN_CPP "${CMAKE_CURRENT_BINARY_DIR}/generated/EmbeddedAdminAssets.cpp")
set(MORGANA_ADMIN_ASSET_FILES
    "${MORGANA_ADMIN_ASSETS_DIR}/admin.css"
    "${MORGANA_ADMIN_ASSETS_DIR}/app-studio-schema.js"
    "${MORGANA_ADMIN_ASSETS_DIR}/app-studio-visuals.js"
    "${MORGANA_ADMIN_ASSETS_DIR}/app-studio.js"
    "${MORGANA_ADMIN_ASSETS_DIR}/app-workbench-tools.js"
    "${MORGANA_ADMIN_ASSETS_DIR}/app-world-atlas.js"
    "${MORGANA_ADMIN_ASSETS_DIR}/app-world.js"
    "${MORGANA_ADMIN_ASSETS_DIR}/app.js"
    "${MORGANA_ADMIN_ASSETS_DIR}/index.html"
)

add_custom_command(
    OUTPUT "${MORGANA_EMBEDDED_ADMIN_CPP}"
    COMMAND ${CMAKE_COMMAND}
        "-DSOURCE_DIR=${MORGANA_ADMIN_ASSETS_DIR}"
        "-DOUTPUT_FILE=${MORGANA_EMBEDDED_ADMIN_CPP}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedAdminAssets.cmake"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedAdminAssets.cmake"
        ${MORGANA_ADMIN_ASSET_FILES}
    COMMENT "Embedding Admin Workbench static assets into morgana_server"
    VERBATIM
)

add_library(morgana_server STATIC
    "${MORGANA_EMBEDDED_ADMIN_CPP}"
    src/AreaOfInterest.cpp
    src/SeamViews.cpp
    src/MoveInputQueue.cpp
    src/PacketLimits.cpp
    src/ConnectionGate.cpp
    src/ResumeTokens.cpp
    src/OwnerPolicy.cpp
    src/TickProfiler.cpp
    src/TipService.cpp
    src/DevTickets.cpp
    src/ReloadStatusFile.cpp
    src/AsyncPersistenceWriter.cpp
    src/ContentWatcher.cpp
    src/ModerationService.cpp
    src/RealmBlueprint.cpp
    src/WorldLibrary.cpp
    src/ServerLogBuffer.cpp
    src/ServerGuiInfo.cpp
    src/PluginManifest.cpp
    src/PluginStorage.cpp
    src/LuaPluginLoader.cpp
    src/GameAssets.cpp
    src/ArtCheck.cpp
    src/ServerHooks.cpp
    src/TrainingPacketHandlers.cpp
    src/MorganaWorldCoordinator.cpp
    src/CoordinatorAuth.cpp
    src/CoordinatorBroadcasts.cpp
    src/CoordinatorEvents.cpp
    src/CoordinatorPackets.cpp
    src/CoordinatorSocial.cpp
    src/CoordinatorEconomyMail.cpp
    src/CoordinatorCommands.cpp
    src/CoordinatorContentReload.cpp
    src/AdminToken.cpp
    src/ServerConsoleCommands.cpp
    src/CoordinatorAdminAccounts.cpp
    src/CoordinatorAdminContent.cpp
    src/CoordinatorAdminWorld.cpp
    src/CoordinatorAdminBackend.cpp
    src/AdminApi.cpp
    src/AdminApiRoutes.cpp
    src/WikiHtml.cpp
    src/GameWiki.cpp
    src/GameWikiPages.cpp
    src/TiledCommands.cpp
    src/ContentTool.cpp
    src/ContentToolCommands.cpp
    src/ServerStressTool.cpp
    src/ServerTls.cpp
    src/HttpCodec.cpp
    src/WebSocketCodec.cpp
    src/AssetHttpHandler.cpp
    src/WebClientHttpHandler.cpp
    src/TlsSocketStream.cpp
    src/AdminHttpServer.cpp
    src/MorganaTcpServer.cpp
    src/MorganaTcpSession.cpp
    src/MorganaServerRuntime.cpp
    src/ServerMain.cpp
)

target_include_directories(morgana_server
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(morgana_server
    PUBLIC
        morgana_domain
        morgana_script
        morgana_protocol
        morgana_persistence
    PRIVATE
        miniz
        asio_standalone
        mbedtls
        mbedx509
        mbedcrypto
)

if(WIN32)
    target_link_libraries(morgana_server PRIVATE bcrypt)
endif()

if(MSVC)
    target_compile_options(morgana_server PRIVATE /W4)
else()
    target_compile_options(morgana_server PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(morgana_server_app src/main_server.cpp)
target_link_libraries(morgana_server_app PRIVATE morgana_server)
if(MSVC)
    target_compile_options(morgana_server_app PRIVATE /W4)
else()
    target_compile_options(morgana_server_app PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(MINGW)
    target_link_options(morgana_server_app PRIVATE -static)
endif()

add_executable(morgana_cli src/main_cli.cpp)
target_link_libraries(morgana_cli PRIVATE morgana_server)
if(MSVC)
    target_compile_options(morgana_cli PRIVATE /W4)
else()
    target_compile_options(morgana_cli PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(MINGW)
    target_link_options(morgana_cli PRIVATE -static)
endif()
