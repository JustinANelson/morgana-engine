package com.morgana.domain.game

import com.morgana.domain.content.InputTokens
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.content.SpellDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.event.Comparison
import com.morgana.domain.item.EquipmentLoadout
import com.morgana.domain.item.EquipmentSlot
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemStack
import com.morgana.domain.item.ItemType
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test
import java.nio.charset.StandardCharsets
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.Paths

/**
 * Live differential parity test comparing Phase 1 Slice 3 C++20 `engine-domain` against Kotlin:
 * `InputTokens`, `NpcDefinition` footprints, `SpellDefinition.effectiveHitCount`, `Comparison.holds`,
 * polymorphic `EventCommand` JSON/CBOR round-trip (`_type` discriminator), `MapNpcInstance.bodyX/bodyY`,
 * and `CharacterState` `effectiveAttributes` / `recalculateVitals` / `gainExperience` on `BlankGame`.
 */
class CppPhase1Slice3DifferentialTest {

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
    fun `content, input tokens, polymorphic events, npc bodies, and character progression match Kotlin`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        // 1. InputTokens
        val tokenInputs = listOf("lmb", "rmb + shift", " space + back + ctrl + shift ", "SHIFT+BACK+SPACE", "BAD", "LMB+RMB", "SHIFT+SHIFT+Q")
        val ktTokens = tokenInputs.joinToString(",", "[", "]") { raw ->
            val canon = InputTokens.canonical(raw)?.let { "\"$it\"" } ?: "null"
            "{\"canonical\":$canon,\"valid\":${InputTokens.isValid(raw)}}"
        }

        // 2. NpcDefinition footprints
        data class FpCase(val w: Int, val h: Int, val ax: Int, val ay: Int, val tx: Int, val ty: Int, val ts: Int)
        val fpCases = listOf(FpCase(1, 1, 2, 3, 2, 3, 32), FpCase(3, 2, 10, 5, 12, 6, 32), FpCase(2, 4, 4, 4, 6, 5, 32))
        val ktFp = fpCases.joinToString(",", "[", "]") { c ->
            val npc = NpcDefinition(id = 1, name = "T", footprintWidth = c.w, footprintHeight = c.h)
            val tiles = npc.footprintTiles(c.ax, c.ay).joinToString(",", "[", "]") { "[${it.x},${it.y}]" }
            val (cx, cy) = npc.footprintCenterPixels((c.ax * c.ts).toFloat(), (c.ay * c.ts).toFloat(), c.ts)
            "{\"centerX\":${cx.toInt()},\"centerY\":${cy.toInt()},\"extraRadius\":${npc.extraRadiusPixels(c.ts).toInt()},\"occupies\":${npc.occupies(c.ax, c.ay, c.tx, c.ty)},\"tiles\":$tiles}"
        }

        // 3. SpellDefinition.effectiveHitCount
        val spCases = listOf(listOf(1, 0, 9, 5), listOf(2, 6, 5, 1), listOf(2, 6, 5, 3), listOf(2, 6, 5, 5), listOf(2, 6, 5, 9))
        val ktSp = spCases.joinToString(",", "[", "]") { (h, mh, ml, lv) ->
            SpellDefinition(id = 1, name = "S", hitCount = h, maxHitCount = mh, maxSpellLevel = ml).effectiveHitCount(lv).toString()
        }

        // 4. Comparison.holds
        val cmpOps = listOf(Comparison.EQUAL, Comparison.NOT_EQUAL, Comparison.AT_LEAST, Comparison.AT_MOST, Comparison.GREATER, Comparison.LESS)
        val ktCmp = cmpOps.joinToString(",", "[", "]") { it.holds(5, 5).toString() }

        // 5. Polymorphic EventDefinition round-trip (matches kotlinx.serialization classDiscriminator = "_type")
        val evJson = """{
            "id":42,"name":"Gatekeeper","mapId":1,"scope":"MAP",
            "pages":[{
              "trigger":"ACTION_INTERACT",
              "commands":[
                {
                  "_type":"dialogue","speakerName":"Warden","text":"Proceed?",
                  "choices":[
                    {
                      "label":"Enter",
                      "commands":[{
                        "_type":"if",
                        "condition":{"type":"LEVEL","comparison":"AT_LEAST","value":2},
                        "then":[
                          {"_type":"give_item","itemId":1,"amount":3},
                          {"_type":"upgrade_gear","kind":"ENHANCE","slot":"WEAPON"},
                          {"_type":"arena_queue","action":"JOIN","size":2},
                          {"_type":"loop","commands":[{"_type":"wait","ticks":5},{"_type":"break_loop"}]}
                        ],
                        "otherwise":[{"_type":"message","text":"Too weak"},{"_type":"stop"}],
                        "matchMode":"ALL"
                      }]
                    },
                    {
                      "label":"Look",
                      "commands":[{
                        "_type":"camera_control","mode":"rail","zoom":1.5,
                        "rail":[{"tileX":3.0,"tileY":4.0,"durationTicks":20,"zoom":1.2}]
                      }]
                    }
                  ]
                },
                {"_type":"heal_player"},
                {"_type":"open_bank"},
                {"_type":"guild_contributions"},
                {"_type":"promote"},
                {"_type":"set_self_variable","key":"visits","operation":"ADD","value":1}
              ]
            }]
        }""".trimIndent().replace("\n", "")
        val ktCmdTypes = """["dialogue","heal_player","open_bank","guild_contributions","promote","set_self_variable"]"""

        // 6. MapNpcInstance.bodyX/bodyY
        val npcBodyCases = listOf(
            MapNpcInstance(instanceId = "a", spawnSlotIndex = 0, npcId = 1, mapId = 1, tileX = 5, tileY = 4, homeX = 5, homeY = 4, subPixel = true, pixelX = 165f, pixelY = 130f),
            MapNpcInstance(instanceId = "b", spawnSlotIndex = 0, npcId = 1, mapId = 1, tileX = 5, tileY = 4, homeX = 5, homeY = 4, subPixel = true, pixelX = 400f, pixelY = 130f),
            MapNpcInstance(instanceId = "c", spawnSlotIndex = 0, npcId = 1, mapId = 1, tileX = 5, tileY = 4, homeX = 5, homeY = 4, subPixel = false, pixelX = 165f, pixelY = 130f),
        )
        val ktNpcBody = npcBodyCases.joinToString(",", "[", "]") { "[${it.bodyX(32).toInt()},${it.bodyY(32).toInt()}]" }

        // 7. CharacterState progression on BlankGame
        val blankDef = BlankGame.definition
        val compiled = CompiledGame.compile(blankDef)
        val sword = ItemDefinition(id = 1, name = "Sword", type = ItemType.WEAPON, attributeBonuses = mapOf("str" to 4), vitalMaxBonuses = mapOf("hp" to 20))
        val catalog = mapOf(1 to sword)
        val ch0 = CharacterState(
            id = "c1", accountId = "a1", name = "Hero",
            attributes = blankDef.attributes.associate { it.id to it.base },
            equipment = EquipmentLoadout(mapOf(EquipmentSlot.WEAPON to ItemStack(itemId = 1, amount = 1)))
        ).recalculateVitals(compiled, catalog, refill = true)
        val xpGain = (compiled.xpToNext(1) ?: 100L) + (compiled.xpToNext(2) ?: 200L) + 19L
        val (chAfter, gained) = ch0.gainExperience(compiled, xpGain, statPointsPerLevel = 3, itemCatalog = catalog)
        val effAfter = chAfter.effectiveAttributes(compiled, catalog).toSortedMap()
            .entries.joinToString(",", "{", "}") { (k, v) -> "\"$k\":$v" }
        val vitalsAfter = chAfter.vitals.toSortedMap()
            .entries.joinToString(",", "{", "}") { (k, v) -> "\"$k\":[${v.cur},${v.max}]" }

        val ch0Attrs = ch0.attributes.toSortedMap().entries.joinToString(",", "{", "}") { (k, v) -> "\"$k\":$v" }
        val ch0Json = """{"id":"c1","accountId":"a1","name":"Hero","level":${ch0.level},"xp":${ch0.xp},"attributes":$ch0Attrs,"equipment":{"equipped":{"WEAPON":{"itemId":1,"amount":1}}}}"""

        val gameCoreJson = """{
            "schemaVersion":1,"engineApi":"1","id":"${blankDef.id}","name":"${blankDef.name}","description":"",
            "tags":[],"attributes":[${blankDef.attributes.joinToString(",") { "{\"id\":\"${it.id}\",\"name\":\"${it.name}\",\"short\":\"${it.short}\",\"base\":${it.base},\"floor\":${it.floor},\"cap\":${it.cap ?: "null"},\"allocatable\":${it.allocatable}}" }}],
            "vitals":[${blankDef.vitals.joinToString(",") { "{\"id\":\"${it.id}\",\"name\":\"${it.name}\",\"short\":\"${it.short}\",\"color\":\"${it.color}\",\"role\":${if (it.role != null) "\"life\"" else "null"},\"max\":\"${it.max}\",\"regen\":null}" }}],
            "progression":{"maxLevel":${blankDef.progression.maxLevel},"xpTable":${if (blankDef.progression.xpTable != null) "[${blankDef.progression.xpTable.joinToString(",")}]" else "null"},"xpExpr":${if (blankDef.progression.xpExpr != null) "\"${blankDef.progression.xpExpr}\"" else "null"}},
            "combat":{"melee":"${blankDef.combat.melee}","ranged":"${blankDef.combat.ranged}","spell":"${blankDef.combat.spell}","critChanceBp":"${blankDef.combat.critChanceBp}","dodgeChanceBp":"${blankDef.combat.dodgeChanceBp}","damageTaken":"${blankDef.combat.damageTaken}","module":"${blankDef.combat.module}"}
        }""".trimIndent().replace("\n", "")

        val payload = """
            {
              "contentSlice3":{
                "inputTokens":[${tokenInputs.joinToString(",") { "\"$it\"" }}],
                "npcFootprints":[${fpCases.joinToString(",") { "{\"w\":${it.w},\"h\":${it.h},\"ax\":${it.ax},\"ay\":${it.ay},\"tx\":${it.tx},\"ty\":${it.ty},\"ts\":${it.ts}}" }}],
                "spellHits":[${spCases.joinToString(",") { "{\"hitCount\":${it[0]},\"maxHitCount\":${it[1]},\"maxSpellLevel\":${it[2]},\"level\":${it[3]}}" }}],
                "comparisons":[${cmpOps.joinToString(",") { "{\"op\":\"${it.name}\",\"left\":5,\"right\":5}" }}],
                "eventRoundTrip":$evJson,
                "npcBodyPos":[${npcBodyCases.joinToString(",") { "{\"tileX\":${it.tileX},\"tileY\":${it.tileY},\"subPixel\":${it.subPixel},\"pixelX\":${it.pixelX},\"pixelY\":${it.pixelY},\"ts\":32}" }}],
                "characterProgression":{
                  "game":$gameCoreJson,
                  "items":[{"id":1,"name":"Sword","type":"WEAPON","attributeBonuses":{"str":4},"vitalMaxBonuses":{"hp":20}}],
                  "character":$ch0Json,
                  "xpGain":$xpGain,
                  "statPointsPerLevel":3
                }
              }
            }
        """.trimIndent().replace("\n", "")

        val response = runOracle(oracle!!, payload)

        assertTrue(response.contains("\"inputTokens\":$ktTokens"), "inputTokens mismatch:\nexpected $ktTokens\ngot $response")
        assertTrue(response.contains("\"npcFootprints\":$ktFp"), "npcFootprints mismatch:\nexpected $ktFp\ngot $response")
        assertTrue(response.contains("\"spellHits\":$ktSp"), "spellHits mismatch:\nexpected $ktSp\ngot $response")
        assertTrue(response.contains("\"comparisons\":$ktCmp"), "comparisons mismatch:\nexpected $ktCmp\ngot $response")
        assertTrue(response.contains("\"cborEqual\":true"), "event CBOR round-trip failed: $response")
        assertTrue(response.contains("\"cmdTypes\":$ktCmdTypes"), "event cmdTypes mismatch: expected $ktCmdTypes in $response")
        assertTrue(response.contains("\"_type\":\"camera_control\""), "nested camera_control missing in $response")
        assertTrue(response.contains("\"_type\":\"upgrade_gear\""), "nested upgrade_gear missing in $response")
        assertTrue(response.contains("\"_type\":\"arena_queue\""), "nested arena_queue missing in $response")
        assertTrue(response.contains("\"_type\":\"break_loop\""), "nested break_loop missing in $response")
        assertTrue(response.contains("\"npcBodyPos\":$ktNpcBody"), "npcBodyPos mismatch:\nexpected $ktNpcBody\ngot $response")
        val expectedProg = "\"characterProgression\":{\"effAttrs\":$effAfter,\"gained\":$gained,\"level\":${chAfter.level},\"unspent\":${chAfter.unspentStatPoints},\"vitals\":$vitalsAfter,\"xp\":\"${chAfter.xp}\"}"
        assertTrue(response.contains(expectedProg), "characterProgression mismatch!\nexpected $expectedProg\ngot $response")
    }
}
