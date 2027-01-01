package com.morgana.domain.game

import com.morgana.domain.onboarding.OnboardingConfig
import com.morgana.domain.onboarding.TipDefinition
import com.morgana.domain.onboarding.TipTrigger
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test
import java.nio.charset.StandardCharsets
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.Paths

/**
 * Live differential parity test comparing Phase 1 Slice 5B C++20 `GameDefinitionValidator`
 * against Kotlin `GameDefinitionValidator.validate` across valid and deliberately invalid game definitions.
 */
class CppPhase1Slice5bDifferentialTest {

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

    private fun blankJsonBase(overrides: String = ""): String = """{
        "schemaVersion":1,"engineApi":"1","id":"blank","name":"Blank Game",
        "attributes":[
          {"id":"str","name":"Strength","short":"STR","base":10,"floor":1,"allocatable":true},
          {"id":"agi","name":"Agility","short":"AGI","base":10,"floor":1,"allocatable":true},
          {"id":"int","name":"Intelligence","short":"INT","base":10,"floor":1,"allocatable":true},
          {"id":"vit","name":"Vitality","short":"VIT","base":10,"floor":1,"allocatable":true}
        ],
        "vitals":[
          {"id":"hp","name":"Health","short":"HP","color":"#dc2626","role":"life","max":"max(10, 80 + level * 15 + vit * 10 + str * 2 + bonus)","regen":{"everyTicks":40,"amount":"max(1, vit / 4)"}},
          {"id":"mp","name":"Mana","short":"MP","color":"#2563eb","max":"max(0, 20 + level * 8 + int * 8 + bonus)","regen":{"everyTicks":40,"amount":"max(1, int / 4)"}}
        ],
        "progression":{"maxLevel":50,"xpExpr":"100 * level * level"},
        "combat":{
          "melee":"max(1, a.str * 2 + weapon - d.vit)",
          "ranged":"max(1, a.agi * 2 + weapon + ammo - d.agi)",
          "spell":"raw = max(1, basePower + (scales ? a.int * 2 : 0)); heals ? raw : max(1, raw - d.int / 2)",
          "critChanceBp":"clamp(a.agi * 50, 500, 5000)",
          "dodgeChanceBp":"clamp(d.agi * 50, 0, 4000)",
          "module":"realtime"
        }$overrides
    }""".trimIndent().replace("\n", "")

    private fun ptrListJson(def: GameDefinition): String =
        GameDefinitionValidator.validate(def).map { it.pointer }.sorted().joinToString(",", "[", "]") { "\"$it\"" }

    @Test
    fun `GameDefinitionValidator issue pointers match Kotlin across valid and invalid cases`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        val valid = BlankGame.definition
        val badHeader = BlankGame.definition.copy(
            schemaVersion = 9, engineApi = "9", id = "Bad", name = "", inventorySlots = 4,
            capabilities = setOf("nope"),
            simulation = SimulationDefinition(25),
            lighting = LightingProfile(bloomIntensity = 1.5f)
        )
        val badFormulas = BlankGame.definition.copy(
            combat = BlankGame.definition.combat.copy(
                melee = "a.str +",
                ranged = "a.nope + 1",
                critChanceBp = "10 / (a.agi - 1)"
            ),
            progression = BlankGame.definition.progression.copy(xpTable = listOf(100L, 200L))
        )
        val badSystems = BlankGame.definition.copy(
            ui = UiProfile(skin = "bogus", cameraYawDeg = 250.0),
            hud = HudDefinition(
                hide = setOf("menu_button"),
                panels = listOf(HudPanel("main")),
                readouts = listOf(HudReadout("r1", "main", "vital:missing"))
            ),
            onboarding = OnboardingConfig(tips = listOf(TipDefinition("custom_empty", TipTrigger.WELCOME, "T", "", 0))),
            paragon = ParagonDefinition(variable = "Bad", xpBase = 0L),
            equipmentSlots = listOf(EquipmentSlotDefinition("SHIELD", "Shield"))
        )
        val badWorld = BlankGame.definition.copy(
            clock = ClockDefinition(dayLengthTicks = 10, seasons = listOf("Spring", "Spring")),
            farming = FarmingDefinition(soilKind = "missing"),
            housing = HousingDefinition(furnitureKinds = listOf("missing_chair")),
            worldObjects = WorldObjectsDefinition(kinds = listOf(WorldObjectKind(id = "wall", maxHp = 0)))
        )

        val casesJson = listOf(
            blankJsonBase(),
            """{"schemaVersion":9,"engineApi":"9","id":"Bad","name":"","inventorySlots":4,"capabilities":["nope"],"simulation":{"tickRateHz":25},"lighting":{"bloomIntensity":1.5},"attributes":[{"id":"str","name":"Strength","short":"STR","base":10,"floor":1,"allocatable":true},{"id":"agi","name":"Agility","short":"AGI","base":10,"floor":1,"allocatable":true},{"id":"int","name":"Intelligence","short":"INT","base":10,"floor":1,"allocatable":true},{"id":"vit","name":"Vitality","short":"VIT","base":10,"floor":1,"allocatable":true}],"vitals":[{"id":"hp","name":"Health","short":"HP","color":"#dc2626","role":"life","max":"max(10, 80 + level * 15 + vit * 10 + str * 2 + bonus)","regen":{"everyTicks":40,"amount":"max(1, vit / 4)"}},{"id":"mp","name":"Mana","short":"MP","color":"#2563eb","max":"max(0, 20 + level * 8 + int * 8 + bonus)","regen":{"everyTicks":40,"amount":"max(1, int / 4)"}}],"progression":{"maxLevel":50,"xpExpr":"100 * level * level"},"combat":{"melee":"max(1, a.str * 2 + weapon - d.vit)","ranged":"max(1, a.agi * 2 + weapon + ammo - d.agi)","spell":"raw = max(1, basePower + (scales ? a.int * 2 : 0)); heals ? raw : max(1, raw - d.int / 2)","critChanceBp":"clamp(a.agi * 50, 500, 5000)","dodgeChanceBp":"clamp(d.agi * 50, 0, 4000)","module":"realtime"}}""",
            """{"schemaVersion":1,"engineApi":"1","id":"blank","name":"Blank Game","attributes":[{"id":"str","name":"Strength","short":"STR","base":10,"floor":1,"allocatable":true},{"id":"agi","name":"Agility","short":"AGI","base":10,"floor":1,"allocatable":true},{"id":"int","name":"Intelligence","short":"INT","base":10,"floor":1,"allocatable":true},{"id":"vit","name":"Vitality","short":"VIT","base":10,"floor":1,"allocatable":true}],"vitals":[{"id":"hp","name":"Health","short":"HP","color":"#dc2626","role":"life","max":"max(10, 80 + level * 15 + vit * 10 + str * 2 + bonus)","regen":{"everyTicks":40,"amount":"max(1, vit / 4)"}},{"id":"mp","name":"Mana","short":"MP","color":"#2563eb","max":"max(0, 20 + level * 8 + int * 8 + bonus)","regen":{"everyTicks":40,"amount":"max(1, int / 4)"}}],"progression":{"maxLevel":50,"xpTable":[100,200],"xpExpr":"100 * level * level"},"combat":{"melee":"a.str +","ranged":"a.nope + 1","spell":"raw = max(1, basePower + (scales ? a.int * 2 : 0)); heals ? raw : max(1, raw - d.int / 2)","critChanceBp":"10 / (a.agi - 1)","dodgeChanceBp":"clamp(d.agi * 50, 0, 4000)","module":"realtime"}}""",
            blankJsonBase(""","ui":{"skin":"bogus","cameraYawDeg":250.0},"hud":{"hide":["menu_button"],"panels":[{"id":"main"}],"readouts":[{"id":"r1","panel":"main","source":"vital:missing"}]},"onboarding":{"tips":[{"id":"custom_empty","trigger":"WELCOME","title":"T","text":"","level":0}]},"paragon":{"variable":"Bad","xpBase":0},"equipmentSlots":[{"id":"SHIELD","name":"Shield"}]"""),
            blankJsonBase(""","clock":{"dayLengthTicks":10,"seasons":["Spring","Spring"]},"farming":{"soilKind":"missing"},"housing":{"furnitureKinds":["missing_chair"]},"worldObjects":{"kinds":[{"id":"wall","maxHp":0}]}""")
        ).joinToString(",", "[", "]")

        val expected = listOf(valid, badHeader, badFormulas, badSystems, badWorld)
            .joinToString(",", "[", "]") { ptrListJson(it) }

        val actual = runOracle(oracle!!, "{\"gameSlice5b\":$casesJson}")
        assertEquals("{\"gameSlice5b\":$expected}", actual)
    }
}
