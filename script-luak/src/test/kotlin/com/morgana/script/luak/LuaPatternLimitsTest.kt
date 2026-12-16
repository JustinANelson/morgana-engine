package com.morgana.script.luak

import net.blueva.luak.LuaError
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Assertions.fail
import org.junit.jupiter.api.Test

class LuaPatternLimitsTest {
    private fun invalid(source: String): ScriptValidationResult.Invalid {
        val res = LuakScriptValidator.validate("t.lua", source)
        return res as? ScriptValidationResult.Invalid ?: fail("Expected Invalid, got $res")
    }

    private fun assertValid(source: String) {
        val res = LuakScriptValidator.validate("t.lua", source)
        assertTrue(res is ScriptValidationResult.Valid, "Expected Valid, got $res")
    }

    @Test
    fun `over-limit gmatch literal is reported with its line`() {
        val src = "local list = ''\n\nfor a, b, c in string.gmatch(list, \"(%d+):(%d+):(%d+):%d+\") do end\n"
        val res = invalid(src)
        assertEquals(3, res.line)
        assertTrue("string.gmatch pattern exceeded max quantifiers of 3 (had 4)" in res.message, res.message)
    }

    @Test
    fun `at-limit literal is not reported`() {
        assertValid("local list = ''\nfor a, b, c in string.gmatch(list, \"(%d+):(%d+):(%d+)\") do end\n")
        assertValid("local s = 'x'\nlocal a = s:match('^(%w+)=(%w*)$')\n")
    }

    @Test
    fun `method forms, single quotes and long strings are checked`() {
        assertEquals(2, invalid("local s = 'x'\nlocal a = s:match('(%d+)-(%d+)-(%d+)')\n").line)
        assertTrue("string.find" in invalid("local s = ''\nlocal i = s:find [[a*b*c*d*]]\n").message)
        assertTrue("string.gsub" in invalid("local s = ''\nlocal t = string.gsub(s, [==[a+b+c+d+]==], '')\n").message)
        assertTrue("string.match" in invalid("local s = ''\nlocal t = (s):match(\"a+\" , 1) or s:match \"a+b+c+d+\"\n").message)
    }

    @Test
    fun `nested arguments, plain finds, comments and runtime-built patterns are not flagged`() {
        // First argument contains commas and calls; the pattern is still found and is within the limit.
        assertValid("local t = {}\nlocal a = string.match(table.concat(t, ','), '(%d+),(%d+)')\n")
        // Plain find: quantifier characters are literal text.
        assertValid("local s = ''\nlocal i = string.find(s, 'a-b-c-d-e', 1, true)\nlocal j = s:find('----', 1, true)\n")
        // Inside comments and other strings.
        assertValid("-- string.match(s, 'a+b+c+d+')\n--[[ s:match('a*b*c*d*') ]]\nlocal x = \"string.match(s, 'a+b+c+d+')\"\n")
        // Built at run time: left to the sandbox.
        assertValid("local s = ''\nlocal p = 'a+b+c+d+'\nlocal a = s:match(p)\n")
    }

    @Test
    fun `plain find with a literal false is still checked`() {
        assertEquals(2, invalid("local s = ''\nlocal i = string.find(s, 'a+b+c+d+', 1, false)\n").line)
    }

    @Test
    fun `several violations are all listed`() {
        val res = invalid("local s = ''\nlocal a = s:match('a+b+c+d+')\nlocal b = s:match('a-b-c-d-')\n")
        assertEquals(2, res.line)
        assertTrue("line 2:" in res.message && "line 3:" in res.message, res.message)
    }

    @Test
    fun `runtime sandbox refuses exactly what the validator reports`() {
        val over = "(%d+):(%d+):(%d+):%d+"
        val at = "(%d+):(%d+):(%d+)"
        assertEquals(4, LuaPatternLimits.countQuantifiers(over))
        val g = LuakSandbox.createGlobals()
        try {
            g.load("return string.match('1:2:3:4', '$over')")!!.call()
            fail("Expected the sandbox to refuse the over-limit pattern")
        } catch (e: LuaError) {
            assertTrue(LuaPatternLimits.patternViolation("match", over)!! in (e.message ?: ""), e.message)
        }
        assertEquals("1", g.load("return string.match('1:2:3', '$at')")!!.call()!!.tojstring())
    }
}
