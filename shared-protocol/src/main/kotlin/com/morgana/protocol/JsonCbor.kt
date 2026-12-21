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
 * Output is deterministic: maps keep the tree's key order, integers use the shortest form, and every other number is a 64-bit
 * float. [encode] writes definite lengths; [transcode], the fast path the server uses, goes straight from JSON text and writes
 * maps and arrays with indefinite length. [decode] (and the client's nlohmann decoder) reads both.
 */
object JsonCbor {
    /**
     * Converts compact JSON [text] (as `kotlinx.serialization` writes it) straight to CBOR, without building a tree: the
     * cheap way to put a packet already encoded as JSON into a binary frame. Maps and arrays are written with indefinite
     * length (no counting ahead); everything else is as [encode] writes it, and [decode] reads both.
     */
    fun transcode(text: String): ByteArray = Transcoder(text).run()

    private class Buf(capacity: Int) {
        var b = ByteArray(capacity)
        var n = 0
        fun put(v: Int) {
            if (n == b.size) b = b.copyOf(b.size * 2)
            b[n++] = v.toByte()
        }
        fun head(major: Int, value: Long) {
            val m = major shl 5
            when {
                value < 24 -> put(m or value.toInt())
                value <= 0xFF -> { put(m or 24); put(value.toInt()) }
                value <= 0xFFFF -> { put(m or 25); be(value, 2) }
                value <= 0xFFFF_FFFFL -> { put(m or 26); be(value, 4) }
                else -> { put(m or 27); be(value, 8) }
            }
        }
        fun be(value: Long, bytes: Int) { for (k in bytes - 1 downTo 0) put(((value ushr (8 * k)) and 0xFF).toInt()) }
        fun bytes(): ByteArray = b.copyOf(n)
    }

    private class Transcoder(val t: String) {
        var i = 0
        val out = Buf(t.length * 3 / 4 + 16)
        val sb = StringBuilder()

        fun run(): ByteArray {
            value()
            ws()
            require(i == t.length) { "trailing characters after JSON value" }
            return out.bytes()
        }

        fun ws() { while (i < t.length && t[i].isWhitespace()) i++ }

        fun expect(c: Char) {
            require(i < t.length && t[i] == c) { "expected '$c' at $i" }
            i++
        }

        fun value() {
            ws()
            require(i < t.length) { "truncated JSON" }
            when (val c = t[i]) {
                '{' -> {
                    i++; out.put(0xBF); ws()
                    if (i < t.length && t[i] == '}') i++ else {
                        while (true) {
                            ws(); string(); ws(); expect(':')
                            value(); ws()
                            if (i < t.length && t[i] == ',') { i++; continue }
                            expect('}'); break
                        }
                    }
                    out.put(0xFF)
                }
                '[' -> {
                    i++; out.put(0x9F); ws()
                    if (i < t.length && t[i] == ']') i++ else {
                        while (true) {
                            value(); ws()
                            if (i < t.length && t[i] == ',') { i++; continue }
                            expect(']'); break
                        }
                    }
                    out.put(0xFF)
                }
                '"' -> string()
                't' -> { require(t.startsWith("true", i)) { "bad literal at $i" }; i += 4; out.put(0xF5) }
                'f' -> { require(t.startsWith("false", i)) { "bad literal at $i" }; i += 5; out.put(0xF4) }
                'n' -> { require(t.startsWith("null", i)) { "bad literal at $i" }; i += 4; out.put(0xF6) }
                else -> { require(c == '-' || c in '0'..'9') { "unexpected '$c' at $i" }; number() }
            }
        }

        fun number() {
            val start = i
            var integral = true
            if (t[i] == '-') i++
            while (i < t.length) {
                val c = t[i]
                if (c in '0'..'9') i++
                else if (c == '.' || c == 'e' || c == 'E' || c == '+' || c == '-') { integral = false; i++ }
                else break
            }
            val s = t.substring(start, i)
            val asLong = if (integral) s.toLongOrNull() else null
            if (asLong != null) {
                if (asLong >= 0) out.head(0, asLong) else out.head(1, -1 - asLong)
            } else {
                out.put(0xFB); out.be(java.lang.Double.doubleToLongBits(s.toDouble()), 8)
            }
        }

        /** The JSON string at [i] (its opening quote), written as a CBOR text string. */
        fun string() {
            expect('"')
            val start = i
            var escaped = false
            while (true) {
                require(i < t.length) { "unterminated string" }
                val c = t[i]
                if (c == '"') break
                if (c == BACKSLASH) { escaped = true; i += 2 } else i++
            }
            val end = i
            i++ // the closing quote
            if (!escaped) { utf8(t, start, end); return }
            sb.setLength(0)
            var k = start
            while (k < end) {
                val c = t[k]
                if (c != BACKSLASH) { sb.append(c); k++; continue }
                when (val e = t[k + 1]) {
                    'n' -> sb.append('\n')
                    't' -> sb.append('\t')
                    'r' -> sb.append('\r')
                    'b' -> sb.append('\b')
                    'f' -> sb.append('\u000C')
                    'u' -> { sb.append(t.substring(k + 2, k + 6).toInt(16).toChar()); k += 4 }
                    else -> sb.append(e)
                }
                k += 2
            }
            utf8(sb, 0, sb.length)
        }

        fun utf8(s: CharSequence, from: Int, to: Int) {
            var len = 0L
            var k = from
            while (k < to) {
                val cp = s[k].code
                len += when {
                    cp < 0x80 -> 1
                    cp < 0x800 -> 2
                    Character.isHighSurrogate(s[k]) && k + 1 < to && Character.isLowSurrogate(s[k + 1]) -> { k++; 4 }
                    else -> 3
                }
                k++
            }
            out.head(3, len)
            k = from
            while (k < to) {
                val c = s[k]
                val cp = c.code
                when {
                    cp < 0x80 -> out.put(cp)
                    cp < 0x800 -> { out.put(0xC0 or (cp shr 6)); out.put(0x80 or (cp and 0x3F)) }
                    Character.isHighSurrogate(c) && k + 1 < to && Character.isLowSurrogate(s[k + 1]) -> {
                        val full = Character.toCodePoint(c, s[k + 1]); k++
                        out.put(0xF0 or (full shr 18)); out.put(0x80 or ((full shr 12) and 0x3F))
                        out.put(0x80 or ((full shr 6) and 0x3F)); out.put(0x80 or (full and 0x3F))
                    }
                    else -> { out.put(0xE0 or (cp shr 12)); out.put(0x80 or ((cp shr 6) and 0x3F)); out.put(0x80 or (cp and 0x3F)) }
                }
                k++
            }
        }

        private companion object { const val BACKSLASH = '\\' }
    }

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
            if (info == 31) return when (major) {
                4 -> JsonArray(buildList { while (peek() != 0xFF) add(read()); pos++ })
                5 -> JsonObject(LinkedHashMap<String, JsonElement>().also { m ->
                    while (peek() != 0xFF) {
                        val key = read()
                        require(key is JsonPrimitive && key.isString) { "CBOR map key is not text" }
                        m[key.content] = read()
                    }
                    pos++
                })
                else -> throw IllegalArgumentException("indefinite-length CBOR of major type $major is not used by this protocol")
            }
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

        private fun peek(): Int {
            require(pos < b.size) { "truncated CBOR" }
            return b[pos].toInt() and 0xFF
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
