add_library(morgana_domain STATIC
    src/game/Formula.cpp
    src/game/GameDefinitionCore.cpp
    src/spatial/GridProjection.cpp
    src/spatial/GridVisibility.cpp
    src/spatial/GridPathfinder.cpp
    src/chat/RolePlayChat.cpp
    src/social/SocialRules.cpp
    src/social/GuildRules.cpp
    src/explore/Exploration.cpp
    src/explore/WorldMapLayout.cpp
    src/item/PaperdollComposition.cpp
    src/item/ItemRolls.cpp
    src/item/ItemAndInventory.cpp
    src/item/EquipmentLoadout.cpp
    src/mail/MailRules.cpp
    src/market/MarketRules.cpp
    src/content/WorldContentModels.cpp
    src/content/ActionCombatModels.cpp
    src/event/EventCommand.cpp
    src/entity/RuntimeEntities.cpp
    src/map/TileModels.cpp
    src/map/MapExtras.cpp
    src/map/MapDefinition.cpp
    src/map/TilesetAndAutotile.cpp
    src/map/WorldLayoutAndTownGates.cpp
    src/map/MapPatch.cpp
    src/map/MapSummary.cpp
    src/map/QuestGuides.cpp
    src/map/FloorGeneration.cpp
    src/game/GameCoreRules.cpp
    src/game/GameProgressionRules.cpp
    src/game/GameWorldSystems.cpp
    src/game/GameVillagersAndStance.cpp
    src/game/GameTimeAndFarming.cpp
    src/game/GameSchedule.cpp
    src/game/GameHudAndUi.cpp
    src/game/GamePresentation.cpp
    src/game/GameDefinition.cpp
    src/game/GameDefinitionValidator.cpp
    src/game/GameDefinitionContentChecks.cpp
    src/game/GameDefinitionSystemChecks.cpp
    src/game/GameDefinitionTrailingChecks.cpp
    src/onboarding/Onboarding.cpp
)

target_include_directories(morgana_domain
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(morgana_domain
    PUBLIC
        nlohmann_json::nlohmann_json
)

if(MSVC)
    target_compile_options(morgana_domain PRIVATE /W4)
else()
    target_compile_options(morgana_domain PRIVATE -Wall -Wextra -Wpedantic)
endif()
