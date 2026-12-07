package com.morgana.script.luak

import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** `world.spawn_npc`, `world.remove_npc` and the instance fields of `world.get_map`. */
class LuaSpawnNpcTest {
    private fun world(): WorldSimulation {
        val sim = WorldSimulation(SeededRandomSource(3L), game = CompiledGame.compile(MorganaClassic.definition), scripts = LuakScriptRuntime())
        sim.npcs[10] = NpcDefinition(id = 10, name = "Rat", behavior = NpcBehavior.ATTACK_ON_SIGHT, vitals = mapOf("hp" to 40), xpReward = 5L)
        sim.npcs[11] = NpcDefinition(id = 11, name = "Portal", behavior = NpcBehavior.FRIENDLY_ROAM, vitals = mapOf("hp" to 1))
        sim.registerMap(MapDefinition(id = 1, name = "Field", width = 20, height = 20))
        sim.spawnOrUpdatePlayer(
            CharacterState(id = "p1", accountId = "a", name = "Ada", position = WorldPosition.fromTile(1, 5, 5)).recalculateVitals(sim.game, sim.items, refill = true)
        )
        return sim
    }

    private fun WorldSimulation.npc(id: String) = mapNpcs[1].orEmpty().firstOrNull { it.instanceId == id }

    @Test
    fun `a script places NPCs that never respawn, on a free tile, and can take them away again`() {
        val sim = world()
        sim.scripts.loadModule(
            "spawn.lua", """
            register.command("spawn", "", 0, function(player, args, world)
              local a = world.spawn_npc(1, 11, 8, 8, { id = "portal-a" })
              local b = world.spawn_npc(1, 10, 5, 5, { variant = "none" })     -- the player's own tile: moved beside them
              world.spawn_npc(1, 11, 9, 9, { id = "portal-a" })                 -- same id: dropped
              local m = world.get_map(1)
              world.set_state("spawned", { a = a, b = b, template = m.template_id, tick = m.instance_tick })
              return true
            end)
            register.command("unspawn", "", 0, function(player, args, world)
              world.remove_npc(1, "spawn-1-portal-a")
              return true
            end)""", sim.asScriptWorldView()
        )
        sim.executeAdminSlashCommand("p1", "/spawn")
        val st = sim.asScriptWorldView().getState("spawned")!!
        assertEquals("spawn-1-portal-a", st["a"])
        assertEquals("0", st["template"], "not an instance copy")
        val portal = sim.npc("spawn-1-portal-a")!!
        assertEquals(8 to 8, portal.tileX to portal.tileY)
        assertEquals(1, sim.mapNpcs.getValue(1).count { it.instanceId == "spawn-1-portal-a" }, "a second spawn with the same id was dropped")
        val rat = sim.npc(st.getValue("b"))!!
        assertTrue(rat.tileX to rat.tileY != 5 to 5, "not on the player's tile")
        assertNull(rat.variantId)
        assertEquals(-1, rat.spawnSlotIndex)

        sim.executeAdminSlashCommand("p1", "/unspawn")
        assertNull(sim.npc("spawn-1-portal-a"))
        repeat(200) { sim.stepTick() }
        assertNull(sim.npc("spawn-1-portal-a"), "it does not come back")
    }
}
