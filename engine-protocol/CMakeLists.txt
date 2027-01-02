add_library(morgana_protocol STATIC
    src/CryptoSha256.cpp
    src/Base64Codec.cpp
    src/CharacterNames.cpp
    src/JsonCbor.cpp
    src/PackedMap.cpp
    src/ServerIdentity.cpp
    src/AssetBundle.cpp
    src/ProtocolDtos.cpp
    src/ClientPackets.cpp
    src/ServerPackets.cpp
    src/PacketCodec.cpp
)

target_include_directories(morgana_protocol
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(morgana_protocol
    PUBLIC
        morgana_domain
)

if(MSVC)
    target_compile_options(morgana_protocol PRIVATE /W4)
else()
    target_compile_options(morgana_protocol PRIVATE -Wall -Wextra -Wpedantic)
endif()
