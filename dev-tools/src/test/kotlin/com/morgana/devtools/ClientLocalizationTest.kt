package com.morgana.devtools

import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import java.nio.charset.StandardCharsets
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.Paths

/**
 * Guards client-side localization hygiene (AGENTS.md Mandate #14):
 * - Every `tr`/`trf`/`trc`/`trn`/`N_` string literal in `client-cpp/src/` exists in `client-cpp/assets/lang/template.json`.
 * - Every shipped catalog in `client-cpp/assets/lang/` (excluding `template.json`) is valid JSON, has a non-empty
 *   `"language"` field, and preserves `{placeholder}` parity across all non-empty translations and plural forms.
 */
class ClientLocalizationTest {

    private val repoRoot: Path = Paths.get("..").toAbsolutePath().normalize()
    private val placeholderRe = Regex("^[A-Za-z0-9_.-]{1,64}$")

    /** Minimal strict JSON parser (handles all UTF-8 escapes and avoids YAML 1.1 coercion of keys like "yes"/"on"). */
    private class MiniJson(private val s: String) {
        private var i = 0

        fun parse(): Any? {
            skipWs()
            val v = parseValue()
            skipWs()
            require(i == s.length) { "Unexpected trailing char at $i" }
            return v
        }

        private fun skipWs() {
            while (i < s.length && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++
        }

        private fun parseValue(): Any? {
            skipWs()
            require(i < s.length) { "Unexpected EOF" }
            return when (s[i]) {
                '{' -> parseObject()
                '[' -> parseArray()
                '"' -> parseString()
                't' -> { expect("true"); true }
                'f' -> { expect("false"); false }
                'n' -> { expect("null"); null }
                else -> parseNumber()
            }
        }

        private fun expect(lit: String) {
            require(s.startsWith(lit, i)) { "Expected '$lit' at $i" }
            i += lit.length
        }

        private fun parseObject(): Map<String, Any?> {
            i++ // '{'
            skipWs()
            val map = linkedMapOf<String, Any?>()
            if (i < s.length && s[i] == '}') { i++; return map }
            while (true) {
                skipWs()
                val key = parseString()
                skipWs()
                require(i < s.length && s[i] == ':') { "Expected ':' at $i" }
                i++
                map[key] = parseValue()
                skipWs()
                when {
                    i < s.length && s[i] == ',' -> i++
                    i < s.length && s[i] == '}' -> { i++; return map }
                    else -> error("Expected ',' or '}' at $i")
                }
            }
        }

        private fun parseArray(): List<Any?> {
            i++ // '['
            skipWs()
            val list = mutableListOf<Any?>()
            if (i < s.length && s[i] == ']') { i++; return list }
            while (true) {
                list.add(parseValue())
                skipWs()
                when {
                    i < s.length && s[i] == ',' -> i++
                    i < s.length && s[i] == ']' -> { i++; return list }
                    else -> error("Expected ',' or ']' at $i")
                }
            }
        }

        private fun parseString(): String {
            require(i < s.length && s[i] == '"') { "Expected '\"' at $i" }
            i++
            val sb = StringBuilder()
            while (i < s.length) {
                val c = s[i++]
                if (c == '"') return sb.toString()
                if (c == '\\') {
                    require(i < s.length) { "Unterminated escape at $i" }
                    when (val n = s[i++]) {
                        '"', '\\', '/' -> sb.append(n)
                        'b' -> sb.append('\b')
                        'f' -> sb.append('\u000C')
                        'n' -> sb.append('\n')
                        'r' -> sb.append('\r')
                        't' -> sb.append('\t')
                        'u' -> {
                            require(i + 4 <= s.length) { "Bad \\u escape at $i" }
                            sb.append(s.substring(i, i + 4).toInt(16).toChar())
                            i += 4
                        }
                        else -> error("Invalid escape '\\$n' at $i")
                    }
                } else {
                    sb.append(c)
                }
            }
            error("Unterminated string")
        }

        private fun parseNumber(): Number {
            val start = i
            if (s[i] == '-') i++
            while (i < s.length && s[i].isDigit()) i++
            var isFloat = false
            if (i < s.length && s[i] == '.') {
                isFloat = true; i++
                while (i < s.length && s[i].isDigit()) i++
            }
            if (i < s.length && (s[i] == 'e' || s[i] == 'E')) {
                isFloat = true; i++
                if (i < s.length && (s[i] == '+' || s[i] == '-')) i++
                while (i < s.length && s[i].isDigit()) i++
            }
            val raw = s.substring(start, i)
            return if (isFloat) raw.toDouble() else raw.toLong()
        }
    }

    private fun extractPlaceholders(text: String): List<String> {
        val out = sortedSetOf<String>()
        var i = 0
        while (i < text.length) {
            if (text[i] == '{' && i + 1 < text.length && text[i + 1] == '{') {
                i += 2; continue
            }
            if (text[i] != '{') { i++; continue }
            val close = text.indexOf('}', i + 1)
            if (close == -1) break
            val key = text.substring(i + 1, close)
            if (placeholderRe.matches(key)) out.add(key)
            i = close + 1
        }
        return out.toList()
    }

    private fun stripCppComments(src: String): String {
        val out = StringBuilder(src.length)
        var i = 0
        while (i < src.length) {
            val c = src[i]
            val n = if (i + 1 < src.length) src[i + 1] else '\u0000'
            if (c == '"' || c == '\'') {
                out.append(src[i++])
                while (i < src.length) {
                    if (src[i] == '\\' && i + 1 < src.length) {
                        out.append(src[i++]).append(src[i++]); continue
                    }
                    val ch = src[i++]
                    out.append(ch)
                    if (ch == c) break
                }
                continue
            }
            if (c == '/' && n == '/') {
                while (i < src.length && src[i] != '\n') i++
                continue
            }
            if (c == '/' && n == '*') {
                i += 2
                while (i < src.length && !(src[i] == '*' && i + 1 < src.length && src[i + 1] == '/')) {
                    if (src[i] == '\n') out.append('\n')
                    i++
                }
                i += 2
                continue
            }
            out.append(src[i++])
        }
        return out.toString()
    }

    private fun unescapeCpp(raw: String): String {
        val out = StringBuilder()
        var i = 0
        while (i < raw.length) {
            val c = raw[i]
            if (c != '\\' || i + 1 >= raw.length) { out.append(c); i++; continue }
            val n = raw[++i]
            when (n) {
                'n' -> out.append('\n')
                'r' -> out.append('\r')
                't' -> out.append('\t')
                '\\' -> out.append('\\')
                '"' -> out.append('"')
                '\'' -> out.append('\'')
                '0' -> out.append('\u0000')
                'x' -> {
                    val m = Regex("^[0-9a-fA-F]{1,2}").find(raw.substring(i + 1))
                    if (m != null) { out.append(m.value.toInt(16).toChar()); i += m.value.length } else out.append(n)
                }
                'u' -> {
                    val m = Regex("^[0-9a-fA-F]{4}").find(raw.substring(i + 1))
                    if (m != null) { out.append(m.value.toInt(16).toChar()); i += 4 } else out.append(n)
                }
                else -> out.append(n)
            }
            i++
        }
        return out.toString()
    }

    private fun isIdentChar(c: Char): Boolean = c.isLetterOrDigit() || c == '_'
    private fun skipWs(src: String, start: Int): Int {
        var i = start
        while (i < src.length && src[i].isWhitespace()) i++
        return i
    }

    private fun readCppStringLiteral(src: String, start: Int): Pair<String, Int>? {
        var i = start
        val combined = StringBuilder()
        var found = false
        while (i < src.length) {
            i = skipWs(src, i)
            if (i >= src.length || src[i] != '"') break
            found = true
            i++
            val raw = StringBuilder()
            while (i < src.length) {
                if (src[i] == '\\' && i + 1 < src.length) {
                    raw.append(src[i++]).append(src[i++]); continue
                }
                if (src[i] == '"') { i++; break }
                raw.append(src[i++])
            }
            combined.append(unescapeCpp(raw.toString()))
        }
        return if (found) combined.toString() to i else null
    }

    private fun extractCppKeys(srcDir: Path): Pair<Set<String>, Map<String, Set<String>>> {
        val strings = linkedSetOf<String>()
        val contexts = linkedMapOf<String, MutableSet<String>>()
        val fnNames = listOf("trc", "trn", "trf", "tr", "N_")

        val files = Files.walk(srcDir).use { stream ->
            stream.filter { Files.isRegularFile(it) }
                .filter { p ->
                    val name = p.fileName.toString()
                    name.endsWith(".cpp") || name.endsWith(".hpp") || name.endsWith(".h")
                }
                .filter { p ->
                    val norm = p.toString().replace('\\', '/')
                    !norm.endsWith("/i18n/Localization.hpp") && !norm.endsWith("/i18n/Localization.cpp")
                }
                .sorted()
                .toList()
        }

        for (file in files) {
            val src = stripCppComments(Files.readString(file, StandardCharsets.UTF_8))
            var i = 0
            while (i < src.length) {
                val c = src[i]
                if (c == '"' || c == '\'') {
                    i++
                    while (i < src.length) {
                        if (src[i] == '\\' && i + 1 < src.length) { i += 2; continue }
                        if (src[i++] == c) break
                    }
                    continue
                }
                if (i > 0 && isIdentChar(src[i - 1])) { i++; continue }

                var matchedFn: String? = null
                var argStart = -1
                for (fn in fnNames) {
                    if (src.startsWith(fn, i) && (i + fn.length >= src.length || !isIdentChar(src[i + fn.length]))) {
                        val after = skipWs(src, i + fn.length)
                        if (after < src.length && src[after] == '(') {
                            matchedFn = fn
                            argStart = after + 1
                            break
                        }
                    }
                }
                if (matchedFn == null) { i++; continue }

                val before = src.substring(maxOf(0, i - 16), i).trimEnd()
                if (before.endsWith("inline") || before.endsWith("char*") || before.endsWith("string&") || before.endsWith("std::string")) {
                    i = argStart; continue
                }

                val lit1 = readCppStringLiteral(src, skipWs(src, argStart))
                if (lit1 == null) { i = argStart; continue }

                when (matchedFn) {
                    "tr", "trf", "N_" -> {
                        if (lit1.first.isNotEmpty()) strings.add(lit1.first)
                        i = lit1.second
                    }
                    "trc" -> {
                        val comma = skipWs(src, lit1.second)
                        if (comma < src.length && src[comma] == ',') {
                            val lit2 = readCppStringLiteral(src, comma + 1)
                            if (lit2 != null && lit2.first.isNotEmpty()) {
                                contexts.getOrPut(lit1.first) { linkedSetOf() }.add(lit2.first)
                                i = lit2.second
                                continue
                            }
                        }
                        i = lit1.second
                    }
                    "trn" -> {
                        val comma = skipWs(src, lit1.second)
                        if (comma < src.length && src[comma] == ',') {
                            val lit2 = readCppStringLiteral(src, comma + 1)
                            if (lit2 != null && lit1.first.isNotEmpty()) {
                                strings.add(lit1.first)
                                i = lit2.second
                                continue
                            }
                        }
                        if (lit1.first.isNotEmpty()) strings.add(lit1.first)
                        i = lit1.second
                    }
                }
            }
        }
        return strings to contexts
    }

    @Suppress("UNCHECKED_CAST")
    private fun readJsonObject(path: Path): Map<String, Any?> {
        val raw = Files.readString(path, StandardCharsets.UTF_8)
        val parsed = MiniJson(raw).parse()
        assertTrue(parsed is Map<*, *>, "${path.fileName}: root must be a JSON object")
        return parsed as Map<String, Any?>
    }

    @Test
    @Suppress("UNCHECKED_CAST")
    fun `template json covers every extracted client-cpp string key`() {
        val tplPath = repoRoot.resolve("client-cpp/assets/lang/template.json")
        assertTrue(Files.isRegularFile(tplPath), "Missing client-cpp/assets/lang/template.json")
        val tpl = readJsonObject(tplPath)
        val tplStrings = (tpl["strings"] as? Map<String, Any?>).orEmpty()
        val tplContexts = (tpl["contexts"] as? Map<String, Map<String, Any?>>).orEmpty()

        val (extStrings, extContexts) = extractCppKeys(repoRoot.resolve("client-cpp/src"))
        val missing = mutableListOf<String>()
        for (k in extStrings) {
            if (k !in tplStrings) missing.add(k)
        }
        for ((ctx, keys) in extContexts) {
            val existing = tplContexts[ctx].orEmpty()
            for (k in keys) {
                if (k !in existing) missing.add("[$ctx] $k")
            }
        }
        assertTrue(
            missing.isEmpty(),
            "client-cpp/assets/lang/template.json is missing ${missing.size} key(s) from client-cpp/src/. " +
                "Run 'node tools/i18n/extract.mjs' (and '--merge' into es.json/fr.json):\n  " +
                missing.sorted().joinToString("\n  ")
        )
    }

    @Test
    @Suppress("UNCHECKED_CAST")
    fun `shipped client language catalogs are valid and preserve placeholder parity`() {
        val langDir = repoRoot.resolve("client-cpp/assets/lang")
        val catalogs = Files.list(langDir).use { stream ->
            stream.filter { Files.isRegularFile(it) }
                .filter { p -> p.fileName.toString().let { it.endsWith(".json") && it != "template.json" } }
                .sorted()
                .toList()
        }
        assertTrue(catalogs.isNotEmpty(), "Expected at least one catalog in client-cpp/assets/lang/")

        val errors = mutableListOf<String>()
        for (catPath in catalogs) {
            val name = catPath.fileName.toString()
            val obj = readJsonObject(catPath)
            val language = obj["language"] as? String
            if (language.isNullOrBlank()) errors.add("$name: missing or empty \"language\"")

            fun checkValue(where: String, key: String, value: Any?) {
                val expected = extractPlaceholders(key)
                when (value) {
                    is String -> {
                        if (value.isNotEmpty()) {
                            val actual = extractPlaceholders(value)
                            if (expected != actual) errors.add("$where: placeholders mismatch (expected $expected, got $actual)")
                        }
                    }
                    is List<*> -> {
                        if (value.any { it !is String }) {
                            errors.add("$where: plural forms must all be strings")
                            return
                        }
                        value.forEachIndexed { idx, form ->
                            val s = form as String
                            if (s.isNotEmpty()) {
                                val actual = extractPlaceholders(s)
                                if (expected != actual) errors.add("$where[$idx]: placeholders mismatch (expected $expected, got $actual)")
                            }
                        }
                    }
                    else -> errors.add("$where: value must be a string or string array")
                }
            }

            (obj["strings"] as? Map<String, Any?>)?.forEach { (k, v) -> checkValue("$name: strings[\"$k\"]", k, v) }
            (obj["contexts"] as? Map<String, Map<String, Any?>>)?.forEach { (ctx, table) ->
                table.forEach { (k, v) -> checkValue("$name: contexts[\"$ctx\"][\"$k\"]", k, v) }
            }
        }
        assertEquals(emptyList<String>(), errors, errors.joinToString("\n"))
    }
}
