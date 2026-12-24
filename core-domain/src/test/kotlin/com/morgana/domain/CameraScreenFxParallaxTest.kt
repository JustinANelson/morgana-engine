package com.morgana.domain

import com.morgana.domain.event.CameraWaypoint
import com.morgana.domain.event.EventCommand
import com.morgana.domain.event.EventDefinition
import com.morgana.domain.event.EventPage
import com.morgana.domain.event.EventTriggerType
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.UiCameraMode
import com.morgana.domain.game.UiProfile
import com.morgana.domain.game.validateUiProfile
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapParallaxLayer
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.map.MapNpcSpawnSlot
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class CameraScreenFxParallaxTest {

    @Test
    fun `MapParallaxLayer validates safe relative asset and numeric bounds`() {
        assertTrue(MapParallaxLayer.problems(MapParallaxLayer(asset = "parallax/sky.png", scrollX = 0.25f, alpha = 0.8f)).isEmpty())
        assertTrue(MapParallaxLayer.problems(MapParallaxLayer(asset = "")).any { it.first == "asset" })
        assertTrue(MapParallaxLayer.problems(MapParallaxLayer(asset = "../secret.png")).any { it.first == "asset" })
        assertTrue(MapParallaxLayer.problems(MapParallaxLayer(asset = "/abs.png")).any { it.first == "asset" })
        assertTrue(MapParallaxLayer.problems(MapParallaxLayer(asset = "sky", scrollX = 10f)).any { it.first == "scrollX" })
        assertTrue(MapParallaxLayer.problems(MapParallaxLayer(asset = "sky", driftX = 999f)).any { it.first == "driftX" })
        assertTrue(MapParallaxLayer.problems(MapParallaxLayer(asset = "sky", alpha = 1.5f)).any { it.first == "alpha" })
    }

    @Test
    fun `validateUiProfile accepts follow and free_pan and rejects bad values`() {
        val errors = mutableListOf<Pair<String, String>>()
        validateUiProfile(UiProfile(cameraMode = UiCameraMode.FREE_PAN, freePanSpeedTilesPerSec = 18f), null) { p, m -> errors += p to m }
        assertTrue(errors.isEmpty(), "Expected no errors, got $errors")

        validateUiProfile(UiProfile(cameraMode = "orbit", freePanSpeedTilesPerSec = 200f), null) { p, m -> errors += p to m }
        assertTrue(errors.any { it.first == "/ui/cameraMode" })
        assertTrue(errors.any { it.first == "/ui/freePanSpeedTilesPerSec" })
    }

    @Test
    fun `screen_effect and camera_control events emit simulation events and resolve npc target`() {
        val game = CompiledGame.compile(MorganaClassic.definition)
        val sim = WorldSimulation(SeededRandomSource(42L), game = game)
        sim.npcs[7] = NpcDefinition(id = 7, name = "Elder", spriteId = 1, vitals = mapOf("hp" to 100))
        sim.registerMap(
            MapDefinition(
                id = 1,
                name = "Square",
                width = 12,
                height = 12,
                cells = List(144) { MapCell() },
                npcSpawns = listOf(MapNpcSpawnSlot(slotIndex = 0, npcId = 7, spawnX = 8, spawnY = 5, respawnTicks = 10)),
                parallax = listOf(MapParallaxLayer(asset = "sky.png", scrollX = 0.2f, scrollY = 0.1f))
            )
        )
        val player = CharacterState(id = "p1", accountId = "acc-1", name = "Hero", classId = 1, spriteId = 1, position = WorldPosition.fromTile(1, 2, 2))
        sim.spawnOrUpdatePlayer(player)
        val npcInstId = sim.mapNpcs[1]!!.single().instanceId

        val ev = EventDefinition(
            id = 50,
            name = "Cutscene",
            mapId = 1,
            tileX = 2,
            tileY = 2,
            pages = listOf(
                EventPage(
                    trigger = EventTriggerType.ACTION_INTERACT,
                    commands = listOf(
                        EventCommand.ScreenEffect(kind = "letterbox", colorHex = "#000000", alpha = 1f, durationTicks = 10, intensity = 0.8f, hold = true),
                        EventCommand.CameraControl(mode = "npc", targetNpcId = 7, zoom = 2.0f),
                        EventCommand.CameraControl(mode = "rail", rail = listOf(CameraWaypoint(6f, 6f, 20, 1.5f)))
                    )
                )
            )
        )
        sim.events[ev.id] = ev
        val out = mutableListOf<WorldSimulationEvent>()
        sim.executeEventCommands(player.id, ev.id, ev.pages[0].commands, out)

        val fx = out.filterIsInstance<WorldSimulationEvent.ScreenEffectTriggered>().single()
        assertEquals("letterbox", fx.kind)
        assertEquals(0.8f, fx.intensity)

        val cams = out.filterIsInstance<WorldSimulationEvent.CameraCommandIssued>()
        assertEquals(2, cams.size)
        assertEquals("npc", cams[0].mode)
        assertEquals(npcInstId, cams[0].targetEntityId)
        assertEquals(2.0f, cams[0].zoom)
        assertEquals("rail", cams[1].mode)
        assertEquals(1, cams[1].rail.size)
    }
}
