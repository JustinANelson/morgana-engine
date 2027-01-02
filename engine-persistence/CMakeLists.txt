FetchContent_Declare(
    sqlite3_amalgamation_src
    URL https://www.sqlite.org/2025/sqlite-amalgamation-3490100.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(sqlite3_amalgamation_src)

add_library(sqlite3_amalgamation STATIC
    "${sqlite3_amalgamation_src_SOURCE_DIR}/sqlite3.c"
)
target_include_directories(sqlite3_amalgamation PUBLIC "${sqlite3_amalgamation_src_SOURCE_DIR}")
target_compile_definitions(sqlite3_amalgamation PRIVATE SQLITE_THREADSAFE=1 SQLITE_ENABLE_FTS5=1)
if(NOT MSVC)
    target_compile_options(sqlite3_amalgamation PRIVATE -w)
endif()

set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_HEADER_ONLY OFF CACHE BOOL "" FORCE)
set(INSTALL_PROJECT OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "" FORCE)
FetchContent_Declare(
    miniz_src
    GIT_REPOSITORY https://github.com/richgel999/miniz.git
    GIT_TAG 3.0.2
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(miniz_src)
if(TARGET miniz AND NOT MSVC)
    target_compile_options(miniz PRIVATE -w)
endif()

add_library(morgana_persistence STATIC
    src/PasswordHasher.cpp
    src/AddressRange.cpp
    src/ServerState.cpp
    src/ReplayLogCodec.cpp
    src/SystemScheduleCalendar.cpp
    src/SqliteStorage.cpp
    src/MapFileFormat.cpp
    src/ContentSchemaExporter.cpp
    src/GameDefinitionLoader.cpp
    src/ContentLoader.cpp
    src/ServerConfig.cpp
    src/WorldObjectRepository.cpp
    src/HomeRepository.cpp
    src/MorganaRepositories.cpp
    src/GameScaffolder.cpp
    src/StorageMigration.cpp
    src/TiledMapConverter.cpp
    src/WorldPack.cpp
)

target_include_directories(morgana_persistence
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(morgana_persistence
    PUBLIC
        morgana_domain
        morgana_protocol
    PRIVATE
        sqlite3_amalgamation
        miniz
)

if(WIN32)
    target_link_libraries(morgana_persistence PRIVATE bcrypt)
endif()
if(MINGW)
    target_link_libraries(morgana_persistence PUBLIC stdc++exp)
endif()

if(MSVC)
    target_compile_options(morgana_persistence PRIVATE /W4 /bigobj)
else()
    target_compile_options(morgana_persistence PRIVATE -Wall -Wextra -Wpedantic)
endif()
