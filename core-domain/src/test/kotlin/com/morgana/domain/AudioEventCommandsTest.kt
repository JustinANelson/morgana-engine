package com.morgana.domain

import com.morgana.domain.event.EventCommand
import com.morgana.domain.event.EventDefinition
import com.morgana.domain.event.EventPage
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.script.ScriptCapability
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.ContentValidator
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class AudioEventCommandsTest {
    @Test
    fun `play_music and play_ambient validate track id and fade range`() {
        val valid = EventDefinition(
            id = 1,
            name = "Music Cue",
            mapId = 1,
            pages = listOf(
                EventPage(
                    commands = listOf(
                        EventCommand.PlayMusic(trackId = "boss_theme", fadeMs = 800),
                        EventCommand.PlayAmbient(trackId = "cyber_rain", fadeMs = 1500),
                        EventCommand.PlayMusic(restoreDefault = true)
                    )
                )
            )
        )
        val map1 = MapDefinition(id = 1, name = "Town", width = 10, height = 10)
        val okReport = ContentValidator.validate(ContentCatalog(maps = mapOf(1 to map1), events = mapOf(1 to valid)), MorganaClassic.COMPILED.definition)
        assertTrue(okReport.errors.isEmpty(), "Unexpected errors: ${okReport.errors}")

        val bad = EventDefinition(
            id = 2,
            name = "Bad Cue",
            mapId = 1,
            pages = listOf(
                EventPage(
                    commands = listOf(
                        EventCommand.PlayMusic(trackId = "INVALID TRACK!", fadeMs = 20_000),
                        EventCommand.PlayAmbient(trackId = "bad-id", fadeMs = -5)
                    )
                )
            )
        )
        val badReport = ContentValidator.validate(ContentCatalog(maps = mapOf(1 to map1), events = mapOf(2 to bad)), MorganaClassic.COMPILED.definition)
        assertTrue(badReport.errors.size >= 4, "Expected >= 4 errors, got ${badReport.errors}")
    }

    @Test
    fun `audio ScriptEffects map to MESSAGE capability`() {
        assertEquals(ScriptCapability.MESSAGE, ScriptCapability.requiredCapability(ScriptEffect.PlaySound("p1", "coin")))
        assertEquals(ScriptCapability.MESSAGE, ScriptCapability.requiredCapability(ScriptEffect.PlayMusic("p1", "town_theme")))
        assertEquals(ScriptCapability.MESSAGE, ScriptCapability.requiredCapability(ScriptEffect.PlayAmbient("p1", "rain")))
        val ev = WorldSimulationEvent.MusicChanged("p1", 1, "boss_theme", 500, false)
        assertEquals("boss_theme", ev.trackId)
    }
}
