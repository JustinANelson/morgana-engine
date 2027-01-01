package com.morgana.domain.game

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.stats.VitalState
import com.morgana.domain.onboarding.OnboardingConfig
import com.morgana.domain.onboarding.OnboardingRules
import com.morgana.domain.onboarding.TipDefinition
import com.morgana.domain.onboarding.TipTrigger
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test
import java.nio.charset.StandardCharsets
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.Paths
import java.time.Instant

/**
 * Live differential parity test comparing Phase 1 Slice 5A C++20 `engine-domain` `game/` + `onboarding/`
 * against Kotlin: `WorldClock`, `WorldWeather`, `CropGrowth`, `UtcScheduleCalendar`, `SkillMasteryConfig`,
 * `NpcRoutine`/`VillagerDefinition`, and `OnboardingRules`.
 */
class CppPhase1Slice5aDifferentialTest {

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

    private fun jsonNum(v: Number): String = v.toString()

    @Test
    fun `clock, weather, crop, schedule, mastery, villager, and onboarding match Kotlin`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        // 1. WorldClock
        val clockDef = ClockDefinition(dayLengthTicks = 1000, daysPerSeason = 4, startTimePermille = 250, dayNight = true)
        val clock = WorldClock(clockDef)
        val ticks = listOf(0L, 250L, 500L, 1234L, 4000L, 16000L)
        val expectedClock = ticks.joinToString(",", "[", "]") { tick ->
            val t = clock.at(tick)
            "{\"day\":${t.day},\"dayOfSeason\":${t.dayOfSeason},\"light\":${t.light},\"permille\":${t.timeOfDayPermille},\"phase\":${t.phase.ordinal},\"seasonIndex\":${t.seasonIndex},\"seasonName\":\"${t.seasonName}\",\"text\":\"${t.clockText}\",\"year\":${t.year}}"
        }

        // 2. WorldWeather
        val zone = WeatherZone(
            id = 7, name = "Coast", periodTicks = 800, seed = 123,
            states = listOf(
                WeatherState(com.morgana.domain.map.WeatherType.NONE, 0.0f, 1),
                WeatherState(com.morgana.domain.map.WeatherType.RAIN, 0.75f, 3),
                WeatherState(com.morgana.domain.map.WeatherType.ASH, 1.0f, 1),
            )
        )
        val wTicks = listOf(0L, 799L, 800L, 2450L, 99999L)
        val expectedWeather = wTicks.joinToString(",", "[", "]") { tick ->
            val now = WorldWeather.inZone(zone, tick)
            "{\"intensity\":${now.intensity},\"type\":\"${now.type.name}\"}"
        }

        // 3. CropGrowth
        val cropClockDef = ClockDefinition(dayLengthTicks = 1000, daysPerSeason = 4, startTimePermille = 0)
        val cropClock = WorldClock(cropClockDef)
        val crop = CropDefinition(
            id = "carrot", name = "Carrot", seedItemId = 1, produceItemId = 2,
            stages = listOf(CropStage("seed", 100), CropStage("grow", 150), CropStage("ripe", 0)),
            seasons = listOf("Spring"), waterGrowthPercent = 100, witherAfterTicks = 200
        )
        var cData = CropGrowth.plant(crop, emptyMap(), 0L, cropClock)
        val cs1 = CropGrowth.state(crop, cData, 150L)
        cData = CropGrowth.water(crop, cData, 100L, 200L, cropClock)
        val cs2 = CropGrowth.state(crop, cData, 160L)
        val cs3 = CropGrowth.state(crop, cData, 400L)
        val expectedCrop = "{\"inSeason0\":${CropGrowth.inSeason(crop, 0L, cropClock)}," +
            "\"inSeasonLate\":${CropGrowth.inSeason(crop, 4000L, cropClock)}," +
            "\"s1Ripe\":${cs1.ripe},\"s1Stage\":${cs1.stage}," +
            "\"s2Stage\":${cs2.stage},\"s2Watered\":${cs2.wateredNow}," +
            "\"s3Ripe\":${cs3.ripe},\"s3Stage\":${cs3.stage},\"s3Withered\":${cs3.withered}}"

        // 4. UtcScheduleCalendar
        val schedDef = ScheduleDefinition(id = "weekly_boss", kind = ScheduleKind.WEEKLY, dayOfWeek = "SATURDAY", time = "14:00")
        val after = Instant.parse("2026-01-01T00:00:00Z").toEpochMilli()
        val upTo = Instant.parse("2026-01-20T00:00:00Z").toEpochMilli()
        val occ = UtcScheduleCalendar.occurrences(schedDef, after, upTo)
        val expectedSched = occ.joinToString(",", "[", "]") { "\"${Instant.ofEpochMilli(it)}\"" }

        // 5. SkillMasteryConfig
        val sm = SkillMasteryConfig(
            enabled = true, maxLevel = 20, usesPerLevel = 20, levelCurveExponent = 1.5,
            damagePercentPerLevel = 3, softCapLevel = 4, tailDamagePermillePerLevel = 7,
            progressMode = "DAMAGE", progressPerTargetLife = 1000,
            levelGapBonusPercentPerLevel = 10, maxLevelGapBonusPercent = 50,
            levelGapPenaltyPercentPerLevel = 15, trivialLevelGap = 6
        )
        val lvs = listOf(1, 2, 3, 5, 10)
        val expectedToNext = lvs.joinToString(",", "[", "]") { jsonNum(sm.toNext(it)) }
        val expectedBonus = lvs.joinToString(",", "[", "]") { jsonNum(sm.bonusPermille(it)) }
        val expectedMastery = "{\"bonus\":$expectedBonus,\"dmgProgress\":${sm.damageProgress(45, 120, 10, 13)},\"gapPct\":${sm.levelGapPercent(10, 13)},\"toNext\":$expectedToNext}"

        // 6. NpcRoutine & VillagerDefinition
        val routine = NpcRoutine(
            npcId = 5,
            stops = listOf(NpcStop("08:00", 1, 4, 5), NpcStop("18:00", 2, 9, 3))
        )
        val villager = VillagerDefinition(npcId = 5, loved = listOf(10), liked = listOf(11), hated = listOf(12))
        val expectedVillager = "{\"stopMap\":${routine.stopAt(7 * 60)?.mapId ?: -1},\"taste\":\"${villager.tasteOf(11).name}\"}"

        // 7. OnboardingRules
        val onbCfg = OnboardingConfig(
            enabled = true, defaults = true,
            tips = listOf(
                TipDefinition("stat_points", TipTrigger.STAT_POINTS, "", "", 0),
                TipDefinition("lvl5", TipTrigger.LEVEL, "Level 5", "Reached 5.", 5)
            )
        )
        val game = BlankGame.definition.copy(onboarding = onbCfg)
        val ch = CharacterState(
            id = "c1", accountId = "a1", name = "Hero", position = WorldPosition.fromTile(1, 0, 0),
            level = 5, vitals = mapOf("hp" to VitalState(10, 100))
        )
        val tips = OnboardingRules.tips(game)
        val raised = OnboardingRules.triggersFor(ch, game, emptyMap(), emptyList())
        val nxt = OnboardingRules.next(ch, tips, raised, emptySet())
        val tipIds = tips.joinToString(",", "[", "]") { "\"${it.id}\"" }
        val expectedOnb = "{\"nextId\":${if (nxt != null) "\"${nxt.id}\"" else "null"},\"tipIds\":$tipIds}"

        val req = """{"gameSlice5a":{
            "clock":{"def":{"dayLengthTicks":1000,"daysPerSeason":4,"startTimePermille":250,"dayNight":true},"ticks":${ticks.joinToString(",", "[", "]")}},
            "weather":{"zone":{"id":7,"name":"Coast","periodTicks":800,"seed":123,"states":[{"type":"NONE","intensity":0.0,"weight":1},{"type":"RAIN","intensity":0.75,"weight":3},{"type":"ASH","intensity":1.0,"weight":1}]},"ticks":${wTicks.joinToString(",", "[", "]")}},
            "crop":{"clock":{"dayLengthTicks":1000,"daysPerSeason":4,"startTimePermille":0},"crop":{"id":"carrot","name":"Carrot","seedItemId":1,"produceItemId":2,"stages":[{"name":"seed","durationTicks":100},{"name":"grow","durationTicks":150},{"name":"ripe","durationTicks":0}],"seasons":["Spring"],"waterGrowthPercent":100,"witherAfterTicks":200},"lateTick":4000},
            "schedule":{"def":{"id":"weekly_boss","kind":"WEEKLY","dayOfWeek":"SATURDAY","time":"14:00"},"after":"2026-01-01T00:00:00Z","upTo":"2026-01-20T00:00:00Z"},
            "mastery":{"skill":{"enabled":true,"maxLevel":20,"usesPerLevel":20,"levelCurveExponent":1.5,"damagePercentPerLevel":3,"softCapLevel":4,"tailDamagePermillePerLevel":7,"progressMode":"DAMAGE","progressPerTargetLife":1000,"levelGapBonusPercentPerLevel":10,"maxLevelGapBonusPercent":50,"levelGapPenaltyPercentPerLevel":15,"trivialLevelGap":6},"dmg":45,"maxHp":120,"pLv":10,"tLv":13},
            "villager":{"routine":{"npcId":5,"stops":[{"at":"08:00","mapId":1,"x":4,"y":5},{"at":"18:00","mapId":2,"x":9,"y":3}]},"villager":{"npcId":5,"loved":[10],"liked":[11],"hated":[12]},"minute":420,"giftItemId":11},
            "onboarding":{"config":{"enabled":true,"defaults":true,"tips":[{"id":"stat_points","trigger":"STAT_POINTS","title":"","text":"","level":0},{"id":"lvl5","trigger":"LEVEL","title":"Level 5","text":"Reached 5.","level":5}]},"level":5,"hp":10}
        }}""".replace("\n", "")

        val actual = runOracle(oracle!!, req)
        val expected = "{\"gameSlice5a\":{\"clock\":$expectedClock,\"crop\":$expectedCrop,\"mastery\":$expectedMastery,\"onboarding\":$expectedOnb,\"schedule\":$expectedSched,\"villager\":$expectedVillager,\"weather\":$expectedWeather}}"
        assertEquals(expected, actual)
    }
}
