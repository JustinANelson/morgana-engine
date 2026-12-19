package com.morgana.domain.sim

import com.morgana.domain.game.ClockTime
import com.morgana.domain.game.DayPhase
import com.morgana.domain.game.NpcRoutine
import com.morgana.domain.game.NpcSchedulesDefinition
import com.morgana.domain.game.NpcStop
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Test

class NpcScheduleFlagTest {
    @Test
    fun `routineFor respects requiresFlag and falls back when flag is unset`() {
        val unlocked = NpcRoutine(
            npcId = 3,
            requiresFlag = "millbrook_road",
            stops = listOf(NpcStop(at = "08:00", mapId = 4, x = 10, y = 10))
        )
        val fallback = NpcRoutine(
            npcId = 3,
            stops = listOf(NpcStop(at = "08:00", mapId = 1, x = 12, y = 12))
        )
        val def = NpcSchedulesDefinition(routines = listOf(unlocked, fallback))
        val time = ClockTime(
            day = 1, dayOfSeason = 1, seasonIndex = 0, seasonName = "Spring",
            year = 0, timeOfDayPermille = 500, phase = DayPhase.DAY, light = 1000
        )

        assertEquals(fallback, def.routineFor(3, time) { false })
        assertEquals(unlocked, def.routineFor(3, time) { it == "millbrook_road" })
    }
}
