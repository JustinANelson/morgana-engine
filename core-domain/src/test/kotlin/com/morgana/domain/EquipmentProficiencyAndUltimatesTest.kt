package com.morgana.domain

import com.morgana.domain.content.ActionSkillDefinition
import com.morgana.domain.content.ComboEntry
import com.morgana.domain.content.HitReaction
import com.morgana.domain.content.HitboxShape
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.content.SkillDamageKind
import com.morgana.domain.content.SkillHit
import com.morgana.domain.content.SkillHitbox
import com.morgana.domain.content.WeaponSetDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.event.QuestDefinition
import com.morgana.domain.event.QuestObjective
import com.morgana.domain.event.QuestObjectiveType
import com.morgana.domain.event.QuestReward
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.EquipmentPassiveBonuses
import com.morgana.domain.game.EquipmentPassiveCategory
import com.morgana.domain.game.EquipmentPassivesConfig
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.WeaponProficiencyConfig
import com.morgana.domain.game.WeaponTypeDefinition
import com.morgana.domain.item.EquipmentLoadout
import com.morgana.domain.item.EquipmentSlot
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemStack
import com.morgana.domain.item.ItemType
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.completeQuestIfEligible
import com.morgana.domain.sim.onActionCombatHitLanded
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.stats.VitalState
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class EquipmentProficiencyAndUltimatesTest {

    private fun buildSim(): WorldSimulation {
        val base = MorganaClassic.COMPILED.definition
        val def = base.copy(
            combat = base.combat.copy(module = "action"),
            weaponProficiency = WeaponProficiencyConfig(
                enabled = true,
                maxLevel = 20,
                hitsPerLevel = 50,
                levelCurveExponent = 1.0,
                damageBonusPercentPerLevel = 2,
                weaponTypes = listOf(WeaponTypeDefinition("sword", "Sword")),
                progressMode = "DAMAGE",
                trainingProgressPerHit = 25
            ),
            equipmentPassives = EquipmentPassivesConfig(
                enabled = true,
                maxLevel = 20,
                progressPerLevel = 50,
                levelCurveExponent = 1.0,
                categories = listOf(
                    EquipmentPassiveCategory(
                        id = "armor",
                        name = "Chest Armor",
                        itemTypes = listOf("ARMOR"),
                        unlockProficiencyLevel = 2,
                        passiveName = "Bulwark",
                        maxHpPercent = 20,
                        armorDefenseBonus = 15
                    )
                )
            )
        )
        val sim = WorldSimulation(SeededRandomSource(42L), game = CompiledGame.compile(def))
        sim.registerMap(MapDefinition(id = 1, name = "Arena", width = 20, height = 20))
        sim.items[1] = ItemDefinition(id = 1, name = "Bronze Sword", type = ItemType.WEAPON, equipSlot = "WEAPON", weaponType = "sword", attackDamage = 10)
        sim.items[2] = ItemDefinition(id = 2, name = "Gambeson", type = ItemType.ARMOR, equipSlot = "ARMOR", armorDefense = 5)
        sim.npcs[10] = NpcDefinition(id = 10, name = "Dummy", level = 5, vitals = mapOf("hp" to 500))
        sim.actionSkills[1] = ActionSkillDefinition(
            id = 1,
            name = "Slash",
            startupTicks = 1,
            activeTicks = 1,
            recoveryTicks = 2,
            hitboxes = listOf(SkillHitbox(1, 1, HitboxShape.ARC, radiusPixels = 64, arcDegrees = 120, hit = SkillHit(SkillDamageKind.MELEE, 100, reaction = HitReaction.NONE)))
        )
        sim.actionSkills[2] = ActionSkillDefinition(
            id = 2,
            name = "Cyclone",
            weaponProficiencyLevelReq = 2,
            startupTicks = 1,
            activeTicks = 1,
            recoveryTicks = 2,
            hitboxes = listOf(SkillHitbox(1, 1, HitboxShape.CIRCLE, radiusPixels = 64, hit = SkillHit(SkillDamageKind.MELEE, 120, reaction = HitReaction.NONE)))
        )
        sim.actionSkills[10] = ActionSkillDefinition(
            id = 10,
            name = "Gathering Cry",
            ultimateStyle = "MELEE",
            startupTicks = 1,
            activeTicks = 1,
            recoveryTicks = 2,
            hitboxes = listOf(SkillHitbox(1, 1, HitboxShape.CIRCLE, radiusPixels = 80, hit = SkillHit(SkillDamageKind.MELEE, 150, reaction = HitReaction.NONE)))
        )
        sim.actionSkills[20] = ActionSkillDefinition(
            id = 20,
            name = "Snare Trap",
            ultimateStyle = "RANGED",
            startupTicks = 1,
            activeTicks = 1,
            recoveryTicks = 2,
            hitboxes = listOf(SkillHitbox(1, 1, HitboxShape.CIRCLE, radiusPixels = 80, hit = SkillHit(SkillDamageKind.RANGED, 150, reaction = HitReaction.NONE)))
        )
        sim.weaponSets[1] = WeaponSetDefinition(
            id = 1,
            name = "Sword",
            weaponTypes = setOf("sword"),
            entries = listOf(ComboEntry("LMB", 1), ComboEntry("RMB", 2))
        )
        val player = CharacterState(
            id = "p1",
            accountId = "a1",
            name = "Arthur",
            position = WorldPosition.fromTile(1, 5, 5),
            equipment = EquipmentLoadout(
                equipped = mapOf(
                    EquipmentSlot.WEAPON to ItemStack(1, 1),
                    EquipmentSlot.ARMOR to ItemStack(2, 1)
                )
            )
        ).recalculateVitals(sim.game, sim.items, refill = true)
        sim.spawnOrUpdatePlayer(player)
        return sim
    }

    @Test
    fun `damage-scaled proficiency levels weapon and armor passives and unlocks skills`() {
        val sim = buildSim()
        val out = mutableListOf<WorldSimulationEvent>()

        // Locked skill (requires sword proficiency Lv 2) is blocked at Lv 1.
        sim.handleAction("p1", "input", mapOf("token" to "RMB"))
        assertNull(sim.actionStates["p1"]?.skillId?.takeIf { it != 0 })

        // Simulate a hit dealing 60 damage to an NPC (enough for Lv 1 -> Lv 2 at 50 needed).
        val npcBefore = MapNpcInstance(
            instanceId = "n1",
            npcId = 10,
            mapId = 1,
            spawnSlotIndex = 0,
            homeX = 6,
            homeY = 5,
            tileX = 6,
            tileY = 5,
            vitals = mapOf("hp" to VitalState(cur = 500, max = 500))
        )
        val npcAfter = npcBefore.copy(vitals = mapOf("hp" to VitalState(cur = 440, max = 500)))
        sim.mapNpcs[1] = mutableListOf(npcAfter)

        val hpBeforePassive = sim.players.getValue("p1").vitals.getValue("hp").max
        sim.onActionCombatHitLanded("p1", 1, out, target = npcBefore)

        val updated = sim.players.getValue("p1")
        assertEquals(2, updated.weaponProficiencyLevel("sword"))
        assertEquals(10, updated.weaponProficiencyHitsFor("sword"))
        assertEquals(2, updated.equipmentProficiencyLevel("armor"))
        assertEquals(10, updated.equipmentProficiencyHitsFor("armor"))

        // Equipment passive ("Bulwark") is now active and boosted Max HP by +20%.
        val bonuses = EquipmentPassiveBonuses.resolve(updated, sim.game.definition, sim.items)
        assertEquals(20, bonuses.maxHpPercent)
        assertEquals(15, bonuses.armorDefenseBonus)
        assertTrue(updated.vitals.getValue("hp").max > hpBeforePassive)

        // Now Cyclone (proficiency Lv 2) can be executed.
        sim.handleAction("p1", "input", mapOf("token" to "RMB"))
        assertEquals(2, sim.actionStates["p1"]?.skillId)
    }

    @Test
    fun `quest teaches ultimate skill, equips one at a time, and casts via F`() {
        val sim = buildSim()
        val out = mutableListOf<WorldSimulationEvent>()
        sim.quests[41] = QuestDefinition(
            id = 41,
            name = "Trial of the Blade",
            objectives = listOf(QuestObjective(QuestObjectiveType.KILL_NPC, targetId = 10, requiredCount = 1)),
            reward = QuestReward(xp = 50, currencyAmount = 10, teachUltimateSkillId = 10)
        )
        sim.quests[42] = QuestDefinition(
            id = 42,
            name = "Trial of the Bow",
            objectives = listOf(QuestObjective(QuestObjectiveType.KILL_NPC, targetId = 10, requiredCount = 1)),
            reward = QuestReward(xp = 50, currencyAmount = 10, teachUltimateSkillId = 20)
        )

        val p = sim.players.getValue("p1").copy(
            quests = mapOf(
                41 to com.morgana.domain.event.PlayerQuestState(41, com.morgana.domain.event.QuestStatus.IN_PROGRESS, listOf(1)),
                42 to com.morgana.domain.event.PlayerQuestState(42, com.morgana.domain.event.QuestStatus.IN_PROGRESS, listOf(1))
            )
        )
        sim.players["p1"] = p

        sim.completeQuestIfEligible("p1", 41, out)
        val afterFirst = sim.players.getValue("p1")
        assertEquals(listOf(10), afterFirst.learnedUltimateSkillIds)
        assertEquals(10, afterFirst.equippedUltimateSkillId)

        // Second quest learns #20, keeps #10 equipped until player switches.
        sim.completeQuestIfEligible("p1", 42, out)
        val afterSecond = sim.players.getValue("p1")
        assertEquals(listOf(10, 20), afterSecond.learnedUltimateSkillIds)
        assertEquals(10, afterSecond.equippedUltimateSkillId)

        // Cannot equip an unlearned ultimate.
        assertNull(sim.equipUltimateSkill("p1", 999))

        // Switch equipped ultimate to #20, then cast via "F".
        val switched = sim.equipUltimateSkill("p1", 20)!!
        assertEquals(20, switched.equippedUltimateSkillId)
        assertFalse(sim.equipUltimateSkill("p1", 20) == null)

        sim.handleAction("p1", "input", mapOf("token" to "F"))
        assertEquals(20, sim.actionStates["p1"]?.skillId)
    }
}
