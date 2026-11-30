package com.morgana.domain

import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.GuildDocument
import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.event.EventCommand
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.GameDefinitionValidator
import com.morgana.domain.game.GuildDonationsDefinition
import com.morgana.domain.game.GuildLevelDefinition
import com.morgana.domain.game.MasteryCurve
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.SkillMasteryConfig
import com.morgana.domain.game.SkillMasteryProgressMode
import com.morgana.domain.game.TrainingConfig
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
import com.morgana.domain.sim.onActionCombatHitLanded
import com.morgana.domain.sim.skillMasteryDamageMultiplierPercent
import com.morgana.domain.sim.weaponProficiencyDamageMultiplierPercent
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.stats.VitalState
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class MasteryCurveAndGuildDonationTest {

    // ---- curve math ----

    @Test
    fun `exponent 1 keeps the classic linear curve and larger exponents grow faster`() {
        assertEquals(25 * 7, MasteryCurve.toNext(25, 1.0, 7))
        assertEquals(25, MasteryCurve.toNext(25, 1.6, 1))
        assertEquals(Math.round(25 * Math.pow(10.0, 1.6)).toInt(), MasteryCurve.toNext(25, 1.6, 10))
        assertTrue(MasteryCurve.toNext(25, 1.6, 40) > MasteryCurve.toNext(25, 1.0, 40) * 8)
    }

    @Test
    fun `the damage bonus slows to the tail rate above the soft cap`() {
        // +2% for levels 2..20 (19 levels = 38%), then +0.5% for each level above 20.
        assertEquals(380, MasteryCurve.bonusPermille(20, 2, 20, 5))
        assertEquals(380 + 30 * 5, MasteryCurve.bonusPermille(50, 2, 20, 5))
        assertEquals(98 * 10, MasteryCurve.bonusPermille(50, 2, 0, 5), "no soft cap: the full rate all the way")
    }

    @Test
    fun `level gap scales damage progress up for stronger targets and to nothing for trivial ones`() {
        val sm = SkillMasteryConfig(progressMode = SkillMasteryProgressMode.DAMAGE, progressPerTargetLife = 1000,
            levelGapBonusPercentPerLevel = 10, maxLevelGapBonusPercent = 50, levelGapPenaltyPercentPerLevel = 15, trivialLevelGap = 6)
        assertEquals(100, sm.levelGapPercent(10, 10))
        assertEquals(130, sm.levelGapPercent(10, 13))
        assertEquals(150, sm.levelGapPercent(10, 30), "capped")
        assertEquals(70, sm.levelGapPercent(10, 8))
        assertEquals(25, sm.levelGapPercent(10, 5))
        assertEquals(0, sm.levelGapPercent(10, 4), "6 levels below is trivial")
        assertEquals(250, sm.damageProgress(50, 200, 10, 10), "a quarter of an even monster's life")
        assertEquals(1, sm.damageProgress(1, 100_000, 10, 10), "chip damage on a huge boss still counts")
        assertEquals(0, sm.damageProgress(500, 200, 10, 4))
    }

    // ---- damage-mode skill mastery in the simulation ----

    private val wolf = NpcDefinition(id = 7, name = "Wolf", behavior = NpcBehavior.ATTACK_ON_SIGHT, level = 12, vitals = mapOf("hp" to 400))

    private fun combatSim(donations: GuildDonationsDefinition? = null): WorldSimulation {
        val def = MorganaClassic.definition.copy(
            weaponProficiency = WeaponProficiencyConfig(maxLevel = 50, hitsPerLevel = 5, levelCurveExponent = 1.0,
                damageBonusPercentPerLevel = 2, softCapLevel = 20, tailDamagePermillePerLevel = 5,
                weaponTypes = listOf(WeaponTypeDefinition("sword", "Sword"))),
            skillMastery = SkillMasteryConfig(maxLevel = 50, usesPerLevel = 1000, levelCurveExponent = 1.0,
                progressMode = SkillMasteryProgressMode.DAMAGE, progressPerTargetLife = 1000),
            training = TrainingConfig(),
            guildDonations = donations
        )
        val s = WorldSimulation(SeededRandomSource(3L), game = CompiledGame.compile(def))
        s.registerMap(MapDefinition(id = 1, name = "Field", width = 20, height = 20))
        s.items[1] = ItemDefinition(id = 1, name = "Iron Sword", type = ItemType.WEAPON, weaponType = "sword", attackDamage = 10)
        s.npcs[7] = wolf
        s.mapNpcs[1] = mutableListOf(MapNpcInstance("w", 0, 7, 1, 10, 10, 10, 10, vitals = mapOf("hp" to VitalState(400, 400))))
        val hero = CharacterState(id = "hero", accountId = "a", name = "Hero", level = 10, position = WorldPosition.fromTile(1, 11, 10, Direction.LEFT),
            equipment = EquipmentLoadout(mapOf(EquipmentSlot.WEAPON to ItemStack(1, 1))))
        s.spawnOrUpdatePlayer(hero)
        return s
    }

    /** Takes [damage] off the wolf as a landed hit would, then runs the mastery hook with the wolf as it was before. */
    private fun WorldSimulation.hitWolf(damage: Int, out: MutableList<WorldSimulationEvent> = mutableListOf()) {
        val list = mapNpcs.getValue(1)
        val before = list[0]
        val life = before.vitals.getValue("hp")
        list[0] = before.copy(vitals = mapOf("hp" to life.copy(cur = (life.cur - damage).coerceAtLeast(0))))
        onActionCombatHitLanded("hero", 1, out, target = before)
    }

    @Test
    fun `damage mode earns skill progress from life taken and the level gap, and weapons still count hits`() {
        val s = combatSim()
        s.hitWolf(100) // a quarter of a level-12 wolf's life, 2 levels above a level-10 hero: 250 * 120% = 300
        var p = s.players.getValue("hero")
        assertEquals(300, p.skillMasteryProgressFor(1))
        assertEquals(1, p.weaponProficiencyHitsFor("sword"))

        s.hitWolf(1000) // overkill: only the 300 life left counts -> 750 * 120% = 900, and level 1 needs 1000
        p = s.players.getValue("hero")
        assertEquals(2, p.skillMasteryLevel(1))
        assertEquals(200, p.skillMasteryProgressFor(1))
    }

    @Test
    fun `mastery bonuses follow the soft-capped curve`() {
        val s = combatSim()
        val hero = s.players.getValue("hero")
        s.spawnOrUpdatePlayer(hero.copy(weaponProficiencyLevels = mapOf("sword" to 50), skillMasteryLevels = mapOf(1 to 20)))
        val p = s.players.getValue("hero")
        assertEquals(153, s.weaponProficiencyDamageMultiplierPercent(p, "sword"), "38% to level 20, then 30 x 0.5%")
        assertEquals(138L, s.skillMasteryDamageMultiplierPercent(p, 1))
    }

    // ---- guild donations ----

    private val ore = ItemDefinition(id = 21, name = "Copper Ore", type = ItemType.MATERIAL, price = 4, stackable = true, maxStack = 99)
    private val hide = ItemDefinition(id = 30, name = "Boar Leather", type = ItemType.MATERIAL, price = 10, stackable = true, maxStack = 99)
    private val rune = ItemDefinition(id = 385, name = "Fang Rune", type = ItemType.MATERIAL, price = 200, stackable = true, maxStack = 99,
        gem = com.morgana.domain.item.GemEffect())
    private val potion = ItemDefinition(id = 4, name = "Potion", type = ItemType.CONSUMABLE, price = 20, stackable = true, maxStack = 99)
    private val merit = ItemDefinition(id = 900, name = "Guild Merit", type = ItemType.MATERIAL, stackable = true, maxStack = 999, boundOnPickup = true)

    private val rules = GuildDonationsDefinition(
        itemPoints = mapOf(30 to 25), materialPricePercent = 100, rewardItemId = 900, pointsPerReward = 100,
        levels = listOf(GuildLevelDefinition(0, "Founded"), GuildLevelDefinition(300, "Rising", xpPercent = 5, masteryPercent = 10))
    )

    private fun guildSim(): WorldSimulation {
        val s = combatSim(rules)
        listOf(ore, hide, rune, potion, merit).forEach { s.items[it.id] = it }
        s.guilds["g1"] = GuildDocument("g1", "Hallkeepers", "HK", "hero", mapOf("hero" to "Founder"))
        val hero = s.players.getValue("hero")
        val inv = hero.inventory.addItem(ore, 50).updatedInventory.addItem(hide, 6).updatedInventory
            .addItem(rune, 1).updatedInventory.addItem(potion, 3).updatedInventory
        s.spawnOrUpdatePlayer(hero.copy(guildId = "g1", guildRank = "Founder", inventory = inv))
        return s
    }

    private fun WorldSimulation.run(cmd: EventCommand) =
        mutableListOf<WorldSimulationEvent>().also { executeEventCommands("hero", 1, listOf(cmd), it) }

    @Test
    fun `donating sinks accepted materials, levels the guild and pays merits`() {
        val s = guildSim()
        val out = s.run(EventCommand.GuildDonate())
        val p = s.players.getValue("hero")
        val g = s.guilds.getValue("g1")
        // 50 ore x 4 (price) + 6 leather x 25 (listed) = 350; the rune (a gem) and the potion are not accepted.
        assertEquals(350L, g.contributionPoints)
        assertEquals(350L, g.memberContributions["hero"])
        assertEquals(0, p.inventory.totalCountOf(21))
        assertEquals(0, p.inventory.totalCountOf(30))
        assertEquals(1, p.inventory.totalCountOf(385))
        assertEquals(3, p.inventory.totalCountOf(4))
        assertEquals(3, p.inventory.totalCountOf(900), "one merit per 100 points")
        assertEquals(2, rules.levelFor(g.contributionPoints))
        assertTrue(out.any { it is WorldSimulationEvent.ChatEmitted && "guild level 2" in it.message })
        assertTrue(out.any { it is WorldSimulationEvent.GuildBankChanged }, "the server is told to save the guild")
    }

    @Test
    fun `a single-item donation takes only that item and a guildless player is refused`() {
        val s = guildSim()
        s.run(EventCommand.GuildDonate(itemId = 21, amount = 10))
        assertEquals(40, s.players.getValue("hero").inventory.totalCountOf(21))
        assertEquals(40L, s.guilds.getValue("g1").contributionPoints)

        s.spawnOrUpdatePlayer(s.players.getValue("hero").copy(guildId = null, guildRank = ""))
        val out = s.run(EventCommand.GuildDonate())
        assertTrue(out.any { it is WorldSimulationEvent.ChatEmitted && "Only guild members" in it.message })
        assertEquals(40, s.players.getValue("hero").inventory.totalCountOf(21))
    }

    @Test
    fun `guild level perks boost skill mastery progress`() {
        val s = guildSim()
        s.run(EventCommand.GuildDonate()) // reaches level 2: +10% mastery
        s.hitWolf(100)
        assertEquals(330, s.players.getValue("hero").skillMasteryProgressFor(1), "300 x 110%")
    }

    @Test
    fun `the validator rejects bad curves and unordered guild levels`() {
        val bad = MorganaClassic.definition.copy(
            skillMastery = SkillMasteryConfig(levelCurveExponent = 5.0, progressMode = "NOPE"),
            guildDonations = GuildDonationsDefinition(levels = listOf(GuildLevelDefinition(100), GuildLevelDefinition(50)))
        )
        val paths = GameDefinitionValidator.validate(bad).map { it.pointer }
        assertTrue("/skillMastery/levelCurveExponent" in paths, "$paths")
        assertTrue("/skillMastery/progressMode" in paths, "$paths")
        assertTrue("/guildDonations/levels/1/points" in paths, "$paths")
    }
}
