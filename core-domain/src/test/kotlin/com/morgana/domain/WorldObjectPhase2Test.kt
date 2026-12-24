package com.morgana.domain

import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.WorldObjectBehavior
import com.morgana.domain.game.WorldObjectBehaviorKind
import com.morgana.domain.game.WorldObjectBehaviorTarget
import com.morgana.domain.game.WorldObjectKind
import com.morgana.domain.game.WorldObjectKindLook
import com.morgana.domain.game.WorldObjectsDefinition
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapNpcSpawnSlot
import com.morgana.domain.replay.StateHasher
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldObjectChange
import com.morgana.domain.sim.WorldObjectObserver
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.stats.VitalState
import com.morgana.domain.systems.WorldObjectResult
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNotNull
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class WorldObjectPhase2Test {
    private val kinds = listOf(
        WorldObjectKind(
            id = "barracks", name = "Barracks", blocksMovement = true, maxHp = 200,
            attackable = true, widthTiles = 3, heightTiles = 2
        ),
        WorldObjectKind(
            id = "turret", name = "Turret", blocksMovement = true, maxHp = 100,
            tickIntervalTicks = 5,
            behavior = WorldObjectBehavior(kind = WorldObjectBehaviorKind.TURRET, rangeTiles = 4, damage = 30)
        ),
        WorldObjectKind(
            id = "shrine", name = "Shrine", blocksMovement = false, maxHp = 100,
            tickIntervalTicks = 5,
            behavior = WorldObjectBehavior(
                kind = WorldObjectBehaviorKind.AURA, rangeTiles = 3, amount = 10,
                vitalId = "hp", target = WorldObjectBehaviorTarget.ALLIES
            )
        ),
        WorldObjectKind(
            id = "mill", name = "Mill", blocksMovement = true, maxHp = 100,
            tickIntervalTicks = 4,
            looks = listOf(WorldObjectKindLook("ready", spriteTilesetId = 1, spriteTileX = 2, spriteTileY = 0)),
            behavior = WorldObjectBehavior(
                kind = WorldObjectBehaviorKind.PRODUCER, outputKey = "flour", outputAmount = 5, outputCap = 10, readyLook = "ready"
            )
        ),
        WorldObjectKind(
            id = "ember", name = "Ember", blocksMovement = false, maxHp = 15,
            tickIntervalTicks = 3,
            behavior = WorldObjectBehavior(kind = WorldObjectBehaviorKind.DECAY, damage = 10)
        )
    )

    private fun makeSim(seed: Long = 11L): WorldSimulation {
        val def = MorganaClassic.definition.copy(worldObjects = WorldObjectsDefinition(kinds = kinds))
        val sim = WorldSimulation(SeededRandomSource(seed), game = CompiledGame.compile(def))
        sim.npcs[50] = NpcDefinition(
            id = 50, name = "Raider", spriteId = 1, vitals = mapOf("hp" to 50),
            behavior = NpcBehavior.ATTACK_ON_SIGHT, aggroRangeTiles = 1, leashRangeTiles = 10,
            moveSpeedTicks = 0, attackDamage = 0
        )
        sim.registerMap(
            MapDefinition(
                id = 1, name = "Field", width = 16, height = 12,
                npcSpawns = listOf(MapNpcSpawnSlot(slotIndex = 0, npcId = 50, spawnX = 4, spawnY = 4, respawnTicks = 100))
            )
        )
        sim.spawnOrUpdatePlayer(
            CharacterState(
                id = "p1", accountId = "a", name = "Ash",
                vitals = mapOf("hp" to VitalState(50, 100)),
                position = WorldPosition.fromTile(1, 1, 1, Direction.RIGHT)
            )
        )
        return sim
    }

    @Test
    fun `multi-tile object blocks and indexes every tile in its footprint`() {
        val sim = makeSim()
        // Outside right edge (14 + 3 = 17 > 16) is refused.
        assertTrue(sim.placeWorldObject("barracks", 1, 14, 2) is WorldObjectResult.Refused)

        val placed = sim.placeWorldObject("barracks", 1, 6, 5) as WorldObjectResult.Placed
        assertEquals(6, kinds[0].footprintTiles(6, 5).size)
        for (dy in 0..1) {
            for (dx in 0..2) {
                assertEquals(placed.obj.id, sim.worldObjectAt(1, 6 + dx, 5 + dy)?.id)
                assertTrue(sim.isTileBlockedByObject(1, 6 + dx, 5 + dy))
            }
        }
        // Overlapping any tile of the footprint is refused.
        assertTrue(sim.placeWorldObject("turret", 1, 8, 6) is WorldObjectResult.Refused)
        // Removal clears every tile of the footprint.
        assertTrue(sim.removeWorldObject(placed.obj.id))
        assertNull(sim.worldObjectAt(1, 8, 6))
        assertFalse(sim.isTileBlockedByObject(1, 8, 6))
    }

    @Test
    fun `declarative turret, aura, producer and decay behaviors fire on schedule`() {
        val sim = makeSim()
        val removedReasons = mutableListOf<Pair<String, String>>()
        sim.install(object : WorldObjectObserver {
            override fun onWorldObject(
                sim: WorldSimulation, obj: com.morgana.domain.entity.WorldObject,
                change: WorldObjectChange, reason: String, out: MutableList<WorldSimulationEvent>
            ) {
                if (change == WorldObjectChange.REMOVED) removedReasons += obj.kind to reason
            }
        })

        val turret = (sim.placeWorldObject("turret", 1, 2, 4, ownerCharacterId = "p1") as WorldObjectResult.Placed).obj
        val shrine = (sim.placeWorldObject("shrine", 1, 2, 1, ownerCharacterId = "p1") as WorldObjectResult.Placed).obj
        val mill = (sim.placeWorldObject("mill", 1, 10, 2) as WorldObjectResult.Placed).obj
        val ember = (sim.placeWorldObject("ember", 1, 10, 5) as WorldObjectResult.Placed).obj
        assertNotNull(turret); assertNotNull(shrine)

        repeat(10) { sim.stepTick() }

        // Turret fired twice (at ticks 5 and 10) for 30 damage each against 50 HP Raider -> dead.
        val raider = sim.mapNpcs[1]!!.single()
        assertFalse(raider.isAlive(sim.game.lifeVitalId))
        // Aura healed Ash twice (+10 each) from 50 -> 70 HP.
        assertEquals(70, sim.players["p1"]!!.vitals["hp"]!!.cur)
        // Mill produced 5 flour at tick 4 and reached cap 10 + look="ready" at tick 8.
        val millAfter = sim.worldObject(mill.id)!!
        assertEquals("10", millAfter.data["flour"])
        assertEquals("ready", millAfter.data[WorldObjectKind.LOOK_KEY])
        // Ember (15 HP, decay 10 every 3 ticks) took 10 at tick 3 and decayed at tick 6.
        assertNull(sim.worldObject(ember.id))
        assertTrue(("ember" to "decayed") in removedReasons)
    }

    @Test
    fun `object behaviors are deterministic across identical simulations`() {
        fun runOnce(): String {
            val sim = makeSim(seed = 99L)
            sim.placeWorldObject("turret", 1, 2, 4, ownerCharacterId = "p1")
            sim.placeWorldObject("mill", 1, 10, 2)
            repeat(12) { sim.stepTick() }
            return StateHasher.canonicalState(sim)
        }
        assertEquals(runOnce(), runOnce())
    }
}
