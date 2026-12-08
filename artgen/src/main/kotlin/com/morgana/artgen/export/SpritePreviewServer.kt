package com.morgana.artgen.export

import com.morgana.artgen.spec.JsonParser
import com.sun.net.httpserver.HttpExchange
import com.sun.net.httpserver.HttpServer
import java.io.InputStream
import java.net.InetSocketAddress
import java.net.URLDecoder
import java.nio.charset.StandardCharsets
import java.nio.file.Files
import java.nio.file.Path
import java.util.concurrent.CountDownLatch
import java.util.concurrent.Executors
import kotlin.io.path.extension
import kotlin.io.path.isDirectory
import kotlin.io.path.name

/**
 * What `artgen preview` shows: every PNG under the given roots, with the frame layout from a sidecar
 * `<name>.anim.json` when one sits next to it (written by `tools/sprite-tools/sprite_walk.py`). Read-only.
 */
object SpritePreviewCatalog {
    data class Entry(
        val root: Int,
        val path: String,
        val width: Int,
        val height: Int,
        val modified: Long,
        /** The sidecar's JSON text, checked to parse, or null. */
        val anim: String?,
        val animError: String? = null,
    )

    private val SKIP_DIRS = setOf(".git", ".gradle", ".kotlin", ".idea", "node_modules", ".toolchain", ".jre")

    fun scan(roots: List<Path>, maxFiles: Int = 5000, maxDepth: Int = 12): List<Entry> {
        val out = mutableListOf<Entry>()
        roots.forEachIndexed { ri, root ->
            if (!root.isDirectory()) return@forEachIndexed
            val base = root.toAbsolutePath().normalize()
            walk(base, base, 0, maxDepth) { file ->
                if (out.size >= maxFiles) return@walk
                val size = pngSize(file) ?: return@walk
                val stem = file.name.removeSuffix(".png").removeSuffix(".PNG")
                val side = file.resolveSibling("$stem.anim.json")
                var anim: String? = null
                var err: String? = null
                var modified = Files.getLastModifiedTime(file).toMillis()
                if (Files.isRegularFile(side)) {
                    modified = maxOf(modified, Files.getLastModifiedTime(side).toMillis())
                    val text = Files.readString(side)
                    try {
                        JsonParser(text).parse()
                        anim = text.trim()
                    } catch (e: Exception) {
                        err = "${side.name}: ${e.message}"
                    }
                }
                out.add(Entry(ri, base.relativize(file).toString().replace('\\', '/'), size.first, size.second, modified, anim, err))
            }
        }
        return out.sortedWith(compareBy({ it.root }, { it.path.lowercase() }))
    }

    private fun walk(base: Path, dir: Path, depth: Int, maxDepth: Int, visit: (Path) -> Unit) {
        val children = try {
            Files.list(dir).use { s -> s.sorted().toList() }
        } catch (_: Exception) {
            return
        }
        for (c in children) {
            if (c.isDirectory()) {
                if (depth < maxDepth && c.name !in SKIP_DIRS && !Files.isSymbolicLink(c)) walk(base, c, depth + 1, maxDepth, visit)
            } else if (c.extension.equals("png", ignoreCase = true)) {
                visit(c)
            }
        }
    }

    /** Width and height from a PNG's IHDR chunk, or null if the file is not a PNG. */
    fun pngSize(file: Path): Pair<Int, Int>? = try {
        Files.newInputStream(file).use { pngSize(it) }
    } catch (_: Exception) {
        null
    }

    fun pngSize(input: InputStream): Pair<Int, Int>? {
        val h = input.readNBytes(24)
        if (h.size < 24) return null
        val sig = byteArrayOf(0x89.toByte(), 'P'.code.toByte(), 'N'.code.toByte(), 'G'.code.toByte(), 13, 10, 26, 10)
        if (!h.copyOfRange(0, 8).contentEquals(sig)) return null
        if (String(h, 12, 4, StandardCharsets.US_ASCII) != "IHDR") return null
        fun int(at: Int) = ((h[at].toInt() and 0xFF) shl 24) or ((h[at + 1].toInt() and 0xFF) shl 16) or
            ((h[at + 2].toInt() and 0xFF) shl 8) or (h[at + 3].toInt() and 0xFF)
        return int(16) to int(20)
    }

    /** [rel] inside [root], or null when it would leave the root (or is not a file). */
    fun resolve(root: Path, rel: String): Path? {
        val base = root.toAbsolutePath().normalize()
        val p = base.resolve(rel.replace('\\', '/').trimStart('/')).normalize()
        return if (p.startsWith(base) && Files.isRegularFile(p)) p else null
    }

    fun listJson(roots: List<Path>, entries: List<Entry>): String {
        val r = roots.joinToString(",") { "\"${esc(it.toAbsolutePath().normalize().toString())}\"" }
        val e = entries.joinToString(",") { x ->
            buildString {
                append("{\"root\":${x.root},\"path\":\"${esc(x.path)}\",\"width\":${x.width},\"height\":${x.height},")
                append("\"modified\":${x.modified},\"anim\":${x.anim ?: "null"}")
                if (x.animError != null) append(",\"animError\":\"${esc(x.animError)}\"")
                append("}")
            }
        }
        return "{\"roots\":[$r],\"entries\":[$e]}"
    }

    private fun esc(s: String) = buildString {
        for (c in s) when {
            c == '"' -> append("\\\"")
            c == '\\' -> append("\\\\")
            c == '\n' -> append("\\n")
            c < ' ' -> append("\\u%04x".format(c.code))
            else -> append(c)
        }
    }
}

/**
 * A small local web dashboard for artgen output: browse sheets, play animations per direction, walk the character
 * around a test ground, zoom, change the background, and see files refresh as tools rewrite them.
 * Binds to 127.0.0.1 unless [lan] (then 0.0.0.0, so a phone on the same network can open it).
 */
class SpritePreviewServer(private val roots: List<Path>, private val port: Int = 7070, private val lan: Boolean = false) {
    private var server: HttpServer? = null
    private val stopped = CountDownLatch(1)

    fun start(): InetSocketAddress {
        val s = HttpServer.create(InetSocketAddress(if (lan) "0.0.0.0" else "127.0.0.1", port), 0)
        s.executor = Executors.newFixedThreadPool(4)
        s.createContext("/") { ex -> handle(ex) }
        s.start()
        server = s
        return s.address
    }

    fun stop() {
        server?.stop(0)
        (server?.executor as? java.util.concurrent.ExecutorService)?.shutdownNow()
        stopped.countDown()
    }

    fun await() = stopped.await()

    private fun handle(ex: HttpExchange) {
        try {
            if (ex.requestMethod != "GET") return send(ex, 405, "text/plain", "GET only".toByteArray())
            val q = query(ex.requestURI.rawQuery)
            when (ex.requestURI.path) {
                "/", "/index.html" -> send(ex, 200, "text/html; charset=utf-8", page())
                "/api/list" -> send(ex, 200, "application/json", SpritePreviewCatalog.listJson(roots, SpritePreviewCatalog.scan(roots)).toByteArray())
                "/img" -> {
                    val root = q["r"]?.toIntOrNull()?.let { roots.getOrNull(it) }
                    val f = root?.let { SpritePreviewCatalog.resolve(it, q["p"] ?: "") }
                    if (f == null || !f.extension.equals("png", true)) send(ex, 404, "text/plain", "not found".toByteArray())
                    else send(ex, 200, "image/png", Files.readAllBytes(f))
                }
                else -> send(ex, 404, "text/plain", "not found".toByteArray())
            }
        } catch (e: Exception) {
            runCatching { send(ex, 500, "text/plain", (e.message ?: "error").toByteArray()) }
        } finally {
            ex.close()
        }
    }

    private fun page(): ByteArray =
        SpritePreviewServer::class.java.getResourceAsStream("/preview/sprite-preview.html")?.use { it.readBytes() }
            ?: error("sprite-preview.html missing from the artgen resources")

    private fun send(ex: HttpExchange, code: Int, type: String, body: ByteArray) {
        ex.responseHeaders.add("Content-Type", type)
        ex.responseHeaders.add("Cache-Control", "no-store")
        ex.sendResponseHeaders(code, body.size.toLong())
        ex.responseBody.use { it.write(body) }
    }

    private fun query(raw: String?): Map<String, String> = raw.orEmpty().split('&').filter { '=' in it }.associate {
        val (k, v) = it.split('=', limit = 2)
        URLDecoder.decode(k, StandardCharsets.UTF_8) to URLDecoder.decode(v, StandardCharsets.UTF_8)
    }
}
