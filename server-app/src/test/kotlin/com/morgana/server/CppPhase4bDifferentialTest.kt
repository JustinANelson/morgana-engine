package com.morgana.server

import com.morgana.persistence.AdminConfig
import com.morgana.persistence.AssetsConfig
import com.morgana.persistence.GameScaffolder
import com.morgana.persistence.ServerConfig
import com.morgana.persistence.TlsConfig
import com.morgana.protocol.ClientPacket
import com.morgana.protocol.PROTOCOL_VERSION
import com.morgana.protocol.PacketCodec
import com.morgana.protocol.ProtocolCapabilities
import com.morgana.protocol.ServerPacket
import com.morgana.protocol.tls.Fingerprint
import com.morgana.server.admin.AdminToken
import com.morgana.server.web.WebClientHttpHandler
import java.io.ByteArrayInputStream
import java.io.DataInputStream
import java.io.DataOutputStream
import java.io.File
import java.net.ServerSocket
import java.net.URI
import java.net.http.HttpClient
import java.net.http.HttpRequest
import java.net.http.HttpResponse
import java.net.http.WebSocket
import java.nio.ByteBuffer
import java.nio.file.Files
import java.nio.file.Path
import java.security.SecureRandom
import java.security.cert.CertificateFactory
import java.security.cert.X509Certificate
import java.util.concurrent.CompletionStage
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.TimeUnit
import javax.net.ssl.SSLContext
import javax.net.ssl.SSLSocket
import javax.net.ssl.TrustManager
import javax.net.ssl.X509TrustManager
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.boolean
import kotlinx.serialization.json.buildJsonArray
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.int
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.put
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNotNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir

class CppPhase4bDifferentialTest {
    private val json = Json { ignoreUnknownKeys = true }

    private fun findBinary(relPaths: List<String>): File? =
        relPaths.map { File(it) }.firstOrNull { it.isFile && it.canExecute() }

    private fun findOracleBinary(): File? = findBinary(
        listOf(
            "../build/cpp/tests/cpp/morgana_diff_oracle.exe",
            "build/cpp/tests/cpp/morgana_diff_oracle.exe",
            "../build/cpp/tests/cpp/morgana_diff_oracle",
            "build/cpp/tests/cpp/morgana_diff_oracle"
        )
    )

    private fun findServerBinary(): File? = findBinary(
        listOf(
            "../build/cpp/engine-server/morgana_server_app.exe",
            "build/cpp/engine-server/morgana_server_app.exe",
            "../build/cpp/engine-server/morgana_server_app",
            "build/cpp/engine-server/morgana_server_app"
        )
    )

    private fun freePort(): Int = ServerSocket(0).use { it.localPort }

    private fun runOracle(binary: File, payload: String): String {
        val proc = ProcessBuilder(binary.absolutePath).redirectErrorStream(false).start()
        proc.outputStream.use { it.write(payload.toByteArray(Charsets.UTF_8)) }
        val stdout = proc.inputStream.bufferedReader(Charsets.UTF_8).readText().trim()
        val stderr = proc.errorStream.bufferedReader(Charsets.UTF_8).readText().trim()
        val code = proc.waitFor()
        require(code == 0) { "morgana_diff_oracle exited $code: $stderr" }
        return stdout
    }

    private class BinaryCollector : WebSocket.Listener {
        val frames = LinkedBlockingQueue<ByteArray>()
        private val partial = java.io.ByteArrayOutputStream()
        override fun onBinary(ws: WebSocket, data: ByteBuffer, last: Boolean): CompletionStage<*>? {
            val chunk = ByteArray(data.remaining()).also { data.get(it) }
            partial.write(chunk)
            if (last) {
                frames.add(partial.toByteArray())
                partial.reset()
            }
            ws.request(1)
            return null
        }
    }

    @Test
    fun `Slice 4B pure parity and live native morgana_server_app interoperability`(
        @TempDir tmp: Path
    ) {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        // Part 1: Pure parity + X.509 DER SHA-256 fingerprint parity
        val webDir = Files.createDirectories(tmp.resolve("web"))
        Files.writeString(webDir.resolve("index.html"), "<html>NativeWeb</html>")
        Files.writeString(webDir.resolve("app.js"), "console.log('parity')")
        Files.writeString(tmp.resolve("secret.txt"), "secret")

        val cliArgs = arrayOf("--port", "7123", "--web", "--agent", "--exit-on-stdin-eof")
        val ktOpts = parseServerArgs(cliArgs, envWsPort = null, envDevLogin = false)
        val webPaths = listOf("/", "/app.js", "/missing.js", "/../secret.txt", "/%2e%2e/secret.txt", "/..%5csecret.txt", "/C:/Windows/win.ini")
        val mimeNames = listOf("index.html", "app.js", "style.css", "font.woff2", "module.wasm", "sound.ogg", "raw.bin")

        val req = buildJsonObject {
            put("phase4b", buildJsonObject {
                put("cliArgs", buildJsonArray { cliArgs.forEach { add(JsonPrimitive(it)) } })
                put("assetBaseCases", buildJsonArray {
                    add(buildJsonObject { put("baseUrl", JsonNull); put("wsPort", JsonNull) })
                    add(buildJsonObject { put("baseUrl", "https://cdn.example.com/art/"); put("wsPort", 8081) })
                    add(buildJsonObject { put("baseUrl", ""); put("wsPort", 8081) })
                })
                put("webRoot", webDir.toString())
                put("webPaths", buildJsonArray { webPaths.forEach { add(JsonPrimitive(it)) } })
                put("mimeNames", buildJsonArray { mimeNames.forEach { add(JsonPrimitive(it)) } })
                put("generateCert", true)
                put("floodCheck", true)
            })
        }

        val resp = json.parseToJsonElement(runOracle(oracle!!, req.toString())).jsonObject["phase4b"]!!.jsonObject
        val cCli = resp["cli"]!!.jsonObject
        assertEquals(ktOpts.port, cCli["port"]!!.jsonPrimitive.int)
        assertEquals(ktOpts.web, cCli["web"]!!.jsonPrimitive.boolean)
        assertEquals(ktOpts.devLogin, cCli["devLogin"]!!.jsonPrimitive.boolean)
        assertEquals(ktOpts.adminPort, cCli["adminPort"]!!.jsonPrimitive.int)
        assertEquals(ktOpts.exitOnStdinEof, cCli["exitOnStdinEof"]!!.jsonPrimitive.boolean)

        val ktAssetUrls = listOf(
            MorganaServerRuntime.resolveAssetBaseUrl(null, null, null),
            MorganaServerRuntime.resolveAssetBaseUrl(AssetsConfig("https://cdn.example.com/art/"), 8081, null),
            MorganaServerRuntime.resolveAssetBaseUrl(AssetsConfig(""), 8081, null)
        )
        val cAssetUrls = resp["assetBaseUrls"]!!.jsonArray.map { if (it is JsonNull) null else it.jsonPrimitive.content }
        assertEquals(ktAssetUrls, cAssetUrls)

        val ktWh = WebClientHttpHandler(webDir)
        val cResolved = resp["webResolved"]!!.jsonObject
        webPaths.forEach { p -> assertEquals(ktWh.resolve(p) != null, cResolved[p]!!.jsonPrimitive.boolean, "resolve($p)") }
        val cMimes = resp["mimeTypes"]!!.jsonObject
        mimeNames.forEach { n -> assertEquals(WebClientHttpHandler.contentType(n), cMimes[n]!!.jsonPrimitive.content, "mime($n)") }

        val cCert = resp["cert"]!!.jsonObject
        val cf = CertificateFactory.getInstance("X.509")
        val jvmCert = cf.generateCertificate(ByteArrayInputStream(cCert["pem"]!!.jsonPrimitive.content.toByteArray(Charsets.UTF_8))) as X509Certificate
        assertEquals(Fingerprint.of(jvmCert), cCert["fingerprint"]!!.jsonPrimitive.content)

        val cFlood = resp["flood"]!!.jsonObject
        assertEquals(RawFloodGuard.MAX_PER_SECOND, cFlood["allowed"]!!.jsonPrimitive.int)
        assertTrue(cFlood["resetOk"]!!.jsonPrimitive.boolean)

        // Part 2: Live native morgana_server_app end-to-end interoperability with JVM clients
        val serverBin = findServerBinary()
        assumeTrue(serverBin != null, "morgana_server_app not built; skipping live server test")

        val dataDir = Files.createDirectories(tmp.resolve("server-data"))
        GameScaffolder.scaffold(dataDir, "NativeServerParity")
        val tcpPort = freePort()
        val wsPort = freePort()
        val adminPort = freePort()
        ServerConfig.save(
            dataDir,
            ServerConfig(
                tls = TlsConfig(mode = "optional"),
                admin = AdminConfig(enabled = true, port = adminPort, bindAddress = "127.0.0.1")
            )
        )

        val proc = ProcessBuilder(
            serverBin!!.absolutePath,
            "--data", dataDir.toString(),
            "--game", dataDir.toString(),
            "--port", tcpPort.toString(),
            "--ws-port", wsPort.toString(),
            "--admin-port", adminPort.toString(),
            "--exit-on-stdin-eof"
        ).directory(tmp.toFile()).redirectErrorStream(true).start()

        try {
            val http = HttpClient.newBuilder().version(HttpClient.Version.HTTP_1_1).build()
            val readyDeadline = System.currentTimeMillis() + 10_000
            var adminReady = false
            while (!adminReady && System.currentTimeMillis() < readyDeadline) {
                try {
                    val r = http.send(HttpRequest.newBuilder(URI.create("http://127.0.0.1:$adminPort/api/status")).GET().build(), HttpResponse.BodyHandlers.ofString())
                    if (r.statusCode() == 401) adminReady = true
                } catch (_: Exception) {
                    Thread.sleep(100)
                }
            }
            assertTrue(adminReady, "native server admin port came up returning 401")

            // Verify embedded Admin Workbench assets are served byte-for-byte with no admin/ dir in CWD
            for ((route, resourceName) in listOf("/" to "index.html", "/app.js" to "app.js", "/admin.css" to "admin.css")) {
                val assetResp = http.send(
                    HttpRequest.newBuilder(URI.create("http://127.0.0.1:$adminPort$route")).GET().build(),
                    HttpResponse.BodyHandlers.ofByteArray()
                )
                assertEquals(200, assetResp.statusCode(), "GET $route")
                if (route == "/") {
                    assertTrue(assetResp.headers().firstValue("Content-Security-Policy").isPresent, "CSP header on /")
                }
                val expectedBytes = com.morgana.server.admin.AdminApi.classpathResource(resourceName)
                assertNotNull(expectedBytes, "classpath resource $resourceName")
                assertTrue(expectedBytes!!.contentEquals(assetResp.body()), "embedded bytes match classpath for $resourceName")
            }

            val token = Files.readString(dataDir.resolve(AdminToken.FILE_NAME)).trim()
            val statusResp = http.send(
                HttpRequest.newBuilder(URI.create("http://127.0.0.1:$adminPort/api/status"))
                    .header("Authorization", "Bearer $token").GET().build(),
                HttpResponse.BodyHandlers.ofString()
            )
            assertEquals(200, statusResp.statusCode())
            assertTrue(statusResp.body().contains("\"protocolVersion\":$PROTOCOL_VERSION"))

            val wikiResp = http.send(
                HttpRequest.newBuilder(URI.create("http://127.0.0.1:$wsPort/wiki/index.html")).GET().build(),
                HttpResponse.BodyHandlers.ofString()
            )
            assertEquals(200, wikiResp.statusCode())

            // WebSocket CBOR binary frames
            val collector = BinaryCollector()
            val ws = http.newWebSocketBuilder()
                .buildAsync(URI.create("ws://127.0.0.1:$wsPort/"), collector)
                .get(5, TimeUnit.SECONDS)
            ws.sendText(
                PacketCodec.encodeClientJson(
                    ClientPacket.Authenticate(
                        "JvmWsHero", "pw1234", true, 1, protocolVersion = PROTOCOL_VERSION,
                        capabilities = ProtocolCapabilities.DEFAULT_CLIENT_CAPABILITIES + ProtocolCapabilities.CBOR_FRAMES
                    )
                ),
                true
            ).get(5, TimeUnit.SECONDS)
            val wsPackets = mutableListOf<ServerPacket>()
            val wsDeadline = System.currentTimeMillis() + 5000
            while (wsPackets.none { it is ServerPacket.MapStateSnapshot } && System.currentTimeMillis() < wsDeadline) {
                val frame = collector.frames.poll(100, TimeUnit.MILLISECONDS) ?: continue
                wsPackets += PacketCodec.decodeServerCborFrame(frame)
            }
            assertTrue(wsPackets.any { it is ServerPacket.AuthResult && it.success }, "WS CBOR AuthResult(success=true)")
            assertTrue(wsPackets.any { it is ServerPacket.MapStateSnapshot }, "WS CBOR MapStateSnapshot")
            ws.sendClose(WebSocket.NORMAL_CLOSURE, "done").get(5, TimeUnit.SECONDS)

            // Real JVM SSLSocket TLS 1.3/1.2 handshake with pinned fingerprint verification
            val diskCert = cf.generateCertificate(ByteArrayInputStream(Files.readAllBytes(dataDir.resolve("tls/server.pem")))) as X509Certificate
            val expectedFp = Fingerprint.of(diskCert)
            var observedFp: String? = null
            val trustPin = arrayOf<TrustManager>(object : X509TrustManager {
                override fun checkClientTrusted(chain: Array<X509Certificate>, authType: String) {}
                override fun checkServerTrusted(chain: Array<X509Certificate>, authType: String) {
                    observedFp = Fingerprint.of(chain[0])
                }
                override fun getAcceptedIssuers(): Array<X509Certificate> = emptyArray()
            })
            val sslCtx = SSLContext.getInstance("TLS")
            sslCtx.init(null, trustPin, SecureRandom())
            (sslCtx.socketFactory.createSocket("127.0.0.1", tcpPort) as SSLSocket).use { tlsSock ->
                tlsSock.soTimeout = 5000
                tlsSock.startHandshake()
                assertEquals(expectedFp, observedFp, "JVM SSLSocket verified Mbed TLS certificate fingerprint")
                val authJson = PacketCodec.encodeClientJson(
                    ClientPacket.Authenticate("JvmTlsHero", "pw1234", true, 1, protocolVersion = PROTOCOL_VERSION)
                ).toByteArray(Charsets.UTF_8)
                val out = DataOutputStream(tlsSock.outputStream)
                out.writeInt(authJson.size)
                out.write(authJson)
                out.flush()
                val inp = DataInputStream(tlsSock.inputStream)
                var tlsAuthOk = false
                repeat(8) {
                    if (!tlsAuthOk) {
                        val len = inp.readInt()
                        val bytes = ByteArray(len)
                        inp.readFully(bytes)
                        val pkt = PacketCodec.decodeServerJson(String(bytes, Charsets.UTF_8))
                        if (pkt is ServerPacket.AuthResult && pkt.success) tlsAuthOk = true
                    }
                }
                assertTrue(tlsAuthOk, "JVM SSLSocket AuthResult(success=true)")
            }

            // Close stdin -> graceful exit 0
            proc.outputStream.close()
            assertTrue(proc.waitFor(10, TimeUnit.SECONDS), "native server exited cleanly on stdin EOF")
            assertEquals(0, proc.exitValue(), "exit code 0")
        } finally {
            if (proc.isAlive) proc.destroyForcibly()
        }
    }
}
