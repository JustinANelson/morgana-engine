package com.morgana.domain

import com.morgana.domain.entity.WorldObject
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.WeatherType
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class WorldSnapshotTest {
    @Test
    fun `snapshot captures and restores tick, flags, weather overrides, and world objects`() {
        val sim = WorldSimulation(SeededRandomSource(42L), game = MorganaClassic.COMPILED)
        sim.maps[1] = MapDefinition(id = 1, name = "Meadow", width = 10, height = 10)
        sim.worldSwitches["bridge"] = true
        sim.worldStringVariables["greet"] = "hello"
        sim.setMapWeatherOverride(1, WeatherType.RAIN)
        sim.loadWorldObjects(listOf(WorldObject(id = "obj-1", kind = "soil", mapId = 1, tileX = 2, tileY = 3, hp = 10, data = mapOf("crop" to "turnip"))))
        sim.stepTick()

        val snap = sim.captureSnapshot()

        // Mutate everything
        sim.stepTick()
        sim.worldSwitches["bridge"] = false
        sim.worldStringVariables["greet"] = "bye"
        sim.setMapWeatherOverride(1, WeatherType.SNOW)
        sim.worldObjects.clear()
        sim.worldObjectTiles.clear()
        sim.worldObjectsByKind.clear()

        assertEquals(WeatherType.SNOW, sim.effectiveWeatherAt(1).first)
        assertTrue(sim.worldObjectsOn(1).isEmpty())

        // Restore
        sim.restoreSnapshot(snap)
        assertEquals(snap.currentTick, sim.currentTick)
        assertEquals(true, sim.worldSwitches["bridge"])
        assertEquals("hello", sim.worldStringVariables["greet"])
        assertEquals(WeatherType.RAIN, sim.effectiveWeatherAt(1).first)
        assertEquals("obj-1", sim.worldObjectAt(1, 2, 3)?.id)
        assertEquals("turnip", sim.worldObjectAt(1, 2, 3)?.data?.get("crop"))

        // Clearing override falls back to normal weather
        sim.setMapWeatherOverride(1, null)
        assertNull(sim.mapWeatherOverrides[1])
    }
}
