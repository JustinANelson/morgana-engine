package com.morgana.script.luak

import com.morgana.domain.content.ActionSkillDefinition
import com.morgana.domain.content.ComboEntry
import com.morgana.domain.content.HitReaction
import com.morgana.domain.content.HitboxShape
import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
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
import com.morgana.domain.map.MapNpcSpawnSlot
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** `register.combat_observer{ after_skill_hit }`: Lua hears each landed action-combat skill hit, with its reaction, and may act on it. */
class LuaSkillHitObserverTest {
    private fun skill(id: Int, reaction: HitReaction) = ActionSkillDefinition(
        id = id, name = "Skill $id", startupTicks = 1, activeTicks = 1, recoveryTicks = 2,
        hitboxes = listOf(
            SkillHitbox(
                1, 1, HitboxShape.CIRCLE, radiusPixels = 64,
                hit = SkillHit(SkillDamageKind.MELEE, 100, reaction = reaction, reactionTicks = if (reaction == HitReaction.NONE) 0 else 10)
            )
        )
    )

    private fun world(): WorldSimulation {
        val base = MorganaClassic.COMPILED.definition
        val sim = WorldSimulation(
            SeededRandomSource(7L), game = CompiledGame.compile(base.copy(combat = base.combat.copy(module = "action"))), scripts = LuakScriptRuntime()
        )
        sim.npcs[10] = NpcDefinition(
            id = 10, name = "Dummy", behavior = NpcBehavior.ATTACK_ON_SIGHT, aggroRangeTiles = 1, vitals = mapOf("hp" to 100_000), attackDamage = 0
        )
        sim.registerMap(MapDefinition(id = 1, name = "Arena", width = 20, height = 20, npcSpawns = listOf(MapNpcSpawnSlot(slotIndex = 0, npcId = 10, spawnX = 6, spawnY = 5))))
        sim.items[1] = ItemDefinition(id = 1, name = "Sword", type = ItemType.WEAPON, equipSlot = "WEAPON", weaponType = "sword", attackDamage = 5)
        sim.actionSkills[1] = skill(1, HitReaction.KNOCKDOWN)
        sim.actionSkills[2] = skill(2, HitReaction.NONE)
        sim.weaponSets[1] = WeaponSetDefinition(id = 1, name = "Sword", weaponTypes = setOf("sword"), entries = listOf(ComboEntry("LMB", 1), ComboEntry("RMB", 2)))
        sim.spawnOrUpdatePlayer(
            CharacterState(
                id = "p1", accountId = "a1", name = "Ada", position = WorldPosition.fromTile(1, 5, 5),
                equipment = EquipmentLoadout(mapOf(EquipmentSlot.WEAPON to ItemStack(1, 1)))
            ).recalculateVitals(sim.game, sim.items, refill = true)
        )
        sim.stepTick()
        return sim
    }

    private fun WorldSimulation.dummyHp() = mapNpcs.getValue(1).first { it.spawnSlotIndex == 0 }.vitals.getValue("hp").cur

    @Test
    fun `a skill hit reaches Lua with its reaction, and Lua can follow it up`() {
        val sim = world()
        sim.scripts.loadModule(
            "link.lua", """
            register.combat_observer{ after_skill_hit = function(player, hit, world)
              world.set_state("last", { reaction = hit.reaction, skill = hit.skill_id, npc = hit.npc_id, who = player.id,
                                        killed = tostring(hit.killed), dealt = hit.damage })
              if hit.reaction == "KNOCKDOWN" then
                world.damage_npc(hit.map_id, hit.instance_id, 1000, "hp", player.id)
                world.floating_text(hit.map_id, hit.x, hit.y, "LINK", "script")
              end
            end }""", sim.asScriptWorldView()
        )
        val before = sim.dummyHp()
        sim.playerAttack("p1") // LMB: the knockdown skill
        val events = (1..10).flatMap { sim.stepTick() }
        val last = sim.asScriptWorldView().getState("last")!!
        assertEquals("KNOCKDOWN", last["reaction"])
        assertEquals("1", last["skill"])
        assertEquals("10", last["npc"])
        assertEquals("p1", last["who"])
        assertEquals("false", last["killed"])
        val dealt = last.getValue("dealt").toInt()
        assertTrue(dealt > 0)
        assertEquals(before - dealt - 1000, sim.dummyHp(), "the skill's damage and the Lua follow-up both landed")
        assertTrue(events.any { it is WorldSimulationEvent.FloatingTextEmitted && it.text == "LINK" })
    }
}
