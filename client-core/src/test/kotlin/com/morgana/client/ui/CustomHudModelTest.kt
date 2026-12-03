package com.morgana.client.ui

import com.badlogic.gdx.Input.Keys
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.HudAnchor
import com.morgana.domain.game.HudKeys
import com.morgana.domain.stats.VitalState
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNotNull
import org.junit.jupiter.api.Assertions.assertTrue

class CustomHudModelTest {
    private val character = CharacterState(
        id = "c", accountId = "a", name = "Ada", level = 7,
        vitals = mapOf("hp" to VitalState(cur = 30, max = 50)),
        variables = mapOf("ammo" to 3),
        switches = mapOf("armed" to true),
        stringVariables = mapOf("title" to "Warden")
    )
    private val data = HudData(character, xp = 40, xpToNext = 100, mapName = "Keep")

    @Test
    fun `sources read the character`() {
        assertEquals(HudValue("30/50", 30, 50), CustomHudModel.read("vital:hp", data))
        assertEquals(HudValue("3", 3), CustomHudModel.read("var:ammo", data))
        assertEquals("40/100", CustomHudModel.read("xp", data).text)
        assertEquals("7", CustomHudModel.read("level", data).text)
        assertEquals("Warden", CustomHudModel.read("text:title", data).text)
        assertEquals("Keep", CustomHudModel.read("map", data).text)
        assertEquals("0", CustomHudModel.read("item:5", data).text)
    }

    @Test
    fun `conditions follow the value`() {
        assertTrue(CustomHudModel.holds("", data))
        assertTrue(CustomHudModel.holds("var:ammo", data))
        assertTrue(CustomHudModel.holds("switch:armed", data))
        assertFalse(CustomHudModel.holds("var:missing", data))
        assertFalse(CustomHudModel.holds("text:missing", data))
    }

    @Test
    fun `panels hang from their anchor and stay on screen`() {
        assertEquals(8f to 552f, CustomHudModel.place(HudAnchor.TOP_LEFT, 8, 8, 100f, 40f, 800f, 600f))
        assertEquals(692f to 8f, CustomHudModel.place(HudAnchor.BOTTOM_RIGHT, 8, 8, 100f, 40f, 800f, 600f))
        assertEquals(350f to 280f, CustomHudModel.place(HudAnchor.CENTER, 0, 0, 100f, 40f, 800f, 600f))
        assertEquals(700f to 0f, CustomHudModel.place(HudAnchor.BOTTOM_LEFT, 5000, -50, 100f, 40f, 800f, 600f))
    }

    @Test
    fun `every listed key name has a key code`() {
        HudKeys.NAMES.forEach { assertNotNull(CustomHudModel.keycode(it), it) }
        assertEquals(HudKeys.NAMES.size, HudKeys.NAMES.map { CustomHudModel.keycode(it) }.toSet().size)
        assertEquals(Keys.B, CustomHudModel.keycode("b"))
        assertEquals(Keys.NUM_0, CustomHudModel.keycode("0"))
        assertEquals(Keys.F5, CustomHudModel.keycode("F5"))
    }
}
