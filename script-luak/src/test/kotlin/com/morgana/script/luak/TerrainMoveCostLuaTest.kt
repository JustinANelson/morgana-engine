package com.morgana.script.luak

import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.TilePlacement
import com.morgana.domain.map.TileProperties
import com.morgana.domain.map.TilesetDefinition
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Test

class TerrainMoveCostLuaTest {

    @Test
    fun `world find_path and reachable_tiles honor use_terrain_cost and terrain_costs overrides`() {
        val sim = WorldSimulation(SeededRandomSource(5L), game = CompiledGame.compile(MorganaClassic.definition))
        sim.tilesets[1] = TilesetDefinition(
            id = 1,
            name = "Marsh",
            tiles = listOf(
                TileProperties(x = 0, y = 0, moveCost = 1, tags = listOf("road")),
                TileProperties(x = 1, y = 0, moveCost = 6, tags = listOf("swamp"))
            )
        )
        var map = MapDefinition(id = 1, name = "Bog", width = 6, height = 5)
        for (y in 0 until 5) {
            for (x in 0 until 6) {
                val tx = if (y == 2 && x in 1..3) 1 else 0
                map = map.withCell(x, y, MapCell(layers = mapOf(MapLayer.GROUND to TilePlacement(1, tx, 0))))
            }
        }
        sim.registerMap(map)

        val effects = mutableListOf<ScriptEffect>()
        val g = LuakSandbox.createGlobals()
        g.set("world", LuakSandbox.bindWorld(g, sim.asScriptWorldView(), effects))
        g.load(
            """
            local detour = world.find_path(1, 0, 2, 4, 2, { use_terrain_cost = true })
            local cut = world.find_path(1, 0, 2, 4, 2, { use_terrain_cost = true, terrain_costs = { swamp = 1 } })
            local r_heavy = world.reachable_tiles(1, 0, 2, 3, { use_terrain_cost = true, terrain_costs = { swamp = 4 } })
            local r_light = world.reachable_tiles(1, 0, 2, 3, { use_terrain_cost = true, terrain_costs = { swamp = 1 } })
            local has_heavy_1_2 = false
            for i = 1, #r_heavy do
                if r_heavy[i].x == 1 and r_heavy[i].y == 2 then has_heavy_1_2 = true end
            end
            local has_light_3_2 = false
            for i = 1, #r_light do
                if r_light[i].x == 3 and r_light[i].y == 2 then has_light_3_2 = true end
            end
            world.set_world_text("res", tostring(#detour) .. ":" .. tostring(#cut) .. ":" .. tostring(has_heavy_1_2) .. ":" .. tostring(has_light_3_2))
            """.trimIndent(),
            "terrain_cost_test"
        )!!.call()

        val text = (effects.single() as ScriptEffect.SetWorldText).value
        assertEquals("6:4:false:true", text)
    }
}
