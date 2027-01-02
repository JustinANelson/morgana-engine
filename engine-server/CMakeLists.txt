add_library(morgana_server STATIC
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
)

if(WIN32)
    target_link_libraries(morgana_server PRIVATE bcrypt)
endif()

if(MSVC)
    target_compile_options(morgana_server PRIVATE /W4)
else()
    target_compile_options(morgana_server PRIVATE -Wall -Wextra -Wpedantic)
endif()
