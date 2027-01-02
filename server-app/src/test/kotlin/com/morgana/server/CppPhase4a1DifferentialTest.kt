package com.morgana.server

import com.morgana.domain.spatial.Direction
import com.morgana.persistence.AddressRange
import com.morgana.protocol.ClientPacket
import com.morgana.server.gui.formatUptime
import com.morgana.server.moderation.ModerationService
import com.morgana.server.moderation.SanctionKind
import com.morgana.server.plugins.PluginManifest
import com.morgana.server.plugins.PluginStorage
import com.morgana.server.worlds.RealmBlueprint
import com.morgana.server.worlds.RealmTemplate
import com.morgana.server.worlds.WorldLibrary
import java.io.File
import java.net.InetAddress
import java.nio.file.Path
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.boolean
import kotlinx.serialization.json.buildJsonArray
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.int
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.long
import kotlinx.serialization.json.put
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir

class CppPhase4a1DifferentialTest {
    private val json = Json { ignoreUnknownKeys = true }

    private fun findOracleBinary(): File? {
        val candidates = listOf(
            File("../build/cpp/tests/cpp/morgana_diff_oracle.exe"),
            File("build/cpp/tests/cpp/morgana_diff_oracle.exe"),
            File("../build/cpp/tests/cpp/morgana_diff_oracle"),
            File("build/cpp/tests/cpp/morgana_diff_oracle")
        )
        return candidates.firstOrNull { it.isFile && it.canExecute() }
    }

    private fun runOracle(binary: File, payload: String): String {
        val proc = ProcessBuilder(binary.absolutePath)
            .redirectErrorStream(false)
            .start()
        proc.outputStream.use { it.write(payload.toByteArray(Charsets.UTF_8)) }
        val stdout = proc.inputStream.bufferedReader(Charsets.UTF_8).readText().trim()
        val stderr = proc.errorStream.bufferedReader(Charsets.UTF_8).readText().trim()
        val code = proc.waitFor()
        require(code == 0) { "morgana_diff_oracle exited $code: $stderr" }
        return stdout
    }

    @Test
    fun `Slice 4A1 server services match C++20`(
        @TempDir tmp: Path
    ) {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        val addrs = listOf("203.0.113.5", "::ffff:192.0.2.1", "2001:db8:abcd:1234::9", "fe80::1")
        val durations = listOf("30m", "12h", "7d", "perm", "999999d", "bogus")
        val describeCases = listOf(0L to 1000L, 91_000L to 1000L, 5_401_000L to 1000L, 90_000_000L to 1000L)
        val slugs = listOf("Default", "My Cool Realm!!", "!!!", "A".repeat(50))
        val manifests = listOf(
            """{"id":"good-mod","apiVersion":1,"main":"init.lua"}""",
            """{"id":"Bad","apiVersion":1,"main":"init.lua"}""",
            """{"id":"old","apiVersion":99,"main":"init.lua"}""",
            """{"id":"self-dep","apiVersion":1,"main":"init.lua","depends":["self-dep"]}"""
        )
        val uptimes = listOf(-5L, 0L, 59L, 3661L, 90061L)
        val longChat = "a".repeat(301)

        // Moderation JSON parity: write in Kotlin, read in C++
        val modDir = tmp.resolve("mod")
        val ktMod = ModerationService(modDir) { 10_000L }
        ktMod.sanction(SanctionKind.BAN, "acc1", "Alice", "grief", "Admin", 60_000L)

        // DevTickets cross-runtime: mint in Kotlin -> redeem in C++
        val ticketDir = tmp.resolve("tickets")
        val ktTickets = DevTickets(ticketDir, clock = { 1000L })
        val ktMinted = ktTickets.mint("Alice", 300L)

        // OwnerPolicy
        val ownerDir = tmp.resolve("owners")
        OwnerPolicy.grant(ownerDir, "Carol")

        // PluginStorage JSON parity
        val psFile = tmp.resolve("plugins/p/storage.json")
        val ktStorage = PluginStorage(psFile)
        ktStorage.set("alpha", "hello")
        ktStorage.set("beta", "world")

        val req = buildJsonObject {
            put("phase4a1", buildJsonObject {
                put("aoi", buildJsonObject {
                    put("cellTiles", 30)
                    put("radiusCells", 1)
                    put("cases", buildJsonArray {
                        add(buildJsonObject {
                            put("ox", 0); put("oy", 0); put("vx", 30); put("vy", 0); put("ex", 80); put("ey", 0)
                        })
                        add(buildJsonObject {
                            put("ox", 0); put("oy", 0); put("vx", -1); put("vy", 0); put("ex", 59); put("ey", 0)
                        })
                    })
                })
                put("keys", buildJsonArray { addrs.forEach { add(kotlinx.serialization.json.JsonPrimitive(it)) } })
                put("gate", buildJsonObject {
                    put("nowMs", 100_000L)
                    put("maxPerIp", 2)
                    put("burst", 3)
                    put("newPerMinute", 6)
                    put("strikesToBan", 2)
                    put("banMinutes", 5)
                    put("allow", buildJsonArray { add(kotlinx.serialization.json.JsonPrimitive("10.0.0.0/8")) })
                    put("ops", buildJsonArray {
                        add(buildJsonObject { put("op", "exempt"); put("addr", "10.1.2.3") })
                        add(buildJsonObject { put("op", "admit"); put("addr", "203.0.113.9") })
                        add(buildJsonObject { put("op", "admit"); put("addr", "203.0.113.9") })
                        add(buildJsonObject { put("op", "admit"); put("addr", "203.0.113.9") })
                        add(buildJsonObject { put("op", "release"); put("addr", "203.0.113.9") })
                        add(buildJsonObject { put("op", "release"); put("addr", "203.0.113.9") })
                        add(buildJsonObject { put("op", "strike"); put("addr", "203.0.113.9") })
                        add(buildJsonObject { put("op", "strike"); put("addr", "203.0.113.9") })
                        add(buildJsonObject { put("op", "admit"); put("addr", "203.0.113.9") })
                    })
                })
                put("durations", buildJsonArray { durations.forEach { add(kotlinx.serialization.json.JsonPrimitive(it)) } })
                put("describeDurations", buildJsonArray {
                    describeCases.forEach { (u, n) -> add(buildJsonObject { put("until", u); put("now", n) }) }
                })
                put("moderationDir", modDir.toString())
                put("slugs", buildJsonArray { slugs.forEach { add(kotlinx.serialization.json.JsonPrimitive(it)) } })
                put("blueprints", buildJsonArray {
                    add(buildJsonObject { put("name", "  "); put("isPack", true); put("hasPack", false) })
                    add(buildJsonObject { put("name", "Good"); put("isPack", false); put("hasPack", false) })
                })
                put("manifests", buildJsonArray { manifests.forEach { add(kotlinx.serialization.json.JsonPrimitive(it)) } })
                put("ticketRedeem", buildJsonObject {
                    put("dataDir", ticketDir.toString())
                    put("nowSec", 1050L)
                    put("ticket", ktMinted)
                })
                put("ticketMint", buildJsonObject {
                    put("dataDir", ticketDir.toString())
                    put("nowSec", 1050L)
                    put("username", "Bob")
                    put("ttl", 120L)
                })
                put("ownerPolicy", buildJsonObject {
                    put("dataDir", ownerDir.toString())
                    put("checkUser", "carol")
                })
                put("uptimes", buildJsonArray { uptimes.forEach { add(kotlinx.serialization.json.JsonPrimitive(it)) } })
                put("packetLimits", true)
                put("inputViolation", longChat)
                put("moveQueue", true)
                put("pluginStorageDir", psFile.toString())
            })
        }

        val resp = json.parseToJsonElement(runOracle(oracle!!, req.toString())).jsonObject["phase4a1"]!!.jsonObject

        // AOI parity
        val aoi = AreaOfInterest(30, 1)
        val aoiResp = resp["aoi"]!!.jsonArray
        assertEquals(aoi.cell(30), aoiResp[0].jsonObject["cell"]!!.jsonPrimitive.int)
        assertEquals(aoi.newlyCovered(0, 0, 30, 0, 80, 0), aoiResp[0].jsonObject["newlyCovered"]!!.jsonPrimitive.boolean)
        assertEquals(aoi.cell(-1), aoiResp[1].jsonObject["cell"]!!.jsonPrimitive.int)
        assertEquals(aoi.sees(-1, 0, 59, 0), aoiResp[1].jsonObject["sees"]!!.jsonPrimitive.boolean)

        // ConnectionGate keyOf & verdicts parity
        val keysResp = resp["keys"]!!.jsonArray.map { it.jsonPrimitive.content }
        addrs.forEachIndexed { idx, addr ->
            assertEquals(ConnectionGate.keyOf(InetAddress.getByName(addr)), keysResp[idx])
        }
        val ktGate = ConnectionGate(
            ConnectionGateSettings(
                maxPerIp = 2, burst = 3, newPerMinute = 6, strikesToBan = 2, banMinutes = 5,
                allow = listOf(AddressRange.parse("10.0.0.0/8")!!)
            ),
            nowMillis = { 100_000L }
        )
        val expectedVerdicts = listOf(
            ktGate.isExempt(InetAddress.getByName("10.1.2.3")).toString(),
            ktGate.admit(InetAddress.getByName("203.0.113.9")).name,
            ktGate.admit(InetAddress.getByName("203.0.113.9")).name,
            ktGate.admit(InetAddress.getByName("203.0.113.9")).name
        )
        ktGate.release(InetAddress.getByName("203.0.113.9"))
        ktGate.release(InetAddress.getByName("203.0.113.9"))
        ktGate.strike(InetAddress.getByName("203.0.113.9"), "test")
        ktGate.strike(InetAddress.getByName("203.0.113.9"), "test")
        val allExpected = expectedVerdicts + ktGate.admit(InetAddress.getByName("203.0.113.9")).name
        val gotVerdicts = resp["gate"]!!.jsonArray.map { it.jsonPrimitive.content }
        assertEquals(allExpected, gotVerdicts)

        // ModerationService parity
        val durResp = resp["durations"]!!.jsonArray
        durations.forEachIndexed { idx, d ->
            val ktVal = ModerationService.parseDuration(d)
            if (ktVal == null) assertTrue(durResp[idx] is JsonNull)
            else assertEquals(ktVal, durResp[idx].jsonPrimitive.long)
        }
        val descResp = resp["describeDurations"]!!.jsonArray.map { it.jsonPrimitive.content }
        describeCases.forEachIndexed { idx, (u, n) ->
            assertEquals(ModerationService.describeDuration(u, n), descResp[idx])
        }
        assertEquals(1, resp["moderationBanCount"]!!.jsonPrimitive.int)
        assertEquals("Alice", resp["moderationFirstBan"]!!.jsonPrimitive.content)

        // WorldLibrary & RealmBlueprint parity
        val slugResp = resp["slugs"]!!.jsonArray.map { it.jsonPrimitive.content }
        assertEquals(slugs.map { WorldLibrary.slugify(it) }, slugResp)
        val bpResp = resp["blueprints"]!!.jsonArray
        assertEquals(RealmBlueprint("  ", RealmTemplate.PACK).problems(), bpResp[0].jsonArray.map { it.jsonPrimitive.content })
        assertEquals(RealmBlueprint("Good", RealmTemplate.BLANK).problems(), bpResp[1].jsonArray.map { it.jsonPrimitive.content })

        // PluginManifest & PluginStorage parity
        val manResp = resp["manifests"]!!.jsonArray
        manifests.forEachIndexed { idx, m ->
            val (parsed, err) = PluginManifest.parse(m)
            assertEquals(parsed != null, manResp[idx].jsonObject["ok"]!!.jsonPrimitive.boolean)
            assertEquals(err != null, manResp[idx].jsonObject["hasErr"]!!.jsonPrimitive.boolean)
        }
        assertEquals(listOf("alpha", "beta"), resp["pluginStorageKeys"]!!.jsonArray.map { it.jsonPrimitive.content })
        assertEquals("hello", resp["pluginStorageVal"]!!.jsonPrimitive.content)

        // DevTickets bidirectional parity (KT->CPP already done; now CPP->KT)
        assertEquals("Alice", resp["ticketRedeem"]!!.jsonPrimitive.content)
        val cppMinted = resp["ticketMint"]!!.jsonPrimitive.content
        assertEquals("Bob", DevTickets(ticketDir, clock = { 1060L }).redeem(cppMinted))

        // OwnerPolicy parity
        val opResp = resp["ownerPolicy"]!!.jsonObject
        val ktPolicy = OwnerPolicy(ownerDir) { null }
        assertEquals(ktPolicy.grantsOwnerOnRegistration("alice", true, true), opResp["firstLoopback"]!!.jsonPrimitive.boolean)
        assertEquals(ktPolicy.grantsOwnerOnRegistration("alice", true, false), opResp["firstRemote"]!!.jsonPrimitive.boolean)
        assertEquals(ktPolicy.isConfiguredOwner("carol"), opResp["configured"]!!.jsonPrimitive.boolean)

        // ServerGuiInfo uptime parity
        assertEquals(uptimes.map { formatUptime(it) }, resp["uptimes"]!!.jsonArray.map { it.jsonPrimitive.content })

        // PacketLimiter, InputLimits & MoveInputQueue parity
        val ktLim = PacketLimiter(PacketLimitSettings(true, 1.0), 1.0) { 1000L }
        val ktChat = ClientPacket.SendChat(message = "hi")
        val ktDecisions = (0 until 8).map { ktLim.admit("s", true, ktChat).verdict.name }
        assertEquals(ktDecisions, resp["packetLimits"]!!.jsonArray.map { it.jsonPrimitive.content })
        assertEquals(InputLimits.violation(ClientPacket.SendChat(message = longChat)), resp["inputViolation"]!!.jsonPrimitive.content)
        val ktQ = MoveInputQueue(2)
        ktQ.offer(ClientPacket.MoveInput(direction = Direction.DOWN, seq = 1), allowedNow = true)?.let { ktQ.markHandled(it) }
        ktQ.offer(ClientPacket.MoveInput(direction = Direction.DOWN, seq = 2), allowedNow = false)
        ktQ.offer(ClientPacket.MoveInput(direction = Direction.DOWN, seq = 3), allowedNow = false)
        assertEquals(ktQ.pollReady(true)!!.seq, resp["moveQueue"]!!.jsonPrimitive.int)
        assertEquals(3, ktQ.pollReady(true)!!.seq)
        assertEquals(null, ktQ.pollReady(true))
    }
}
