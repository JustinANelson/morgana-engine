package com.morgana.protocol

import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.booleanOrNull
import java.io.ByteArrayOutputStream

/**
 * Writes a JSON tree as CBOR (RFC 8949) and reads it back: the same tree, keys and `pkt` discriminator as the JSON wire format,
 * only in binary. This is what [ProtocolCapabilities.CBOR_FRAMES] sends, so a client decodes it with any CBOR reader
 * (`nlohmann::json::from_cbor` in the C++ client) and then reads the packet exactly as it reads JSON.
 *
 * Output is deterministic: maps keep the tree's key order, lengths are definite, integers use the shortest form, and every
 * other number is a 64-bit float.
 */
object JsonCbor {
    fun encode(element: JsonElement): ByteArray = ByteArrayOutputStream(256).also { write(it, element) }.toByteArray()

    fun decode(bytes: ByteArray): JsonElement {
        val reader = Reader(bytes)
        val value = reader.read()
        require(reader.pos == bytes.size) { "trailing bytes after CBOR value" }
        return value
    }

    private fun write(out: ByteArrayOutputStream, element: JsonElement) {
        when (element) {
            is JsonNull -> out.write(0xF6)
            is JsonObject -> {
                head(out, 5, element.size.toLong())
                for ((k, v) in element) { text(out, k); write(out, v) }
            }
            is JsonArray -> {
                head(out, 4, element.size.toLong())
                for (v in element) write(out, v)
            }
            is JsonPrimitive -> when {
                element.isString -> text(out, element.content)
                element.booleanOrNull != null -> out.write(if (element.content == "true") 0xF5 else 0xF4)
                else -> number(out, element.content)
            }
        }
    }

    private fun number(out: ByteArrayOutputStream, content: String) {
        val asLong = content.toLongOrNull()
        if (asLong != null) {
            if (asLong >= 0) head(out, 0, asLong) else head(out, 1, -1 - asLong)
            return
        }
        val bits = java.lang.Double.doubleToLongBits(content.toDouble())
        out.write(0xFB)
        for (shift in 56 downTo 0 step 8) out.write(((bits ushr shift) and 0xFF).toInt())
    }

    private fun text(out: ByteArrayOutputStream, s: String) {
        val bytes = s.toByteArray(Charsets.UTF_8)
        head(out, 3, bytes.size.toLong())
        out.write(bytes)
    }

    /** A major type and its argument in the shortest encoding. [value] is never negative here. */
    private fun head(out: ByteArrayOutputStream, major: Int, value: Long) {
        val m = major shl 5
        when {
            value < 24 -> out.write(m or value.toInt())
            value <= 0xFF -> { out.write(m or 24); out.write(value.toInt()) }
            value <= 0xFFFF -> { out.write(m or 25); be(out, value, 2) }
            value <= 0xFFFF_FFFFL -> { out.write(m or 26); be(out, value, 4) }
            else -> { out.write(m or 27); be(out, value, 8) }
        }
    }

    private fun be(out: ByteArrayOutputStream, value: Long, bytes: Int) {
        for (i in bytes - 1 downTo 0) out.write(((value ushr (8 * i)) and 0xFF).toInt())
    }

    private class Reader(val b: ByteArray) {
        var pos = 0

        fun read(): JsonElement {
            val initial = byte()
            val major = initial ushr 5
            val info = initial and 0x1F
            if (major == 7) return when (info) {
                20 -> JsonPrimitive(false)
                21 -> JsonPrimitive(true)
                22, 23 -> JsonNull
                25 -> JsonPrimitive(halfToDouble(arg(25).toInt()))
                26 -> JsonPrimitive(java.lang.Float.intBitsToFloat(arg(26).toInt()).toDouble())
                27 -> JsonPrimitive(java.lang.Double.longBitsToDouble(arg(27)))
                else -> throw IllegalArgumentException("unsupported CBOR simple value $info")
            }
            require(info != 31) { "indefinite-length CBOR is not used by this protocol" }
            val n = arg(info)
            return when (major) {
                0 -> JsonPrimitive(n)
                1 -> JsonPrimitive(-1 - n)
                3 -> JsonPrimitive(String(slice(n), Charsets.UTF_8))
                4 -> JsonArray(List(count(n)) { read() })
                5 -> JsonObject(LinkedHashMap<String, JsonElement>().also { m ->
                    repeat(count(n)) {
                        val key = read()
                        require(key is JsonPrimitive && key.isString) { "CBOR map key is not text" }
                        m[key.content] = read()
                    }
                })
                else -> throw IllegalArgumentException("unsupported CBOR major type $major")
            }
        }

        private fun byte(): Int {
            require(pos < b.size) { "truncated CBOR" }
            return b[pos++].toInt() and 0xFF
        }

        private fun arg(info: Int): Long = when {
            info < 24 -> info.toLong()
            info == 24 -> byte().toLong()
            info == 25 -> (0 until 2).fold(0L) { acc, _ -> (acc shl 8) or byte().toLong() }
            info == 26 -> (0 until 4).fold(0L) { acc, _ -> (acc shl 8) or byte().toLong() }
            info == 27 -> (0 until 8).fold(0L) { acc, _ -> (acc shl 8) or byte().toLong() }
            else -> throw IllegalArgumentException("bad CBOR length $info")
        }

        private fun count(n: Long): Int {
            require(n in 0..(b.size - pos).toLong()) { "CBOR length past the end" }
            return n.toInt()
        }

        private fun slice(n: Long): ByteArray {
            val len = count(n)
            return b.copyOfRange(pos, pos + len).also { pos += len }
        }

        private fun halfToDouble(h: Int): Double {
            val exp = (h ushr 10) and 0x1F
            val mant = h and 0x3FF
            val v = when (exp) {
                0 -> mant * Math.pow(2.0, -24.0)
                31 -> if (mant == 0) Double.POSITIVE_INFINITY else Double.NaN
                else -> (mant + 1024) * Math.pow(2.0, exp - 25.0)
            }
            return if (h and 0x8000 != 0) -v else v
        }
    }
}
