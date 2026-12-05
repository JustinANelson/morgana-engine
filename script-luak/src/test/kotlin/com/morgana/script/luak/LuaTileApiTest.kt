package com.morgana.script.luak

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.TilePlacement
import com.morgana.domain.map.TileProperties
import com.morgana.domain.map.TilesetDefinition
import com.morgana.domain.script.ScriptCompilationResult
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** The Lua tile API: `world.get_tile`, `is_walkable`, `find_path`, `line_of_sight`, `set_tile`, `set_tile_attribute`, `restore_tile`, `register.on_enter_tile`. */
class LuaTileApiTest {
    private fun world(): WorldSimulation {
        val sim = WorldSimulation(SeededRandomSource(2L), game = CompiledGame.compile(MorganaClassic.definition), scripts = LuakScriptRuntime())
        val base = MapDefinition(id = 1, name = "Vault", width = 12, height = 8)
        val cells = base.cells.toMutableList()
        for (y in 0 until 8) cells[base.cellIndex(6, y)] = MapCell(attribute = TileAttribute.Blocked)
        // A spike tile at (2, 4) on a tileset whose document tags it.
        cells[base.cellIndex(2, 4)] = MapCell(mapOf(MapLayer.GROUND to TilePlacement(tilesetId = 5, srcTileX = 1, srcTileY = 2)))
        sim.registerMap(base.copy(cells = cells))
        sim.tilesets[5] = TilesetDefinition(id = 5, name = "Traps", tiles = listOf(TileProperties(x = 1, y = 2, material = "metal", tags = listOf("spikes"))))
        return sim
    }

    private fun WorldSimulation.load(name: String, source: String) =
        assertTrue(scripts.loadModule(name, source, asScriptWorldView()) is ScriptCompilationResult.Success, name)

    private fun WorldSimulation.state(key: String) = scriptState.getValue(key).toMap()

    @Test
    fun `scripts read tiles, find paths and sight, then open and close a wall`() {
        val sim = world()
        sim.load("vault.lua", """
            register.tick{ every = 1, run = function(world)
              local step = tonumber((world.get_state("step") or { n = "0" }).n)
              if step == 0 then
                local t = world.get_tile(1, 2, 4)
                local wall = world.get_tile(1, 6, 3)
                world.set_state("read", {
                  ground = t.layers.ground.tileset .. ":" .. t.layers.ground.x .. ":" .. t.layers.ground.y,
                  spikes = tostring(t.tags.spikes), material = t.material, wall = wall.attribute.type,
                  walkable = tostring(world.is_walkable(1, 6, 3)) .. "/" .. tostring(world.is_walkable(1, 5, 3)),
                  path = tostring(world.find_path(1, 5, 3, 7, 3)), sight = tostring(world.line_of_sight(1, 5, 3, 7, 3)),
                  off = tostring(world.get_tile(1, 40, 40))
                })
                world.set_tile_attribute(1, 6, 3, "none")
                world.set_tile(1, 6, 3, "ground", { tileset = 5, x = 0, y = 0 })
              elseif step == 1 then
                local path = world.find_path(1, 5, 3, 7, 3)
                world.set_state("opened", {
                  steps = tostring(#path), first = path[1].x .. "," .. path[1].y, sight = tostring(world.line_of_sight(1, 5, 3, 7, 3)),
                  edited = tostring(world.get_tile(1, 6, 3).edited), door = world.get_tile(1, 6, 3).layers.ground.tileset
                })
                world.set_tile_attribute(1, 6, 2, { type = "warp", targetMapId = 1, targetX = 0, targetY = 0 })
              elseif step == 2 then
                world.set_state("warp", { target = tostring(world.get_tile(1, 6, 2).attribute.targetMapId) })
                world.restore_tile(1, 6, 3)
                world.restore_tile(1, 6, 2)
              elseif step == 3 then
                world.set_state("closed", { path = tostring(world.find_path(1, 5, 3, 7, 3)), edited = tostring(world.get_tile(1, 6, 3).edited) })
              end
              world.set_state("step", { n = tostring(step + 1) })
            end }""")
        repeat(5) { sim.stepTick() }

        assertEquals(
            mapOf("ground" to "5:1:2", "spikes" to "true", "material" to "metal", "wall" to "blocked", "walkable" to "false/true",
                "path" to "nil", "sight" to "false", "off" to "nil"),
            sim.state("read")
        )
        assertEquals(mapOf("steps" to "2", "first" to "6,3", "sight" to "true", "edited" to "true", "door" to "5"), sim.state("opened"))
        assertEquals(mapOf("target" to "1"), sim.state("warp"))
        assertEquals(mapOf("path" to "nil", "edited" to "false"), sim.state("closed"))
        assertTrue(sim.tileOriginals.isEmpty())
    }

    @Test
    fun `scripts see every attribute of a tile and set turned tiles`() {
        val sim = world()
        val map = sim.maps.getValue(1)
        sim.registerMap(map.withCell(3, 3, MapCell(attribute = TileAttribute.ShopTile(4), extraAttributes = listOf(TileAttribute.LightSource(64f, "#FFAA00", 0.8f, flicker = true)))))
        sim.load("stack.lua", """
            register.tick{ every = 1, run = function(world)
              if world.get_state("done") then return end
              local t = world.get_tile(1, 3, 3)
              world.set_tile(1, 1, 1, "ground", { tileset = 1, x = 2, y = 0, flip_x = true, rotation = 90 })
              world.set_state("done", { main = t.attribute.type, count = tostring(#t.attributes), first = t.attributes[1].type, second = t.attributes[2].type })
            end }""")
        repeat(3) { sim.stepTick() }
        assertEquals(mapOf("main" to "shop", "count" to "2", "first" to "shop", "second" to "light_source"), sim.state("done"))
        assertEquals(TilePlacement(tilesetId = 1, srcTileX = 2, srcTileY = 0, flipX = true, rotation = 90), sim.maps.getValue(1).getCell(1, 1)!!.layers[MapLayer.GROUND])
    }

    @Test
    fun `bad tile changes are script errors, not silent`() {
        val sim = world()
        for ((name, call) in listOf(
            "layer.lua" to """world.set_tile(1, 1, 1, "sky", { tileset = 1, x = 0, y = 0 })""",
            "sheet.lua" to """world.set_tile(1, 1, 1, "ground", { x = 0, y = 0 })""",
            "frames.lua" to """world.set_tile(1, 1, 1, "ground", { tileset = 1, x = 0, y = 0, frames = 99 })""",
            "attr.lua" to """world.set_tile_attribute(1, 1, 1, "lava")""",
            "spawn.lua" to """world.set_tile_attribute(1, 1, 1, { type = "resource_node", resourceId = 1 })"""
        )) {
            sim.load(name, """register.tick{ every = 1, run = function(world) $call end }""")
        }
        sim.stepTick()
        assertTrue(sim.tileOriginals.isEmpty(), "nothing was changed")
    }

    @Test
    fun `on_enter_tile runs for the maps and tags it names, and may change the world`() {
        val sim = world()
        sim.load("traps.lua", """
            register.on_enter_tile{ tags = { "spikes" }, run = function(player, tile, world)
              world.set_state("hit", { who = player.id, at = tile.x .. "," .. tile.y, material = tile.material })
              world.set_tile(tile.map_id, tile.x, tile.y, "ground", nil)
            end }
            register.on_enter_tile{ maps = { 2 }, run = function(player, tile, world) world.set_state("other_map", { n = "1" }) end }
            register.on_enter_tile(function(player, tile, world)
              local seen = tonumber((world.get_state("steps") or { n = "0" }).n)
              world.set_state("steps", { n = tostring(seen + 1) })
            end)""")
        sim.spawnOrUpdatePlayer(
            CharacterState(
                id = "rogue", accountId = "a", name = "Rogue",
                attributes = mapOf("str" to 10, "def" to 10, "agi" to 10, "vit" to 10),
                position = WorldPosition.fromTile(1, 2, 2, Direction.DOWN)
            ).recalculateVitals(sim.game, sim.items, refill = true)
        )
        fun step(d: Direction) { repeat(10) { sim.stepTick() }; sim.movePlayer("rogue", d) }
        step(Direction.DOWN)
        assertEquals(mapOf("n" to "1"), sim.state("steps"))
        assertTrue("hit" !in sim.scriptState, "(2, 3) has no spikes")
        step(Direction.DOWN)
        assertEquals(mapOf("who" to "rogue", "at" to "2,4", "material" to "metal"), sim.state("hit"))
        assertEquals(null, sim.maps.getValue(1).getCell(2, 4)!!.layers[MapLayer.GROUND], "the trap was sprung and removed")
        assertEquals(mapOf("n" to "2"), sim.state("steps"))
        assertTrue("other_map" !in sim.scriptState)
    }
}
