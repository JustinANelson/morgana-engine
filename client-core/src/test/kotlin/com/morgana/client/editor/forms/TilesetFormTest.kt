package com.morgana.client.editor.forms

import com.morgana.domain.map.AutotileCell
import com.morgana.domain.map.AutotileDefinition
import com.morgana.domain.map.AutotileLayout
import com.morgana.domain.map.TileProperties
import com.morgana.domain.map.TilesetDefinition
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.ContentValidator
import com.morgana.domain.game.MorganaClassic
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** The F1 tileset form: tile-property and autotile lines round-trip and explain what is wrong. */
class TilesetFormTest {
    private val context = FormContext()

    private val doc = TilesetDefinition(
        id = 4, name = "Dungeon", defaultMaterial = "stone",
        tiles = listOf(
            TileProperties(0, 0, width = 8, height = 2, flat = true),
            TileProperties(0, 2, width = 8, blocks = true, tags = listOf("wall")),
            TileProperties(3, 2, blocks = false, material = "wood", tags = listOf("door", "wooden")),
            TileProperties(0, 5, animationFrames = 4, animationSpeedMs = 150, animationFrameStep = 2, flat = false)
        ),
        autotiles = listOf(
            AutotileDefinition(name = "water", x = 0, y = 8, cells = listOf(AutotileCell(255, 20, 20))),
            AutotileDefinition(name = "path", layout = AutotileLayout.CARDINAL_16, x = 8, y = 8, columns = 2, joins = listOf("bridge"), edgesJoin = false)
        )
    )

    @Test
    fun `a document survives the form unchanged`() {
        val values = TilesetForm.valuesOf(doc, context)
        assertEquals("0,2 8x1 blocks tags=wall", values.getValue("tiles").lines()[1])
        assertEquals("path cardinal 8,8 columns=2 joins=bridge edges=no", values.getValue("autotiles").lines()[1])
        assertEquals(doc, TilesetForm.apply(doc, values, context), "pieces placed with cells in the file are kept")
        assertEquals(emptyList<String>(), FormRules.problems(TilesetForm, values, context))
    }

    @Test
    fun `typed lines become tile properties and autotiles`() {
        val values = mapOf(
            "name" to "Caves", "defaultMaterial" to "",
            "tiles" to "# floors\n0,0 4x4 flat material=dirt\n5,1 blocks tags=rock,dark",
            "autotiles" to "lava 0,10 joins=magma"
        )
        val out = TilesetForm.apply(TilesetDefinition(id = 7, name = "x"), values, context)
        assertEquals(listOf(TileProperties(0, 0, 4, 4, flat = true, material = "dirt"), TileProperties(5, 1, blocks = true, tags = listOf("rock", "dark"))), out.tiles)
        assertEquals(listOf(AutotileDefinition(name = "lava", x = 0, y = 10, joins = listOf("magma"))), out.autotiles)
        assertTrue(ContentValidator.validate(ContentCatalog(tilesets = mapOf(7 to out)), MorganaClassic.definition).issues.none { it.severity.name == "ERROR" && it.collection == com.morgana.domain.validation.ContentCollection.TILESETS })
    }

    @Test
    fun `mistakes are explained line by line`() {
        val values = mapOf(
            "name" to "Bad", "defaultMaterial" to "Stone",
            "tiles" to "3 2 blocks\n1,1 frames=999\n2,2 shiny\n4,4\n5,5 tags=Door",
            "autotiles" to "water blob\nWater 0,0\nlava 0,0 columns=99\nlava 1,1"
        )
        val problems = FormRules.problems(TilesetForm, values, context)
        fun has(text: String) = assertTrue(problems.any { text in it }, "expected '$text' in $problems")
        has("Material: use lowercase")
        has("Tiles line 1: start with the tile's position")
        has("Tiles line 2: frames must be a whole number")
        has("Tiles line 3: 'shiny' is not")
        has("Tiles line 4: say what the tiles are")
        has("Tiles line 5: 'Door' must be lowercase")
        has("Autotiles line 1: give the first piece's position")
        has("Autotile line 1: name must be lowercase")
        has("Autotile line 2: columns must be")
        has("Two autotiles are named 'lava'")
    }

    @Test
    fun `a new tileset takes the first sheet without a document`() {
        val withSheets = FormContext(tilesetSheetIds = listOf(1, 2, 4, 5))
        assertEquals(2, TilesetForm.nextId(listOf(TilesetDefinition(id = 1, name = "a"), TilesetDefinition(id = 4, name = "b")), withSheets))
        assertEquals(5, TilesetForm.nextId(listOf(1, 2, 4).map { TilesetDefinition(id = it, name = "t") }, FormContext()), "no sheets known: one past the highest")
    }
}
