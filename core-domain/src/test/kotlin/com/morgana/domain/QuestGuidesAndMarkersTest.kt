package com.morgana.domain

import com.morgana.domain.content.CraftingStationType
import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.content.NpcDropEntry
import com.morgana.domain.content.RecipeDefinition
import com.morgana.domain.content.ResourceCategory
import com.morgana.domain.content.ResourceDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.event.DialogueChoice
import com.morgana.domain.event.EventCommand
import com.morgana.domain.event.EventDefinition
import com.morgana.domain.event.EventPage
import com.morgana.domain.event.PlayerQuestState
import com.morgana.domain.event.QuestDefinition
import com.morgana.domain.event.QuestObjective
import com.morgana.domain.event.QuestObjectiveType
import com.morgana.domain.event.QuestStatus
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapNpcSpawnSlot
import com.morgana.domain.map.QuestGuides
import com.morgana.domain.map.TileAttribute
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class QuestGuidesAndMarkersTest {

    @Test
    fun `npc markers prioritize turn-in over available over in-progress`() {
        val npcs = mapOf(
            1 to NpcDefinition(id = 1, name = "Elder", behavior = NpcBehavior.QUEST_GIVER, eventId = 10),
            2 to NpcDefinition(id = 2, name = "Guard", behavior = NpcBehavior.QUEST_GIVER, eventId = 11),
            3 to NpcDefinition(id = 3, name = "Scout", behavior = NpcBehavior.QUEST_GIVER, eventId = 12)
        )
        val events = mapOf(
            10 to EventDefinition(
                id = 10,
                name = "Elder Talk",
                mapId = 1,
                tileX = 2,
                tileY = 2,
                pages = listOf(
                    EventPage(
                        commands = listOf(
                            EventCommand.ShowDialogue(
                                speakerName = "Elder",
                                text = "Hello",
                                choices = listOf(
                                    DialogueChoice("Accept", listOf(EventCommand.StartQuest(1))),
                                    DialogueChoice("Turn In", listOf(EventCommand.CompleteQuest(2)))
                                )
                            )
                        )
                    )
                )
            ),
            11 to EventDefinition(
                id = 11,
                name = "Guard Talk",
                mapId = 1,
                tileX = 5,
                tileY = 5,
                pages = listOf(EventPage(commands = listOf(EventCommand.CompleteQuest(3))))
            ),
            12 to EventDefinition(
                id = 12,
                name = "Scout Talk",
                mapId = 1,
                tileX = 8,
                tileY = 8,
                pages = listOf(EventPage(commands = listOf(EventCommand.StartQuest(4))))
            )
        )
        val quests = mapOf(
            1 to QuestDefinition(id = 1, name = "Q1", levelReq = 1),
            2 to QuestDefinition(id = 2, name = "Q2", levelReq = 1, objectives = listOf(QuestObjective(QuestObjectiveType.KILL_NPC, 99, 1))),
            3 to QuestDefinition(id = 3, name = "Q3", levelReq = 1, objectives = listOf(QuestObjective(QuestObjectiveType.KILL_NPC, 99, 2))),
            4 to QuestDefinition(id = 4, name = "Q4", levelReq = 10) // above player level
        )
        val map = MapDefinition(id = 1, name = "Town", width = 10, height = 10)
        val player = CharacterState(
            id = "p1",
            accountId = "a1",
            name = "Arthur",
            level = 3,
            quests = mapOf(
                2 to PlayerQuestState(2, QuestStatus.IN_PROGRESS, listOf(1)), // ready to turn in
                3 to PlayerQuestState(3, QuestStatus.IN_PROGRESS, listOf(0))  // in progress, not ready
            )
        )

        val markers = QuestGuides.computeNpcMarkers(player, mapOf(1 to map), npcs, events, quests)
        assertEquals("TURN_IN", markers[1])
        assertEquals("IN_PROGRESS", markers[2])
        assertEquals(null, markers[3]) // level 10 > player level 3
    }

    @Test
    fun `guides route ready turn-ins, collect item drops and nodes, and crafting stations`() {
        val cells = MutableList(100) { MapCell() }
        cells[7 * 10 + 8] = MapCell(attribute = TileAttribute.ResourceNode(resourceId = 50))
        val map = MapDefinition(
            id = 1,
            name = "Ironkeep",
            width = 10,
            height = 10,
            cells = cells,
            npcSpawns = listOf(
                MapNpcSpawnSlot(slotIndex = 0, npcId = 1, spawnX = 2, spawnY = 3),
                MapNpcSpawnSlot(slotIndex = 1, npcId = 20, spawnX = 6, spawnY = 4)
            )
        )
        val npcs = mapOf(
            1 to NpcDefinition(id = 1, name = "Quartermaster", behavior = NpcBehavior.QUEST_GIVER, eventId = 10),
            20 to NpcDefinition(id = 20, name = "Forest Wolf", behavior = NpcBehavior.ATTACK_ON_SIGHT, drops = listOf(NpcDropEntry(itemId = 100, chanceBasisPoints = 10000)))
        )
        val resources = mapOf(
            50 to ResourceDefinition(id = 50, name = "Oak Tree", category = ResourceCategory.TREE, rewardItemId = 101)
        )
        val recipes = mapOf(
            70 to RecipeDefinition(id = 70, name = "Iron Blade", stationType = CraftingStationType.ANVIL, outputItemId = 200)
        )
        val events = mapOf(
            10 to EventDefinition(id = 10, name = "Quartermaster", mapId = 1, tileX = 2, tileY = 3, pages = listOf(EventPage(commands = listOf(EventCommand.CompleteQuest(1))))),
            11 to EventDefinition(id = 11, name = "Town Anvil", mapId = 1, tileX = 4, tileY = 9, pages = listOf(EventPage(commands = listOf(EventCommand.OpenCrafting(CraftingStationType.ANVIL)))))
        )
        val quests = mapOf(
            1 to QuestDefinition(id = 1, name = "Done Quest", objectives = listOf(QuestObjective(QuestObjectiveType.KILL_NPC, 20, 1))),
            2 to QuestDefinition(id = 2, name = "Wolf Pelt", objectives = listOf(QuestObjective(QuestObjectiveType.COLLECT_ITEM, 100, 1, "Collect Wolf Pelt"))),
            3 to QuestDefinition(id = 3, name = "Oak Logs", objectives = listOf(QuestObjective(QuestObjectiveType.COLLECT_ITEM, 101, 1, "Chop Oak Logs"))),
            4 to QuestDefinition(id = 4, name = "Forge Blade", objectives = listOf(QuestObjective(QuestObjectiveType.CRAFT_RECIPE, 70, 1, "Forge Iron Blade")))
        )
        val active = mapOf(
            1 to PlayerQuestState(1, QuestStatus.IN_PROGRESS, listOf(1)),
            2 to PlayerQuestState(2, QuestStatus.IN_PROGRESS, listOf(0)),
            3 to PlayerQuestState(3, QuestStatus.IN_PROGRESS, listOf(0)),
            4 to PlayerQuestState(4, QuestStatus.IN_PROGRESS, listOf(0))
        )

        val guides = QuestGuides.compute(
            maps = mapOf(1 to map),
            mapId = 1,
            tileX = 1,
            tileY = 1,
            quests = active,
            definitions = quests,
            events = events,
            npcs = npcs,
            resources = resources,
            recipes = recipes
        )

        val turnIn = guides.first { it.questId == 1 }
        assertEquals("TURN_IN", turnIn.kind)
        assertEquals(2, turnIn.tileX)
        assertEquals(3, turnIn.tileY)
        assertTrue(turnIn.label.contains("Quartermaster"))

        val dropGuide = guides.first { it.questId == 2 }
        assertEquals("OBJECTIVE", dropGuide.kind)
        assertEquals(6, dropGuide.tileX)
        assertEquals(4, dropGuide.tileY)

        val resGuide = guides.first { it.questId == 3 }
        assertEquals(8, resGuide.tileX)
        assertEquals(7, resGuide.tileY)

        val craftGuide = guides.first { it.questId == 4 }
        assertEquals(4, craftGuide.tileX)
        assertEquals(9, craftGuide.tileY)
    }
}
