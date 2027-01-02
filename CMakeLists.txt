cmake_minimum_required(VERSION 3.22)
project(MorganaEngine LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(MORGANA_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(MORGANA_ENABLE_TSAN "Enable ThreadSanitizer" OFF)
option(MORGANA_ENABLE_FUZZERS "Build libFuzzer targets (requires Clang)" OFF)

if(MORGANA_ENABLE_SANITIZERS AND MORGANA_ENABLE_TSAN)
    message(FATAL_ERROR "MORGANA_ENABLE_SANITIZERS and MORGANA_ENABLE_TSAN cannot be enabled simultaneously.")
endif()

if(MORGANA_ENABLE_SANITIZERS AND NOT MSVC)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
elseif(MORGANA_ENABLE_TSAN AND NOT MSVC)
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
    add_link_options(-fsanitize=thread -fno-omit-frame-pointer)
endif()

include(FetchContent)

set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    asio
    GIT_REPOSITORY https://github.com/chriskohlhoff/asio.git
    GIT_TAG asio-1-32-0
    GIT_SHALLOW TRUE
)

set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    mbedtls
    URL https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.5/mbedtls-3.6.5.tar.bz2
    URL_HASH SHA256=4a11f1777bb95bf4ad96721cac945a26e04bf19f57d905f241fe77ebeddf46d8
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

FetchContent_MakeAvailable(nlohmann_json asio mbedtls)

foreach(mbed_tgt mbedcrypto mbedx509 mbedtls)
    target_include_directories(${mbed_tgt} PUBLIC "${CMAKE_SOURCE_DIR}/engine-server/mbedtls-config")
    target_compile_definitions(${mbed_tgt} PUBLIC MBEDTLS_USER_CONFIG_FILE="morgana_mbedtls_user_config.h")
endforeach()

add_library(asio_standalone INTERFACE)
target_include_directories(asio_standalone SYSTEM INTERFACE ${asio_SOURCE_DIR}/asio/include)
target_compile_definitions(asio_standalone INTERFACE ASIO_STANDALONE)
if(WIN32)
    target_compile_definitions(asio_standalone INTERFACE _WIN32_WINNT=0x0A00 NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(asio_standalone INTERFACE ws2_32 mswsock)
else()
    find_package(Threads REQUIRED)
    target_link_libraries(asio_standalone INTERFACE Threads::Threads)
endif()

enable_testing()

add_subdirectory(engine-domain)
add_subdirectory(engine-script)
add_subdirectory(engine-protocol)
add_subdirectory(engine-persistence)
add_subdirectory(engine-server)
add_subdirectory(tests/cpp)
