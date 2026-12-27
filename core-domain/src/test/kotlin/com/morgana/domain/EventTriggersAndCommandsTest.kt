package com.morgana.domain

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.event.CommonEventDefinition
import com.morgana.domain.event.CommonEventTrigger
import com.morgana.domain.event.EventCommand
import com.morgana.domain.event.PlayerQuestState
import com.morgana.domain.event.QuestDefinition
import com.morgana.domain.event.QuestStatus
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class EventTriggersAndCommandsTest {

    private fun sim(): WorldSimulation {
        val s = WorldSimulation(SeededRandomSource(1L), game = MorganaClassic.COMPILED)
        s.maps[1] = MapDefinition(id = 1, name = "Town", width = 10, height = 10)
        val hero = CharacterState(
            id = "p1", accountId = "a1", name = "Hero", classId = 1, level = 1,
            position = WorldPosition.fromTile(1, 2, 2)
        ).recalculateVitals(s.game, s.items, refill = true)
        s.spawnOrUpdatePlayer(hero)
        return s
    }

    private fun runCmds(s: WorldSimulation, vararg cmds: EventCommand): List<WorldSimulationEvent> {
        val out = mutableListOf<WorldSimulationEvent>()
        s.executeEventCommands("p1", 1, cmds.toList(), out)
        return out
    }

    @Test
    fun `wave 3 no-code event commands and filtered common event triggers run cleanly`() {
        val s = sim()
        val floatEvents = runCmds(s, EventCommand.FloatingText("Boom {level}", "INFO"))
        assertTrue(floatEvents.any { it is WorldSimulationEvent.FloatingTextEmitted && it.text == "Boom 1" })

        val lifeId = s.game.lifeVitalId
        val startHp = s.players["p1"]!!.vitals[lifeId]!!.cur
        runCmds(s, EventCommand.DamagePlayer(5, "Spikes"))
        assertEquals(startHp - 5, s.players["p1"]!!.vitals[lifeId]!!.cur)

        val mpKey = s.players["p1"]!!.vitals.keys.firstOrNull { it != lifeId } ?: lifeId
        val startMp = s.players["p1"]!!.vitals[mpKey]!!.cur
        runCmds(s, EventCommand.ConsumeVital(mpKey, 3))
        assertEquals((startMp - 3).coerceAtLeast(0), s.players["p1"]!!.vitals[mpKey]!!.cur)

        runCmds(s, EventCommand.SetTile(mapId = 1, x = 2, y = 2, layer = "MASK_1", tilesetId = 1, srcX = 3, srcY = 4))
        assertEquals(3, s.maps[1]?.getCell(2, 2)?.layers?.get(MapLayer.MASK_1)?.srcTileX)
        runCmds(s, EventCommand.RestoreTile(mapId = 1, x = 2, y = 2))
        assertNull(s.maps[1]?.getCell(2, 2)?.layers?.get(MapLayer.MASK_1))

        s.commonEvents[20] = CommonEventDefinition(
            id = 20, name = "QuestDoneHook",
            trigger = CommonEventTrigger.ON_QUEST_COMPLETE, triggerFilter = "15",
            commands = listOf(EventCommand.SetVariable("quest_15_hook", 1))
        )
        s.commonEvents[21] = CommonEventDefinition(
            id = 21, name = "WrongQuestHook",
            trigger = CommonEventTrigger.ON_QUEST_COMPLETE, triggerFilter = "99",
            commands = listOf(EventCommand.SetVariable("quest_99_hook", 1))
        )
        s.quests[15] = QuestDefinition(id = 15, name = "Done", objectives = emptyList())
        s.spawnOrUpdatePlayer(s.players["p1"]!!.copy(quests = mapOf(15 to PlayerQuestState(15, QuestStatus.IN_PROGRESS, emptyList()))))
        runCmds(s, EventCommand.CompleteQuest(15))
        assertEquals(1, s.players["p1"]!!.variables["quest_15_hook"])
        assertNull(s.players["p1"]!!.variables["quest_99_hook"])
    }
}
