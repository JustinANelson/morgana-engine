package com.morgana.domain

import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.game.ClockDefinition
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.GameDefinitionValidator
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.NpcRoutine
import com.morgana.domain.game.NpcSchedulesDefinition
import com.morgana.domain.game.NpcStop
import com.morgana.domain.game.RelationshipsDefinition
import com.morgana.domain.game.VillagerDefinition
import com.morgana.domain.item.Inventory
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemType
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapNpcSpawnSlot
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.replay.StateHasher
import com.morgana.domain.sim.ModuleFlags
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.ContentValidator
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** Villager schedules (`npcSchedules`) and friendship (`relationships`). */
class VillagerSystemsTest {
    // One tick is one minute: a 1440-tick day starting at midnight, 7-day seasons.
    private val clock = ClockDefinition(dayLengthTicks = 1440, daysPerSeason = 7, seasons = listOf("Spring", "Summer"), startTimePermille = 0)

    private val fisher = NpcDefinition(id = 7, name = "Wren", behavior = NpcBehavior.FRIENDLY_ROAM, moveSpeedTicks = 1, chatGreeting = "Fish are biting.")
    private val baker = NpcDefinition(id = 8, name = "Hazel", behavior = NpcBehavior.FRIENDLY_ROAM, moveSpeedTicks = 100_000, chatGreeting = "Fresh bread!")
    private val stranger = NpcDefinition(id = 9, name = "Traveller", behavior = NpcBehavior.FRIENDLY_ROAM, moveSpeedTicks = 100_000, chatGreeting = "Hello.")

    private val routine = NpcRoutine(
        npcId = 7, stops = listOf(NpcStop("00:00", 1, 2, 4), NpcStop("06:00", 2, 6, 4, Direction.DOWN))
    )
    private val schedules = NpcSchedulesDefinition(routines = listOf(routine), stuckTicks = 20)

    private val pie = ItemDefinition(id = 50, name = "Pie", type = ItemType.MATERIAL, stackable = true, maxStack = 99)
    private val rock = ItemDefinition(id = 51, name = "Rock", type = ItemType.MATERIAL, stackable = true, maxStack = 99)
    private val bread = ItemDefinition(id = 52, name = "Bread", type = ItemType.MATERIAL, stackable = true, maxStack = 99)
    private val relationships = RelationshipsDefinition(
        villagers = listOf(VillagerDefinition(npcId = 8, loved = listOf(50), hated = listOf(51), birthdaySeason = "Summer", birthdayDay = 3)),
        pointsPerHeart = 100, maxHearts = 5, talkPoints = 20, giftsPerDay = 1, giftsPerWeek = 2
    )

    private fun townMap() = MapDefinition(id = 1, name = "Town", width = 12, height = 8)
        .withCell(11, 4, MapCell(attribute = TileAttribute.Warp(2, 1, 4)))
    private fun farmMap() = MapDefinition(id = 2, name = "Farm", width = 12, height = 8)
        .withCell(0, 4, MapCell(attribute = TileAttribute.Warp(1, 10, 4)))

    private fun sim(modules: ModuleFlags = ModuleFlags(), sched: NpcSchedulesDefinition? = schedules): WorldSimulation {
        val def = MorganaClassic.definition.copy(clock = clock, npcSchedules = sched, relationships = relationships)
        val s = WorldSimulation(SeededRandomSource(3L), game = CompiledGame.compile(def))
        s.modules = modules
        listOf(fisher, baker, stranger).forEach { s.npcs[it.id] = it }
        listOf(pie, rock, bread).forEach { s.items[it.id] = it }
        s.registerMap(townMap().copy(npcSpawns = listOf(MapNpcSpawnSlot(0, 8, 5, 1), MapNpcSpawnSlot(1, 9, 9, 1))))
        s.registerMap(farmMap())
        return s
    }

    private fun WorldSimulation.at(tick: Long) { worldEpochTicks = tick - currentTick }
    private fun WorldSimulation.wren(): MapNpcInstance? = mapNpcs.values.flatten().firstOrNull { it.npcId == 7 }
    private fun WorldSimulation.ticks(n: Int) = repeat(n) { stepTick() }
    private fun List<WorldSimulationEvent>.said(text: String) = any { it is WorldSimulationEvent.ChatEmitted && it.message.contains(text) }

    private fun WorldSimulation.addPlayer(x: Int, y: Int, facing: Direction = Direction.UP): CharacterState {
        var bag = Inventory().addItem(pie, 5).updatedInventory.addItem(rock, 2).updatedInventory.addItem(bread, 2).updatedInventory
        val p = CharacterState(id = "p", accountId = "a", name = "Pat", position = WorldPosition.fromTile(1, x, y, facing), inventory = bag)
        spawnOrUpdatePlayer(p)
        return p
    }

    private fun WorldSimulation.points(npcId: Int = 8): Int = players.getValue("p").friendships[npcId]?.points ?: 0

    // ---- schedules ------------------------------------------------------------------------------------------------------------

    @Test
    fun `a scheduled NPC is placed at the stop in force and the stop is found by the clock`() {
        assertEquals(1, routine.stopAt(0)!!.mapId)
        assertEquals(1, routine.stopAt(359)!!.mapId)
        assertEquals(2, routine.stopAt(360)!!.mapId)
        assertEquals(2, NpcRoutine(7, listOf(NpcStop("06:00", 1, 0, 0), NpcStop("20:00", 2, 0, 0))).stopAt(120)!!.mapId, "before the first stop is the day's last")
        assertEquals(-1, NpcStop("25:00", 1, 0, 0).minuteOfDay)

        val s = sim()
        s.at(60)
        s.stepTick()
        val w = s.wren()!!
        assertEquals("villager-7", w.instanceId)
        assertEquals(Triple(1, 2, 4), Triple(w.mapId, w.tileX, w.tileY))
    }

    @Test
    fun `at its next stop's time it walks across the map, through the warp and to the stop, then faces the way it should`() {
        val s = sim()
        s.at(350)
        s.ticks(2)
        assertEquals(1, s.wren()!!.mapId)
        s.ticks(60)
        val w = s.wren()!!
        assertEquals(Triple(2, 6, 4), Triple(w.mapId, w.tileX, w.tileY), "on the farm at its stop")
        assertEquals(Direction.DOWN, w.direction)
        assertEquals(1, s.mapNpcs.values.flatten().count { it.npcId == 7 }, "one copy only")
        // It stays put (the kernel's wandering leaves it alone).
        repeat(200) {
            s.stepTick()
            val now = s.wren()!!
            assertEquals(6 to 4, now.tileX to now.tileY)
        }
    }

    @Test
    fun `someone in the way holds it back, then it walks through after stuckTicks`() {
        val s = sim()
        s.at(400)
        s.ticks(5)
        s.ticks(40)
        assertEquals(Triple(2, 6, 4), s.wren()!!.let { Triple(it.mapId, it.tileX, it.tileY) })
        // Back to town at midnight; a player stands on the path at (7, 4) of the town.
        val p = CharacterState(id = "p", accountId = "a", name = "Pat", position = WorldPosition.fromTile(1, 7, 4, Direction.LEFT))
        s.spawnOrUpdatePlayer(p)
        s.at(1440)
        s.ticks(9) // 5 steps to the warp, the crossing, then (10,4), (9,4), (8,4)
        assertEquals(Triple(1, 8, 4), s.wren()!!.let { Triple(it.mapId, it.tileX, it.tileY) }, "waiting behind the player")
        s.ticks(10)
        assertEquals(8 to 4, s.wren()!!.let { it.tileX to it.tileY }, "still waiting")
        s.ticks(40)
        assertEquals(Triple(1, 2, 4), s.wren()!!.let { Triple(it.mapId, it.tileX, it.tileY) }, "walked through and home")
    }

    @Test
    fun `switched off, no scheduled NPC appears, and replays of the walk are identical`() {
        val off = sim(ModuleFlags(disabled = setOf(OptionalModule.NPC_SCHEDULES)))
        off.ticks(5)
        assertNull(off.wren())

        fun run(): String {
            val s = sim()
            s.at(340)
            s.ticks(80)
            return StateHasher.hash(s)
        }
        assertEquals(run(), run())
    }

    @Test
    fun `validation catches bad routines and a scheduled NPC also spawned by a map`() {
        val bad = MorganaClassic.definition.copy(
            clock = clock,
            npcSchedules = NpcSchedulesDefinition(routines = listOf(NpcRoutine(7, listOf(NpcStop("7am", 1, 1, 1), NpcStop("7am", 1, 1, 1)), seasons = listOf("Monsoon"), weekdays = listOf(9))))
        )
        val errors = GameDefinitionValidator.validate(bad).joinToString()
        assertTrue("not a 24-hour time" in errors, errors)
        assertTrue("same time" in errors, errors)
        assertTrue("Monsoon" in errors, errors)
        assertTrue("weekdays" in errors, errors)
        assertTrue("needs a clock" in GameDefinitionValidator.validate(bad.copy(clock = null)).joinToString())

        val game = MorganaClassic.definition.copy(clock = clock, npcSchedules = schedules.copy(routines = schedules.routines + NpcRoutine(8, listOf(NpcStop("01:00", 3, 1, 1)))), relationships = relationships.copy(villagers = relationships.villagers + VillagerDefinition(99, loved = listOf(77))))
        val catalog = ContentCatalog(
            npcs = mapOf(7 to fisher, 8 to baker),
            items = mapOf(50 to pie, 51 to rock),
            maps = mapOf(1 to townMap().copy(npcSpawns = listOf(MapNpcSpawnSlot(0, 7, 1, 1))), 2 to farmMap())
        )
        val report = ContentValidator.validate(catalog, game).issues.joinToString { it.message }
        assertTrue("must not also be spawned by map 1" in report, report)
        assertTrue("map 3, which does not exist" in report, report)
        assertTrue("Villager 99 is not an NPC" in report, report)
        assertTrue("item 77, which does not exist" in report, report)
    }

    // ---- relationships --------------------------------------------------------------------------------------------------------

    @Test
    fun `the day's first talk earns points, a second talk that day does not, and the greeting still follows`() {
        val s = sim(sched = null)
        s.addPlayer(5, 2, Direction.UP)
        val first = s.playerInteractFacing("p")
        assertEquals(20, s.points())
        assertTrue(first.said("Fresh bread!"), "the talk is not taken over")
        s.playerInteractFacing("p")
        assertEquals(20, s.points(), "once a day")
        s.at(s.effectiveWorldTick() + 1440)
        s.playerInteractFacing("p")
        assertEquals(40, s.points(), "the next day counts again")
    }

    @Test
    fun `a stranger who is not a villager earns nothing, and nothing counts when the system is off`() {
        val s = sim(sched = null)
        s.addPlayer(9, 2, Direction.UP)
        s.playerInteractFacing("p")
        assertTrue(s.players.getValue("p").friendships.isEmpty())

        val off = sim(ModuleFlags(disabled = setOf(OptionalModule.RELATIONSHIPS)), sched = null)
        off.addPlayer(5, 2, Direction.UP)
        off.playerInteractFacing("p")
        assertFalse(off.giveGift("p", 8, 50))
        assertTrue(off.players.getValue("p").friendships.isEmpty())
    }

    @Test
    fun `gifts earn the points of the villager's taste, within the day's and week's limits, and hearts are announced`() {
        val s = sim(sched = null)
        s.addPlayer(5, 2)
        s.at(1440L * 7 * 0 + 600) // Spring 1
        val out = mutableListOf<WorldSimulationEvent>()
        assertTrue(s.giveGift("p", 8, 50, out))
        assertEquals(80, s.points())
        assertEquals(4, s.players.getValue("p").inventory.slots.filterNotNull().filter { it.itemId == 50 }.sumOf { it.amount }, "the gift is taken")
        assertFalse(s.giveGift("p", 8, 50), "one gift a day")

        s.at(1440L + 600)
        val second = mutableListOf<WorldSimulationEvent>()
        assertTrue(s.giveGift("p", 8, 52, second))
        assertEquals(100, s.points(), "neutral: 20")
        assertTrue(second.said("grew to 1 heart"))

        s.at(1440L * 2 + 600)
        assertFalse(s.giveGift("p", 8, 51), "two gifts a week")
        s.at(1440L * 7 + 600) // a new week
        assertTrue(s.giveGift("p", 8, 51))
        assertEquals(60, s.points(), "hated: -40")
        assertFalse(s.giveGift("p", 9, 50), "not a villager")
    }

    @Test
    fun `a gift on the villager's birthday counts several times, and points stay within the hearts`() {
        val s = sim(sched = null)
        s.addPlayer(5, 2)
        s.at(1440L * 9 + 600) // Summer 3
        assertTrue(s.giveGift("p", 8, 50))
        assertEquals(500, s.points(), "80 x 8 = 640, capped at 5 hearts of 100")
        assertTrue(s.addFriendship("p", 8, -900))
        assertEquals(0, s.points(), "never below zero")
        assertFalse(s.addFriendship("p", 9, 10))
    }

    @Test
    fun `a farmer carrying a hoe still talks to the villager in front, and off the farm maps the hoe stays quiet`() {
        val soil = com.morgana.domain.game.WorldObjectKind("soil", "Soil", blocksMovement = false)
        val hoe = ItemDefinition(id = 60, name = "Hoe", type = ItemType.MATERIAL)
        val def = MorganaClassic.definition.copy(
            clock = clock, relationships = relationships,
            worldObjects = com.morgana.domain.game.WorldObjectsDefinition(listOf(soil)),
            farming = com.morgana.domain.game.FarmingDefinition(soilKind = "soil", tillToolItemIds = listOf(60), tillableMapIds = listOf(2))
        )
        val s = WorldSimulation(SeededRandomSource(3L), game = CompiledGame.compile(def))
        listOf(baker, stranger).forEach { s.npcs[it.id] = it }
        s.items[60] = hoe
        s.registerMap(townMap().copy(npcSpawns = listOf(MapNpcSpawnSlot(0, 8, 5, 1))))
        s.registerMap(farmMap().copy(npcSpawns = listOf(MapNpcSpawnSlot(0, 9, 5, 1))))
        s.spawnOrUpdatePlayer(CharacterState(id = "p", accountId = "a", name = "Pat", position = WorldPosition.fromTile(1, 5, 2, Direction.UP), inventory = Inventory().addItem(hoe, 1).updatedInventory))
        val talk = s.playerInteractFacing("p")
        assertTrue(talk.said("Fresh bread!"), "talked to, not tilled")
        assertEquals(20, s.points())
        // Facing bare ground in town (no farm here) with a villager two tiles off: the hoe stays out of it and the villager answers.
        s.spawnOrUpdatePlayer(s.players.getValue("p").copy(position = WorldPosition.fromTile(1, 5, 3, Direction.DOWN)))
        val nearby = s.playerInteractFacing("p")
        assertFalse(nearby.said("cannot be tilled"))
        assertTrue(nearby.said("Fresh bread!"))
        // On the farm map, a person in front is still talked to rather than tilled under.
        s.spawnOrUpdatePlayer(s.players.getValue("p").copy(position = WorldPosition.fromTile(2, 5, 2, Direction.UP)))
        assertTrue(s.playerInteractFacing("p").said("Hello."))
        assertNull(s.worldObjectAt(2, 5, 1))
    }
}
