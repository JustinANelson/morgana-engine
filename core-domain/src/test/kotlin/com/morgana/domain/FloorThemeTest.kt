package com.morgana.domain

import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.RunRulesDefinition
import com.morgana.domain.map.FloorGeneration
import com.morgana.domain.map.FloorGenerator
import com.morgana.domain.map.FloorTheme
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.WeatherType
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.MapMoral
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.TilePlacement
import com.morgana.domain.map.WeightedSpawn
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** A floor template's `themes`, picked by the opener's `themeVariable`, change its look, monsters, light and music. */
class FloorThemeTest {
    private val iceWall = TilePlacement(tilesetId = 2, srcTileX = 4, srcTileY = 1)
    private val recipe = FloorGenerator(
        width = 24, height = 20, roomsMin = 3, roomsMax = 4,
        monsters = listOf(WeightedSpawn(10, 1)), monstersPerRoomMin = 1, monstersPerRoomMax = 1,
        nextMapId = 0, exitMapId = 1, exitX = 5, exitY = 6,
        themes = listOf(
            FloorTheme(name = "Frozen", wallTile = iceWall, monsters = listOf(WeightedSpawn(11, 1)), ambientLightHex = "#88CCFF", bgmTrackId = "ice",
                weather = WeatherType.SNOW, weatherIntensity = 0.8f,
                motes = com.morgana.domain.map.MapMotes(style = "dust", colorHex = "#DDEEFF", density = 0.4f),
                grade = com.morgana.domain.map.MapGrade(keyHex = "#CFE8FF", strength = 0.7f)),
            FloorTheme(name = "Plain")
        ),
        themeVariable = "area_theme"
    )

    private fun world(themeValue: Int?): WorldSimulation {
        val sim = WorldSimulation(SeededRandomSource(7L), game = CompiledGame.compile(MorganaClassic.definition.copy(runs = RunRulesDefinition(enabled = true))))
        sim.npcs[10] = NpcDefinition(id = 10, name = "Rat", behavior = NpcBehavior.PASSIVE, level = 1, vitals = mapOf("hp" to 20), attackDamage = 0, aggroRangeTiles = 0)
        sim.npcs[11] = NpcDefinition(id = 11, name = "Frost Rat", behavior = NpcBehavior.PASSIVE, level = 1, vitals = mapOf("hp" to 20), attackDamage = 0, aggroRangeTiles = 0)
        sim.registerMap(
            MapDefinition(id = 1, name = "Hub", width = 10, height = 10, moral = MapMoral.SAFE_ZONE)
                .withCell(5, 4, MapCell(attribute = TileAttribute.Warp(targetMapId = 2, targetX = 0, targetY = 0)))
        )
        sim.registerMap(
            MapDefinition(id = 2, name = "Den (floor 1)", width = 10, height = 10, instanced = true, moral = MapMoral.INSTANCED_DUNGEON,
                ambientLightHex = "#FFFFFF", bgmTrackId = "dungeon", generator = recipe)
        )
        sim.spawnOrUpdatePlayer(
            CharacterState(
                id = "h1", accountId = "a", name = "Delver", level = 5, classId = 1,
                position = WorldPosition.fromTile(1, 5, 5, Direction.UP),
                variables = themeValue?.let { mapOf("area_theme" to it) } ?: emptyMap()
            )
        )
        sim.executeAdminSlashCommand("h1", "/seed 99")
        sim.movePlayer("h1", Direction.UP)
        sim.stepTick()
        return sim
    }

    private fun WorldSimulation.floor(): MapDefinition = maps[players["h1"]!!.position.mapId]!!

    @Test
    fun `the theme the variable picks changes walls, monsters, light, music and weather`() {
        val themed = world(1)
        val plain = world(null)
        val tf = themed.floor()
        val pf = plain.floor()
        assertTrue(tf.id != 2 && pf.id != 2, "both players are on a generated copy")
        assertEquals("#88CCFF", tf.ambientLightHex)
        assertEquals("ice", tf.bgmTrackId)
        assertEquals("#FFFFFF", pf.ambientLightHex)
        assertEquals("dungeon", pf.bgmTrackId)
        assertEquals(WeatherType.SNOW, tf.weather)
        assertEquals(0.8f, tf.weatherIntensity)
        assertEquals(WeatherType.NONE, pf.weather)
        assertEquals(com.morgana.domain.map.MapMotes("dust", "#DDEEFF", 0.4f), tf.motes)
        assertEquals(null, pf.motes)
        assertEquals(com.morgana.domain.map.MapGrade(keyHex = "#CFE8FF", strength = 0.7f), tf.grade)
        assertEquals(null, pf.grade)
        assertEquals(setOf(11), themed.mapNpcs[tf.id].orEmpty().map { it.npcId }.toSet())
        assertEquals(setOf(10), plain.mapNpcs[pf.id].orEmpty().map { it.npcId }.toSet())
        assertTrue(tf.cells.any { it.layers[MapLayer.GROUND] == iceWall || it.layers.values.contains(iceWall) }, "themed walls are used")
        assertTrue(pf.cells.none { it.layers.values.contains(iceWall) })
        // The same seed lays out the same rooms whatever the theme: only the look changes.
        assertEquals(tf.cells.map { it.attribute is TileAttribute.Blocked }, pf.cells.map { it.attribute is TileAttribute.Blocked })
    }

    @Test
    fun `a value outside the list, or an empty theme, keeps the recipe as written`() {
        val out = world(9).floor()
        assertEquals("#FFFFFF", out.ambientLightHex)
        val empty = world(2)
        assertEquals("dungeon", empty.floor().bgmTrackId)
        assertEquals(setOf(10), empty.mapNpcs[empty.floor().id].orEmpty().map { it.npcId }.toSet())
    }

    @Test
    fun `themes need a variable to pick them, and theme weights are checked`() {
        val problems = FloorGeneration.problems(
            recipe.copy(themeVariable = "", themes = listOf(FloorTheme(monsters = listOf(WeightedSpawn(10, 0)))))
        ).map { it.first }
        assertTrue("/generator/themeVariable" in problems, problems.toString())
        assertTrue("/generator/themes/0/monsters/0/weight" in problems, problems.toString())
        assertTrue(FloorGeneration.problems(recipe).isEmpty())
    }
}
