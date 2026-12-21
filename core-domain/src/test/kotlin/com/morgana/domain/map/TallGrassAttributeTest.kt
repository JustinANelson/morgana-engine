package com.morgana.domain.map

import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.script.ScriptTileAttributes
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.ContentValidator
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class TallGrassAttributeTest {
    private val game = MorganaClassic.COMPILED.definition

    @Test
    fun `tall grass is walkable as main or extra attribute`() {
        val mainCell = MapCell(attribute = TileAttribute.TallGrass())
        assertTrue(mainCell.has<TileAttribute.TallGrass>())
        assertFalse(mainCell.isBlocked)

        val extraCell = MapCell(
            attribute = TileAttribute.LightSource(),
            extraAttributes = listOf(TileAttribute.TallGrass("#C29B38", "#F0D570", 1.4f, "wheat_rustle"))
        )
        assertTrue(extraCell.has<TileAttribute.TallGrass>())
        assertFalse(extraCell.isBlocked)
        assertEquals("wheat_rustle", extraCell.find<TileAttribute.TallGrass>()?.rustleSoundId)
    }

    @Test
    fun `lua script tile bridge converts tall grass to and from plain trees`() {
        assertEquals("tall_grass", ScriptTileAttributes.typeOf(TileAttribute.TallGrass()))
        assertEquals(TileAttribute.TallGrass(), ScriptTileAttributes.fromTree("tall_grass"))

        val custom = TileAttribute.TallGrass("#2A6F4E", "#65C491", 0.75f, "reeds_swish")
        val tree = ScriptTileAttributes.toTree(custom)
        assertEquals("tall_grass", tree["type"])
        assertEquals(custom, ScriptTileAttributes.fromTree(tree))
    }

    @Test
    fun `content validator accepts valid tall grass and rejects bad colors or sway`() {
        val validMap = MapDefinition(
            id = 1,
            name = "Meadow",
            width = 5,
            height = 5,
            cells = MutableList(25) { i ->
                if (i == 0) MapCell(attribute = TileAttribute.TallGrass("#3E8E41", "#74C365", 1.2f, "grass_rustle"))
                else MapCell()
            }
        )
        val okErrors = ContentValidator.validate(ContentCatalog(maps = mapOf(1 to validMap)), game).errors
        assertTrue(okErrors.isEmpty(), okErrors.toString())

        val badMap = MapDefinition(
            id = 1,
            name = "Broken Meadow",
            width = 5,
            height = 5,
            cells = MutableList(25) { i ->
                if (i == 0) MapCell(attribute = TileAttribute.TallGrass("green", "#ZZZ", 3.5f))
                else MapCell()
            }
        )
        val badErrors = ContentValidator.validate(ContentCatalog(maps = mapOf(1 to badMap)), game).errors
        assertEquals(2, badErrors.count { it.code == "invalid_color" }, badErrors.toString())
        assertEquals(1, badErrors.count { it.code == "out_of_range" && it.pointer.endsWith("/swayStrength") }, badErrors.toString())
    }
}
