package com.morgana.domain

import com.morgana.domain.content.NpcAura
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.ContentValidator
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class NpcAuraTest {
    @Test
    fun `an npc has no aura unless it says so`() {
        assertNull(NpcDefinition(id = 2, name = "Keeper").aura)
        assertEquals(40, NpcAura().radiusPixels)
    }

    @Test
    fun `validation keeps an aura in range`() {
        fun codes(a: NpcAura) = ContentValidator.validate(
            ContentCatalog(npcs = mapOf(2 to NpcDefinition(id = 2, name = "Keeper", aura = a))), MorganaClassic.COMPILED.definition
        ).issues.map { it.code to it.pointer }
        assertTrue(codes(NpcAura()).none { it.second.startsWith("/aura") })
        assertTrue(codes(NpcAura(style = NpcAura.STYLE_HALO, rings = 1)).none { it.second.startsWith("/aura") })
        val bad = codes(NpcAura(style = "spiral", colorHex = "blue", radiusPixels = 4, rings = 9, glyphsPerRing = 1, turnMillis = 0))
        assertTrue(("unknown_style" to "/aura/style") in bad, "$bad")
        assertTrue(("invalid_color" to "/aura/colorHex") in bad, "$bad")
        for (field in listOf("radiusPixels", "rings", "glyphsPerRing", "turnMillis")) {
            assertTrue(("out_of_range" to "/aura/$field") in bad, "$field: $bad")
        }
    }
}
