# Standalone domain-independent wire, crypto, CBOR, TLS identity, and MAB1 asset-bundle target.
# Linked directly by client-cpp/ (zero dependency on morgana_domain) and publicly by morgana_protocol.
add_library(morgana_protocol_wire STATIC
    src/CryptoSha256.cpp
    src/Base64Codec.cpp
    src/CharacterNames.cpp
    src/JsonCbor.cpp
    src/ServerIdentity.cpp
    src/AssetBundle.cpp
)

target_include_directories(morgana_protocol_wire
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(morgana_protocol_wire
    PUBLIC
        nlohmann_json::nlohmann_json
)

if(MSVC)
    target_compile_options(morgana_protocol_wire PRIVATE /W4)
else()
    target_compile_options(morgana_protocol_wire PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(TARGET morgana_domain)
    add_library(morgana_protocol STATIC
        src/PackedMap.cpp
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
            morgana_protocol_wire
            morgana_domain
    )

    if(MSVC)
        target_compile_options(morgana_protocol PRIVATE /W4 /bigobj)
    else()
        target_compile_options(morgana_protocol PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()
