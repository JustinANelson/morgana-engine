package com.morgana.artgen.export

import com.morgana.artgen.spec.JsonParser
import com.morgana.artgen.spec.JsonValue
import java.nio.file.Files
import java.nio.file.Path

/**
 * Updates `sprites.uiHeights` inside a game's `game.json` with newly exported sprite heights,
 * merging into existing entries and preserving the rest of the file's formatting.
 */
object GameJsonUiHeightsUpdater {

    fun update(gameDir: Path, newHeights: Map<Int, Int>): Path? {
        if (newHeights.isEmpty()) return null
        val gameJsonPath = gameDir.resolve("game.json")
        if (!Files.isRegularFile(gameJsonPath)) return null

        val raw = Files.readString(gameJsonPath)
        val root = JsonParser(raw).parse() as? JsonValue.Obj ?: return null
        val spritesObj = root.entries["sprites"] as? JsonValue.Obj ?: return null

        val merged = linkedMapOf<Int, Int>()
        val existingObj = spritesObj.entries["uiHeights"] as? JsonValue.Obj
        if (existingObj != null) {
            for ((k, v) in existingObj.entries) {
                val id = k.toIntOrNull() ?: continue
                val h = (v as? JsonValue.Num)?.value?.toInt() ?: continue
                merged[id] = h
            }
        }
        merged.putAll(newHeights)
        val sorted = merged.entries.sortedBy { it.key }

        val uiHeightsPattern = Regex("(\"uiHeights\"\\s*:\\s*)\\{[^{}]*\\}", setOf(RegexOption.DOT_MATCHES_ALL))
        val match = uiHeightsPattern.find(raw) ?: return null
        val lineStart = raw.lastIndexOf('\n', match.range.first).let { if (it < 0) 0 else it + 1 }
        val baseIndent = raw.substring(lineStart, match.range.first).takeWhile { it == ' ' || it == '\t' }
        val entryIndent = "$baseIndent    "

        val body = if (sorted.isEmpty()) {
            "{}"
        } else {
            buildString {
                append("{\n")
                sorted.forEachIndexed { idx, (id, h) ->
                    append(entryIndent).append('"').append(id).append("\": ").append(h)
                    if (idx < sorted.lastIndex) append(',')
                    append('\n')
                }
                append(baseIndent).append('}')
            }
        }

        val updated = raw.replaceRange(match.range, "${match.groupValues[1]}$body")
        Files.writeString(gameJsonPath, updated)
        return gameJsonPath
    }
}
