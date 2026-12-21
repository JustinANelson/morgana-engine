package com.morgana.devtools

import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.yaml.snakeyaml.Yaml
import java.nio.charset.StandardCharsets
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.Paths

/**
 * Enforces the repository's source file size and line-count limits defined in `config/source-size-limits.json`
 * (AGENTS.md Mandate #13).
 *
 * Existing oversized files are frozen at their baseline sizes and may only shrink. Once a baseline file drops back
 * within the global limits (or is deleted/renamed), its entry must be removed from `config/source-size-limits.json`.
 */
class SourceFileSizeTest {

    private data class FileMetrics(val lines: Int, val bytes: Int)
    private data class LimitsConfig(
        val maxLines: Int,
        val maxBytes: Int,
        val extensions: Set<String>,
        val ignoredPrefixes: List<String>,
        val baseline: Map<String, FileMetrics>,
    )

    private val repoRoot: Path = Paths.get("..").toAbsolutePath().normalize()

    private fun measureSourceText(rawText: String): FileMetrics {
        val normalized = rawText.replace("\r\n", "\n").replace("\r", "\n")
        val bytes = normalized.toByteArray(StandardCharsets.UTF_8).size
        val lines = if (normalized.isEmpty()) {
            0
        } else {
            val newlines = normalized.count { it == '\n' }
            newlines + if (normalized.endsWith('\n')) 0 else 1
        }
        return FileMetrics(lines = lines, bytes = bytes)
    }

    @Suppress("UNCHECKED_CAST")
    private fun loadConfig(): LimitsConfig {
        val configFile = repoRoot.resolve("config/source-size-limits.json")
        assertTrue(Files.isRegularFile(configFile), "Missing config/source-size-limits.json at $configFile")
        val parsed = Yaml().load<Map<String, Any>>(Files.readString(configFile, StandardCharsets.UTF_8))
        val maxLines = (parsed["maxLines"] as Number).toInt()
        val maxBytes = (parsed["maxBytes"] as Number).toInt()
        val extensions = (parsed["extensions"] as List<String>).toSet()
        val ignoredPrefixes = (parsed["ignoredPrefixes"] as List<String>)
        val rawBaseline = (parsed["baseline"] as? Map<String, Map<String, Any>>).orEmpty()
        val baseline = rawBaseline.mapValues { (_, entry) ->
            FileMetrics(
                lines = (entry["maxLines"] as Number).toInt(),
                bytes = (entry["maxBytes"] as Number).toInt(),
            )
        }
        return LimitsConfig(maxLines, maxBytes, extensions, ignoredPrefixes, baseline)
    }

    private fun listSourceFiles(config: LimitsConfig): List<String> {
        val proc = ProcessBuilder("git", "-C", repoRoot.toString(), "ls-files", "-z", "--cached", "--others", "--exclude-standard")
            .redirectErrorStream(false)
            .start()
        val stdoutBytes = proc.inputStream.readBytes()
        val stderrText = proc.errorStream.readBytes().toString(StandardCharsets.UTF_8)
        val exitCode = proc.waitFor()
        assertEquals(0, exitCode, "git ls-files failed ($exitCode): $stderrText")

        return stdoutBytes.toString(StandardCharsets.UTF_8)
            .split('\u0000')
            .asSequence()
            .filter { it.isNotEmpty() }
            .map { it.replace('\\', '/') }
            .distinct()
            .filter { rel -> config.ignoredPrefixes.none { rel.startsWith(it) } }
            .filter { rel ->
                val dot = rel.lastIndexOf('.')
                val slash = rel.lastIndexOf('/')
                dot > slash && rel.substring(dot) in config.extensions
            }
            .filter { rel -> Files.isRegularFile(repoRoot.resolve(rel)) }
            .sorted()
            .toList()
    }

    @Test
    fun `measureSourceText normalizes line endings and counts LF UTF-8 lines and bytes consistently`() {
        assertEquals(FileMetrics(0, 0), measureSourceText(""))
        assertEquals(FileMetrics(1, 1), measureSourceText("a"))
        assertEquals(FileMetrics(1, 2), measureSourceText("a\n"))
        assertEquals(FileMetrics(2, 4), measureSourceText("a\r\nb\r\n"))
        assertEquals(FileMetrics(2, 4), measureSourceText("a\nb\n"))
        assertEquals(FileMetrics(2, 3), measureSourceText("a\rb"))
    }

    @Test
    fun `source files stay within configured line and byte limits and baseline only shrinks`() {
        val config = loadConfig()
        val files = listSourceFiles(config)
        val seenBaseline = mutableSetOf<String>()
        val newViolations = mutableListOf<String>()
        val growthViolations = mutableListOf<String>()
        val staleEntries = mutableListOf<String>()

        for (rel in files) {
            val metrics = measureSourceText(Files.readString(repoRoot.resolve(rel), StandardCharsets.UTF_8))
            val cap = config.baseline[rel]
            if (cap != null) {
                seenBaseline.add(rel)
                if (metrics.lines <= config.maxLines && metrics.bytes <= config.maxBytes) {
                    staleEntries.add("$rel (now ${metrics.lines} lines, ${metrics.bytes} B — within global limits; remove from baseline)")
                } else if (metrics.lines > cap.lines || metrics.bytes > cap.bytes) {
                    growthViolations.add("$rel (${metrics.lines} lines / ${metrics.bytes} B exceeds baseline ${cap.lines} lines / ${cap.bytes} B)")
                }
            } else if (metrics.lines > config.maxLines || metrics.bytes > config.maxBytes) {
                newViolations.add("$rel (${metrics.lines} lines / ${metrics.bytes} B exceeds limit ${config.maxLines} lines / ${config.maxBytes} B)")
            }
        }

        for (rel in config.baseline.keys) {
            if (rel !in seenBaseline) {
                staleEntries.add("$rel (missing, deleted, or ignored — remove from baseline)")
            }
        }

        val messages = buildList {
            if (newViolations.isNotEmpty()) {
                add(
                    "New or previously compliant source files exceed the limit (${config.maxLines} lines, ${config.maxBytes} bytes). " +
                        "Split them into focused modules instead of adding baseline entries:\n  " +
                        newViolations.joinToString("\n  ")
                )
            }
            if (growthViolations.isNotEmpty()) {
                add(
                    "Grandfathered oversized files grew beyond their frozen baseline in config/source-size-limits.json. " +
                        "Extract new code into focused modules instead:\n  " +
                        growthViolations.joinToString("\n  ")
                )
            }
            if (staleEntries.isNotEmpty()) {
                add(
                    "Stale baseline entries in config/source-size-limits.json (delete them so the ratchet stays tight):\n  " +
                        staleEntries.sorted().joinToString("\n  ")
                )
            }
        }

        assertTrue(messages.isEmpty(), messages.joinToString("\n\n"))
    }
}
