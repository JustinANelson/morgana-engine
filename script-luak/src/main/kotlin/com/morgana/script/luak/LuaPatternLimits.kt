package com.morgana.script.luak

/**
 * Bounds on Lua string patterns, shared by the run-time sandbox wrapper ([LuakSandbox]) and the static
 * script validator ([LuakScriptValidator]) so the two cannot disagree about what is refused.
 *
 * They guard `string.find`, `string.match`, `string.gmatch` and `string.gsub` (and the `s:match(...)` method
 * forms, which are the same functions) against catastrophic backtracking.
 */
object LuaPatternLimits {
    /** The `string` library functions whose second argument is a pattern. */
    val PATTERN_FUNCS: List<String> = listOf("find", "match", "gmatch", "gsub")

    const val MAX_SUBJECT_LENGTH = 4096
    const val MAX_PATTERN_LENGTH = 256
    const val MAX_PATTERN_QUANTIFIERS = 3

    /**
     * Counts the quantifier characters (`*`, `+`, `-`) in [pattern]. The count is deliberately coarse: an
     * escaped `%-` or a literal `-` inside a set counts too.
     */
    fun countQuantifiers(pattern: String): Int = pattern.count { it == '*' || it == '+' || it == '-' }

    /** The reason [pattern] would be refused by `string.[funcName]`, or null if it is within the limits. */
    fun patternViolation(funcName: String, pattern: String): String? {
        if (pattern.length > MAX_PATTERN_LENGTH) {
            return "string.$funcName pattern exceeded max length of $MAX_PATTERN_LENGTH (was ${pattern.length})"
        }
        val quantifiers = countQuantifiers(pattern)
        if (quantifiers > MAX_PATTERN_QUANTIFIERS) {
            return "string.$funcName pattern exceeded max quantifiers of $MAX_PATTERN_QUANTIFIERS (had $quantifiers)"
        }
        return null
    }

    /** The reason [subject] would be refused by `string.[funcName]`, or null if it is within the limits. */
    fun subjectViolation(funcName: String, subject: String): String? =
        if (subject.length > MAX_SUBJECT_LENGTH) {
            "string.$funcName subject exceeded max length of $MAX_SUBJECT_LENGTH (was ${subject.length})"
        } else null
}
