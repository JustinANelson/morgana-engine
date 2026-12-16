package com.morgana.script.luak

/**
 * Finds Lua string patterns written as string literals that the sandbox ([LuaPatternLimits]) would refuse at
 * run time, so script validation reports them instead of the script failing in play.
 *
 * Recognised call forms (the pattern must be a single string literal, quoted or long-bracketed):
 * - `string.match(s, "pat")`, and likewise `find`, `gmatch`, `gsub`
 * - `s:match("pat")` and `s:match "pat"`
 *
 * Patterns built at run time (variables, concatenation, `string.rep`) and calls through a local alias
 * (`local m = string.match`) are not checked here; the run-time wrapper still refuses them. A `find` whose
 * `plain` argument is anything but a literal `false` or `nil` is skipped, since a plain find is not limited.
 */
object LuaPatternLiteralCheck {
    data class Violation(val line: Int, val message: String)

    private sealed interface Tok { val line: Int }
    private data class Name(val text: String, override val line: Int) : Tok
    private data class Str(val value: String, override val line: Int) : Tok
    private data class Punct(val text: String, override val line: Int) : Tok
    private data class Other(override val line: Int) : Tok

    fun check(source: String): List<Violation> {
        val toks = tokenize(source)
        val out = mutableListOf<Violation>()
        var i = 0
        while (i < toks.size) {
            val t = toks[i]
            // string . NAME (
            if (t is Name && t.text == "string" && isPunct(toks.getOrNull(i + 1), ".")) {
                val fn = toks.getOrNull(i + 2)
                if (fn is Name && fn.text in LuaPatternLimits.PATTERN_FUNCS && isPunct(toks.getOrNull(i + 3), "(")) {
                    val args = splitArgs(toks, i + 4)
                    checkCall(fn.text, args, patternIndex = 1, out)
                    i += 4
                    continue
                }
            }
            // : NAME ( ... )  or  : NAME "literal"
            if (isPunct(t, ":")) {
                val fn = toks.getOrNull(i + 1)
                if (fn is Name && fn.text in LuaPatternLimits.PATTERN_FUNCS) {
                    val next = toks.getOrNull(i + 2)
                    if (isPunct(next, "(")) {
                        checkCall(fn.text, splitArgs(toks, i + 3), patternIndex = 0, out)
                    } else if (next is Str) {
                        checkCall(fn.text, listOf(listOf(next)), patternIndex = 0, out)
                    }
                    i += 2
                    continue
                }
            }
            i++
        }
        return out
    }

    private fun checkCall(fn: String, args: List<List<Tok>>, patternIndex: Int, out: MutableList<Violation>) {
        val pat = args.getOrNull(patternIndex)?.singleOrNull() as? Str ?: return
        if (fn == "find") {
            val plain = args.getOrNull(patternIndex + 2)
            if (plain != null) {
                val only = plain.singleOrNull()
                if (!(only is Name && (only.text == "false" || only.text == "nil"))) return
            }
        }
        LuaPatternLimits.patternViolation(fn, pat.value)?.let { out += Violation(pat.line, it) }
    }

    private fun isPunct(t: Tok?, text: String) = t is Punct && t.text == text

    /** Splits the argument list starting just after an opening `(` at [start] into top-level arguments. */
    private fun splitArgs(toks: List<Tok>, start: Int): List<List<Tok>> {
        val args = mutableListOf<List<Tok>>()
        var cur = mutableListOf<Tok>()
        var depth = 0
        var i = start
        while (i < toks.size) {
            val t = toks[i]
            if (t is Punct) {
                when (t.text) {
                    "(", "{", "[" -> depth++
                    ")", "}", "]" -> {
                        if (depth == 0) {
                            if (cur.isNotEmpty() || args.isNotEmpty()) args += cur
                            return args
                        }
                        depth--
                    }
                    "," -> if (depth == 0) {
                        args += cur
                        cur = mutableListOf()
                        i++
                        continue
                    }
                }
            }
            cur += t
            i++
        }
        return args
    }

    private fun tokenize(src: String): List<Tok> {
        val out = mutableListOf<Tok>()
        var i = 0
        var line = 1
        val n = src.length

        fun longBracketLevel(at: Int): Int {
            // at points to '['; returns level if "[=*[" starts here, else -1
            var j = at + 1
            var level = 0
            while (j < n && src[j] == '=') { level++; j++ }
            return if (j < n && src[j] == '[') level else -1
        }

        fun readLong(at: Int, level: Int): Pair<String, Int> {
            var j = at + level + 2
            if (j < n && src[j] == '\r') j++
            if (j < n && src[j] == '\n') j++
            val close = "]" + "=".repeat(level) + "]"
            val end = src.indexOf(close, j).let { if (it < 0) n else it }
            val body = src.substring(j.coerceAtMost(n), end)
            line += src.substring(at, (end + close.length).coerceAtMost(n)).count { it == '\n' }
            return body to (end + close.length).coerceAtMost(n)
        }

        while (i < n) {
            val c = src[i]
            when {
                c == '\n' -> { line++; i++ }
                c.isWhitespace() -> i++
                c == '-' && i + 1 < n && src[i + 1] == '-' -> {
                    if (i + 2 < n && src[i + 2] == '[') {
                        val level = longBracketLevel(i + 2)
                        if (level >= 0) {
                            i = readLong(i + 2, level).second
                            continue
                        }
                    }
                    while (i < n && src[i] != '\n') i++
                }
                c == '[' && longBracketLevel(i) >= 0 -> {
                    val startLine = line
                    val (body, next) = readLong(i, longBracketLevel(i))
                    out += Str(body, startLine)
                    i = next
                }
                c == '"' || c == '\'' -> {
                    val startLine = line
                    val sb = StringBuilder()
                    i++
                    while (i < n && src[i] != c && src[i] != '\n') {
                        if (src[i] == '\\' && i + 1 < n) {
                            val e = src[i + 1]
                            i += 2
                            when (e) {
                                'n' -> sb.append('\n')
                                't' -> sb.append('\t')
                                'r' -> sb.append('\r')
                                'a' -> sb.append('\u0007')
                                'b' -> sb.append('\b')
                                'f' -> sb.append('\u000C')
                                'v' -> sb.append('\u000B')
                                '\n' -> { sb.append('\n'); line++ }
                                'x' -> {
                                    val hex = src.substring(i, (i + 2).coerceAtMost(n))
                                    hex.toIntOrNull(16)?.let { sb.append(it.toChar()) }
                                    i += hex.length
                                }
                                'z' -> while (i < n && src[i].isWhitespace()) { if (src[i] == '\n') line++; i++ }
                                in '0'..'9' -> {
                                    var j = i - 1
                                    val end = (j + 3).coerceAtMost(n)
                                    while (j < end && src[j].isDigit()) j++
                                    src.substring(i - 1, j).toIntOrNull()?.let { sb.append(it.toChar()) }
                                    i = j
                                }
                                else -> sb.append(e)
                            }
                        } else {
                            sb.append(src[i])
                            i++
                        }
                    }
                    if (i < n && src[i] == c) i++
                    out += Str(sb.toString(), startLine)
                }
                c.isLetter() || c == '_' -> {
                    val s = i
                    while (i < n && (src[i].isLetterOrDigit() || src[i] == '_')) i++
                    out += Name(src.substring(s, i), line)
                }
                c.isDigit() -> {
                    while (i < n && (src[i].isLetterOrDigit() || src[i] == '.' ||
                            ((src[i] == '+' || src[i] == '-') && src[i - 1] in "eEpP"))) i++
                    out += Other(line)
                }
                c == '.' -> {
                    var j = i
                    while (j < n && src[j] == '.' && j - i < 3) j++
                    out += Punct(src.substring(i, j), line)
                    i = j
                }
                c == ':' && i + 1 < n && src[i + 1] == ':' -> { out += Punct("::", line); i += 2 }
                else -> { out += Punct(c.toString(), line); i++ }
            }
        }
        return out
    }
}
