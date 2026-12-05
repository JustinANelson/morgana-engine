package com.morgana.domain

import com.morgana.domain.game.BlankGame
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.TilePlacement
import com.morgana.domain.map.TileProperties
import com.morgana.domain.map.TilesetCatalog
import com.morgana.domain.map.TilesetDefinition
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.ContentCollection
import com.morgana.domain.validation.ContentValidator
import com.morgana.domain.validation.IssueSeverity
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class TilesetDefinitionTest {

    private val dungeon = TilesetDefinition(
        id = 4, name = "Dungeon", defaultMaterial = "stone",
        tiles = listOf(
            TileProperties(x = 0, y = 0, width = 8, height = 2, flat = true),          // floors
            TileProperties(x = 0, y = 2, width = 8, height = 1, blocks = true, tags = listOf("wall")),
            TileProperties(x = 3, y = 2, material = "wood", blocks = false, tags = listOf("door")),
            TileProperties(x = 0, y = 5, animationFrames = 4, animationSpeedMs = 150)
        )
    )

    @Test
    fun `later entries override earlier ones field by field and tags add up`() {
        val wall = dungeon.propertiesAt(1, 2)
        assertTrue(wall.blocks)
        assertEquals("stone", wall.material, "default material fills in")
        assertEquals(setOf("wall"), wall.tags)

        val door = dungeon.propertiesAt(3, 2)
        assertFalse(door.blocks)
        assertEquals("wood", door.material)
        assertEquals(setOf("wall", "door"), door.tags)

        assertEquals(true, dungeon.propertiesAt(7, 1).flat)
        assertNull(dungeon.propertiesAt(7, 3).flat, "nothing said about row 3")
        assertEquals("stone", dungeon.propertiesAt(30, 30).material)
    }

    @Test
    fun `a default animation is applied to a painted tile unless it already animates`() {
        val props = dungeon.propertiesAt(0, 5)
        val plain = TilePlacement(tilesetId = 4, srcTileX = 0, srcTileY = 5)
        assertEquals(4, props.applyDefaults(plain).animationFrames)
        assertEquals(150, props.applyDefaults(plain).animationSpeedMs)
        val own = plain.copy(animationFrames = 2, animationSpeedMs = 900)
        assertEquals(own, props.applyDefaults(own))
    }

    @Test
    fun `tile collision blocks only cells whose attribute is still none`() {
        val base = MapDefinition(id = 1, name = "m", width = 5, height = 5)
        val cells = base.cells.toMutableList()
        cells[0] = MapCell(layers = mapOf(MapLayer.MASK_1 to TilePlacement(4, 1, 2)))
        cells[1] = MapCell(layers = mapOf(MapLayer.MASK_1 to TilePlacement(4, 3, 2)))  // door: not blocking
        cells[2] = MapCell(layers = mapOf(MapLayer.MASK_1 to TilePlacement(4, 2, 2)), attribute = TileAttribute.Warp(2, 1, 1))
        cells[3] = MapCell(layers = mapOf(MapLayer.MASK_1 to TilePlacement(9, 1, 2)))  // no document for tileset 9
        val (map, changed) = TilesetCatalog(listOf(dungeon)).withTileCollision(base.copy(cells = cells))
        assertEquals(1, changed)
        assertEquals(TileAttribute.Blocked, map.cells[0].attribute)
        assertEquals(TileAttribute.None, map.cells[1].attribute)
        assertTrue(map.cells[2].attribute is TileAttribute.Warp)
        assertEquals(TileAttribute.None, map.cells[3].attribute)
    }

    @Test
    fun `validation reports bad names, ranges and empty entries`() {
        val bad = TilesetDefinition(
            id = 2, name = "Bad", defaultMaterial = "Stone!",
            tiles = listOf(
                TileProperties(x = -1, y = 0, blocks = true),
                TileProperties(x = 0, y = 0, width = 0, material = "wo od"),
                TileProperties(x = 0, y = 0, animationFrames = 99, tags = listOf("OK")),
                TileProperties(x = 1, y = 1)
            )
        )
        val issues = ContentValidator.validate(ContentCatalog(tilesets = mapOf(2 to bad, 4 to dungeon)), BlankGame.definition)
            .issues.filter { it.collection == ContentCollection.TILESETS }
        val byPointer = issues.associate { it.pointer to it.severity }
        assertEquals(IssueSeverity.ERROR, byPointer["/defaultMaterial"])
        assertEquals(IssueSeverity.ERROR, byPointer["/tiles/0/x"])
        assertEquals(IssueSeverity.ERROR, byPointer["/tiles/1/width"])
        assertEquals(IssueSeverity.ERROR, byPointer["/tiles/1/material"])
        assertEquals(IssueSeverity.ERROR, byPointer["/tiles/2/animationFrames"])
        assertEquals(IssueSeverity.ERROR, byPointer["/tiles/2/tags/0"])
        assertEquals(IssueSeverity.WARNING, byPointer["/tiles/3"])
        assertTrue(issues.none { it.id == 4 }, "the good tileset has no issues: $issues")
    }
}
