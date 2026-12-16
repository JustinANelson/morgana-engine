package com.morgana.script.luak

import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.ClockDefinition
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.NpcRoutine
import com.morgana.domain.game.NpcSchedulesDefinition
import com.morgana.domain.game.NpcStop
import com.morgana.domain.game.RelationshipsDefinition
import com.morgana.domain.game.VillagerDefinition
import com.morgana.domain.item.Inventory
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemType
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapNpcSpawnSlot
import com.morgana.domain.script.ScriptCompilationResult
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** Lua and villagers: `register.npc_talk`, `world.friendship`, `world.gift_preview`, `world.give_gift`, `world.npc_schedule`. */
class LuaVillagerTest {
    private val pie = ItemDefinition(id = 50, name = "Pie", type = ItemType.MATERIAL, stackable = true, maxStack = 99)

    private fun world(): WorldSimulation {
        val def = MorganaClassic.definition.copy(
            clock = ClockDefinition(dayLengthTicks = 1440, daysPerSeason = 7, seasons = listOf("Spring"), startTimePermille = 0),
            relationships = RelationshipsDefinition(villagers = listOf(VillagerDefinition(npcId = 8, loved = listOf(50))), pointsPerHeart = 100),
            npcSchedules = NpcSchedulesDefinition(routines = listOf(NpcRoutine(7, listOf(NpcStop("00:00", 1, 15, 15)))))
        )
        val sim = WorldSimulation(SeededRandomSource(1L), game = CompiledGame.compile(def), scripts = LuakScriptRuntime())
        sim.npcs[7] = NpcDefinition(id = 7, name = "Wren", behavior = NpcBehavior.FRIENDLY_ROAM)
        sim.npcs[8] = NpcDefinition(id = 8, name = "Hazel", behavior = NpcBehavior.FRIENDLY_ROAM, moveSpeedTicks = 100_000, chatGreeting = "Fresh bread!")
        sim.items[50] = pie
        sim.registerMap(MapDefinition(id = 1, name = "Town", width = 20, height = 20, npcSpawns = listOf(MapNpcSpawnSlot(0, 8, 5, 1))))
        sim.spawnOrUpdatePlayer(
            CharacterState(id = "p", accountId = "a", name = "Pat", position = WorldPosition.fromTile(1, 5, 2, Direction.UP), inventory = Inventory().addItem(pie, 3).updatedInventory)
        )
        return sim
    }

    private fun WorldSimulation.load(name: String, source: String): ScriptCompilationResult = scripts.loadModule(name, source, asScriptWorldView())

    @Test
    fun `a talk hook takes the talk over, sees the day's friendship, previews and gives a gift`() {
        val sim = world()
        assertTrue(sim.load("villagers.lua", """
            register.npc_talk{ npcs = { 8 }, talk = function(player, npc, world)
              local f = world.friendship(player.id, npc.npc_id)
              local p = world.gift_preview(player.id, npc.npc_id, 50)
              world.set_state("talk", { points = f.points, talked = tostring(f.talked_today), taste = p.taste, gift = p.points,
                after = p.hearts_after, can = tostring(f.can_gift), none = tostring(world.friendship(player.id, 7)) })
              world.npc_say(npc.map_id, npc.instance_id, "Hello, " .. player.name .. "!")
              world.give_gift(player.id, npc.npc_id, 50)
            end }""") is ScriptCompilationResult.Success)

        val events = sim.playerInteractFacing("p")
        val talk = sim.scriptState.getValue("talk")
        assertEquals("20", talk["points"], "the engine counted the day's talk before the script ran")
        assertEquals("true", talk["talked"])
        assertEquals("loved", talk["taste"])
        assertEquals("80", talk["gift"])
        assertEquals("1", talk["after"])
        assertEquals("true", talk["can"])
        assertEquals("nil", talk["none"], "Wren is not a villager")
        assertFalse(events.any { it is WorldSimulationEvent.ChatEmitted && it.message == "Fresh bread!" }, "taken over: no greeting")
        assertTrue(events.any { it is WorldSimulationEvent.ChatEmitted && it.message == "Hello, Pat!" })
        assertEquals(100, sim.players.getValue("p").friendships.getValue(8).points)

        sim.playerInteractFacing("p")
        assertEquals("false", sim.scriptState.getValue("talk")["can"], "one gift a day")
    }

    @Test
    fun `npc_schedule tells where a villager is heading and where it stands`() {
        val sim = world()
        assertTrue(sim.load("where.lua", """
            register.tick{ every = 1, run = function(world)
              local s = world.npc_schedule(7)
              if s and s.map_id then world.set_state("where", { at = s.at, stop = s.stop_x .. "," .. s.stop_y, now = s.x .. "," .. s.y }) end
              world.set_state("none", { v = tostring(world.npc_schedule(8)) })
            end }""") is ScriptCompilationResult.Success)
        repeat(3) { sim.stepTick() }
        assertEquals(mapOf("at" to "00:00", "stop" to "15,15", "now" to "15,15"), sim.scriptState["where"])
        assertEquals("nil", sim.scriptState.getValue("none")["v"])
    }

    @Test
    fun `bad npc_talk declarations are refused`() {
        val sim = world()
        assertTrue(sim.load("bad.lua", "register.npc_talk{ npcs = { 8 } }") is ScriptCompilationResult.Error)
        assertTrue(sim.load("bad2.lua", "register.npc_talk{ npcs = 5, talk = function() end }") is ScriptCompilationResult.Error)
    }
}
