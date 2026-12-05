package com.morgana.domain.map

import com.morgana.domain.validation.ContentCollection
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.validation.ContentCatalog
import com.morgana.domain.validation.ContentValidator
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertSame
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** Autotiles declared in a tileset document pick their pieces from the neighbouring tiles. */
class AutotilerTest {
    private val water = AutotileDefinition(name = "water", x = 0, y = 4)
    private val path = AutotileDefinition(name = "path", layout = AutotileLayout.CARDINAL_16, x = 0, y = 10, edgesJoin = false)
    private val catalog = TilesetCatalog(listOf(TilesetDefinition(id = 1, name = "Terrain", autotiles = listOf(water, path))))

    private fun piece(a: AutotileDefinition, mask: Int) = a.pieces.getValue(mask)

    @Test
    fun `there are 47 blob masks and 16 cardinal ones, in ascending order`() {
        assertEquals(47, Autotiler.BLOB_47_MASKS.size)
        assertEquals(0, Autotiler.BLOB_47_MASKS.first())
        assertEquals(255, Autotiler.BLOB_47_MASKS.last())
        assertEquals(Autotiler.BLOB_47_MASKS.sorted(), Autotiler.BLOB_47_MASKS)
        assertEquals(16, Autotiler.CARDINAL_16_MASKS.size)
        // A corner only counts with both its sides.
        assertEquals(Autotiler.N, Autotiler.canonicalBlob(Autotiler.N or Autotiler.NE))
        assertEquals(Autotiler.N or Autotiler.E or Autotiler.NE, Autotiler.canonicalBlob(Autotiler.N or Autotiler.E or Autotiler.NE))
    }

    @Test
    fun `standard order lays pieces row by row and cells override it`() {
        assertEquals(0 to 4, piece(water, 0))
        assertEquals(1 to 4, piece(water, Autotiler.BLOB_47_MASKS[1]))
        assertEquals(0 to 5, piece(water, Autotiler.BLOB_47_MASKS[8]))
        val moved = water.copy(cells = listOf(AutotileCell(255, 20, 20)))
        assertEquals(20 to 20, piece(moved, 255))
        assertEquals(0 to 11, piece(path, 4), "a cardinal sheet is 4 pieces wide unless it says otherwise")
        assertEquals(255, moved.maskAt[20 to 20])
    }

    @Test
    fun `a painted block of water picks edges, corners and the middle`() {
        var map = MapDefinition(id = 1, name = "Pond", width = 5, height = 5)
        val any = TilePlacement(tilesetId = 1, srcTileX = 0, srcTileY = 4)
        val painted = mutableListOf<Pair<Int, Int>>()
        for (y in 1..3) for (x in 1..3) {
            map = map.withCell(x, y, MapCell(layers = mapOf(MapLayer.GROUND to any)), bumpRevision = false)
            painted += x to y
        }
        map = Autotiler.retile(map, MapLayer.GROUND, painted, catalog)
        fun at(x: Int, y: Int) = map.getCell(x, y)!!.layers.getValue(MapLayer.GROUND).let { it.srcTileX to it.srcTileY }
        assertEquals(piece(water, 255), at(2, 2), "the middle is water on every side")
        assertEquals(piece(water, Autotiler.E or Autotiler.SE or Autotiler.S), at(1, 1), "the top-left corner")
        assertEquals(piece(water, Autotiler.W or Autotiler.SW or Autotiler.S or Autotiler.E or Autotiler.SE), at(2, 1), "the top edge")
        // Re-running changes nothing and returns the same map.
        assertSame(map, Autotiler.retile(map, MapLayer.GROUND, painted, catalog))
    }

    @Test
    fun `the map edge joins when edgesJoin is set, and tiles that are not pieces are left alone`() {
        var map = MapDefinition(id = 1, name = "Edge", width = 5, height = 5)
        val any = TilePlacement(tilesetId = 1, srcTileX = 0, srcTileY = 4)
        val rock = TilePlacement(tilesetId = 1, srcTileX = 30, srcTileY = 30)
        map = map.withCell(0, 0, MapCell(layers = mapOf(MapLayer.GROUND to any)), bumpRevision = false)
            .withCell(1, 0, MapCell(layers = mapOf(MapLayer.GROUND to rock)), bumpRevision = false)
        map = Autotiler.retileAll(map, catalog)
        assertEquals(piece(water, Autotiler.N or Autotiler.W or Autotiler.NW), map.getCell(0, 0)!!.layers.getValue(MapLayer.GROUND).let { it.srcTileX to it.srcTileY })
        assertEquals(rock, map.getCell(1, 0)!!.layers[MapLayer.GROUND])
    }

    @Test
    fun `a cardinal path joins only by its sides and not past the edge`() {
        var map = MapDefinition(id = 1, name = "Path", width = 5, height = 5)
        val any = TilePlacement(tilesetId = 1, srcTileX = 0, srcTileY = 10, rotation = 90)
        for (x in 0..2) map = map.withCell(x, 1, MapCell(layers = mapOf(MapLayer.MASK_1 to any)), bumpRevision = false)
        map = Autotiler.retileAll(map, catalog)
        val left = map.getCell(0, 1)!!.layers.getValue(MapLayer.MASK_1)
        assertEquals(piece(path, 2), left.srcTileX to left.srcTileY, "east only: the map edge does not join")
        assertEquals(90, left.rotation, "other placement fields are kept")
        assertEquals(piece(path, 2 or 8), map.getCell(1, 1)!!.layers.getValue(MapLayer.MASK_1).let { it.srcTileX to it.srcTileY })
    }

    @Test
    fun `bad declarations are reported by the content validator`() {
        val bad = TilesetDefinition(
            id = 2, name = "Bad",
            autotiles = listOf(
                AutotileDefinition(name = "Water!", columns = -1),
                AutotileDefinition(name = "lava", cells = listOf(AutotileCell(mask = 3, x = 0, y = 0))),
                AutotileDefinition(name = "lava", layout = AutotileLayout.CARDINAL_16, cells = listOf(AutotileCell(mask = 0, x = 1, y = 0)))
            )
        )
        val issues = ContentValidator.validate(ContentCatalog(tilesets = mapOf(2 to bad)), MorganaClassic.definition).issues
            .filter { it.collection == ContentCollection.TILESETS }
        fun has(code: String, pointer: String) = issues.any { it.code == code && it.pointer == pointer }
        assertTrue(has("invalid_autotile", "/autotiles/0/name"), issues.toString())
        assertTrue(has("invalid_autotile", "/autotiles/0/columns"), issues.toString())
        assertTrue(has("invalid_autotile", "/autotiles/1/cells/0/mask"), issues.toString())
        assertTrue(has("invalid_autotile", "/autotiles/2/cells"), "mask 0 moved onto mask 1's tile: " + issues)
        assertTrue(has("duplicate_autotile", "/autotiles/2/name"), issues.toString())
    }

    @Test
    fun `a tileset without autotiles keeps its old text, so fingerprints do not change`() {
        assertTrue("autotiles" !in TilesetDefinition(id = 1, name = "T").toString())
        assertTrue("autotiles" in TilesetDefinition(id = 1, name = "T", autotiles = listOf(water)).toString())
    }
}
