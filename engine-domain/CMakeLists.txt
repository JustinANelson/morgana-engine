add_library(morgana_domain STATIC
    src/game/Formula.cpp
    src/game/GameDefinitionCore.cpp
    src/spatial/GridProjection.cpp
    src/spatial/GridVisibility.cpp
    src/spatial/GridPathfinder.cpp
    src/chat/RolePlayChat.cpp
    src/social/SocialRules.cpp
    src/explore/Exploration.cpp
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
