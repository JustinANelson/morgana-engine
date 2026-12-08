package com.morgana.artgen.export

import com.morgana.artgen.TileImage
import com.morgana.artgen.spec.JsonParser
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNotNull
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.net.URI
import java.net.http.HttpClient
import java.net.http.HttpRequest
import java.net.http.HttpResponse
import java.nio.file.Files
import java.nio.file.Path

class SpritePreviewServerTest {

    private fun png(dir: Path, rel: String, w: Int, h: Int): Path {
        val f = dir.resolve(rel)
        Files.createDirectories(f.parent)
        PngEncoder.writeToFile(TileImage(w, h), f)
        return f
    }

    @Test
    fun `catalog lists PNGs with their size and attaches a valid anim sidecar`(@TempDir dir: Path) {
        png(dir, "sprites/hero/hero.png", 384, 256)
        Files.writeString(dir.resolve("sprites/hero/hero.anim.json"), """{"frameWidth":64,"frameHeight":64,"rows":["down","left","right","up"]}""")
        png(dir, "sprites/other.png", 32, 48)
        png(dir, "sprites/broken.png", 16, 16)
        Files.writeString(dir.resolve("sprites/broken.anim.json"), "{not json")
        Files.writeString(dir.resolve("sprites/notes.png"), "not a png")
        png(dir, "node_modules/skip.png", 8, 8)

        val entries = SpritePreviewCatalog.scan(listOf(dir))
        assertEquals(listOf("sprites/broken.png", "sprites/hero/hero.png", "sprites/other.png"), entries.map { it.path })
        val hero = entries.single { it.path.endsWith("hero.png") }
        assertEquals(384 to 256, hero.width to hero.height)
        assertTrue(hero.anim!!.contains("\"frameWidth\":64"))
        val broken = entries.single { it.path.endsWith("broken.png") }
        assertNull(broken.anim)
        assertNotNull(broken.animError)

        // the list JSON embeds the sidecar as an object and parses as a whole
        val json = JsonParser(SpritePreviewCatalog.listJson(listOf(dir), entries)).parse() as com.morgana.artgen.spec.JsonValue.Obj
        val list = json.entries["entries"] as com.morgana.artgen.spec.JsonValue.Arr
        assertEquals(3, list.items.size)
        val heroJson = list.items.map { it as com.morgana.artgen.spec.JsonValue.Obj }.single { (it.entries["path"] as com.morgana.artgen.spec.JsonValue.Str).value.endsWith("hero.png") }
        assertTrue(heroJson.entries["anim"] is com.morgana.artgen.spec.JsonValue.Obj)
    }

    @Test
    fun `resolve refuses paths that leave the root`(@TempDir dir: Path) {
        png(dir, "a/b.png", 4, 4)
        Files.writeString(dir.parent.resolve("outside-${dir.fileName}.png"), "x")
        assertNotNull(SpritePreviewCatalog.resolve(dir, "a/b.png"))
        assertNull(SpritePreviewCatalog.resolve(dir, "../outside-${dir.fileName}.png"))
        assertNull(SpritePreviewCatalog.resolve(dir, "a/../../outside-${dir.fileName}.png"))
        assertNull(SpritePreviewCatalog.resolve(dir, "a"))
    }

    @Test
    fun `server serves the page, the list and images, and nothing outside the root`(@TempDir dir: Path) {
        png(dir, "s/hero.png", 64, 64)
        val server = SpritePreviewServer(listOf(dir), port = 0)
        val port = server.start().port
        try {
            val http = HttpClient.newHttpClient()
            fun get(path: String) = http.send(HttpRequest.newBuilder(URI("http://127.0.0.1:$port$path")).build(), HttpResponse.BodyHandlers.ofByteArray())
            val page = get("/")
            assertEquals(200, page.statusCode())
            assertTrue(String(page.body()).contains("artgen preview"))
            val list = get("/api/list")
            assertTrue(String(list.body()).contains("\"path\":\"s/hero.png\""))
            val img = get("/img?r=0&p=s%2Fhero.png")
            assertEquals(200, img.statusCode())
            assertEquals(64 to 64, SpritePreviewCatalog.pngSize(img.body().inputStream()))
            assertEquals(404, get("/img?r=0&p=..%2F..%2Fanything.png").statusCode())
            assertEquals(404, get("/img?r=5&p=s%2Fhero.png").statusCode())
        } finally {
            server.stop()
        }
    }
}
