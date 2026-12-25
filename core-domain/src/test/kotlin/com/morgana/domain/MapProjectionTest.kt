package com.morgana.domain

import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapProjection
import com.morgana.domain.spatial.GridProjection
import com.morgana.domain.spatial.TileCoord
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class MapProjectionTest {

    @Test
    fun `MapDefinition defaults to orthogonal with unchanged toString fingerprint`() {
        val ortho = MapDefinition(id = 1, name = "Town", width = 8, height = 8)
        assertEquals(MapProjection.ORTHOGONAL, ortho.projection)
        assertFalse(ortho.toString().contains("projection="))

        val iso = ortho.copy(projection = MapProjection.ISOMETRIC)
        assertTrue(iso.toString().contains("projection=ISOMETRIC"))

        val hex = ortho.copy(projection = MapProjection.HEX)
        assertTrue(hex.toString().contains("projection=HEX"))
    }

    @Test
    fun `tileToProjected and projectedToTile round-trip across 12x12 grid for all projections`() {
        val ts = 32f
        for (proj in MapProjection.entries) {
            for (y in 0 until 12) {
                for (x in 0 until 12) {
                    val (wx, wy) = GridProjection.tileToProjected(x.toFloat(), y.toFloat(), ts, proj)
                    val picked = GridProjection.projectedToTile(wx, wy, ts, proj)
                    assertEquals(TileCoord(x, y), picked, "proj=$proj tile=($x,$y) world=($wx,$wy)")
                }
            }
        }
    }

    @Test
    fun `hex neighbors are symmetric and hex distance matches cube metric`() {
        for (y in 1 until 8) {
            for (x in 1 until 8) {
                val c = TileCoord(x, y)
                val ns = GridProjection.hexNeighbors(c)
                assertEquals(6, ns.size)
                assertEquals(6, ns.toSet().size)
                for (n in ns) {
                    assertTrue(c in GridProjection.hexNeighbors(n), "neighbor symmetry failed for $c <-> $n")
                    assertEquals(1, GridProjection.hexDistance(c, n))
                }
            }
        }
        assertEquals(0, GridProjection.hexDistance(TileCoord(3, 3), TileCoord(3, 3)))
        assertEquals(2, GridProjection.hexDistance(TileCoord(2, 2), TileCoord(4, 2)))
        assertEquals(2, GridProjection.distanceFor(TileCoord(2, 2), TileCoord(4, 2), MapProjection.HEX))
        assertEquals(6, GridProjection.neighborsFor(TileCoord(4, 4), MapProjection.HEX).size)
        assertEquals(8, GridProjection.neighborsFor(TileCoord(4, 4), MapProjection.ISOMETRIC).size)
        assertEquals(4, GridProjection.neighborsFor(TileCoord(4, 4), MapProjection.ORTHOGONAL).size)
    }
}
