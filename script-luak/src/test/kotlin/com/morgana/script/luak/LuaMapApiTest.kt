package com.morgana.script.luak

import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.item.Inventory
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemType
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapNpcSpawnSlot
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.script.ScriptCompilationResult
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** The per-map Lua API a zoned reset plugin needs: who is on a map, what lives there, send people away, clear and refill it. */
class LuaMapApiTest {
    private fun world(): WorldSimulation {
        val sim = WorldSimulation(SeededRandomSource(1L), game = CompiledGame.compile(MorganaClassic.definition), scripts = LuakScriptRuntime())
        sim.npcs[1] = NpcDefinition(id = 1, name = "Wolf", behavior = NpcBehavior.PASSIVE)
        sim.npcs[2] = NpcDefinition(id = 2, name = "Boar", behavior = NpcBehavior.PASSIVE)
        sim.registerMap(MapDefinition(id = 1, name = "Hub", width = 20, height = 20))
        sim.registerMap(
            MapDefinition(
                id = 2, name = "Wilds", width = 20, height = 20,
                npcSpawns = listOf(MapNpcSpawnSlot(0, 1, 5, 5), MapNpcSpawnSlot(1, 1, 7, 5), MapNpcSpawnSlot(2, 2, 9, 5))
            ).withCell(3, 3, MapCell(attribute = TileAttribute.ResourceNode(1)))
        )
        for ((id, x) in listOf("a" to 4, "b" to 6)) {
            sim.spawnOrUpdatePlayer(CharacterState(id = id, accountId = "acc-$id", name = id.uppercase(), position = WorldPosition.fromTile(2, x, 10, Direction.DOWN)))
        }
        sim.spawnOrUpdatePlayer(CharacterState(id = "c", accountId = "acc-c", name = "C", position = WorldPosition.fromTile(1, 2, 2, Direction.DOWN)))
        return sim
    }

    private fun WorldSimulation.load(name: String, source: String) = scripts.loadModule(name, source, asScriptWorldView())

    @Test
    fun `a plugin can list a map, send its people away, clear it and refill it`() {
        val sim = world()
        assertTrue(sim.load("zone.lua", """
            register.tick{ every = 1, run = function(world)
              local step = tonumber((world.get_state("step") or { n = "0" }).n)
              if step == 0 then
                local people, beasts = world.players_on_map(2), world.npcs_on_map(2)
                world.set_state("seen", { players = tostring(#people), npcs = tostring(#beasts), first = people[1].name, kind = beasts[1].name })
                for _, p in ipairs(people) do world.warp_player(p.id, 1, 10, 10) end
                world.despawn_npcs(2, 1)
              elseif step == 1 then
                world.set_state("after_despawn", { npcs = tostring(#world.npcs_on_map(2)), left = world.npcs_on_map(2)[1].name, hub = tostring(#world.players_on_map(1)) })
                world.reset_map(2)
              elseif step == 2 then
                world.set_state("after_reset", { npcs = tostring(#world.npcs_on_map(2)) })
              end
              world.set_state("step", { n = tostring(step + 1) })
            end }""") is ScriptCompilationResult.Success)

        val events = mutableListOf<WorldSimulationEvent>()
        repeat(4) { events += sim.stepTick() }
        assertEquals(mapOf("players" to "2", "npcs" to "3", "first" to "A", "kind" to "Wolf"), sim.scriptState.getValue("seen").toMap())
        assertEquals(mapOf("npcs" to "1", "left" to "Boar", "hub" to "3"), sim.scriptState.getValue("after_despawn").toMap())
        assertEquals(mapOf("npcs" to "3"), sim.scriptState.getValue("after_reset").toMap())
        assertEquals(2, events.count { it is WorldSimulationEvent.MapRuntimeReset }, "clients are told when a map is cleared or reset")
    }

    @Test
    fun `a reset puts wounded monsters and used nodes back`() {
        val sim = world()
        val life = sim.game.lifeVitalId
        val wolf = sim.mapNpcs.getValue(2).first { it.spawnSlotIndex == 0 }
        sim.mapNpcs.getValue(2)[sim.mapNpcs.getValue(2).indexOf(wolf)] = wolf.copy(vitals = wolf.vitals + (life to wolf.vitals.getValue(life).copy(cur = 0)), tileX = 15)
        assertTrue(sim.resetMapRuntime(2))
        val fresh = sim.mapNpcs.getValue(2).first { it.spawnSlotIndex == 0 }
        assertEquals(fresh.vitals.getValue(life).max, fresh.vitals.getValue(life).cur)
        assertEquals(5, fresh.tileX)
        assertTrue(!sim.resetMapRuntime(99), "no such map")
    }

    @Test
    fun `a plugin can see each piece's quality and take one certain piece`() {
        val sim = world()
        val armor = com.morgana.domain.item.ItemStack(7, 1)
        val slots = List(20) { i ->
            when (i) {
                2 -> armor.copy(plus = 3, rolls = com.morgana.domain.item.ItemRolls("rare"))
                4 -> armor
                else -> null
            }
        }
        sim.players["a"] = sim.players.getValue("a").copy(inventory = Inventory(maxSlots = slots.size, slots = slots))
        assertTrue(sim.load("salvage.lua", """
            register.tick{ every = 1, run = function(world)
              if world.get_state("done") then return end
              local out = {}
              for _, s in ipairs(world.bag("a")) do out["s" .. s.slot] = s.plus .. s.rarity end
              world.set_state("done", out)
              world.remove_item("a", 7, 1, 5)
              world.remove_item("a", 7, 1, 1)
              world.remove_item("a", 8, 1, 3)
            end }""") is ScriptCompilationResult.Success)
        sim.stepTick()
        assertEquals(mapOf("s3" to "3rare", "s5" to "0"), sim.scriptState.getValue("done").toMap())
        val left = sim.players.getValue("a").inventory.slots
        assertEquals(3, left[2]?.plus, "the better piece stays; an empty slot or another item takes nothing")
        assertEquals(null, left[4])
    }

    @Test
    fun `a plugin can count what a player carries before it charges for it`() {
        val sim = world()
        val plank = ItemDefinition(id = 7, name = "Plank", type = ItemType.MATERIAL, stackable = true, maxStack = 99)
        sim.items[7] = plank
        sim.players["a"] = sim.players.getValue("a").copy(inventory = Inventory().addItem(plank, 5).updatedInventory)
        assertTrue(sim.load("count.lua", """
            register.tick{ every = 1, run = function(world)
              world.set_state("counts", { has = tostring(world.item_count("a", 7)), none = tostring(world.item_count("b", 7)), ghost = tostring(world.item_count("nobody", 7)), other = tostring(world.item_count("a", 8)) })
            end }""") is ScriptCompilationResult.Success)
        sim.stepTick()
        assertEquals(mapOf("has" to "5", "none" to "0", "ghost" to "0", "other" to "0"), sim.scriptState.getValue("counts").toMap())
    }

    @Test
    fun `get_item reads a definition and bag lists the filled slots`() {
        val sim = world()
        val plank = ItemDefinition(id = 7, name = "Plank", description = "Sawn wood.", type = ItemType.MATERIAL, stackable = true, maxStack = 99, price = 12, iconId = 70)
        val rope = ItemDefinition(id = 8, name = "Rope", type = ItemType.MATERIAL, stackable = true, maxStack = 99)
        sim.items[7] = plank
        sim.items[8] = rope
        val bag = Inventory().addItem(plank, 5).updatedInventory.addItem(rope, 2).updatedInventory
        sim.players["a"] = sim.players.getValue("a").copy(inventory = bag)
        assertTrue(sim.load("items.lua", """
            register.tick{ every = 1, run = function(world)
              local item = world.get_item(7)
              local slots = world.bag("a")
              world.set_state("item", { name = item.name, description = item.description, type = item.type, price = item.price,
                stackable = tostring(item.stackable), max_stack = item.max_stack, icon = item.icon_id, missing = tostring(world.get_item(99) == nil) })
              world.set_state("bag", { n = #slots, first = slots[1].slot .. ":" .. slots[1].item_id .. "x" .. slots[1].amount,
                second = slots[2].slot .. ":" .. slots[2].item_id .. "x" .. slots[2].amount, nobody = #world.bag("nobody"), empty = #world.bag("b") })
            end }""") is ScriptCompilationResult.Success)
        sim.stepTick()
        assertEquals(
            mapOf("name" to "Plank", "description" to "Sawn wood.", "type" to "MATERIAL", "price" to "12", "stackable" to "true", "max_stack" to "99", "icon" to "70", "missing" to "true"),
            sim.scriptState.getValue("item").toMap()
        )
        assertEquals(mapOf("n" to "2", "first" to "1:7x5", "second" to "2:8x2", "nobody" to "0", "empty" to "0"), sim.scriptState.getValue("bag").toMap())
    }
}
