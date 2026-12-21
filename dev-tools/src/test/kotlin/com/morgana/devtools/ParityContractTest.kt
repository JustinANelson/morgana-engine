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
     * All protocol packets are now mirrored in C++; keep this empty so any new Kotlin packet must
     * be mirrored immediately.
     */
    private val knownUnmirroredPackets: Set<String> = emptySet()

    @Test
    fun `shared-protocol packets are mirrored in client-cpp`() {
        val protocolDir = repoRoot.resolve("shared-protocol/src/main/kotlin/com/morgana/protocol")
        val packetsKt = Files.walk(protocolDir).use { stream ->
            stream.filter { Files.isRegularFile(it) && it.toString().endsWith(".kt") }
                .map { Files.readString(it) }
                .toList()
                .joinToString("\n")
        }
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
        val luakDir = repoRoot.resolve("script-luak/src/main/kotlin/com/morgana/script/luak")
        val sandboxKt = Files.walk(luakDir).use { stream ->
            stream.filter { Files.isRegularFile(it) && it.toString().endsWith(".kt") }
                .map { Files.readString(it) }
                .toList()
                .joinToString("\n")
        }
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
