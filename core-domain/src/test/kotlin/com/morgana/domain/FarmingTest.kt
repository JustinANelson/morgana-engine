package com.morgana.domain

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.WorldObject
import com.morgana.domain.game.ClaimKindDefinition
import com.morgana.domain.game.ClaimLevel
import com.morgana.domain.game.ClockDefinition
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.CropDefinition
import com.morgana.domain.game.CropGrowth
import com.morgana.domain.game.CropStage
import com.morgana.domain.game.FarmingDefinition
import com.morgana.domain.game.GameDefinition
import com.morgana.domain.game.GameDefinitionValidator
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.OutOfSeason
import com.morgana.domain.game.TerritoryDefinition
import com.morgana.domain.game.WorldClock
import com.morgana.domain.game.WorldObjectKind
import com.morgana.domain.game.WorldObjectsDefinition
import com.morgana.domain.item.Inventory
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemType
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.TilePlacement
import com.morgana.domain.map.TileProperties
import com.morgana.domain.map.TilesetDefinition
import com.morgana.domain.replay.InputRecorder
import com.morgana.domain.replay.ReplayPlayer
import com.morgana.domain.replay.SimInput
import com.morgana.domain.replay.StateHasher
import com.morgana.domain.sim.ModuleFlags
import com.morgana.domain.sim.promoteLifeskillGrandmaster
import com.morgana.domain.sim.unlockLifeskillBranch
import com.morgana.domain.sim.OptionalModule
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.systems.WorldObjectResult
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.ContentValidator
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNotNull
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** Farming (ADR 0019): soil is a world object, a crop lives in its data, and growth is derived from the tick. */
class FarmingTest {
    // A 200-tick day, 2 days a season: Spring is ticks [-50, 350), Summer [350, 750) and so on (the day starts at 25%, tick 0 = 06:00).
    private val clock = ClockDefinition(dayLengthTicks = 200, daysPerSeason = 2, seasons = listOf("Spring", "Summer"), startTimePermille = 250)
    private val soilKind = WorldObjectKind("soil", "Tilled soil", blocksMovement = false)
    private val lot = WorldObjectKind("lot", "Homestead deed")

    private val parsnip = CropDefinition(
        id = "parsnip", name = "Parsnip", seedItemId = 32, produceItemId = 33, minYield = 1, maxYield = 1,
        stages = listOf(CropStage("Seed", 100, 5, 0, 0), CropStage("Sprout", 100, 5, 1, 0), CropStage("Ripe", 0, 5, 2, 0)),
        waterGrowthPercent = 200, xpReward = 7
    )
    private val berry = CropDefinition(
        id = "berry", name = "Berry", seedItemId = 34, produceItemId = 35, minYield = 2, maxYield = 2,
        stages = listOf(CropStage("Bush", 100), CropStage("Flowers", 100), CropStage("Berries")),
        seasons = listOf("Spring"), regrowToStage = 1
    )
    private val farming = FarmingDefinition(soilKind = "soil", tillToolItemIds = listOf(30), waterToolItemIds = listOf(31), wateredForTicks = 50, crops = listOf(parsnip, berry))

    private val hoe = ItemDefinition(id = 30, name = "Hoe", type = ItemType.MATERIAL)
    private val can = ItemDefinition(id = 31, name = "Watering can", type = ItemType.MATERIAL)
    private val seed = ItemDefinition(id = 32, name = "Parsnip seeds", type = ItemType.MATERIAL, stackable = true, maxStack = 99)
    private val produce = ItemDefinition(id = 33, name = "Parsnip", type = ItemType.MATERIAL, stackable = true, maxStack = 99)
    private val berrySeed = ItemDefinition(id = 34, name = "Berry seeds", type = ItemType.MATERIAL, stackable = true, maxStack = 99)
    private val berries = ItemDefinition(id = 35, name = "Berries", type = ItemType.MATERIAL, stackable = true, maxStack = 99)

    private fun definition(f: FarmingDefinition = farming, territory: TerritoryDefinition? = null): GameDefinition =
        MorganaClassic.definition.copy(clock = clock, worldObjects = WorldObjectsDefinition(listOf(soilKind, lot)), farming = f, territory = territory)

    private fun sim(f: FarmingDefinition = farming, modules: ModuleFlags = ModuleFlags(), territory: TerritoryDefinition? = null): WorldSimulation {
        val s = WorldSimulation(SeededRandomSource(5L), game = CompiledGame.compile(definition(f, territory)))
        s.modules = modules
        listOf(hoe, can, seed, produce, berrySeed, berries).forEach { s.items[it.id] = it }
        s.registerMap(
            MapDefinition(id = 1, name = "Field", width = 12, height = 12)
                .withCell(5, 2, MapCell(attribute = TileAttribute.Blocked))
        )
        s.spawnOrUpdatePlayer(player("p", "Pat", 2, 2, hoe, can))
        return s
    }

    private fun player(id: String, name: String, x: Int, y: Int, vararg tools: ItemDefinition): CharacterState {
        var bag = Inventory().addItem(seed, 5).updatedInventory.addItem(berrySeed, 2).updatedInventory
        tools.forEach { bag = bag.addItem(it, 1).updatedInventory }
        return CharacterState(id = id, accountId = "a-$id", name = name, position = WorldPosition.fromTile(1, x, y, Direction.RIGHT), inventory = bag)
    }

    private fun WorldSimulation.at(tick: Long) { worldEpochTicks = tick - currentTick }
    private fun WorldSimulation.soil(x: Int = 3, y: Int = 2, mapId: Int = 1): WorldObject? = worldObjectAt(mapId, x, y)
    private fun WorldSimulation.sow(who: String = "p", itemId: Int = 32): List<WorldSimulationEvent> =
        useInventorySlot(who, players.getValue(who).inventory.slots.indexOfFirst { it?.itemId == itemId })
    private fun WorldSimulation.count(who: String, itemId: Int): Int = players.getValue(who).inventory.slots.filterNotNull().filter { it.itemId == itemId }.sumOf { it.amount }
    private fun List<WorldSimulationEvent>.said(text: String) = any { it is WorldSimulationEvent.ChatEmitted && it.message.contains(text) }

    // ---- growth, pure ---------------------------------------------------------------------------------------------------------

    @Test
    fun `stages begin on ticks worked out once, and watering speeds the watered part`() {
        val c = WorldClock(clock)
        val planted = CropGrowth.plant(parsnip, emptyMap(), 0L, c)
        assertEquals(listOf(0L, 100L, 200L), CropGrowth.stageStarts(planted), "100 ticks a stage, unwatered")
        assertEquals(1, CropGrowth.state(parsnip, planted, 150L).stage)
        assertTrue(CropGrowth.state(parsnip, planted, 200L).ripe)

        // Watered at 40 for 50 ticks at 200%: 40 + 50*2 = 140 points-ticks by 90, then 1 a tick: stage 1 at 70, ripe at 150.
        val watered = CropGrowth.water(parsnip, planted, 40L, 50L, c)
        assertEquals(listOf(40L, 70L, 150L), CropGrowth.stageStarts(watered))
        assertEquals(4000L, CropGrowth.pointsAt(parsnip, watered, 40L))
        assertEquals(14000L, CropGrowth.pointsAt(parsnip, watered, 90L))
        assertTrue(CropGrowth.state(parsnip, watered, 60L).wateredNow)
        assertFalse(CropGrowth.state(parsnip, watered, 90L).wateredNow)
    }

    @Test
    fun `a crop that needs water stops when dry and withers if left too long`() {
        val thirsty = parsnip.copy(needsWater = true, waterGrowthPercent = 100, witherAfterTicks = 120)
        val c = WorldClock(clock)
        val planted = CropGrowth.plant(thirsty, emptyMap(), 0L, c)
        assertEquals(listOf(0L), CropGrowth.stageStarts(planted), "dry, it never reaches stage 1")
        assertEquals(120L, planted[CropGrowth.KEY_WITHER_AT]?.toLong())
        assertNull(CropGrowth.state(thirsty, planted, 119L).nextStageTick)
        assertTrue(CropGrowth.state(thirsty, planted, 120L).withered)

        val watered = CropGrowth.water(thirsty, planted, 100L, 300L, c)
        assertEquals(listOf(100L, 200L, 300L), CropGrowth.stageStarts(watered))
        assertNull(watered[CropGrowth.KEY_WITHER_AT], "it ripens (300) while still watered (until 400)")
        val shortDrink = CropGrowth.water(thirsty, planted, 100L, 50L, c)
        assertEquals(270L, shortDrink[CropGrowth.KEY_WITHER_AT]?.toLong(), "dry from 150: withers 120 ticks later, before it could ripen")
    }

    @Test
    fun `seasons wither a crop when one it does not grow in begins, and the clock knows where seasons start`() {
        val c = WorldClock(clock)
        assertEquals(-50L, c.seasonStartTick(0L))
        assertEquals(350L, c.seasonStartTick(350L))
        assertEquals(400L, c.seasonLengthTicks)
        assertEquals(350L, CropGrowth.seasonWither(berry, 10L, c), "Spring ends at 350")
        assertEquals(400L, CropGrowth.seasonWither(berry, 400L, c), "planted in Summer: withered at once")
        assertNull(CropGrowth.seasonWither(berry.copy(outOfSeason = OutOfSeason.IGNORE), 10L, c))
        assertNull(CropGrowth.seasonWither(berry, 10L, null), "no clock, no seasons")
        assertTrue(CropGrowth.inSeason(berry, 349L, c))
        assertFalse(CropGrowth.inSeason(berry, 350L, c))
    }

    // ---- the definition ---------------------------------------------------------------------------------------------------------

    @Test
    fun `the farming section is validated with a pointer for each field`() {
        fun pointers(f: FarmingDefinition, d: GameDefinition = definition(f)) = GameDefinitionValidator.validate(d).map { it.pointer }
        assertTrue(GameDefinitionValidator.validate(definition()).isEmpty())
        assertTrue("/farming/soilKind" in pointers(farming.copy(soilKind = "mud")), "unknown kind")
        assertTrue("/farming/soilKind" in pointers(farming.copy(soilKind = "lot"), definition().copy(worldObjects = WorldObjectsDefinition(listOf(soilKind, lot.copy(blocksMovement = true))), farming = farming.copy(soilKind = "lot"))), "a blocking kind")
        assertTrue("/farming/crops/1/id" in pointers(farming.copy(crops = listOf(parsnip, parsnip.copy(seedItemId = 99)))))
        assertTrue("/farming/crops/1/seedItemId" in pointers(farming.copy(crops = listOf(parsnip, berry.copy(seedItemId = 32)))))
        assertTrue("/farming/crops/0/stages" in pointers(farming.copy(crops = listOf(parsnip.copy(stages = parsnip.stages.take(1))))))
        assertTrue("/farming/crops/0/stages/0/durationTicks" in pointers(farming.copy(crops = listOf(parsnip.copy(stages = listOf(CropStage(durationTicks = 0), CropStage()))))))
        assertTrue("/farming/crops/0/seasons" in pointers(farming.copy(crops = listOf(parsnip.copy(seasons = listOf("Monsoon"))))))
        assertTrue("/farming/crops/0/regrowToStage" in pointers(farming.copy(crops = listOf(parsnip.copy(regrowToStage = 2)))))
        assertTrue("/farming/crops/0/minYield" in pointers(farming.copy(crops = listOf(parsnip.copy(minYield = 3, maxYield = 2)))))
        assertTrue("/farming/crops/0/waterGrowthPercent" in pointers(farming.copy(crops = listOf(parsnip.copy(waterGrowthPercent = 0)))))
    }

    @Test
    fun `content validation checks the items farming names`() {
        val catalog = ContentCatalog(items = listOf(hoe, can, seed, produce, berrySeed).associateBy { it.id })
        val issues = ContentValidator.validate(catalog, definition()).issues
        assertTrue(issues.any { it.pointer == "/farming/crops/1/produceItemId" }, "berries (35) do not exist: $issues")
        assertEquals(1, issues.size, "$issues")
        val sword = ItemDefinition(id = 32, name = "Sword seed", type = ItemType.WEAPON)
        val withSword = ContentValidator.validate(catalog.copy(items = catalog.items + (32 to sword) + (35 to berries)), definition()).issues
        assertTrue(withSword.any { it.pointer == "/farming/crops/0/seedItemId" && it.code == "invalid_value" }, "a seed that equips: $withSword")
    }

    // ---- tilling, sowing, watering, harvesting ------------------------------------------------------------------------------------

    @Test
    fun `till, sow, water and harvest a crop with the usual inputs`() {
        val s = sim()
        s.at(0L)
        s.playerInteractFacing("p")
        val soil = s.soil()
        assertNotNull(soil)
        assertEquals("soil", soil!!.kind)
        assertEquals("p", soil.ownerCharacterId)

        // Interacting again waters the empty soil; a seed sown now starts watered.
        s.playerInteractFacing("p")
        assertEquals("50", s.soil()!!.data[CropGrowth.KEY_WATERED_UNTIL])
        s.sow()
        assertEquals(4, s.count("p", 32), "one seed used")
        assertEquals("parsnip", s.soil()!!.data[CropGrowth.KEY_CROP])
        assertEquals(listOf(0L, 50L, 150L), CropGrowth.stageStarts(s.soil()!!.data), "watered for its first 50 ticks")

        assertTrue(s.playerInteractFacing("p").said("Parsnip: Seed (1 of 3), watered"), "watered already: it reports instead")
        s.at(60L)
        assertTrue(s.sow().said("Something is already growing there."))
        s.playerInteractFacing("p")
        assertEquals(listOf(60L, 60L, 105L), CropGrowth.stageStarts(s.soil()!!.data), "watered again at 60: 11000 points, 9000 more at 200%")

        s.at(110L)
        val events = s.playerInteractFacing("p")
        assertEquals(1, s.count("p", 33), "harvested a parsnip")
        assertTrue(events.any { it is WorldSimulationEvent.FloatingTextEmitted && it.text == "+1 Parsnip" })
        assertNull(s.soil()!!.data[CropGrowth.KEY_CROP], "it does not regrow: the soil is empty")
        assertNotNull(s.soil(), "the soil stays")
    }

    @Test
    fun `seeds go in tilled soil only, in season, and the ground must be tillable`() {
        val s = sim()
        assertTrue(s.sow().said("Sow seeds in tilled soil."))
        s.spawnOrUpdatePlayer(s.players.getValue("p").copy(position = WorldPosition.fromTile(1, 4, 2, Direction.RIGHT)))
        assertTrue(s.playerInteractFacing("p").said("cannot be tilled"), "a blocked tile")
        assertNull(s.soil(5, 2))

        s.spawnOrUpdatePlayer(s.players.getValue("p").copy(position = WorldPosition.fromTile(1, 2, 2, Direction.RIGHT)))
        s.at(400L) // Summer
        s.playerInteractFacing("p")
        assertTrue(s.sow(itemId = 34).said("Berry can only be planted in Spring."))
        assertEquals(2, s.count("p", 34))
    }

    @Test
    fun `tillable tags and maps limit where a hoe works, and without a hoe interacting falls through`() {
        val tagged = farming.copy(tillableTileTags = listOf("soil"), tillableMapIds = listOf(1))
        val s = sim(tagged)
        s.tilesets[7] = TilesetDefinition(7, "Ground", tiles = listOf(TileProperties(0, 0, tags = listOf("soil"))))
        s.registerMap(
            MapDefinition(id = 1, name = "Field", width = 12, height = 12)
                .withCell(3, 2, MapCell(layers = mapOf(MapLayer.GROUND to TilePlacement(7, 0, 0))))
                .withCell(3, 3, MapCell(layers = mapOf(MapLayer.GROUND to TilePlacement(7, 1, 0))))
        )
        s.playerInteractFacing("p")
        assertNotNull(s.soil(), "a soil-tagged ground tile")
        s.spawnOrUpdatePlayer(s.players.getValue("p").copy(position = WorldPosition.fromTile(1, 2, 3, Direction.RIGHT)))
        assertTrue(s.playerInteractFacing("p").said("cannot be tilled"), "a ground tile without the tag")

        val bare = sim()
        bare.spawnOrUpdatePlayer(bare.players.getValue("p").copy(inventory = Inventory().addItem(seed, 1).updatedInventory))
        assertTrue(bare.playerInteractFacing("p").isEmpty(), "no hoe: nothing happens here")
    }

    @Test
    fun `a crop that regrows goes back to its regrow stage and keeps producing`() {
        val s = sim()
        s.at(0L)
        s.playerInteractFacing("p")
        s.spawnOrUpdatePlayer(s.players.getValue("p").let { it.copy(inventory = it.inventory.removeByItemId(31, 1)!!) }) // no can: interacting only reports
        s.sow(itemId = 34)
        s.at(200L)
        s.playerInteractFacing("p")
        assertEquals(2, s.count("p", 35))
        val data = s.soil()!!.data
        assertEquals("berry", data[CropGrowth.KEY_CROP])
        assertEquals(1, CropGrowth.state(berry, data, 200L).stage, "back to flowers")
        assertEquals(300L, CropGrowth.stageStarts(data).last(), "ripe again 100 ticks later")
        s.at(300L)
        s.playerInteractFacing("p")
        assertEquals(4, s.count("p", 35))
    }

    @Test
    fun `a withered crop is cleared, not harvested`() {
        val s = sim()
        s.at(0L)
        s.playerInteractFacing("p")
        s.at(60L)
        s.sow(itemId = 34)
        s.at(360L) // Summer: the Spring berry has withered
        assertTrue(CropGrowth.state(berry, s.soil()!!.data, 360L).withered)
        s.playerInteractFacing("p")
        assertEquals(0, s.count("p", 35))
        assertNull(s.soil()!!.data[CropGrowth.KEY_CROP])
    }

    @Test
    fun `inside someone else's claim a neighbour may water but not till, plant or harvest`() {
        val territory = TerritoryDefinition(claimKinds = listOf(ClaimKindDefinition("lot", listOf(ClaimLevel(radiusTiles = 3)))))
        val s = sim(territory = territory)
        s.spawnOrUpdatePlayer(player("q", "Quinn", 2, 4, hoe, can))
        assertTrue(s.placeWorldObject("lot", 1, 3, 1, ownerCharacterId = "p") is WorldObjectResult.Placed) // covers x 0..6, y -2..4
        s.at(0L)
        s.playerInteractFacing("q")
        assertNull(s.soil(3, 4), "Quinn cannot till inside Pat's lot")

        s.playerInteractFacing("p")
        s.sow()
        s.spawnOrUpdatePlayer(s.players.getValue("q").copy(position = WorldPosition.fromTile(1, 2, 2, Direction.RIGHT)))
        s.spawnOrUpdatePlayer(s.players.getValue("p").copy(position = WorldPosition.fromTile(1, 2, 5, Direction.RIGHT)))
        s.at(10L)
        s.playerInteractFacing("q")
        assertEquals("60", s.soil()!!.data[CropGrowth.KEY_WATERED_UNTIL], "a neighbour waters")
        s.at(400L)
        assertTrue(s.playerInteractFacing("q").said("That land belongs to Pat."), "but cannot harvest")
        assertEquals(0, s.count("q", 33))

        val strict = sim(farming.copy(anyoneMayWater = false), territory = territory)
        strict.placeWorldObject("lot", 1, 3, 1, ownerCharacterId = "p")
        strict.playerInteractFacing("p")
        strict.spawnOrUpdatePlayer(player("q", "Quinn", 2, 2, can))
        strict.spawnOrUpdatePlayer(strict.players.getValue("p").copy(position = WorldPosition.fromTile(1, 2, 5, Direction.RIGHT)))
        assertTrue(strict.playerInteractFacing("q").said("That land belongs to Pat."))
    }

    @Test
    fun `with farming switched off nothing tills, sows or harvests`() {
        val s = sim(modules = ModuleFlags(disabled = setOf(OptionalModule.FARMING)))
        s.playerInteractFacing("p")
        assertNull(s.soil())
        s.placeWorldObject("soil", 1, 3, 2, ownerCharacterId = "p")
        s.sow()
        assertEquals(5, s.count("p", 32), "the seed is not used")
        assertNull(s.soil()!!.data[CropGrowth.KEY_CROP])
    }

    @Test
    fun `a farming session replays to the same state`() {
        fun fresh() = sim()
        val live = fresh()
        val recorder = InputRecorder(live, seed = 5L)
        recorder.apply(SimInput.InteractFacing("p"))
        recorder.apply(SimInput.UseInventorySlot("p", live.players.getValue("p").inventory.slots.indexOfFirst { it?.itemId == 32 }))
        repeat(120) { recorder.apply(SimInput.Tick()) }
        recorder.apply(SimInput.InteractFacing("p")) // waters at 120: ripe at 160
        repeat(50) { recorder.apply(SimInput.Tick()) }
        recorder.apply(SimInput.InteractFacing("p"))
        val log = recorder.finish()
        assertEquals(1, live.count("p", 33), "the live run harvested")

        val result = ReplayPlayer.replay(fresh(), log)
        assertTrue(result.ok, "the replay agrees with the live run: $result")
        assertEquals(StateHasher.hash(live), result.finalHash)
    }

    @Test
    fun `waterSoil waters a planted crop and accelerates its stage ticks`() {
        val s = sim()
        s.at(0L)
        s.playerInteractFacing("p")
        s.sow()
        assertEquals(listOf(0L, 100L, 200L), CropGrowth.stageStarts(s.soil()!!.data))
        s.at(40L)
        assertTrue(s.waterSoil(1, 3, 2))
        assertEquals(listOf(40L, 70L, 150L), CropGrowth.stageStarts(s.soil()!!.data))
        assertFalse(s.waterSoil(1, 9, 9), "non-soil tile returns false")
    }

    @Test
    fun `two players farm one claimed lot with farmhand permission and a sprinkler waters adjacent soil`() {
        val territory = TerritoryDefinition(claimKinds = listOf(ClaimKindDefinition("lot", listOf(ClaimLevel(radiusTiles = 3)))))
        val deed = ItemDefinition(id = 36, name = "Lot Deed", type = ItemType.CONSUMABLE, stackable = true, maxStack = 10, placesObject = "lot")
        val s = sim(territory = territory)
        s.items[36] = deed
        s.at(0L)
        // Pat places the lot claim at (3, 2)
        val pWithDeed = s.players.getValue("p").let { it.copy(inventory = it.inventory.addItem(deed, 1).updatedInventory) }
        s.spawnOrUpdatePlayer(pWithDeed)
        val deedSlot = s.players.getValue("p").inventory.slots.indexOfFirst { it?.itemId == 36 }
        s.useInventorySlot("p", deedSlot)
        assertEquals("lot", s.soil(3, 2)?.kind)

        // Quinn (allowed farmhand) and Riley (unallowed neighbour)
        s.spawnOrUpdatePlayer(player("q", "Quinn", 3, 3, hoe, can))
        s.spawnOrUpdatePlayer(player("r", "Riley", 4, 3, hoe, can))
        // Unallowed Riley cannot till (4, 2) inside Pat's lot
        s.spawnOrUpdatePlayer(s.players.getValue("r").copy(position = WorldPosition.fromTile(1, 3, 2, Direction.RIGHT)))
        s.playerInteractFacing("r")
        assertNull(s.soil(4, 2), "unallowed neighbour cannot till inside lot")

        // Pat grants farmhand permission to Quinn
        s.executeAdminSlashCommand("p", "/claim allow Quinn")
        s.spawnOrUpdatePlayer(s.players.getValue("q").copy(position = WorldPosition.fromTile(1, 3, 2, Direction.RIGHT)))
        s.playerInteractFacing("q") // Quinn tills (4, 2)
        assertNotNull(s.soil(4, 2), "farmhand Quinn can till inside lot")
        s.sow("q", 32) // Quinn sows parsnip
        assertEquals("parsnip", s.soil(4, 2)!!.data[CropGrowth.KEY_CROP])

        // Sprinkler waters adjacent soil at tick 40 (ripe at 150)
        s.at(40L)
        assertTrue(s.waterSoil(1, 4, 2))
        s.at(160L)

        // Unallowed Riley still cannot harvest, even though they could water
        s.spawnOrUpdatePlayer(s.players.getValue("r").copy(position = WorldPosition.fromTile(1, 3, 2, Direction.RIGHT)))
        s.playerInteractFacing("r")
        assertEquals(0, s.count("r", 33), "unallowed neighbour cannot harvest")

        // Owner Pat harvests Quinn's ripe parsnip
        s.spawnOrUpdatePlayer(s.players.getValue("p").copy(position = WorldPosition.fromTile(1, 3, 2, Direction.RIGHT)))
        s.playerInteractFacing("p")
        assertEquals(1, s.count("p", 33), "owner harvests farmhand's ripe crop")
        assertNull(s.soil(4, 2)!!.data[CropGrowth.KEY_CROP])
    }

    @Test
    fun `harvesting crops advances configured farming lifeskill from apprentice to grandmaster and rolls bonus yield`() {
        val lifeskillCfg = com.morgana.domain.game.LifeskillMasteryConfig(
            enabled = true,
            apprenticeMaxLevel = 5,
            journeymanMaxLevel = 12,
            grandmasterMaxLevel = 20,
            maxJourneymanBranches = 3,
            maxGrandmasterBranches = 1,
            actionsPerLevel = 1,
            apprenticeBonusPercentPerLevel = 2,
            lifeskills = listOf(
                com.morgana.domain.game.LifeskillDefinition(
                    id = "farming",
                    name = "Farming",
                    kind = "GATHERING",
                    branches = listOf(
                        com.morgana.domain.game.LifeskillBranchDefinition("green_thumb", "Green Thumb", bonusPercentPerLevel = 6)
                    )
                )
            )
        )
        val def = MorganaClassic.definition.copy(
            clock = clock,
            worldObjects = WorldObjectsDefinition(kinds = listOf(WorldObjectKind(id = "soil", name = "Soil", blocksMovement = false))),
            farming = farming.copy(lifeskillId = "farming"),
            lifeskillMastery = lifeskillCfg
        )
        val s = WorldSimulation(game = CompiledGame.compile(def))
        s.registerMap(MapDefinition(id = 1, name = "Field", width = 12, height = 12))
        listOf(hoe, can, seed, produce).forEach { s.items[it.id] = it }
        s.spawnOrUpdatePlayer(player("p", "Pat", 2, 2, hoe, seed))

        fun plantAndHarvestAt(tick: Long) {
            s.at(tick)
            if (s.soil() == null) s.playerInteractFacing("p")
            s.spawnOrUpdatePlayer(s.players.getValue("p").let { it.copy(inventory = it.inventory.addItem(seed, 1).updatedInventory) })
            s.sow()
            s.at(tick + 300L)
            s.playerInteractFacing("p")
        }

        // Advance Apprentice Lv 1 -> 5 (1+2+3+4 = 10 harvests)
        repeat(10) { i -> plantAndHarvestAt(i * 400L) }
        assertEquals(5, s.players.getValue("p").lifeskillState.levelOf("farming"))

        // Unlock Journeyman & advance Lv 6 -> 12 (6+7+8+9+10+11 = 51 harvests)
        s.unlockLifeskillBranch("p", "green_thumb")
        repeat(51) { i -> plantAndHarvestAt((20 + i) * 400L) }
        assertEquals(12, s.players.getValue("p").lifeskillState.branchLevelOf("green_thumb", 5))

        // Promote to Grandmaster & advance Lv 13 -> 20 (12+13+14+15+16+17+18+19 = 124 harvests)
        s.promoteLifeskillGrandmaster("p", "green_thumb")
        repeat(124) { i -> plantAndHarvestAt((100 + i) * 400L) }
        assertEquals(20, s.players.getValue("p").lifeskillState.branchLevelOf("green_thumb", 5))
        assertTrue(s.count("p", 33) > 185, "bonus yield from high mastery should grant extra produce")
    }

    @Test
    fun `greenhouse maps allow planting watering growing and harvesting out of season`() {
        val ghFarming = farming.copy(greenhouseMapIds = listOf(2))
        val s = sim(ghFarming)
        s.registerMap(MapDefinition(id = 2, name = "Greenhouse", width = 12, height = 12))
        // Move Pat into map 2 facing (3, 2)
        s.spawnOrUpdatePlayer(s.players.getValue("p").copy(position = WorldPosition.fromTile(2, 2, 2, Direction.RIGHT)))
        s.at(400L) // Summer (berry is Spring-only)
        s.playerInteractFacing("p")
        assertNotNull(s.soil(3, 2, mapId = 2))
        val sowEvents = s.sow(itemId = 34)
        assertTrue(sowEvents.any { it is WorldSimulationEvent.FloatingTextEmitted && it.text == "Planted Berry" })
        val plantedData = s.soil(3, 2, mapId = 2)!!.data
        assertNull(plantedData[CropGrowth.KEY_WITHER_AT], "greenhouse crop should not schedule season wither")

        // Water it and confirm it still does not schedule season wither
        s.playerInteractFacing("p")
        val wateredData = s.soil(3, 2, mapId = 2)!!.data
        assertNull(wateredData[CropGrowth.KEY_WITHER_AT])
        assertFalse(CropGrowth.state(berry, wateredData, 600L).withered)

        // Advance well into Summer/Fall and harvest regrowing berry
        s.at(700L)
        assertTrue(CropGrowth.state(berry, wateredData, 700L).ripe)
        s.playerInteractFacing("p")
        assertEquals(2, s.count("p", 35), "harvested regrowing berry out of season inside greenhouse")
        val regrowData = s.soil(3, 2, mapId = 2)!!.data
        assertNull(regrowData[CropGrowth.KEY_WITHER_AT], "regrowing greenhouse crop should not schedule season wither")
    }

    @Test
    fun `greenhouse tile tags bypass seasons per tile while non-tagged tiles enforce seasons`() {
        val ghFarming = farming.copy(greenhouseTileTags = listOf("greenhouse"))
        val s = sim(ghFarming)
        s.tilesets[9] = TilesetDefinition(9, "GlassFloor", tiles = listOf(TileProperties(0, 0, tags = listOf("greenhouse"))))
        s.registerMap(
            MapDefinition(id = 1, name = "Field", width = 12, height = 12)
                .withCell(3, 2, MapCell(layers = mapOf(MapLayer.GROUND to TilePlacement(9, 0, 0))))
                .withCell(3, 3, MapCell(layers = mapOf(MapLayer.GROUND to TilePlacement(9, 1, 0))))
        )
        s.at(400L) // Summer

        // Tile (3, 2) has greenhouse tag -> allowed
        s.spawnOrUpdatePlayer(s.players.getValue("p").copy(position = WorldPosition.fromTile(1, 2, 2, Direction.RIGHT)))
        s.playerInteractFacing("p")
        s.sow(itemId = 34)
        assertEquals("berry", s.soil(3, 2)!!.data[CropGrowth.KEY_CROP])
        assertNull(s.soil(3, 2)!!.data[CropGrowth.KEY_WITHER_AT])

        // Tile (3, 3) lacks greenhouse tag -> rejected
        s.spawnOrUpdatePlayer(s.players.getValue("p").copy(position = WorldPosition.fromTile(1, 2, 3, Direction.RIGHT)))
        s.playerInteractFacing("p")
        assertTrue(s.sow(itemId = 34).said("Berry can only be planted in Spring."))
        assertNull(s.soil(3, 3)!!.data[CropGrowth.KEY_CROP])
    }

    @Test
    fun `rain waters outdoor soil automatically while skipping indoor and greenhouse maps`() {
        val rainFarming = farming.copy(rainWatersSoil = true, rainWaterCheckIntervalTicks = 1, greenhouseMapIds = listOf(2))
        val s = sim(rainFarming)
        s.registerMap(MapDefinition(id = 1, name = "Field", width = 12, height = 12, weather = com.morgana.domain.map.WeatherType.RAIN))
        s.registerMap(MapDefinition(id = 2, name = "Greenhouse", width = 12, height = 12, weather = com.morgana.domain.map.WeatherType.RAIN))
        s.registerMap(MapDefinition(id = 3, name = "Cellar", width = 12, height = 12, weather = com.morgana.domain.map.WeatherType.RAIN, isIndoors = true))

        // Till on all three maps
        s.playerInteractFacing("p")
        s.spawnOrUpdatePlayer(s.players.getValue("p").copy(position = WorldPosition.fromTile(2, 2, 2, Direction.RIGHT)))
        s.playerInteractFacing("p")
        s.spawnOrUpdatePlayer(s.players.getValue("p").copy(position = WorldPosition.fromTile(3, 2, 2, Direction.RIGHT)))
        s.playerInteractFacing("p")

        s.stepTick()

        assertNotNull(s.soil(3, 2, mapId = 1)!!.data[CropGrowth.KEY_WATERED_UNTIL], "outdoor soil watered by rain")
        assertNull(s.soil(3, 2, mapId = 2)!!.data[CropGrowth.KEY_WATERED_UNTIL], "greenhouse soil skipped by rain")
        assertNull(s.soil(3, 2, mapId = 3)!!.data[CropGrowth.KEY_WATERED_UNTIL], "indoor soil skipped by rain")
    }

    @Test
    fun `fertilizer boosts growth speed, yield, and quality tier rolls`() {
        val fertItem = ItemDefinition(id = 40, name = "Compost", type = ItemType.MATERIAL, stackable = true, maxStack = 99)
        val goldParsnip = ItemDefinition(id = 41, name = "Gold Parsnip", type = ItemType.MATERIAL, stackable = true, maxStack = 99)
        val fertDef = com.morgana.domain.game.FertilizerDefinition(
            id = "compost", name = "Compost", itemId = 40, speedBonusPercent = 100, qualityBonusPercent = 100, yieldBonus = 2
        )
        val richParsnip = parsnip.copy(goldProduceItemId = 41, goldChancePercent = 5)
        val f = farming.copy(fertilizers = listOf(fertDef), crops = listOf(richParsnip))
        val s = sim(f)
        s.items[40] = fertItem
        s.items[41] = goldParsnip
        val bag = s.players.getValue("p").inventory.addItem(fertItem, 2).updatedInventory
        s.spawnOrUpdatePlayer(s.players.getValue("p").copy(inventory = bag))

        s.at(0L)
        s.playerInteractFacing("p") // till
        val fertSlot = s.players.getValue("p").inventory.slots.indexOfFirst { it?.itemId == 40 }
        s.useInventorySlot("p", fertSlot)
        assertEquals("compost", s.soil()!!.data[CropGrowth.KEY_FERTILIZER])

        s.sow()
        val starts = CropGrowth.stageStarts(s.soil()!!.data)
        assertEquals(50L, starts[1], "100% speed bonus halves stage duration from 100 to 50 ticks")

        s.at(starts.last())
        s.playerInteractFacing("p") // harvest
        assertEquals(3, s.count("p", 41), "gold produce with +2 yield bonus from fertilizer")
        assertNull(s.soil()!!.data[CropGrowth.KEY_FERTILIZER], "fertilizer cleared after non-regrowing harvest")
    }

    @Test
    fun `watering can tracks capacity, refuses when empty, and refills at water tiles`() {
        val capFarming = farming.copy(wateringCanCapacity = 2, waterRefillTileTags = listOf("water"))
        val s = sim(capFarming)
        s.tilesets[8] = TilesetDefinition(8, "Pond", tiles = listOf(TileProperties(0, 0, tags = listOf("water"))))
        s.registerMap(
            MapDefinition(id = 1, name = "Field", width = 12, height = 12)
                .withCell(1, 2, MapCell(layers = mapOf(MapLayer.GROUND to TilePlacement(8, 0, 0))))
        )

        // Till two soil tiles (3,2) and (3,3)
        s.playerInteractFacing("p")
        s.spawnOrUpdatePlayer(s.players.getValue("p").copy(position = WorldPosition.fromTile(1, 2, 3, Direction.RIGHT)))
        s.playerInteractFacing("p")
        s.spawnOrUpdatePlayer(s.players.getValue("p").copy(position = WorldPosition.fromTile(1, 2, 4, Direction.RIGHT)))
        s.playerInteractFacing("p")

        // Water tile (3,2): 2 -> 1
        s.spawnOrUpdatePlayer(s.players.getValue("p").copy(position = WorldPosition.fromTile(1, 2, 2, Direction.RIGHT)))
        s.playerInteractFacing("p")
        assertEquals(1, s.players.getValue("p").inventory.slots.first { it?.itemId == 31 }!!.durability)

        // Water tile (3,3): 1 -> 0
        s.spawnOrUpdatePlayer(s.players.getValue("p").copy(position = WorldPosition.fromTile(1, 2, 3, Direction.RIGHT)))
        s.playerInteractFacing("p")
        assertEquals(0, s.players.getValue("p").inventory.slots.first { it?.itemId == 31 }!!.durability)

        // Water tile (3,4): empty -> refused
        s.spawnOrUpdatePlayer(s.players.getValue("p").copy(position = WorldPosition.fromTile(1, 2, 4, Direction.RIGHT)))
        assertTrue(s.playerInteractFacing("p").said("watering can is empty"))

        // Face pond tile (1,2) -> refilled to 2
        s.spawnOrUpdatePlayer(s.players.getValue("p").copy(position = WorldPosition.fromTile(1, 2, 2, Direction.LEFT)))
        val refillEvents = s.playerInteractFacing("p")
        assertTrue(refillEvents.any { it is WorldSimulationEvent.FloatingTextEmitted && it.text == "Refilled" })
        assertEquals(2, s.players.getValue("p").inventory.slots.first { it?.itemId == 31 }!!.durability)
    }
}
