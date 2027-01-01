package com.morgana.domain.game

import com.morgana.domain.explore.MapNode
import com.morgana.domain.explore.WorldMapLayout
import com.morgana.domain.item.AffixDefinition
import com.morgana.domain.item.AffixPosition
import com.morgana.domain.item.AffixStat
import com.morgana.domain.item.EquipmentLoadout
import com.morgana.domain.item.EquipmentSlot
import com.morgana.domain.item.GearRules
import com.morgana.domain.item.GemEffect
import com.morgana.domain.item.Inventory
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemRollText
import com.morgana.domain.item.ItemRoller
import com.morgana.domain.item.ItemRolls
import com.morgana.domain.item.ItemStack
import com.morgana.domain.item.ItemType
import com.morgana.domain.item.LootRules
import com.morgana.domain.item.RarityDefinition
import com.morgana.domain.item.RolledAffix
import com.morgana.domain.mail.MailRules
import com.morgana.domain.market.MarketRules
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.social.GuildRules
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test
import java.nio.charset.StandardCharsets
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.Paths

/**
 * Live differential parity test comparing Phase 1 Slice 2 C++20 `engine-domain` against Kotlin:
 * `ItemRoller`, `Inventory`, `EquipmentLoadout`, `PaperdollComposer`, `GuildRules`, `MailRules`, `MarketRules`, `WorldMapLayout`.
 */
class CppPhase1Slice2DifferentialTest {

    private fun findOracleBinary(): Path? {
        val repoRoot = Paths.get("..").toAbsolutePath().normalize()
        return listOf(
            repoRoot.resolve("build/cpp/tests/cpp/morgana_diff_oracle.exe"),
            repoRoot.resolve("build/cpp/tests/cpp/morgana_diff_oracle"),
            repoRoot.resolve("build/cpp/tests/cpp/Release/morgana_diff_oracle.exe"),
        ).firstOrNull { Files.isRegularFile(it) }
    }

    private fun runOracle(binary: Path, payload: String): String {
        val proc = ProcessBuilder(binary.toString()).redirectErrorStream(false).start()
        proc.outputStream.use { it.write(payload.toByteArray(StandardCharsets.UTF_8)) }
        val stdout = proc.inputStream.readBytes().toString(StandardCharsets.UTF_8).trim()
        val stderr = proc.errorStream.readBytes().toString(StandardCharsets.UTF_8).trim()
        assertEquals(0, proc.waitFor(), "morgana_diff_oracle exited non-zero: $stderr")
        return stdout
    }

    @Test
    fun `item rolls, inventory, equipment totals, paperdolls, guild, mail, market, and layout match Kotlin`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        val sword = ItemDefinition(
            id = 1, name = "Iron Sword", type = ItemType.WEAPON, price = 100,
            attackDamage = 20, attributeBonuses = mapOf("str" to 4),
            paperdollSpriteId = 11, paperdollOffHandSpriteId = 12
        )
        val armor = ItemDefinition(
            id = 2, name = "Plate Mail", type = ItemType.ARMOR, armorDefense = 15,
            attributeBonuses = mapOf("vit" to 5), vitalMaxBonuses = mapOf("hp" to 30),
            paperdollSpriteId = 21, paperdollTintHex = "#336699"
        )
        val potion = ItemDefinition(id = 3, name = "Salve", type = ItemType.CONSUMABLE, maxStack = 999)
        val ruby = ItemDefinition(
            id = 10, name = "Ruby", type = ItemType.MATERIAL,
            gem = GemEffect(attributeBonuses = mapOf("str" to 2), attackDamage = 3, xpPercent = 10)
        )
        val catalog = mapOf(1 to sword, 2 to armor, 3 to potion, 10 to ruby)

        val rules = LootRules(
            rarities = listOf(
                RarityDefinition(id = "common", name = "Common", weight = 60, affixesMin = 0, affixesMax = 0),
                RarityDefinition(id = "rare", name = "Rare", color = "#3b82f6", weight = 40, affixesMin = 2, affixesMax = 2, priceMultiplierPercent = 200, socketChanceBasisPoints = 5000, statPercent = 25)
            ),
            affixes = listOf(
                AffixDefinition(id = "cruel", name = "Cruel", position = AffixPosition.PREFIX, stat = AffixStat.ATTACK_DAMAGE, min = 3, max = 7, weight = 100),
                AffixDefinition(id = "bear", name = "of the Bear", position = AffixPosition.SUFFIX, stat = AffixStat.ATTRIBUTE, statId = "str", min = 2, max = 5, weight = 100),
                AffixDefinition(id = "keen", name = "Keen", position = AffixPosition.PREFIX, stat = AffixStat.CRIT_CHANCE_BP, min = 100, max = 250, weight = 80),
            )
        )

        // 1. ItemRoller
        val rng = SeededRandomSource(20270101L)
        val rolled = ItemRoller.roll(sword, 10, rules, rng)
        val sockets = ItemRoller.rollDropSockets(rolled, rules, 3, rng)
        val dispName = ItemRollText.displayName(sword, rolled, rules, 2)
        val price = ItemRollText.price(sword.price, rolled, rules, 2)
        val rngFp = rng.stateFingerprint.toString()

        // 2. Inventory
        var inv = Inventory(maxSlots = 4)
        inv = inv.addItem(potion, 7).updatedInventory
        val st1 = ItemStack(itemId = 1, amount = 1, durability = 65, plus = 3, sockets = listOf(10, 0))
        inv = inv.addStack(sword, st1).updatedInventory
        val roomSword = inv.roomFor(sword)
        inv = inv.sorted(catalog)
        inv = inv.removeByItemId(3, 2)!!
        val ktSlotsJson = inv.slots.joinToString(",", "[", "]") { s ->
            if (s == null) "null" else "{\"amount\":${s.amount},\"durability\":${s.durability},\"itemId\":${s.itemId},\"plus\":${s.plus}}"
        }

        // 3. EquipmentLoadout
        val gearRules = GearRules(
            brokenPercent = 50, unarmedDamage = 2, plusWeaponDamage = 3, plusArmorDefense = 2,
            plusRingHp = 15, plusPercentPerLevel = 10, rarityStatPercent = mapOf("rare" to 25),
            plusMinPerLevel = 0, plusAllStats = true
        )
        val eq = EquipmentLoadout(
            mapOf(
                EquipmentSlot.WEAPON to ItemStack(
                    itemId = 1, plus = 2, sockets = listOf(10),
                    rolls = ItemRolls("rare", 5, listOf(RolledAffix("cruel", AffixStat.ATTACK_DAMAGE, "", 5), RolledAffix("keen", AffixStat.CRIT_CHANCE_BP, "", 150)))
                ),
                EquipmentSlot.SHIELD to ItemStack(itemId = 1, durability = 100),
                EquipmentSlot.ARMOR to ItemStack(itemId = 2, durability = 0),
            )
        )
        val ktAttrs = eq.totalAttributeBonuses(catalog, gearRules).toSortedMap()
            .entries.joinToString(",", "{", "}") { (k, v) -> "\"$k\":$v" }
        val ktLayers = eq.resolvedPaperdollLayers(catalog, 0, "rare")
            .joinToString(",", "[", "]") { l -> "{\"glow\":${l.glow},\"slot\":\"${l.slot.name}\",\"spriteId\":${l.spriteId}}" }

        // 4. Guild / Mail / Market / WorldMapLayout
        var g = GuildRules.create("g1", "Order", "ord", "alice")
        g = (GuildRules.join(g, "bob") as GuildRules.Change.Updated).guild
        g = (GuildRules.join(g, "carol") as GuildRules.Change.Updated).guild
        g = (GuildRules.setRank(g, "alice", "carol", true) as GuildRules.Change.Updated).guild
        g = (GuildRules.leave(g, "alice") as GuildRules.Change.Updated).guild
        g = (GuildRules.setMotd(g, "carol", "Hail") as GuildRules.Change.Updated).guild
        val layout = WorldMapLayout.layout(listOf(MapNode(1, east = 2), MapNode(2, east = 3, west = 1), MapNode(3, west = 2), MapNode(9)))
        val ktLayout = layout.entries.joinToString(",", "[", "]") { (id, p) -> "[$id,${p.x},${p.y}]" }

        val itemsJson = """[
            {"id":1,"name":"Iron Sword","type":"WEAPON","price":100,"attackDamage":20,"attributeBonuses":{"str":4},"paperdollSpriteId":11,"paperdollOffHandSpriteId":12},
            {"id":2,"name":"Plate Mail","type":"ARMOR","armorDefense":15,"attributeBonuses":{"vit":5},"vitalMaxBonuses":{"hp":30},"paperdollSpriteId":21,"paperdollTintHex":"#336699"},
            {"id":3,"name":"Salve","type":"CONSUMABLE","maxStack":999},
            {"id":10,"name":"Ruby","type":"MATERIAL","gem":{"attributeBonuses":{"str":2},"attackDamage":3,"xpPercent":10}}
        ]""".trimIndent().replace("\n", "")

        val payload = """
            {
              "itemRoll":{
                "item":{"id":1,"name":"Iron Sword","type":"WEAPON","price":100,"attackDamage":20,"attributeBonuses":{"str":4},"paperdollSpriteId":11,"paperdollOffHandSpriteId":12},
                "rules":{"rarities":[{"id":"common","name":"Common","weight":60,"affixesMin":0,"affixesMax":0},{"id":"rare","name":"Rare","color":"#3b82f6","weight":40,"affixesMin":2,"affixesMax":2,"priceMultiplierPercent":200,"socketChanceBasisPoints":5000,"statPercent":25}],"affixes":[{"id":"cruel","name":"Cruel","position":"PREFIX","stat":"ATTACK_DAMAGE","min":3,"max":7,"weight":100},{"id":"bear","name":"of the Bear","position":"SUFFIX","stat":"ATTRIBUTE","statId":"str","min":2,"max":5,"weight":100},{"id":"keen","name":"Keen","position":"PREFIX","stat":"CRIT_CHANCE_BP","min":100,"max":250,"weight":80}]},
                "seed":20270101,"itemLevel":10,"maxSockets":3,"plus":2
              },
              "inventory":{
                "items":$itemsJson,"maxSlots":4,"ops":[
                  {"kind":"addItem","itemId":3,"amount":7},
                  {"kind":"addStack","stack":{"itemId":1,"amount":1,"durability":65,"plus":3,"sockets":[10,0]}},
                  {"kind":"roomFor","itemId":1},
                  {"kind":"sorted"},
                  {"kind":"removeByItemId","itemId":3,"amount":2}
                ]
              },
              "equipment":{
                "items":$itemsJson,
                "equipment":{"equipped":{"WEAPON":{"itemId":1,"plus":2,"sockets":[10],"rolls":{"rarity":"rare","itemLevel":5,"affixes":[{"id":"cruel","stat":"ATTACK_DAMAGE","statId":"","value":5},{"id":"keen","stat":"CRIT_CHANCE_BP","statId":"","value":150}]}},"SHIELD":{"itemId":1,"durability":100},"ARMOR":{"itemId":2,"durability":0}}},
                "rules":{"brokenPercent":50,"unarmedDamage":2,"plusWeaponDamage":3,"plusArmorDefense":2,"plusRingHp":15,"plusPercentPerLevel":10,"plusMinPerLevel":0,"plusAllStats":true,"rarityStatPercent":{"rare":25}},
                "classId":0,"topRarity":"rare"
              },
              "guildMailMarket":{}
            }
        """.trimIndent().replace("\n", "")

        val response = runOracle(oracle!!, payload)

        assertTrue(response.contains("\"displayName\":\"$dispName\""), "displayName mismatch: expected $dispName in $response")
        assertTrue(response.contains("\"price\":$price"), "price mismatch: expected $price in $response")
        assertTrue(response.contains("\"rngFingerprint\":\"$rngFp\""), "rngFingerprint mismatch: expected $rngFp in $response")
        assertTrue(response.contains("\"sockets\":[${sockets.joinToString(",")}]"), "sockets mismatch in $response")
        assertTrue(response.contains("\"inventory\":{\"roomChecks\":[$roomSword],\"slots\":$ktSlotsJson}"), "inventory mismatch:\nexpected slots=$ktSlotsJson room=$roomSword\ngot $response")
        val expectedEq = "\"equipment\":{\"armor\":${eq.totalArmorDefense(catalog, gearRules)},\"attrs\":$ktAttrs,\"critBp\":${eq.totalCritBonusBp(catalog, gearRules)},\"dodgeBp\":${eq.totalDodgeBonusBp(catalog, gearRules)},\"gemXp\":${eq.totalGemXpPercent(catalog, gearRules)},\"hpBonus\":${eq.totalVitalMaxBonuses("hp", catalog, gearRules)},\"layers\":$ktLayers,\"leech\":${eq.totalLifeLeechPercent(catalog, gearRules)},\"mf\":${eq.totalMagicFindPercent(catalog, gearRules)},\"rolledAttack\":${eq.rolledAttackDamage(catalog, gearRules)}}"
        assertTrue(response.contains(expectedEq), "equipment mismatch!\nexpected: $expectedEq\ngot: $response")
        val expectedGmm = "\"guildMailMarket\":{\"guildFounder\":\"${g.founderCharacterId}\",\"guildMotd\":\"${g.motd}\",\"layout\":$ktLayout,\"mailCount\":5,\"mailTaken\":true,\"marketProceeds\":${MarketRules.proceeds(1234)},\"marketTax\":${MarketRules.tax(1234)}}"
        assertTrue(response.contains(expectedGmm), "guildMailMarket mismatch!\nexpected: $expectedGmm\ngot: $response")
    }
}
