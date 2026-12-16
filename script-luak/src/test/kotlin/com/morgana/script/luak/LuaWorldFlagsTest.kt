package com.morgana.script.luak

import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.WorldFlagArea
import com.morgana.domain.game.WorldFlagDefinition
import com.morgana.domain.game.WorldFlagsDefinition
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.script.ScriptCompilationResult
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** Lua and server-wide flags: `world.flag`, `world.set_flag`. */
class LuaWorldFlagsTest {
    private fun world(): WorldSimulation {
        val def = MorganaClassic.definition.copy(
            worldFlags = WorldFlagsDefinition(
                flags = listOf(WorldFlagDefinition("road_open")),
                areas = listOf(WorldFlagArea(flag = "road_open", mapId = 1, x = 2, y = 2, width = 2))
            )
        )
        val sim = WorldSimulation(SeededRandomSource(1L), game = CompiledGame.compile(def), scripts = LuakScriptRuntime())
        sim.registerMap(MapDefinition(id = 1, name = "Town", width = 10, height = 10))
        return sim
    }

    @Test
    fun `a script reads a flag, sets it and the area opens, and an undeclared flag reads nil`() {
        val sim = world()
        assertTrue(sim.scripts.loadModule("flags.lua", """
            register.tick{ every = 1, run = function(world)
              local seen = world.get_state("seen") or {}
              local n = (tonumber(seen.n) or 0) + 1
              world.set_state("seen", { n = tostring(n), road = tostring(world.flag("road_open")), other = tostring(world.flag("nope")) })
              if n == 2 then world.set_flag("road_open") end
            end }""", sim.asScriptWorldView()) is ScriptCompilationResult.Success)

        sim.stepTick()
        assertEquals(TileAttribute.Blocked, sim.maps.getValue(1).let { it.cells[it.cellIndex(2, 2)] }.attribute)
        assertEquals("false", sim.scriptState.getValue("seen")["road"])
        assertEquals("nil", sim.scriptState.getValue("seen")["other"])

        sim.stepTick()
        assertEquals(true, sim.worldSwitches["road_open"])
        assertEquals(TileAttribute.None, sim.maps.getValue(1).let { it.cells[it.cellIndex(2, 2)] }.attribute)
        sim.stepTick()
        assertEquals("true", sim.scriptState.getValue("seen")["road"])
    }
}
