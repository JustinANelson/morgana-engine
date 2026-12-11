package com.morgana.artgen.export

import com.morgana.artgen.cli.ArtGenCli
import com.morgana.artgen.spec.JsonParser
import com.morgana.artgen.spec.JsonValue
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.io.ByteArrayOutputStream
import java.io.PrintStream
import java.nio.file.Files
import java.nio.file.Path

class ArtGenBatchAndUiHeightsTest {

    @Test
    fun `batch runs all specs in one invocation and updates uiHeights in game json`(@TempDir tempDir: Path) {
        val specsDir = tempDir.resolve("specs").also { Files.createDirectories(it) }
        val gameDir = tempDir.resolve("game").also { Files.createDirectories(it) }

        Files.writeString(
            gameDir.resolve("game.json"),
            """
            {
                "id": "test_game",
                "sprites": {
                    "cellWidth": 64,
                    "cellHeight": 64,
                    "uiHeights": {
                        "999": 40
                    }
                }
            }
            """.trimIndent()
        )

        Files.writeString(
            specsDir.resolve("heroes.json"),
            """
            {
              "cellWidth": 64,
              "cellHeight": 64,
              "bodies": [
                {"id": 1, "name": "hero", "build": "slim"}
              ],
              "gear": []
            }
            """.trimIndent()
        )
        Files.writeString(
            specsDir.resolve("monsters.json"),
            """
            {
              "cellWidth": 64,
              "cellHeight": 64,
              "monsters": [
                {"id": 220, "kind": "scorpion", "hue": 18, "scale": 0.62}
              ]
            }
            """.trimIndent()
        )
        Files.writeString(
            specsDir.resolve("objects.json"),
            """
            {
              "cellWidth": 64,
              "cellHeight": 64,
              "objects": [
                {"id": 16, "kind": "shrine"}
              ]
            }
            """.trimIndent()
        )
        Files.writeString(
            specsDir.resolve("icons.json"),
            """
            {
              "size": 32,
              "finish": "rmxp",
              "icons": [
                {"id": 1, "kind": "coin"}
              ],
              "projectiles": [
                {"id": 3, "kind": "orb"}
              ]
            }
            """.trimIndent()
        )
        Files.writeString(
            specsDir.resolve("vfx.json"),
            """
            {
              "cellSize": 48,
              "frames": 5,
              "effects": [
                {"id": 1, "kind": "fire_burst"}
              ]
            }
            """.trimIndent()
        )
        val manifest = specsDir.resolve("manifest.json")
        Files.writeString(
            manifest,
            """
            {
              "heroes": "heroes.json",
              "monsters": "monsters.json",
              "objects": "objects.json",
              "icons": "icons.json",
              "vfx": "vfx.json"
            }
            """.trimIndent()
        )

        val outBuf = ByteArrayOutputStream()
        val errBuf = ByteArrayOutputStream()
        val code = ArtGenCli.run(
            arrayOf("batch", "--manifest", manifest.toString(), "--game", gameDir.toString(), "--update-ui-heights"),
            PrintStream(outBuf),
            PrintStream(errBuf)
        )
        assertEquals(0, code, errBuf.toString())
        assertTrue(Files.isRegularFile(gameDir.resolve("assets/sprites/1.png")))
        assertTrue(Files.isRegularFile(gameDir.resolve("assets/sprites/220.png")))
        assertTrue(Files.isRegularFile(gameDir.resolve("assets/sprites/16.png")))
        assertTrue(Files.isRegularFile(gameDir.resolve("assets/icons/1.png")))
        assertTrue(Files.isRegularFile(gameDir.resolve("assets/projectiles/3.png")))
        assertTrue(Files.isRegularFile(gameDir.resolve("assets/animations/1.png")))

        val parsed = JsonParser(Files.readString(gameDir.resolve("game.json"))).parse() as JsonValue.Obj
        val sprites = parsed.entries["sprites"] as JsonValue.Obj
        val heights = sprites.entries["uiHeights"] as JsonValue.Obj
        assertTrue(heights.entries.containsKey("1"))
        assertTrue(heights.entries.containsKey("16"))
        assertTrue(heights.entries.containsKey("220"))
        assertEquals(40.0, (heights.entries["999"] as JsonValue.Num).value)
    }
}
