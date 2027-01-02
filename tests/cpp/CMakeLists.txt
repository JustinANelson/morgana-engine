add_executable(morgana_engine_tests
    test_main.cpp
    formula_tests.cpp
    schema_tests.cpp
    lua_sandbox_tests.cpp
    spatial_tests.cpp
    foundations_tests.cpp
    item_tests.cpp
    economy_social_tests.cpp
    content_event_tests.cpp
    map_tests.cpp
    floor_gen_tests.cpp
    game_rules_tests.cpp
    time_farming_onboarding_tests.cpp
    game_validator_tests.cpp
    combat_validation_tests.cpp
    script_replay_tests.cpp
    sim_foundations_tests.cpp
    sim_kernel_tests.cpp
    sim_combat_ai_tests.cpp
    sim_inventory_event_script_tests.cpp
    sim_physics_swarm_replay_tests.cpp
    systems_combat_tests.cpp
    systems_world_tests.cpp
    systems_runtime_tests.cpp
    script_bindings_tests.cpp
    script_runtime_tests.cpp
    protocol_foundations_tests.cpp
    protocol_packets_tests.cpp
    persistence_tests.cpp
    server_services_tests.cpp
    coordinator_tests.cpp
    admin_tools_tests.cpp
    network_runtime_tests.cpp
    fuzz_security_tests.cpp
)

target_link_libraries(morgana_engine_tests
    PRIVATE
        morgana_domain
        morgana_script
        morgana_protocol
        morgana_persistence
        morgana_server
        asio_standalone
        mbedtls
        mbedx509
        mbedcrypto
)

target_compile_definitions(morgana_engine_tests
    PRIVATE
        MORGANA_REPO_ROOT="${CMAKE_SOURCE_DIR}"
)

add_executable(morgana_diff_oracle
    diff_oracle.cpp
    diff_oracle_spatial.cpp
    diff_oracle_items.cpp
    diff_oracle_content.cpp
    diff_oracle_map.cpp
    diff_oracle_game.cpp
    diff_oracle_validation.cpp
    diff_oracle_script.cpp
    diff_oracle_sim_a.cpp
    diff_oracle_sim_b.cpp
    diff_oracle_sim_c1.cpp
    diff_oracle_sim_c2.cpp
    diff_oracle_sim_c3.cpp
    diff_oracle_sys_9a.cpp
    diff_oracle_sys_9b.cpp
    diff_oracle_sys_9c.cpp
    diff_oracle_script_p2a.cpp
    diff_oracle_script_p2b.cpp
    diff_oracle_proto_3a1.cpp
    diff_oracle_proto_3a2.cpp
    diff_oracle_persist_3b.cpp
    diff_oracle_server_4a1.cpp
    diff_oracle_server_4a2.cpp
    diff_oracle_server_4a3.cpp
    diff_oracle_server_4b.cpp
)

target_link_libraries(morgana_diff_oracle
    PRIVATE
        morgana_domain
        morgana_script
        morgana_protocol
        morgana_persistence
        morgana_server
)

foreach(tgt morgana_engine_tests morgana_diff_oracle)
    if(MSVC)
        target_compile_options(${tgt} PRIVATE /W4 /bigobj)
    else()
        target_compile_options(${tgt} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    if(MINGW)
        target_link_options(${tgt} PRIVATE -static)
    endif()
endforeach()

add_test(NAME morgana_engine_tests COMMAND morgana_engine_tests)

if(MORGANA_ENABLE_FUZZERS)
    foreach(fuzz_name fuzz_http_codec fuzz_websocket_parser fuzz_packet_codec fuzz_packed_map_and_bundle)
        add_executable(${fuzz_name} fuzz/${fuzz_name}.cpp)
        target_link_libraries(${fuzz_name} PRIVATE morgana_server morgana_protocol)
        target_compile_options(${fuzz_name} PRIVATE -Wall -Wextra -Wpedantic -fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer)
        target_link_options(${fuzz_name} PRIVATE -fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer)
    endforeach()
endif()
