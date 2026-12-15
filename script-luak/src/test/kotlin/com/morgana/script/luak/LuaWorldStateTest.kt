package com.morgana.script.luak

import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.WorldObjectKind
import com.morgana.domain.game.WorldObjectsDefinition
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.script.ScriptCompilationResult
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.systems.WorldObjectResult
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** Lua taking part in world state: placement rules (`register.object_gate`), queries and effects. */
class LuaWorldStateTest {
    private fun world(): WorldSimulation {
        val definition = MorganaClassic.definition.copy(
            worldObjects = WorldObjectsDefinition(listOf(WorldObjectKind("wall", "Wall", maxHp = 40), WorldObjectKind("sign", "Sign", blocksMovement = false, maxHp = 5)))
        )
        val sim = WorldSimulation(SeededRandomSource(1L), game = CompiledGame.compile(definition), scripts = LuakScriptRuntime())
        sim.registerMap(MapDefinition(id = 1, name = "Field", width = 20, height = 20))
        return sim
    }

    private fun WorldSimulation.load(name: String, source: String): ScriptCompilationResult = scripts.loadModule(name, source, asScriptWorldView())
    private fun refusal(r: WorldObjectResult) = (r as WorldObjectResult.Refused).reason

    @Test
    fun `a Lua gate refuses placements by reading what is nearby, and only for the kinds it names`() {
        val sim = world()
        assertTrue(sim.load("rules.lua", """
            register.object_gate{ kinds = { "wall" }, check = function(info, world)
              for _, o in ipairs(world.objects_near(info.map_id, info.x, info.y, 2)) do
                if o.owner_id ~= info.owner_id then return false, "Too close to " .. tostring(o.owner_id) .. "'s base." end
              end
            end }""") is ScriptCompilationResult.Success)

        assertTrue(sim.placeWorldObject("wall", 1, 5, 5, "alice") is WorldObjectResult.Placed, "nothing near")
        assertEquals("Too close to alice's base.", refusal(sim.placeWorldObject("wall", 1, 6, 5, "bob")), "within 2 tiles of someone else's wall")
        assertTrue(sim.placeWorldObject("wall", 1, 6, 5, "alice") is WorldObjectResult.Placed, "your own base is fine")
        assertTrue(sim.placeWorldObject("wall", 1, 15, 15, "bob") is WorldObjectResult.Placed, "far away is fine")
        assertTrue(sim.placeWorldObject("sign", 1, 7, 5, "bob") is WorldObjectResult.Placed, "the gate names only walls")
    }

    @Test
    fun `the shorthand gate with a default message, and bad declarations`() {
        val sim = world()
        assertTrue(sim.load("all.lua", "register.object_gate(function(info, world) if info.x < 3 then return false end end)") is ScriptCompilationResult.Success)
        assertEquals("You cannot build that here.", refusal(sim.placeWorldObject("sign", 1, 1, 1)))
        assertTrue(sim.placeWorldObject("sign", 1, 4, 4) is WorldObjectResult.Placed)
        assertTrue(sim.load("bad.lua", """register.object_gate{ kinds = { "wall" } }""") is ScriptCompilationResult.Error)
        assertTrue(sim.load("bad2.lua", """register.object_gate{ kinds = 5, check = function() end }""") is ScriptCompilationResult.Error)
    }

    @Test
    fun `scripts place, read, tag, damage and remove objects through effects`() {
        val sim = world()
        sim.load("builder.lua", """
            register.tick{ every = 1, run = function(world)
              local step = tonumber((world.get_state("step") or { n = "0" }).n)
              if step == 0 then
                world.place_object("wall", 1, 8, 8, "carol", { tier = "2", paid = "yes" })
              elseif step == 1 then
                local near = world.objects_near(1, 8, 8, 1)
                world.set_state("seen", { count = tostring(#near), kind = near[1].kind, owner = near[1].owner_id, tier = near[1].data.tier, hp = tostring(near[1].hp) })
                world.set_object_data(near[1].id, { tier = "3" })
                world.damage_object(near[1].id, 15)
              elseif step == 2 then
                local o = world.objects_near(1, 8, 8, 0)[1]
                world.set_state("after", { tier = o.data.tier, hp = tostring(o.hp), by_id = world.get_object(o.id).kind })
                world.remove_object(o.id, "razed")
              end
              world.set_state("step", { n = tostring(step + 1) })
            end }""")
        repeat(4) { sim.stepTick() }
        assertEquals(mapOf("count" to "1", "kind" to "wall", "owner" to "carol", "tier" to "2", "hp" to "40"), sim.scriptState.getValue("seen").toMap())
        assertEquals(mapOf("tier" to "3", "hp" to "25", "by_id" to "wall"), sim.scriptState.getValue("after").toMap())
        assertNull(sim.worldObjectAt(1, 8, 8), "removed in the last step")
    }

    @Test
    fun `register object_use refuses with a reason or carries out the use with effects`() {
        val sim = world()
        sim.spawnOrUpdatePlayer(com.morgana.domain.entity.CharacterState(
            id = "p", accountId = "a", name = "Pat", position = com.morgana.domain.spatial.WorldPosition.fromTile(1, 2, 2, com.morgana.domain.spatial.Direction.RIGHT)
        ))
        val placed = sim.placeWorldObject("wall", 1, 3, 2, "pat") as WorldObjectResult.Placed
        assertTrue(sim.load("use.lua", """
            register.object_use{ kinds = { "wall" },
              gate = function(player, obj, world) if obj.data.locked == "yes" then return false, "It is locked." end end,
              use = function(player, obj, world) world.set_object_data(obj.id, { used_by = player.id }) end }""") is ScriptCompilationResult.Success)

        sim.playerInteractFacing("p")
        assertEquals("p", sim.worldObject(placed.obj.id)!!.data["used_by"])

        sim.setWorldObjectData(placed.obj.id, mapOf("locked" to "yes"))
        val events = sim.playerInteractFacing("p")
        assertTrue(events.any { it is com.morgana.domain.sim.WorldSimulationEvent.ChatEmitted && it.message == "It is locked." })
        assertEquals(null, sim.worldObject(placed.obj.id)!!.data["used_by"], "the data was replaced by the lock and the use did not run")
        assertTrue(sim.load("bad.lua", "register.object_use{ kinds = { \"wall\" } }") is ScriptCompilationResult.Error)
    }

    @Test
    fun `world water_soil waters soil world objects through the farming system`() {
        val def = MorganaClassic.definition.copy(
            clock = com.morgana.domain.game.ClockDefinition(dayLengthTicks = 200, daysPerSeason = 2, seasons = listOf("Spring")),
            worldObjects = WorldObjectsDefinition(listOf(WorldObjectKind("soil", "Soil", blocksMovement = false))),
            farming = com.morgana.domain.game.FarmingDefinition(soilKind = "soil", wateredForTicks = 50, crops = emptyList())
        )
        val sim = WorldSimulation(SeededRandomSource(1L), game = CompiledGame.compile(def), scripts = LuakScriptRuntime())
        sim.registerMap(MapDefinition(id = 1, name = "Field", width = 20, height = 20))
        val soil = (sim.placeWorldObject("soil", 1, 5, 5, "p") as WorldObjectResult.Placed).obj
        assertTrue(sim.load("sprinkler.lua", """
            register.tick{ every = 1, run = function(world)
              world.water_soil(1, 5, 5, 120)
            end }""") is ScriptCompilationResult.Success)
        sim.stepTick()
        assertEquals("121", sim.worldObject(soil.id)!!.data[com.morgana.domain.game.CropGrowth.KEY_WATERED_UNTIL])
    }

    @Test
    fun `world get_item names the crop an item plants or comes from`() {
        val stages = listOf(com.morgana.domain.game.CropStage(durationTicks = 10), com.morgana.domain.game.CropStage())
        val def = MorganaClassic.definition.copy(
            worldObjects = WorldObjectsDefinition(listOf(WorldObjectKind("soil", "Soil", blocksMovement = false))),
            farming = com.morgana.domain.game.FarmingDefinition(soilKind = "soil", crops = listOf(
                com.morgana.domain.game.CropDefinition(id = "parsnip", seedItemId = 20, produceItemId = 40, stages = stages)
            ))
        )
        val sim = WorldSimulation(SeededRandomSource(1L), game = CompiledGame.compile(def), scripts = LuakScriptRuntime())
        sim.registerMap(MapDefinition(id = 1, name = "Field", width = 20, height = 20))
        for (id in listOf(20, 40, 50)) sim.items[id] = com.morgana.domain.item.ItemDefinition(id = id, name = "Item $id", type = com.morgana.domain.item.ItemType.MATERIAL)
        assertTrue(sim.load("roles.lua", """
            register.tick{ every = 1, run = function(world)
              local seed, crop, other = world.get_item(20), world.get_item(40), world.get_item(50)
              world.set_state("roles", { seed = tostring(seed.seed_of) .. "/" .. tostring(seed.harvest_of),
                crop = tostring(crop.seed_of) .. "/" .. tostring(crop.harvest_of), other = tostring(other.seed_of) .. "/" .. tostring(other.harvest_of) })
            end }""") is ScriptCompilationResult.Success)
        sim.stepTick()
        assertEquals(mapOf("seed" to "parsnip/nil", "crop" to "nil/parsnip", "other" to "nil/nil"), sim.scriptState.getValue("roles").toMap())
    }
}
