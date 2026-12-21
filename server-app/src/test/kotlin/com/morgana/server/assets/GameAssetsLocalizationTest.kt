package com.morgana.server.assets

import com.morgana.protocol.realms.AssetKind
import io.netty.channel.embedded.EmbeddedChannel
import io.netty.handler.codec.http.DefaultFullHttpRequest
import io.netty.handler.codec.http.FullHttpResponse
import io.netty.handler.codec.http.HttpHeaderNames
import io.netty.handler.codec.http.HttpMethod
import io.netty.handler.codec.http.HttpResponseStatus
import io.netty.handler.codec.http.HttpVersion
import org.junit.jupiter.api.Assertions.assertArrayEquals
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Files
import java.nio.file.Path

class GameAssetsLocalizationTest {
    private val ttfBytes = byteArrayOf(0x00, 0x01, 0x00, 0x00, 0, 12, 0, 0)
    private val otfBytes = byteArrayOf(0x4F, 0x54, 0x54, 0x4F, 0, 12, 0, 0)
    private val ttcBytes = byteArrayOf(0x74, 0x74, 0x63, 0x66, 0, 1, 0, 0)

    private fun write(dir: Path, rel: String, bytes: ByteArray) {
        val file = dir.resolve("assets/$rel")
        Files.createDirectories(file.parent)
        Files.write(file, bytes)
    }

    private fun writeText(dir: Path, rel: String, text: String) {
        write(dir, rel, text.toByteArray(Charsets.UTF_8))
    }

    @Test
    fun `valid language catalogs enter the manifest as misc and template is ignored`(@TempDir dir: Path) {
        writeText(dir, "lang/fr.json", """{"language":"fr","name":"Français","strings":{"Play":"Jouer"}}""")
        writeText(dir, "lang/pt-BR.json", """{"language":"pt-BR","name":"Português (Brasil)","strings":{}}""")
        writeText(dir, "lang/template.json", """{"strings":{"Play":""}}""")

        val scan = GameAssets.scan(dir, "g")
        assertEquals(emptyList<String>(), scan.errors)
        assertEquals(AssetKind.MISC, scan.manifest.assets.getValue("lang/fr.json").kind)
        assertEquals(AssetKind.MISC, scan.manifest.assets.getValue("lang/pt-BR.json").kind)
        assertNull(scan.manifest.assets["lang/template.json"])
        assertTrue(scan.fileFor("lang/fr.json") != null)
    }

    @Test
    fun `malformed language catalogs and bad names are reported and left out`(@TempDir dir: Path) {
        writeText(dir, "lang/bad name!.json", """{"language":"xx"}""")
        writeText(dir, "lang/de.txt", """{"language":"de"}""")
        writeText(dir, "lang/es.json", """{not json""")
        writeText(dir, "lang/it.json", """{"strings":{"Play":"Gioca"}}""")
        writeText(dir, "lang/jp.json", """{"language":"","strings":{}}""")

        val scan = GameAssets.scan(dir, "g")
        assertEquals(5, scan.errors.size, scan.errors.toString())
        assertTrue(scan.manifest.assets.isEmpty())
    }

    @Test
    fun `valid ttf otf ttc fonts enter the manifest as font`(@TempDir dir: Path) {
        write(dir, "fonts/ui.ttf", ttfBytes)
        write(dir, "fonts/alt.otf", otfBytes)
        write(dir, "fonts/cjk.ttc", ttcBytes)

        val scan = GameAssets.scan(dir, "g")
        assertEquals(emptyList<String>(), scan.errors)
        assertEquals(AssetKind.FONT, scan.manifest.assets.getValue("fonts/ui.ttf").kind)
        assertEquals(AssetKind.FONT, scan.manifest.assets.getValue("fonts/alt.otf").kind)
        assertEquals(AssetKind.FONT, scan.manifest.assets.getValue("fonts/cjk.ttc").kind)
    }

    @Test
    fun `invalid fonts are reported and importPng rejects fonts`(@TempDir dir: Path) {
        write(dir, "fonts/bad.woff2", ttfBytes)
        write(dir, "fonts/fake.ttf", byteArrayOf(1, 2, 3, 4, 5, 6))
        write(dir, "fonts/empty.ttf", ByteArray(0))

        val scan = GameAssets.scan(dir, "g")
        assertEquals(3, scan.errors.size, scan.errors.toString())
        assertTrue(scan.manifest.assets.isEmpty())

        val outcome = GameAssets.importPng(dir, "g", AssetKind.FONT, "1", ttfBytes)
        assertTrue(outcome is GameAssets.ImportOutcome.Rejected)
    }

    @Test
    fun `asset handler serves json and font files with proper content types`(@TempDir dir: Path) {
        val frJson = """{"language":"fr","strings":{"Play":"Jouer"}}""".toByteArray(Charsets.UTF_8)
        write(dir, "lang/fr.json", frJson)
        write(dir, "fonts/ui.ttf", ttfBytes)
        val scan = GameAssets.scan(dir, "g")
        val handler = AssetHttpHandler(scan)

        val ch1 = EmbeddedChannel(handler)
        ch1.writeInbound(DefaultFullHttpRequest(HttpVersion.HTTP_1_1, HttpMethod.GET, "/assets/lang/fr.json"))
        val res1 = ch1.readOutbound<FullHttpResponse>()
        assertEquals(HttpResponseStatus.OK, res1.status())
        assertEquals("application/json; charset=utf-8", res1.headers().get(HttpHeaderNames.CONTENT_TYPE))
        val body1 = ByteArray(res1.content().readableBytes())
        res1.content().readBytes(body1)
        assertArrayEquals(frJson, body1)
        res1.release()
        ch1.finishAndReleaseAll()

        val ch2 = EmbeddedChannel(handler)
        ch2.writeInbound(DefaultFullHttpRequest(HttpVersion.HTTP_1_1, HttpMethod.GET, "/assets/fonts/ui.ttf"))
        val res2 = ch2.readOutbound<FullHttpResponse>()
        assertEquals(HttpResponseStatus.OK, res2.status())
        assertEquals("font/ttf", res2.headers().get(HttpHeaderNames.CONTENT_TYPE))
        val body2 = ByteArray(res2.content().readableBytes())
        res2.content().readBytes(body2)
        assertArrayEquals(ttfBytes, body2)
        res2.release()
        ch2.finishAndReleaseAll()
    }
}
