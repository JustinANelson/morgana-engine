package com.morgana.server

import kotlin.math.abs

/**
 * Area-of-interest buckets: a map is cut into square cells of [cellTiles] tiles, and a player is sent the changes of
 * everything in their own cell and the [radiusCells] cells around it, instead of every change on the whole map. Pure
 * arithmetic (no state, no I/O), so the rules are unit-tested; the coordinator applies them to its broadcasts.
 */
class AreaOfInterest(
    val cellTiles: Int = DEFAULT_CELL_TILES,
    val radiusCells: Int = DEFAULT_RADIUS_CELLS,
    /** The most other players one viewer is sent at once; 0 means no cap. See [pickVisible]. */
    val maxVisiblePlayers: Int = 0
) {
    init {
        require(cellTiles >= 1) { "cellTiles must be at least 1" }
        require(radiusCells >= 0) { "radiusCells must not be negative" }
        require(maxVisiblePlayers >= 0) { "maxVisiblePlayers must not be negative" }
    }

    /** Another player a viewer could be sent: where they stand and whether they are the viewer's party or guild. */
    data class Candidate(val id: String, val tileX: Int, val tileY: Int, val companion: Boolean)

    /**
     * Which of [candidates] (players inside the viewer's area) a viewer on ([viewerX], [viewerY]) is sent when the area holds more
     * than [maxVisiblePlayers]: party and guild members first, then the nearest. A player in [sticky] (the viewer's current pick)
     * counts as a quarter nearer, so two players at about the same distance do not swap in and out every re-pick. Ties keep the
     * order of [candidates] (the server passes players sorted by id), so the choice is reproducible. Null when there is no cap or
     * the candidates fit under it (the viewer is sent everyone).
     *
     * One primitive sort of packed keys: about 50 microseconds for 1,500 candidates.
     */
    fun pickVisible(viewerX: Int, viewerY: Int, candidates: List<Candidate>, sticky: Set<String> = emptySet()): Set<String>? {
        if (maxVisiblePlayers <= 0 || candidates.size <= maxVisiblePlayers) return null
        require(candidates.size < (1 shl INDEX_BITS)) { "too many candidates" }
        val keys = LongArray(candidates.size)
        for ((index, c) in candidates.withIndex()) {
            val dx = (c.tileX - viewerX).toLong()
            val dy = (c.tileY - viewerY).toLong()
            var d = (dx * dx + dy * dy) * 16
            if (c.id in sticky) d = d * 9 / 16 // three quarters of the distance, squared
            val group = if (c.companion) 0L else 1L
            keys[index] = (group shl 62) or (d.coerceAtMost(MAX_DISTANCE_KEY) shl INDEX_BITS) or index.toLong()
        }
        keys.sort()
        val out = LinkedHashSet<String>(maxVisiblePlayers * 2)
        for (k in 0 until maxVisiblePlayers) out += candidates[(keys[k] and INDEX_MASK).toInt()].id
        return out
    }

    /** The cell column or row that tile coordinate [tile] falls in. */
    fun cell(tile: Int): Int = Math.floorDiv(tile, cellTiles)

    /** Whether something on tile ([entityX], [entityY]) is inside the area of a viewer standing on ([viewerX], [viewerY]). */
    fun sees(viewerX: Int, viewerY: Int, entityX: Int, entityY: Int): Boolean =
        abs(cell(viewerX) - cell(entityX)) <= radiusCells && abs(cell(viewerY) - cell(entityY)) <= radiusCells

    /** Whether the viewer's own cell differs between the two tiles (the area has moved). */
    fun cellChanged(oldX: Int, oldY: Int, newX: Int, newY: Int): Boolean =
        cell(oldX) != cell(newX) || cell(oldY) != cell(newY)

    /**
     * Whether a tile is covered by the area of a viewer who has just moved from ([oldX], [oldY]) to ([newX], [newY])
     * but was not covered before: what the viewer must be told about when their area moves.
     */
    fun newlyCovered(oldX: Int, oldY: Int, newX: Int, newY: Int, entityX: Int, entityY: Int): Boolean =
        sees(newX, newY, entityX, entityY) && !sees(oldX, oldY, entityX, entityY)

    companion object {
        private const val INDEX_BITS = 21
        private const val INDEX_MASK = (1L shl INDEX_BITS) - 1
        private const val MAX_DISTANCE_KEY = (1L shl 40) - 1
        const val DEFAULT_CELL_TILES = 30
        const val DEFAULT_RADIUS_CELLS = 1
    }
}
