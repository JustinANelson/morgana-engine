package com.morgana.domain

import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.GameDefinitionValidator
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.SpriteProfile
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.canNpcOccupyFootprint
import com.morgana.domain.sim.npcBodyCenterPixels
import com.morgana.domain.sim.npcHitRadiusBonus
import com.morgana.domain.sim.npcOccupiesTile
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.MovementMode
import com.morgana.domain.spatial.TileCoord
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.stats.VitalState
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.ContentValidator
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class MultiTileAndEightDirTest {

    @Test
    fun `8-direction SpriteProfile computes sheet height and row index and validates allowed counts`() {
        val p4 = SpriteProfile(cellWidth = 32, cellHeight = 32, directions = 4)
        assertEquals(128, p4.sheetHeight)
        assertEquals(Direction.UP.ordinal, p4.rowFor(Direction.UP_LEFT))

        val p8 = SpriteProfile(cellWidth = 32, cellHeight = 48, directions = 8)
        assertEquals(384, p8.sheetHeight)
        for (dir in Direction.entries) {
            assertEquals(dir.ordinal, p8.rowFor(dir))
        }

        val okDef = MorganaClassic.definition.copy(sprites = p8)
        assertTrue(GameDefinitionValidator.validate(okDef).isEmpty())

        val badDef = MorganaClassic.definition.copy(sprites = p8.copy(directions = 6))
        assertTrue(GameDefinitionValidator.validate(badDef).any { it.pointer == "/sprites/directions" })
    }

    @Test
    fun `multi-tile NPC footprint blocks all covered tiles, expands hitboxes, and keeps 1x1 fingerprint unchanged`() {
        val npc1x1 = NpcDefinition(id = 1, name = "Rat", vitals = mapOf("hp" to 20))
        assertFalse(npc1x1.toString().contains("footprintWidth"))

        val boss2x2 = NpcDefinition(
            id = 2,
            name = "Hydra",
            behavior = NpcBehavior.ATTACK_ON_SIGHT,
            vitals = mapOf("hp" to 200),
            footprintWidth = 2,
            footprintHeight = 2
        )
        assertTrue(boss2x2.toString().contains("footprintWidth=2"))
        assertEquals(
            listOf(TileCoord(5, 5), TileCoord(6, 5), TileCoord(5, 6), TileCoord(6, 6)),
            boss2x2.footprintTiles(5, 5)
        )

        val sim = WorldSimulation(SeededRandomSource(7L), game = CompiledGame.compile(MorganaClassic.definition))
        var map = MapDefinition(id = 1, name = "Arena", width = 16, height = 16)
        map = map.withCell(7, 5, map.getCell(7, 5)!!.copy(attribute = TileAttribute.Blocked))
        sim.registerMap(map)
        sim.npcs[1] = npc1x1
        sim.npcs[2] = boss2x2

        val inst = MapNpcInstance(
            instanceId = "boss-1",
            spawnSlotIndex = 0,
            npcId = 2,
            mapId = 1,
            tileX = 5,
            tileY = 5,
            homeX = 5,
            homeY = 5,
            vitals = mapOf("hp" to VitalState(200, 200))
        )
        sim.mapNpcs[1] = mutableListOf(inst)

        // All 4 tiles occupied; adjacent tile free
        assertTrue(sim.npcOccupiesTile(inst, 5, 5))
        assertTrue(sim.npcOccupiesTile(inst, 6, 5))
        assertTrue(sim.npcOccupiesTile(inst, 5, 6))
        assertTrue(sim.npcOccupiesTile(inst, 6, 6))
        assertFalse(sim.npcOccupiesTile(inst, 7, 6))

        // Footprint center & hit radius bonus
        val (cx, cy) = sim.npcBodyCenterPixels(inst, 32)
        assertEquals(5 * 32 + 32f, cx)
        assertEquals(5 * 32 + 32f, cy)
        assertEquals(16f, sim.npcHitRadiusBonus(inst, 32))

        // Player cannot step onto bottom-right corner (6, 6) of the 2x2 boss
        val player = CharacterState(
            id = "p1",
            accountId = "a1",
            name = "Hero",
            position = WorldPosition.fromTile(1, 6, 7, Direction.UP)
        )
        sim.spawnOrUpdatePlayer(player)
        sim.movePlayer("p1", Direction.UP, MovementMode.GRID_LOCKED)
        assertEquals(TileCoord(6, 7), sim.players["p1"]!!.position.tileCoord)

        // Boss cannot step right onto (6, 5) because (7, 5) is blocked
        assertFalse(sim.canNpcOccupyFootprint(map, TileCoord(5, 5), 6, 5, 2, 2, Direction.RIGHT, "boss-1"))
        assertTrue(sim.canNpcOccupyFootprint(map, TileCoord(5, 5), 4, 5, 2, 2, Direction.LEFT, "boss-1"))

        // Validator rejects invalid footprints
        val badNpc = boss2x2.copy(footprintWidth = 9)
        val report = ContentValidator.validate(ContentCatalog(npcs = mapOf(2 to badNpc)), MorganaClassic.definition)
        assertTrue(report.errors.any { it.pointer == "/footprintWidth" })
    }
}
