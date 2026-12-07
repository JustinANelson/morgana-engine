package com.morgana.domain

import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapGrade
import com.morgana.domain.map.MapIsland
import com.morgana.domain.map.MapMotes
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.ContentValidator
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class MapMotesTest {
    private fun issues(m: MapMotes?, island: MapIsland? = null, grade: MapGrade? = null) = ContentValidator.validate(
        ContentCatalog(maps = mapOf(1 to MapDefinition(id = 1, name = "Plaza", motes = m, island = island, grade = grade))), MorganaClassic.COMPILED.definition
    ).issues.map { it.pointer }

    @Test
    fun `a grade is checked field by field`() {
        assertTrue(issues(null, grade = MapGrade()).none { it.startsWith("/grade") })
        for (side in MapGrade.SIDES) assertTrue(issues(null, grade = MapGrade(lightFrom = side)).none { it.startsWith("/grade") }, side)
        val bad = issues(null, grade = MapGrade(keyHex = "warm", shadowHex = "#12345", strength = 1.5f, lightFrom = "up", vignette = -0.1f,
            shadows = 2f, shadowLength = 0f))
        for (f in listOf("keyHex", "shadowHex", "strength", "lightFrom", "vignette", "shadows", "shadowLength")) assertTrue("/grade/$f" in bad, "$f: $bad")
    }

    @Test
    fun `an island is checked field by field`() {
        assertTrue(issues(null, MapIsland()).none { it.startsWith("/island") })
        val bad = issues(null, MapIsland(soilHex = "brown", rockHex = "#GGGGGG", depthTiles = 0))
        for (f in listOf("soilHex", "rockHex", "depthTiles")) assertTrue("/island/$f" in bad, "$f: $bad")
    }

    @Test
    fun `valid motes pass and a map without them is unchanged`() {
        assertTrue(issues(null).none { it.startsWith("/motes") })
        for (style in MapMotes.STYLES) assertTrue(issues(MapMotes(style = style)).none { it.startsWith("/motes") }, style)
    }

    @Test
    fun `bad motes are reported field by field`() {
        val bad = issues(MapMotes(style = "bubbles", colorHex = "#12", density = 2f))
        for (f in listOf("style", "colorHex", "density")) assertTrue("/motes/$f" in bad, "$f: $bad")
    }
}
