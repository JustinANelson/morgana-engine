package com.morgana.persistence

import com.morgana.domain.entity.OwnedHome
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.StandardCopyOption

/** One character's persisted home interior as saved on disk. */
@Serializable
data class HomeDocument(
    val schemaVersion: Int = CURRENT_SCHEMA_VERSION,
    val home: OwnedHome
) {
    companion object {
        const val CURRENT_SCHEMA_VERSION = 1
    }
}

/**
 * Saves persisted per-owner home interiors ([OwnedHome]) as one JSON file per owner, `<data dir>/homes/<ownerId>.json`.
 * Writes are atomic (a temporary file moved into place). Unreadable files are skipped with a warning rather than
 * stopping the server.
 */
class HomeRepository(private val dir: Path) {
    private val json = Json {
        ignoreUnknownKeys = true
        prettyPrint = false
        encodeDefaults = true
    }

    private fun safeName(ownerId: String): String =
        ownerId.replace(Regex("[^a-zA-Z0-9._-]"), "_")

    private fun fileFor(ownerId: String): Path = dir.resolve("${safeName(ownerId)}.json")

    /** Every saved home, sorted by filename. */
    fun loadAll(onProblem: (String) -> Unit = {}): List<OwnedHome> {
        if (!Files.isDirectory(dir)) return emptyList()
        val out = ArrayList<OwnedHome>()
        Files.list(dir).use { files ->
            files.filter { it.fileName.toString().endsWith(".json") }.sorted().forEach { file ->
                try {
                    val doc = json.decodeFromString(HomeDocument.serializer(), Files.readString(file))
                    out += doc.home
                } catch (e: Exception) {
                    onProblem("Could not read ${file.fileName}: ${e.message}")
                }
            }
        }
        return out
    }

    /** Atomically saves [home] to `<ownerId>.json`. */
    fun save(home: OwnedHome) {
        Files.createDirectories(dir)
        val file = fileFor(home.ownerId)
        val temp = dir.resolve("${safeName(home.ownerId)}.json.tmp")
        Files.writeString(temp, json.encodeToString(HomeDocument.serializer(), HomeDocument(home = home)))
        try {
            Files.move(temp, file, StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE)
        } catch (_: Exception) {
            Files.move(temp, file, StandardCopyOption.REPLACE_EXISTING)
        }
    }
}
