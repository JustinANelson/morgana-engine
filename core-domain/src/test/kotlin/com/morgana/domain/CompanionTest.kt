package com.morgana.domain

import com.morgana.domain.content.CompanionTraits
import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.content.PetTraits
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.replay.StateHasher
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.stats.VitalState
import com.morgana.domain.systems.companionDamage
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.ContentValidator
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import kotlin.math.abs

/** Companions: allies a script brings along (`world.set_companions`) that follow and fight for their character. */
class CompanionTest {
    private val blade = NpcDefinition(
        id = 40, name = "Blade", behavior = NpcBehavior.FRIENDLY_ROAM, vitals = mapOf("hp" to 50), attackDamage = 10, attackSpeedTicks = 5, moveSpeedTicks = 4,
        companion = CompanionTraits(followDistance = 2, engageRangeTiles = 7, attackRangeTiles = 1, damagePerOwnerLevelPercent = 50)
    )
    private val caster = NpcDefinition(
        id = 41, name = "Caster", behavior = NpcBehavior.FRIENDLY_ROAM, vitals = mapOf("hp" to 50), attackDamage = 8, attackSpeedTicks = 5, moveSpeedTicks = 4,
        companion = CompanionTraits(attackRangeTiles = 4, attackAnimationId = 3)
    )
    private val third = blade.copy(id = 42, name = "Third")
    private val rat = NpcDefinition(id = 31, name = "Rat", behavior = NpcBehavior.ATTACK_ON_SIGHT, vitals = mapOf("hp" to 500), attackDamage = 1, xpReward = 12L)

    private fun world(): WorldSimulation {
        val sim = WorldSimulation(SeededRandomSource(1L), game = MorganaClassic.COMPILED)
        for (d in listOf(blade, caster, third, rat)) sim.npcs[d.id] = d
        sim.registerMap(MapDefinition(id = 1, name = "Field", width = 40, height = 20))
        sim.registerMap(MapDefinition(id = 2, name = "Wood", width = 20, height = 20))
        sim.spawnOrUpdatePlayer(
            CharacterState(
                id = "h", accountId = "a", name = "h", level = 3, attributes = mapOf("str" to 10, "def" to 10, "agi" to 10, "vit" to 10),
                position = WorldPosition.fromTile(1, 5, 5, Direction.DOWN)
            ).recalculateVitals(sim.game, sim.items, refill = true)
        )
        return sim
    }

    private fun WorldSimulation.party() = mapNpcs.values.flatten().filter { it.ownerId == "h" && it.instanceId.startsWith("companion-") }
    private fun WorldSimulation.ratHp() = mapNpcs.getValue(1).first { it.instanceId == "rat1" }.vitals.getValue("hp").cur
    private fun WorldSimulation.addRat(x: Int, y: Int) =
        mapNpcs.getOrPut(1) { mutableListOf() }.add(MapNpcInstance("rat1", 0, 31, 1, x, y, x, y, vitals = mapOf("hp" to VitalState(500, 500))))

    @Test
    fun `a script sets the party, unknown ids are dropped and the list is capped`() {
        val sim = world()
        sim.applyScriptEffect(ScriptEffect.SetCompanions("h", listOf(40, 31, 40, 41, 42)))
        assertEquals(listOf(40, 41), sim.players.getValue("h").companionNpcIds, "not-companions and repeats dropped, cut to maxCompanions 2")
        sim.stepTick()
        assertEquals(2, sim.party().size)
        assertTrue(sim.party().all { abs(it.tileX - 5) <= 2 && abs(it.tileY - 5) <= 2 }, "they appear beside the character")
        assertEquals(2, sim.party().map { it.tileX to it.tileY }.toSet().size, "on different tiles")
        sim.applyScriptEffect(ScriptEffect.SetCompanions("h", emptyList()))
        sim.stepTick()
        assertTrue(sim.party().isEmpty(), "an empty list sends them home")
    }

    @Test
    fun `companions follow across maps and leave with their character`() {
        val sim = world()
        sim.applyScriptEffect(ScriptEffect.SetCompanions("h", listOf(40)))
        sim.stepTick()
        sim.spawnOrUpdatePlayer(sim.players.getValue("h").copy(position = WorldPosition.fromTile(1, 14, 5, Direction.DOWN)))
        repeat(60) { sim.stepTick() }
        val c = sim.party().single()
        assertTrue(abs(c.tileX - 14) + abs(c.tileY - 5) <= 3, "it kept up: ${c.tileX},${c.tileY}")
        sim.spawnOrUpdatePlayer(sim.players.getValue("h").copy(position = WorldPosition.fromTile(2, 8, 8, Direction.DOWN)))
        sim.stepTick()
        assertEquals(2, sim.party().single().mapId)
        sim.removePlayer("h")
        sim.stepTick()
        assertTrue(sim.party().isEmpty(), "a companion does not outlive its character's visit")
    }

    @Test
    fun `a melee companion closes in and hits, scaled by its character's level`() {
        val sim = world()
        assertEquals(20, companionDamage(blade, 3), "10 grown by 50% for each of two levels")
        sim.applyScriptEffect(ScriptEffect.SetCompanions("h", listOf(40)))
        sim.stepTick()
        sim.addRat(10, 5)
        repeat(60) { sim.stepTick() }
        assertTrue(sim.ratHp() < 500, "the rat was hit")
    }

    @Test
    fun `a ranged companion strikes from range without walking up`() {
        val sim = world()
        sim.applyScriptEffect(ScriptEffect.SetCompanions("h", listOf(41)))
        sim.stepTick()
        val start = sim.party().single()
        sim.addRat(start.tileX + 3, start.tileY)
        val events = (1..6).flatMap { sim.stepTick() }
        assertTrue(sim.ratHp() < 500, "hit from three tiles")
        assertTrue(events.any { it is com.morgana.domain.sim.WorldSimulationEvent.AnimationTriggered && it.animationId == 3 }, "with its animation")
    }

    @Test
    fun `pets and companions do not clear each other, and empty lists leave the state hash alone`() {
        val sim = world()
        assertFalse(StateHasher.canonicalState(sim).contains("companionNpcIds"))
        sim.npcs[30] = NpcDefinition(id = 30, name = "Fox", behavior = NpcBehavior.FRIENDLY_ROAM, vitals = mapOf("hp" to 50), pet = PetTraits())
        sim.spawnOrUpdatePlayer(sim.players.getValue("h").copy(activePetNpcId = 30, pets = mapOf(30 to com.morgana.domain.entity.PetState())))
        sim.applyScriptEffect(ScriptEffect.SetCompanions("h", listOf(40)))
        repeat(5) { sim.stepTick() }
        assertEquals(2, sim.mapNpcs.values.flatten().count { it.ownerId == "h" }, "the pet and the companion both stay")
    }

    @Test
    fun `companions path around walls instead of getting stuck`() {
        val sim = world()
        // U-shaped wall at x=8 blocking the direct line between companion (near x=5,y=5) and owner (x=12,y=5).
        val baseMap = sim.maps.getValue(1)
        val cells = baseMap.cells.toMutableList()
        fun block(x: Int, y: Int) {
            val idx = baseMap.cellIndex(x, y)
            cells[idx] = cells[idx].copy(attribute = com.morgana.domain.map.TileAttribute.Blocked)
        }
        for (y in 2..8) block(8, y)
        for (x in 5..8) { block(x, 2); block(x, 8) }
        sim.registerMap(baseMap.copy(cells = cells))

        sim.applyScriptEffect(ScriptEffect.SetCompanions("h", listOf(40)))
        sim.stepTick()
        sim.spawnOrUpdatePlayer(sim.players.getValue("h").copy(position = WorldPosition.fromTile(1, 12, 5, Direction.DOWN)))
        repeat(120) { sim.stepTick() }
        val c = sim.party().single()
        assertTrue(abs(c.tileX - 12) + abs(c.tileY - 5) <= 3, "companion navigated around wall to owner: ${c.tileX},${c.tileY}")
    }

    @Test
    fun `validation keeps companions friendly and in range`() {
        val bad = blade.copy(behavior = NpcBehavior.ATTACK_ON_SIGHT, companion = CompanionTraits(attackRangeTiles = 0))
        val codes = ContentValidator.validate(ContentCatalog(npcs = mapOf(40 to bad)), MorganaClassic.COMPILED.definition).issues.map { it.code to it.pointer }
        assertTrue(("companion_not_friendly" to "/behavior") in codes, "$codes")
        assertTrue(("out_of_range" to "/companion/attackRangeTiles") in codes, "$codes")
    }

    @Test
    fun `comp_hp and comp_atk variables boost companion spawned HP and attack damage`() {
        val baseSim = world()
        baseSim.applyScriptEffect(ScriptEffect.SetCompanions("h", listOf(40)))
        baseSim.stepTick()
        val baseComp = baseSim.party().single()
        val baseMaxHp = baseComp.vitals.getValue("hp").max
        baseSim.addRat(baseComp.tileX + 1, baseComp.tileY)
        repeat(6) { baseSim.stepTick() }
        val baseDamageDealt = 500 - baseSim.ratHp()

        val boostedSim = world()
        boostedSim.spawnOrUpdatePlayer(
            boostedSim.players.getValue("h").copy(variables = mapOf("comp_hp_30" to 120, "comp_atk_30" to 25))
        )
        boostedSim.applyScriptEffect(ScriptEffect.SetCompanions("h", listOf(40)))
        boostedSim.stepTick()
        val boostedComp = boostedSim.party().single()
        val boostedMaxHp = boostedComp.vitals.getValue("hp").max
        assertEquals(baseMaxHp + 120, boostedMaxHp)
        boostedSim.addRat(boostedComp.tileX + 1, boostedComp.tileY)
        repeat(6) { boostedSim.stepTick() }
        val boostedDamageDealt = 500 - boostedSim.ratHp()
        assertTrue(boostedDamageDealt > baseDamageDealt, "expected $boostedDamageDealt > $baseDamageDealt")
    }
}
