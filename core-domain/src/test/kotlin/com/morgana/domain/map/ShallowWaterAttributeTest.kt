package com.morgana.domain.map

import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.script.ScriptTileAttributes
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.ContentValidator
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class ShallowWaterAttributeTest {
    private val game = MorganaClassic.COMPILED.definition

    @Test
    fun `shallow water is walkable as main or extra attribute`() {
        val mainCell = MapCell(attribute = TileAttribute.ShallowWater())
        assertTrue(mainCell.has<TileAttribute.ShallowWater>())
        assertFalse(mainCell.isBlocked)

        val extraCell = MapCell(
            attribute = TileAttribute.LightSource(),
            extraAttributes = listOf(TileAttribute.ShallowWater("#2B7A9E", "#D2F4FF", 1.5f, "stream_splash"))
        )
        assertTrue(extraCell.has<TileAttribute.ShallowWater>())
        assertFalse(extraCell.isBlocked)
        assertEquals("stream_splash", extraCell.find<TileAttribute.ShallowWater>()?.splashSoundId)
    }

    @Test
    fun `lua script tile bridge converts shallow water to and from plain trees`() {
        assertEquals("shallow_water", ScriptTileAttributes.typeOf(TileAttribute.ShallowWater()))
        assertEquals(TileAttribute.ShallowWater(), ScriptTileAttributes.fromTree("shallow_water"))

        val custom = TileAttribute.ShallowWater("#246C99", "#A8E2FF", 0.8f, "puddle_plop")
        val tree = ScriptTileAttributes.toTree(custom)
        assertEquals("shallow_water", tree["type"])
        assertEquals(custom, ScriptTileAttributes.fromTree(tree))
    }

    @Test
    fun `content validator accepts valid shallow water and rejects bad colors or ripple`() {
        val validMap = MapDefinition(
            id = 1,
            name = "Brook",
            width = 5,
            height = 5,
            cells = MutableList(25) { i ->
                if (i == 0) MapCell(attribute = TileAttribute.ShallowWater("#3A8EC2", "#BCE8FF", 1.2f, "water_splash"))
                else MapCell()
            }
        )
        val okErrors = ContentValidator.validate(ContentCatalog(maps = mapOf(1 to validMap)), game).errors
        assertTrue(okErrors.isEmpty(), okErrors.toString())

        val badMap = MapDefinition(
            id = 1,
            name = "Broken Brook",
            width = 5,
            height = 5,
            cells = MutableList(25) { i ->
                if (i == 0) MapCell(attribute = TileAttribute.ShallowWater("blue", "#XYZ", 3.0f))
                else MapCell()
            }
        )
        val badErrors = ContentValidator.validate(ContentCatalog(maps = mapOf(1 to badMap)), game).errors
        assertEquals(2, badErrors.count { it.code == "invalid_color" }, badErrors.toString())
        assertEquals(1, badErrors.count { it.code == "out_of_range" && it.pointer.endsWith("/rippleStrength") }, badErrors.toString())
    }
}
