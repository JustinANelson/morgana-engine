package com.morgana.domain.map

import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** Tiles can be drawn mirrored and turned; the eight results, their single spelling and Tiled's flag bits agree. */
class TileTransformTest {
    private fun apply(m: TileTransform.Matrix, x: Int, y: Int) = (m.a * x + m.b * y) to (m.c * x + m.d * y)

    @Test
    fun `a quarter turn is clockwise on screen and the flips come before the turn`() {
        // y points down: a point to the right of the centre ends up below it.
        assertEquals(0 to 1, apply(TileTransform.matrix(false, false, 90), 1, 0))
        assertEquals(-1 to 0, apply(TileTransform.matrix(false, false, 180), 1, 0))
        // Mirror first (right -> left), then turn clockwise (left -> up).
        assertEquals(0 to -1, apply(TileTransform.matrix(true, false, 90), 1, 0))
    }

    @Test
    fun `there are eight results and each has one spelling`() {
        val all = listOf(false, true).flatMap { fx -> listOf(false, true).flatMap { fy -> TileTransform.ROTATIONS.map { TileTransform.matrix(fx, fy, it) } } }
        assertEquals(8, all.toSet().size)
        for (fx in listOf(false, true)) for (fy in listOf(false, true)) for (r in TileTransform.ROTATIONS) {
            val p = TilePlacement(flipX = fx, flipY = fy, rotation = r)
            val n = TileTransform.normalized(p)
            assertEquals(TileTransform.matrix(p), TileTransform.matrix(n), "$fx $fy $r")
            assertEquals(false, n.flipY)
        }
        assertEquals(TilePlacement(rotation = 180), TileTransform.normalized(TilePlacement(flipX = true, flipY = true)))
    }

    @Test
    fun `Tiled's flag bits map to the same drawing both ways`() {
        val h = TileTransform.TILED_FLIP_H
        val v = TileTransform.TILED_FLIP_V
        val d = TileTransform.TILED_FLIP_D
        // Tiled's documented combinations: D+H is a clockwise quarter turn, D+V a counter-clockwise one, H+V half a turn.
        assertEquals(TileTransform.Spelling(false, 90), TileTransform.fromTiledFlags(d or h))
        assertEquals(TileTransform.Spelling(false, 270), TileTransform.fromTiledFlags(d or v))
        assertEquals(TileTransform.Spelling(false, 180), TileTransform.fromTiledFlags(h or v))
        assertEquals(TileTransform.Spelling(true, 0), TileTransform.fromTiledFlags(h or 7L))
        assertEquals(TileTransform.Spelling(false, 0), TileTransform.fromTiledFlags(7L))
        for (fx in listOf(false, true)) for (r in TileTransform.ROTATIONS) {
            val p = TilePlacement(flipX = fx, rotation = r)
            assertEquals(TileTransform.Spelling(fx, r), TileTransform.fromTiledFlags(TileTransform.tiledFlags(p)), "$fx $r")
        }
        assertEquals(0L, TileTransform.tiledFlags(TilePlacement()))
    }

    @Test
    fun `a rotation that is not a quarter turn is a problem`() {
        assertTrue(TileTransform.problems(TilePlacement(rotation = 90)).isEmpty())
        assertEquals("rotation", TileTransform.problems(TilePlacement(rotation = 45)).single().first)
    }

    @Test
    fun `a placement without a transform keeps its old text, so replay fingerprints do not change`() {
        assertEquals(
            "TilePlacement(tilesetId=2, srcTileX=3, srcTileY=4, autotileMode=NONE, animationFrames=1, animationSpeedMs=250, roofGroupId=0, animationFrameStep=1)",
            TilePlacement(tilesetId = 2, srcTileX = 3, srcTileY = 4).toString()
        )
        assertTrue("rotation=90" in TilePlacement(rotation = 90).toString())
    }
}
