package com.morgana.domain.map

/**
 * How a [TilePlacement] is turned when drawn: mirrored left-right ([TilePlacement.flipX]), mirrored top-bottom
 * ([TilePlacement.flipY]), then turned clockwise by [TilePlacement.rotation] degrees (0, 90, 180 or 270). The flips come
 * first, then the turn. Only how the tile looks changes; attributes and rules ignore it.
 *
 * Eight distinct results exist (the symmetries of a square), and several field combinations give the same one (both
 * flips equal a 180 degree turn); [normalized] picks one spelling, which is also what Tiled's flip flags convert to.
 */
object TileTransform {
    val ROTATIONS = listOf(0, 90, 180, 270)

    /** A transform as the 2 x 2 integer matrix it applies to tile coordinates (x right, y down): `(a, b, c, d)` maps (x, y) to (a*x + b*y, c*x + d*y). */
    data class Matrix(val a: Int, val b: Int, val c: Int, val d: Int) {
        /** This one, then [next]. */
        fun then(next: Matrix) = Matrix(
            next.a * a + next.b * c, next.a * b + next.b * d,
            next.c * a + next.d * c, next.c * b + next.d * d
        )
    }

    private val IDENTITY = Matrix(1, 0, 0, 1)
    private val FLIP_X = Matrix(-1, 0, 0, 1)
    private val FLIP_Y = Matrix(1, 0, 0, -1)
    private val TURN_90 = Matrix(0, -1, 1, 0) // clockwise on screen, y pointing down
    private val TRANSPOSE = Matrix(0, 1, 1, 0) // Tiled's "diagonal" flag

    fun matrix(flipX: Boolean, flipY: Boolean, rotation: Int): Matrix {
        var m = IDENTITY
        if (flipX) m = m.then(FLIP_X)
        if (flipY) m = m.then(FLIP_Y)
        repeat(((rotation % 360 + 360) % 360) / 90) { m = m.then(TURN_90) }
        return m
    }

    fun matrix(p: TilePlacement): Matrix = matrix(p.flipX, p.flipY, p.rotation)

    /** The one spelling of each of the eight results: no flip or a left-right flip only, then a turn. */
    data class Spelling(val flipX: Boolean, val rotation: Int)

    private val spellings: Map<Matrix, Spelling> =
        listOf(false, true).flatMap { fx -> ROTATIONS.map { r -> matrix(fx, false, r) to Spelling(fx, r) } }.toMap()

    fun spellingOf(m: Matrix): Spelling = spellings.getValue(m)

    /** [p] with its transform in the single spelling (no `flipY`), or [p] itself when it is already in it. */
    fun normalized(p: TilePlacement): TilePlacement {
        if (!p.flipY && p.rotation in ROTATIONS) return p
        val s = spellingOf(matrix(p))
        return p.copy(flipX = s.flipX, flipY = false, rotation = s.rotation)
    }

    /** True when the placement is drawn as it is on the sheet. */
    fun isIdentity(p: TilePlacement): Boolean = matrix(p) == IDENTITY

    // ---- Tiled (gid flag bits: horizontal 0x80000000, vertical 0x40000000, diagonal 0x20000000) ----

    const val TILED_FLIP_H = 0x80000000L
    const val TILED_FLIP_V = 0x40000000L
    const val TILED_FLIP_D = 0x20000000L

    /** Tiled applies the diagonal flip first, then the horizontal, then the vertical one. */
    private fun tiledMatrix(h: Boolean, v: Boolean, d: Boolean): Matrix {
        var m = IDENTITY
        if (d) m = m.then(TRANSPOSE)
        if (h) m = m.then(FLIP_X)
        if (v) m = m.then(FLIP_Y)
        return m
    }

    private val tiledFlags: Map<Matrix, Long> = buildMap {
        for (bits in 0 until 8) {
            val h = bits and 4 != 0; val v = bits and 2 != 0; val d = bits and 1 != 0
            val m = tiledMatrix(h, v, d)
            if (m !in this) put(m, (if (h) TILED_FLIP_H else 0L) or (if (v) TILED_FLIP_V else 0L) or (if (d) TILED_FLIP_D else 0L))
        }
    }

    /** The transform fields for a Tiled gid's flag bits (the hexagonal 0x10000000 bit is ignored). */
    fun fromTiledFlags(gid: Long): Spelling =
        spellingOf(tiledMatrix(gid and TILED_FLIP_H != 0L, gid and TILED_FLIP_V != 0L, gid and TILED_FLIP_D != 0L))

    /** Tiled's flag bits for [p]'s transform, to OR into its gid. */
    fun tiledFlags(p: TilePlacement): Long = tiledFlags.getValue(matrix(p))

    /** Problems with a placement's transform fields, as (field, message) pairs. */
    fun problems(p: TilePlacement): List<Pair<String, String>> =
        if (p.rotation in ROTATIONS) emptyList() else listOf("rotation" to "rotation must be 0, 90, 180 or 270 (got ${p.rotation})")
}
