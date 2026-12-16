package com.morgana.devtools

import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.Paths

/**
 * Cross-language and documentation parity contracts:
 * 1. Every new wire packet in `shared-protocol/.../Packets.kt` must be mirrored in `client-cpp/src/protocol/`.
 * 2. Every `world.*` Lua binding in `script-luak/.../LuakSandbox.kt` must be documented in `docs/API_REFERENCE.md`.
 */
class ParityContractTest {

    private val repoRoot: Path = Paths.get("..").toAbsolutePath().normalize()

    /**
     * Legacy / F1-editor packets in `Packets.kt` not yet mirrored in `client-cpp/src/protocol/`.
     * This set may only shrink: adding a new unmirrored packet fails the test, and implementing
     * one of these in `client-cpp` requires removing it from this set.
     */
    private val knownUnmirroredPackets: Set<String> = setOf(
        "c_realm_info", "s_realm_info",
        "c_map_resync",
        "c_set_pk_mode",
        "c_jump_to",
        "c_tips",
        "c_plugin_msg", "s_plugin_msg",
        "c_admin_cmd",
        "c_admin_req_catalog",
        "c_admin_save_map",
        "c_admin_save_item",
        "c_admin_save_npc",
        "c_admin_save_spell",
        "c_admin_save_shop",
        "c_admin_save_resource",
        "c_admin_save_game",
        "c_admin_save_action_skill",
        "c_admin_save_weapon_set",
        "c_admin_set_modules",
        "c_admin_save_class",
        "c_admin_save_recipe",
        "c_admin_save_quest",
        "c_admin_save_event",
        "c_admin_test_event",
        "c_admin_save_common_event",
        "c_admin_save_animation",
        "c_admin_save_tileset",
        "c_admin_import_art"
    )

    @Test
    fun `shared-protocol packets are mirrored in client-cpp`() {
        val packetsKt = Files.readString(repoRoot.resolve("shared-protocol/src/main/kotlin/com/morgana/protocol/Packets.kt"))
        val serialRegex = Regex("""@SerialName\("([cs]_[a-z0-9_]+)"\)""")
        val protocolPackets = serialRegex.findAll(packetsKt)
            .map { it.groupValues[1] }
            .filter { it != "c_unknown" && it != "s_unknown" }
            .toSet()

        val cppProtoDir = repoRoot.resolve("client-cpp/src/protocol")
        val cppContent = Files.walk(cppProtoDir).use { stream ->
            stream.filter { Files.isRegularFile(it) && (it.toString().endsWith(".cpp") || it.toString().endsWith(".hpp")) }
                .map { Files.readString(it) }
                .toList()
                .joinToString("\n")
        }

        val unmirrored = protocolPackets.filter { !cppContent.contains("\"$it\"") }.toSet()
        val unexpected = unmirrored - knownUnmirroredPackets
        val staleAllowlist = knownUnmirroredPackets.filter { !unmirrored.contains(it) }

        assertTrue(
            unexpected.isEmpty(),
            "New shared-protocol packets are missing from client-cpp/src/protocol/: $unexpected. " +
                "Mirror them in Packets.hpp/Packets.cpp (see .agents/skills/cpp-client-and-protocol/SKILL.md)."
        )
        assertTrue(
            staleAllowlist.isEmpty(),
            "These packets are now mirrored in client-cpp/src/protocol/ — remove them from knownUnmirroredPackets in ParityContractTest.kt: $staleAllowlist"
        )
    }

    @Test
    fun `Lua world bindings in LuakSandbox are documented in docs API_REFERENCE`() {
        val sandboxKt = Files.readString(repoRoot.resolve("script-luak/src/main/kotlin/com/morgana/script/luak/LuakSandbox.kt"))
        val bindingRegex = Regex("""world\.set\("([a-z0-9_]+)"""")
        val bindings = bindingRegex.findAll(sandboxKt)
            .map { it.groupValues[1] }
            .toSet()

        val apiRef = Files.readString(repoRoot.resolve("docs/API_REFERENCE.md"))
        val undocumented = bindings.filter { !apiRef.contains("world.$it") }.sorted()

        assertTrue(
            undocumented.isEmpty(),
            "Lua world.* bindings missing from docs/API_REFERENCE.md: $undocumented"
        )
    }
}
