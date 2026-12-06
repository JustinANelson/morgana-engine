package com.morgana.domain

import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Test

/** The script view of a monster carries the enemy variant it spawned as. */
class NpcVariantSnapshotTest {
    @Test
    fun `getNpc reports the variant, or null for a plain monster`() {
        val sim = WorldSimulation(SeededRandomSource(1L), game = CompiledGame.compile(MorganaClassic.definition))
        sim.registerMap(MapDefinition(id = 1, name = "Field", width = 10, height = 10))
        fun npc(id: String, variant: String?) = MapNpcInstance(instanceId = id, spawnSlotIndex = 0, npcId = 10, mapId = 1, tileX = 2, tileY = 2, homeX = 2, homeY = 2, variantId = variant)
        sim.mapNpcs[1] = mutableListOf(npc("plain", null), npc("odd", "corrupted"))
        val view = sim.asScriptWorldView()
        assertNull(view.getNpc(1, "plain")!!.variant)
        assertEquals("corrupted", view.getNpc(1, "odd")!!.variant)
        assertEquals(mapOf("plain" to null, "odd" to "corrupted"), view.npcsOnMap(1).associate { it.instanceId to it.variant })
    }
}
