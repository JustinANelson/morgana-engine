package com.morgana.domain

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.event.EventCommand
import com.morgana.domain.event.EventDefinition
import com.morgana.domain.event.EventPage
import com.morgana.domain.event.EventPageCondition
import com.morgana.domain.event.EventScope
import com.morgana.domain.event.EventTriggerType
import com.morgana.domain.event.VariableOperation
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapRegion
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.fireRegionEvents
import com.morgana.domain.sim.fireTriggerEvents
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.ContentValidator
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class RegionsAndEventsTest {
    @Test
    fun `map regions resolve containment and validate bounds and uniqueness`() {
        val reg = MapRegion(id = "square", name = "Town Square", x = 2, y = 2, width = 4, height = 4, tags = listOf("safe", "hub"))
        val map = MapDefinition(id = 1, name = "Town", width = 10, height = 10, regions = listOf(reg))
        assertTrue(reg.contains(2, 2))
        assertTrue(reg.contains(5, 5))
        assertFalse(reg.contains(6, 5))
        assertEquals(listOf("square"), map.regionsAt(3, 3).map { it.id })
        assertTrue(map.regionsAt(0, 0).isEmpty())

        val badMap = MapDefinition(
            id = 2, name = "Bad", width = 8, height = 8,
            regions = listOf(
                MapRegion(id = "dup", x = 0, y = 0, width = 3, height = 3),
                MapRegion(id = "dup", x = 6, y = 6, width = 4, height = 4)
            )
        )
        val report = ContentValidator.validate(ContentCatalog(maps = mapOf(2 to badMap)), MorganaClassic.COMPILED.definition)
        assertTrue(report.errors.any { it.code == "duplicate_region_id" })
        assertTrue(report.errors.any { it.code == "region_out_of_bounds" })
    }

    @Test
    fun `self switches and variables honor PLAYER and MAP scopes and record event traces`() {
        val sim = WorldSimulation(SeededRandomSource(9L), game = MorganaClassic.COMPILED)
        val evPlayer = EventDefinition(
            id = 1, name = "Chest", mapId = 1, scope = EventScope.PLAYER,
            pages = listOf(
                EventPage(
                    pageIndex = 0,
                    commands = listOf(
                        EventCommand.SetSelfSwitch("opened", true),
                        EventCommand.SetSelfVariable("hits", VariableOperation.ADD, 3)
                    )
                ),
                EventPage(
                    pageIndex = 1,
                    condition = EventPageCondition(requiredSelfSwitch = "opened", requiredSelfSwitchValue = true, selfVariableId = "hits", minSelfVariableValue = 3)
                )
            )
        )
        val evMap = EventDefinition(
            id = 2, name = "Lever", mapId = 1, scope = EventScope.MAP,
            pages = listOf(EventPage(pageIndex = 0, commands = listOf(EventCommand.SetSelfSwitch("pulled", true))))
        )
        sim.events[1] = evPlayer
        sim.events[2] = evMap
        sim.maps[1] = MapDefinition(id = 1, name = "Room", width = 10, height = 10, eventIds = listOf(1, 2))
        val p1 = CharacterState(id = "p1", accountId = "a1", name = "One", position = WorldPosition.fromTile(1, 1, 1))
        val p2 = CharacterState(id = "p2", accountId = "a2", name = "Two", position = WorldPosition.fromTile(1, 1, 1))
        sim.players["p1"] = p1
        sim.players["p2"] = p2

        val out = mutableListOf<WorldSimulationEvent>()
        val page0 = sim.resolveActiveEventPage(sim.players.getValue("p1"), evPlayer)!!
        assertEquals(0, page0.pageIndex)
        sim.executeEventCommands("p1", 1, page0.commands, out)

        // p1 sees page 1; p2 still sees page 0 (PLAYER scope isolation)
        assertEquals(1, sim.resolveActiveEventPage(sim.players.getValue("p1"), evPlayer)?.pageIndex)
        assertEquals(0, sim.resolveActiveEventPage(sim.players.getValue("p2"), evPlayer)?.pageIndex)

        // MAP scope switch lands in worldSwitches
        sim.executeEventCommands("p1", 2, evMap.pages[0].commands, out)
        assertEquals(true, sim.worldSwitches["map:1:ev:2:pulled"])

        // E7 event trace captured evaluations
        assertTrue(sim.eventTraceBuffer.size >= 3)
        assertTrue(sim.eventTraceBuffer.any { it.eventId == 1 && it.pageChosen == 1 })
    }

    @Test
    fun `region enter leave, timer, and flag triggers execute deterministically`() {
        val sim = WorldSimulation(SeededRandomSource(11L), game = MorganaClassic.COMPILED)
        val reg = MapRegion(id = "hall", x = 3, y = 3, width = 3, height = 3)
        sim.events[10] = EventDefinition(
            id = 10, name = "EnterHall", mapId = 1,
            pages = listOf(EventPage(pageIndex = 0, trigger = EventTriggerType.REGION_ENTER, regionId = "hall", commands = listOf(EventCommand.SetSelfSwitch("entered", true))))
        )
        sim.events[11] = EventDefinition(
            id = 11, name = "LeaveHall", mapId = 1,
            pages = listOf(EventPage(pageIndex = 0, trigger = EventTriggerType.REGION_LEAVE, regionId = "hall", commands = listOf(EventCommand.SetSelfSwitch("left", true))))
        )
        sim.events[12] = EventDefinition(
            id = 12, name = "FlagWatcher", mapId = 1,
            pages = listOf(EventPage(pageIndex = 0, trigger = EventTriggerType.WORLD_FLAG_CHANGED, triggerFlagId = "bridge", commands = listOf(EventCommand.SetSelfSwitch("seen", true))))
        )
        sim.maps[1] = MapDefinition(id = 1, name = "Hall", width = 10, height = 10, eventIds = listOf(10, 11, 12), regions = listOf(reg))
        sim.players["p1"] = CharacterState(id = "p1", accountId = "a1", name = "One", position = WorldPosition.fromTile(1, 1, 1))

        val out = mutableListOf<WorldSimulationEvent>()
        sim.fireRegionEvents("p1", 1, 1, 1, 4, 4, out)
        assertEquals(true, sim.players["p1"]?.switches?.get("ev:10:entered"))
        assertEquals(null, sim.players["p1"]?.switches?.get("ev:11:left"))

        sim.fireRegionEvents("p1", 1, 4, 4, 1, 1, out)
        assertEquals(true, sim.players["p1"]?.switches?.get("ev:11:left"))

        sim.fireTriggerEvents(1, "p1", EventTriggerType.WORLD_FLAG_CHANGED, matchTag = "bridge", out = out)
        assertEquals(true, sim.players["p1"]?.switches?.get("ev:12:seen"))
    }
}
