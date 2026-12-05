package com.morgana.domain.map

import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.isStandable
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.TileCoord
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.validation.ContentValidator
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** A tile can carry several attributes: a step needs all of them to allow it, and each effect uses the first of its kind. */
class StackedTileAttributesTest {
    private val light = TileAttribute.LightSource(96f, "#FFAA00", 0.8f, flicker = false)

    @Test
    fun `the helpers see the main attribute and the extras`() {
        val cell = MapCell(attribute = TileAttribute.ShopTile(2), extraAttributes = listOf(light, TileAttribute.Blocked))
        assertEquals(listOf(TileAttribute.ShopTile(2), light, TileAttribute.Blocked), cell.attributes)
        assertTrue(cell.isBlocked)
        assertEquals(light, cell.find<TileAttribute.LightSource>())
        assertNull(cell.find<TileAttribute.Warp>())
        assertEquals(listOf(light), MapCell(extraAttributes = listOf(light)).attributes)
        assertEquals(emptyList<TileAttribute>(), MapCell().attributes)
    }

    @Test
    fun `every attribute must allow a step`() {
        val base = MapDefinition(id = 1, name = "T", width = 5, height = 5)
        val map = base
            .withCell(2, 1, MapCell(attribute = light, extraAttributes = listOf(TileAttribute.Blocked)))
            .withCell(2, 2, MapCell(attribute = light, extraAttributes = listOf(TileAttribute.NpcAvoid)))
            .withCell(2, 3, MapCell(attribute = light, extraAttributes = listOf(TileAttribute.DirectionalBlock(blockRight = true))))
        assertFalse(map.canTraverse(TileCoord(1, 1), TileCoord(2, 1), Direction.RIGHT), "a light that is also blocked blocks")
        assertTrue(map.canTraverse(TileCoord(1, 2), TileCoord(2, 2), Direction.RIGHT), "players walk through npc_avoid")
        assertFalse(map.canTraverse(TileCoord(1, 2), TileCoord(2, 2), Direction.RIGHT, isNpc = true), "monsters do not")
        assertTrue(map.canTraverse(TileCoord(1, 3), TileCoord(2, 3), Direction.RIGHT))
        assertFalse(map.canTraverse(TileCoord(2, 3), TileCoord(3, 3), Direction.RIGHT), "the extra's exit block holds")
    }

    @Test
    fun `a warp under a light still warps, and a blocked extra makes a tile unstandable`() {
        val sim = WorldSimulation(SeededRandomSource(4L), game = CompiledGame.compile(MorganaClassic.definition))
        val base = MapDefinition(id = 1, name = "T", width = 6, height = 6)
        sim.registerMap(
            base.withCell(3, 2, MapCell(attribute = light, extraAttributes = listOf(TileAttribute.Warp(2, 1, 1))))
                .withCell(4, 4, MapCell(extraAttributes = listOf(TileAttribute.Blocked)))
        )
        sim.registerMap(MapDefinition(id = 2, name = "Cellar", width = 5, height = 5))
        assertFalse(sim.isStandable(1, 4, 4))
        sim.spawnOrUpdatePlayer(
            CharacterState(
                id = "h", accountId = "a", name = "h", attributes = mapOf("str" to 10, "def" to 10, "agi" to 10, "vit" to 10),
                position = WorldPosition.fromTile(1, 2, 2, Direction.RIGHT)
            ).recalculateVitals(sim.game, sim.items, refill = true)
        )
        repeat(10) { sim.stepTick() }
        sim.movePlayer("h", Direction.RIGHT)
        val p = sim.players.getValue("h").position
        assertEquals(Triple(2, 1, 1), Triple(p.mapId, p.tileX, p.tileY))
    }

    @Test
    fun `extras are validated like the main attribute, never none, and one of each kind`() {
        val base = MapDefinition(id = 1, name = "T", width = 5, height = 5)
        val map = base
            .withCell(0, 0, MapCell(attribute = light, extraAttributes = listOf(TileAttribute.Warp(9, 0, 0))))
            .withCell(1, 0, MapCell(extraAttributes = listOf(TileAttribute.None)))
            .withCell(2, 0, MapCell(attribute = light, extraAttributes = listOf(light.copy(colorHex = "#00FF00"))))
        val issues = ContentValidator.validate(ContentCatalog(maps = mapOf(1 to map)), MorganaClassic.definition).issues
        fun has(code: String, pointer: String) = issues.any { it.code == code && it.pointer.startsWith(pointer) }
        assertTrue(has("missing_map_link", "/cells/0/extraAttributes/0"), issues.toString())
        assertTrue(has("invalid_extra_attribute", "/cells/1/extraAttributes/0"), issues.toString())
        assertTrue(has("duplicate_tile_attribute", "/cells/2/extraAttributes/0"), issues.toString())
    }

    @Test
    fun `a cell without extras keeps its old text, so replay fingerprints do not change`() {
        assertEquals("MapCell(layers={}, attribute=${TileAttribute.Blocked})", MapCell(attribute = TileAttribute.Blocked).toString())
        assertTrue("extraAttributes" in MapCell(extraAttributes = listOf(light)).toString())
    }
}
