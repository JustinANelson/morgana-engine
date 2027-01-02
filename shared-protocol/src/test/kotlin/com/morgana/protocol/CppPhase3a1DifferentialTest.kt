package com.morgana.protocol

import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import com.morgana.protocol.realms.AssetBundle
import com.morgana.protocol.tls.Fingerprint
import com.morgana.protocol.tls.InviteCode
import java.io.File
import kotlinx.serialization.encodeToString
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonArray
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.put
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test

class CppPhase3a1DifferentialTest {
    private val json = Json { encodeDefaults = true; ignoreUnknownKeys = true }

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

    private fun ByteArray.toHex(): String = joinToString("") { "%02x".format(it) }

    @Test
    fun `Base64, CharacterNames, JsonCbor, PackedMap, InviteCode, AssetBundle, and PluginWindowDto match C++20`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        val b64Inputs = listOf("", "f", "fo", "foo", "foob", "fooba", "foobar")
        val nameInputs = listOf("Aria", "A", "A  B", "---", "Sir O'Neil-2", "Bad!")
        val cborSample = """{"a":1,"b":-42,"c":3.5,"d":true,"e":false,"f":null,"g":[0,24,1000,"hi\n"]}"""
        val fp = Fingerprint.ofDer("CERT1".toByteArray(Charsets.UTF_8))
        val inviteInputs = listOf(
            "morgana://play.example.com:7001#fp=$fp",
            "morgana://[::1]:7443#fp=${Fingerprint.display(fp)}",
            "localhost",
            "bad:99999"
        )
        val map = MapDefinition(
            id = 5,
            name = "Test",
            width = 6,
            height = 5,
            cells = List(30) { if (it in 7..9) MapCell(attribute = TileAttribute.Blocked) else MapCell() }
        )
        val packedJsonStr = json.encodeToString(PackedMapSerializer, map)
        val packedElem = json.parseToJsonElement(packedJsonStr)
        val bundleParts: List<ByteArray?> = listOf("abc".toByteArray(), null, ByteArray(0))
        val windows = listOf(
            PluginWindowDto(id = "demo:ok", title = "OK", buttons = listOf(PluginWindowButton(id = "b1", label = "Go", color = "#22c55e"))),
            PluginWindowDto(id = "demo:dup", title = "Dup", buttons = listOf(PluginWindowButton(id = "b1", label = "A"), PluginWindowButton(id = "b1", label = "B"))),
            PluginWindowDto(id = "demo:bad", title = "Bad", canvasNodes = listOf(PluginWindowCanvasNode(id = "n1", kind = "panel", picture = "../evil.png")))
        )

        val payload = buildJsonObject {
            put("phase3a1", buildJsonObject {
                put("base64", JsonArray(b64Inputs.map { JsonPrimitive(it) }))
                put("names", JsonArray(nameInputs.map { JsonPrimitive(it) }))
                put("cborJson", cborSample)
                put("packedMap", packedElem)
                put("invites", JsonArray(inviteInputs.map { JsonPrimitive(it) }))
                put("assetBundle", buildJsonArray {
                    for (p in bundleParts) add(if (p == null) JsonNull else JsonPrimitive(p.decodeToString()))
                })
                put("windows", JsonArray(windows.map { json.encodeToJsonElement(PluginWindowDto.serializer(), it) }))
            })
        }.toString()

        val actualRoot = json.parseToJsonElement(runOracle(oracle!!, payload)).jsonObject["phase3a1"]!!.jsonObject

        assertEquals(b64Inputs.map { Base64Codec.encode(it.toByteArray()) }, actualRoot["base64"]!!.let { json.decodeFromJsonElement(kotlinx.serialization.builtins.ListSerializer(kotlinx.serialization.serializer<String>()), it) })
        assertEquals(
            nameInputs.map { CharacterNames.problem(it) },
            actualRoot["names"]!!.let { (it as JsonArray).map { e -> if (e is JsonNull) null else e.jsonPrimitive.content } }
        )
        assertEquals(JsonCbor.transcode(cborSample).toHex(), actualRoot["cbor"]!!.jsonObject["transcodedHex"]!!.jsonPrimitive.content)
        assertEquals(packedElem.jsonObject["runs"], actualRoot["packedMap"]!!.jsonObject["runs"])
        assertEquals(
            inviteInputs.map { InviteCode.parse(it)?.format() },
            actualRoot["invites"]!!.let { (it as JsonArray).map { e -> if (e is JsonNull) null else e.jsonPrimitive.content } }
        )
        assertEquals(AssetBundle.encode(bundleParts).toHex(), actualRoot["assetBundleHex"]!!.jsonPrimitive.content)
        assertEquals(AssetBundle.encodeQueryValue("sprites/my hero.png"), actualRoot["queryEncoded"]!!.jsonPrimitive.content)
        assertEquals(
            windows.map { it.problem() },
            actualRoot["windows"]!!.let { (it as JsonArray).map { e -> if (e is JsonNull) null else e.jsonPrimitive.content } }
        )
    }
}
