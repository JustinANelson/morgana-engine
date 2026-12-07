package com.morgana.domain

import com.morgana.domain.content.ActionSkillDefinition
import com.morgana.domain.content.ComboEntry
import com.morgana.domain.content.HitReaction
import com.morgana.domain.content.HitboxShape
import com.morgana.domain.content.SkillDamageKind
import com.morgana.domain.content.SkillHit
import com.morgana.domain.content.SkillHitbox
import com.morgana.domain.content.WeaponSetDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.item.EquipmentLoadout
import com.morgana.domain.item.EquipmentSlot
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemStack
import com.morgana.domain.item.ItemType
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.replay.StateHasher
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.ContentValidator
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** Gear that grants action skills while worn (`grantedActionSkillIds`) and teaches them after enough uses (`skillLearnUses`). */
class ItemGrantedSkillsTest {

    private fun skill(id: Int, name: String) = ActionSkillDefinition(
        id = id, name = name, startupTicks = 1, activeTicks = 1, recoveryTicks = 2,
        hitboxes = listOf(SkillHitbox(1, 1, HitboxShape.CIRCLE, radiusPixels = 64, hit = SkillHit(SkillDamageKind.MELEE, 100, reaction = HitReaction.NONE)))
    )

    private fun buildSim(wearCharm: Boolean = true): WorldSimulation {
        val base = MorganaClassic.COMPILED.definition
        val sim = WorldSimulation(SeededRandomSource(7L), game = CompiledGame.compile(base.copy(combat = base.combat.copy(module = "action"))))
        sim.registerMap(MapDefinition(id = 1, name = "Arena", width = 20, height = 20))
        sim.items[1] = ItemDefinition(id = 1, name = "Sword", type = ItemType.WEAPON, equipSlot = "WEAPON", weaponType = "sword", attackDamage = 5)
        sim.items[2] = ItemDefinition(id = 2, name = "Whirl Charm", type = ItemType.ARMOR, equipSlot = "ARMOR", grantedActionSkillIds = listOf(5), skillLearnUses = 3)
        sim.actionSkills[1] = skill(1, "Slash")
        sim.actionSkills[5] = skill(5, "Whirl")
        sim.weaponSets[1] = WeaponSetDefinition(id = 1, name = "Sword", weaponTypes = setOf("sword"), entries = listOf(ComboEntry("LMB", 1)))
        val worn = buildMap {
            put(EquipmentSlot.WEAPON, ItemStack(1, 1))
            if (wearCharm) put(EquipmentSlot.ARMOR, ItemStack(2, 1))
        }
        sim.spawnOrUpdatePlayer(
            CharacterState(id = "p1", accountId = "a1", name = "Ada", position = WorldPosition.fromTile(1, 5, 5), equipment = EquipmentLoadout(worn))
                .recalculateVitals(sim.game, sim.items, refill = true)
        )
        return sim
    }

    private fun WorldSimulation.useSkill(id: Int) {
        handleAction("p1", "skill", mapOf("skillId" to id.toString()))
    }

    private fun WorldSimulation.finishSkill() = repeat(10) { stepTick() }

    @Test
    fun `worn gear lets the player use its skill and enough uses teach it`() {
        val sim = buildSim()
        sim.useSkill(5)
        assertEquals(5, sim.actionStates["p1"]?.skillId)
        assertEquals(1, sim.players.getValue("p1").itemSkillUses[5])
        sim.finishSkill()
        sim.useSkill(5); sim.finishSkill()
        assertFalse(5 in sim.players.getValue("p1").learnedItemSkillIds)
        sim.useSkill(5); sim.finishSkill()
        val p = sim.players.getValue("p1")
        assertTrue(5 in p.learnedItemSkillIds)
        assertFalse(5 in p.itemSkillUses)

        // Learned: still usable after the charm comes off.
        sim.players["p1"] = p.copy(equipment = EquipmentLoadout(mapOf(EquipmentSlot.WEAPON to ItemStack(1, 1))))
        sim.useSkill(5)
        assertEquals(5, sim.actionStates["p1"]?.skillId)
    }

    @Test
    fun `a skill no worn gear grants is refused`() {
        val sim = buildSim(wearCharm = false)
        sim.useSkill(5)
        assertEquals(0, sim.actionStates["p1"]?.skillId ?: 0)
        sim.useSkill(1) // the weapon set's own skill is not a gear skill either
        assertEquals(0, sim.actionStates["p1"]?.skillId ?: 0)
    }

    @Test
    fun `a running skill is not cut before its cancel point`() {
        val sim = buildSim()
        sim.handleAction("p1", "input", mapOf("token" to "LMB"))
        assertEquals(1, sim.actionStates["p1"]?.skillId)
        sim.useSkill(5)
        assertEquals(1, sim.actionStates["p1"]?.skillId)
    }

    @Test
    fun `default fields leave the state hash unchanged`() {
        val sim = buildSim()
        assertFalse(StateHasher.canonicalState(sim).contains("learnedItemSkillIds"))
    }

    @Test
    fun `validation catches unknown skills and non-gear`() {
        val cat = ContentCatalog(
            items = mapOf(
                1 to ItemDefinition(id = 1, name = "Charm", type = ItemType.ARMOR, equipSlot = "ARMOR", grantedActionSkillIds = listOf(99)),
                2 to ItemDefinition(id = 2, name = "Herb", type = ItemType.CONSUMABLE, grantedActionSkillIds = listOf(5))
            ),
            actionSkills = mapOf(5 to skill(5, "Whirl"))
        )
        val codes = ContentValidator.validate(cat, MorganaClassic.COMPILED.definition).issues.map { it.code to it.pointer }
        assertTrue(("missing_reference" to "/grantedActionSkillIds/0") in codes, "$codes")
        assertTrue(("not_gear" to "/grantedActionSkillIds") in codes, "$codes")
    }
}
