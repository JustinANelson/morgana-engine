package com.morgana.domain

import com.morgana.domain.combat.ActionCombatModule
import com.morgana.domain.combat.actionDefence
import com.morgana.domain.content.ActionSkillDefinition
import com.morgana.domain.content.BossEncounter
import com.morgana.domain.content.BossPhase
import com.morgana.domain.content.ComboEntry
import com.morgana.domain.content.HitboxShape
import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.content.SkillDamageKind
import com.morgana.domain.content.SkillHit
import com.morgana.domain.content.SkillHitbox
import com.morgana.domain.content.SkillProjectile
import com.morgana.domain.content.WeaponSetDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.NpcScale
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.item.EquipmentLoadout
import com.morgana.domain.item.EquipmentSlot
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemStack
import com.morgana.domain.item.ItemType
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapMoral
import com.morgana.domain.map.MapNpcSpawnSlot
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.sim.ModuleFlags
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.sim.spawnBulletPattern
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.stats.ActiveStatusEffect
import com.morgana.domain.stats.StatusEffectType
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** `combat.projectilesUseTargetDefence` (a shot meets the target's own defence) and bullet patterns that scale with the monster firing them. */
class ShotDefenceTest {
    private val shot = ActionSkillDefinition(
        id = 7, name = "Shot", startupTicks = 1, activeTicks = 2, recoveryTicks = 2,
        hitboxes = listOf(
            SkillHitbox(
                1, 1, HitboxShape.CIRCLE, radiusPixels = 8, hit = SkillHit(damageKind = SkillDamageKind.RANGED, damagePercent = 100),
                projectile = SkillProjectile(speedPixelsPerTick = 10, rangePixels = 320, freeAngle = true)
            )
        )
    )

    private fun world(onLanding: Boolean, crit: String = "0", npcDefence: Int = 10, moral: MapMoral = MapMoral.SAFE_ZONE, npc: Boolean = true): WorldSimulation {
        val base = MorganaClassic.definition
        val definition = base.copy(
            combat = base.combat.copy(ranged = "crit ? 200 - d.def : 100 - d.def", critChanceBp = crit, projectilesUseTargetDefence = onLanding)
        )
        val sim = WorldSimulation(SeededRandomSource(5L), game = CompiledGame.compile(definition))
        sim.modules = ModuleFlags.ALL_ENABLED
        sim.combat = ActionCombatModule()
        sim.npcs[9] = NpcDefinition(
            id = 9, name = "Dummy", behavior = NpcBehavior.PASSIVE, level = 1, attributes = mapOf("def" to npcDefence),
            vitals = mapOf("hp" to 100_000), attackDamage = 0, aggroRangeTiles = 0
        )
        sim.actionSkills[7] = shot
        sim.weaponSets[1] = WeaponSetDefinition(id = 1, name = "Set", skillIds = listOf(7), entries = listOf(ComboEntry("RMB", 7)))
        sim.registerMap(
            MapDefinition(
                id = 1, name = "Range", width = 24, height = 16, moral = moral,
                npcSpawns = if (npc) listOf(MapNpcSpawnSlot(0, 9, 8, 5)) else emptyList()
            )
        )
        sim.hero("ann", 4)
        return sim
    }

    private fun WorldSimulation.hero(id: String, x: Int, defence: Int = 10) = spawnOrUpdatePlayer(
        CharacterState(
            id = id, accountId = "a-$id", name = id, level = 10, attributes = mapOf("str" to 10, "def" to defence, "agi" to 10, "vit" to 200),
            position = WorldPosition.fromTile(1, x, 5, Direction.RIGHT)
        ).recalculateVitals(game, items, refill = true)
    )

    private fun WorldSimulation.fire(): List<WorldSimulationEvent> {
        handleAction("ann", "input", mapOf("token" to "RMB", "aimX" to "272", "aimY" to "176"))
        return (1..30).flatMap { stepTick() }
    }

    private fun WorldSimulation.npcDamage(): Int { fire(); return 100_000 - mapNpcs.getValue(1).single().vitals.getValue("hp").cur }

    @Test
    fun `a shot meets the monster's own defence when the game asks for it`() {
        val soft = world(onLanding = true, npcDefence = 0).npcDamage()
        val hard = world(onLanding = true, npcDefence = 60).npcDamage()
        assertTrue(soft > hard * 2, "100 against 40 before class bonuses, got $soft and $hard")
    }

    @Test
    fun `by default a shot's damage is fixed when fired`() {
        assertEquals(world(onLanding = false, npcDefence = 0).npcDamage(), world(onLanding = false, npcDefence = 60).npcDamage())
    }

    @Test
    fun `a critical shot keeps its critical damage on landing`() {
        val plain = world(onLanding = true, crit = "0", npcDefence = 0).npcDamage()
        val crit = world(onLanding = true, crit = "10000", npcDefence = 0).npcDamage()
        assertEquals(plain * 2, crit)
    }

    @Test
    fun `a shot meets another player's defence and shows a critical hit`() {
        fun damageOn(defence: Int): Pair<Int, List<WorldSimulationEvent>> {
            val sim = world(onLanding = true, crit = "10000", moral = MapMoral.ARENA, npc = false)
            sim.hero("bob", 8, defence)
            val full = sim.players.getValue("bob").vitals.getValue("hp").cur
            val events = sim.fire()
            return full - sim.players.getValue("bob").vitals.getValue("hp").cur to events
        }
        val (soft, events) = damageOn(0)
        val (hard, _) = damageOn(60)
        assertTrue(soft > hard && hard > 0, "got $soft and $hard")
        assertTrue(events.filterIsInstance<WorldSimulationEvent.FloatingTextEmitted>().any { it.category == "CRIT_DAMAGE" })
    }

    private fun areaDamage(hitsPlayers: Boolean, percent: Int = 100, targetX: Int = 8, moral: MapMoral = MapMoral.ARENA): Int {
        val base = world(onLanding = false, moral = moral, npc = false)
        val definition = base.game.definition
        val sim = WorldSimulation(
            SeededRandomSource(5L),
            game = CompiledGame.compile(definition.copy(combat = definition.combat.copy(areaSkillsHitPlayers = hitsPlayers, pvpDamagePercent = percent)))
        )
        sim.modules = ModuleFlags.ALL_ENABLED
        sim.combat = ActionCombatModule()
        sim.actionSkills[8] = ActionSkillDefinition(
            id = 8, name = "Blast", startupTicks = 1, activeTicks = 2, recoveryTicks = 2,
            hitboxes = listOf(SkillHitbox(1, 2, HitboxShape.CIRCLE, radiusPixels = 40, hit = SkillHit(damageKind = SkillDamageKind.RANGED), groundTarget = true, maxRangePixels = 300))
        )
        sim.weaponSets[1] = WeaponSetDefinition(id = 1, name = "Set", skillIds = listOf(8), entries = listOf(ComboEntry("RMB", 8)))
        sim.registerMap(base.maps.getValue(1))
        sim.hero("ann", 4)
        sim.hero("bob", targetX)
        val annFull = sim.players.getValue("ann").vitals.getValue("hp").cur
        val full = sim.players.getValue("bob").vitals.getValue("hp").cur
        sim.fire()
        assertEquals(annFull, sim.players.getValue("ann").vitals.getValue("hp").cur, "never its own user")
        return full - sim.players.getValue("bob").vitals.getValue("hp").cur
    }

    @Test
    fun `an area skill strikes players only when the game asks, and only where PvP is on`() {
        assertEquals(0, areaDamage(hitsPlayers = false))
        assertTrue(areaDamage(hitsPlayers = true) > 0)
        assertEquals(0, areaDamage(hitsPlayers = true, targetX = 16), "outside the blast")
        assertEquals(0, areaDamage(hitsPlayers = true, moral = MapMoral.SAFE_ZONE))
    }

    @Test
    fun `pvpDamagePercent scales what players do to each other`() {
        val full = areaDamage(hitsPlayers = true)
        assertEquals(full / 4, areaDamage(hitsPlayers = true, percent = 25))
    }

    @Test
    fun `a pattern scales with the monster firing it only when asked`() {
        val sim = world(onLanding = false)
        sim.npcs[9] = sim.npcs.getValue(9).copy(encounter = BossEncounter(phases = listOf(BossPhase(attackPercent = 200))))
        val list = sim.mapNpcs.getValue(1)
        list[0] = list[0].copy(scale = NpcScale(attackPercent = 150))
        fun damage(source: String, scaled: Boolean): Int {
            sim.mapProjectiles.clear()
            sim.spawnBulletPattern(ScriptEffect.SpawnBulletPattern(mapId = 1, sourceEntityId = source, tileX = 8, tileY = 5, count = 1, damage = 10, scaleWithSource = scaled), mutableListOf())
            return sim.mapProjectiles.getValue(1).single().damage
        }
        val boss = list[0].instanceId
        assertEquals(10, damage(boss, scaled = false))
        assertEquals(30, damage(boss, scaled = true), "tier scaling 150% times the phase's 200%")
        assertEquals(10, damage("nobody", scaled = true), "an unknown source changes nothing")
    }

    @Test
    fun `a shield takes its strength in percent off enemy hits when the game says so`() {
        fun hit(on: Boolean, vararg strengths: Int): Int {
            val base = MorganaClassic.definition
            val sim = WorldSimulation(SeededRandomSource(5L), game = CompiledGame.compile(base.copy(tuning = base.gameplayTuning.copy(shieldStatusBlocksPercent = on))))
            sim.combat = ActionCombatModule()
            sim.registerMap(MapDefinition(id = 1, name = "Range", width = 24, height = 16))
            sim.hero("ann", 4)
            val ann = sim.players.getValue("ann").let { p ->
                p.copy(statusEffects = strengths.map { ActiveStatusEffect("s$it", StatusEffectType.SHIELD, "ann", magnitude = it, remainingTicks = 100) })
            }
            return sim.actionDefence(ann, 5, 5, 50, mutableListOf())
        }
        assertEquals(50, hit(false, 40), "off by default: the effect has no rule of its own")
        assertEquals(50, hit(true))
        assertEquals(30, hit(true, 40))
        assertEquals(30, hit(true, 40, 20), "the strongest counts, they do not add up")
        assertEquals(5, hit(true, 100), "never more than 90 percent")
    }

    /** What a monster's bullet of 20 takes from a player in a vest of 10 defence and [plus] levels. */
    private fun bulletHit(formula: String?, plus: Int, vest: Boolean = true): Int {
        val base = MorganaClassic.definition
        val combat = if (formula == null) base.combat else base.combat.copy(damageTaken = formula)
        val sim = WorldSimulation(SeededRandomSource(5L), game = CompiledGame.compile(base.copy(combat = combat)))
        sim.combat = ActionCombatModule()
        sim.items[70] = ItemDefinition(id = 70, name = "Vest", type = ItemType.ARMOR, armorDefense = 10)
        sim.registerMap(MapDefinition(id = 1, name = "Range", width = 24, height = 16))
        sim.hero("ann", 6)
        val worn = if (vest) mapOf(EquipmentSlot.ARMOR to ItemStack(70, 1, plus = plus)) else emptyMap()
        sim.players["ann"] = sim.players.getValue("ann").copy(equipment = EquipmentLoadout(worn))
        val full = sim.players.getValue("ann").vitals.getValue("hp").cur
        sim.spawnBulletPattern(ScriptEffect.SpawnBulletPattern(mapId = 1, sourceEntityId = "monster", tileX = 3, tileY = 5, count = 1, damage = 20), mutableListOf())
        // The lowest point, before the player heals again.
        return full - (1..40).minOf { sim.stepTick(); sim.players.getValue("ann").vitals.getValue("hp").cur }
    }

    @Test
    fun `worn armour and its plus levels lower a monster's bullet when the game gives a formula`() {
        val formula = "damage * 100 / (100 + armor * 10)"
        assertEquals(20, bulletHit(null, plus = 5), "off by default: a bullet hits for its own damage")
        assertEquals(20, bulletHit(formula, plus = 0, vest = false))
        assertEquals(10, bulletHit(formula, plus = 0))
        assertTrue(bulletHit(formula, plus = 5) < 10, "every + level counts")
        assertEquals(1, bulletHit("0", plus = 0), "a hit never does less than 1")
    }
}
