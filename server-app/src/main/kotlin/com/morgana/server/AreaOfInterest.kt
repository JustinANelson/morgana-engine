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
     * than [maxVisiblePlayers]: party and guild members first, then the nearest, ties broken by id so the choice is reproducible.
     * Null when there is no cap or the candidates fit under it (the viewer is sent everyone).
     */
    fun pickVisible(viewerX: Int, viewerY: Int, candidates: List<Candidate>): Set<String>? {
        if (maxVisiblePlayers <= 0 || candidates.size <= maxVisiblePlayers) return null
        return candidates
            .sortedWith(
                compareBy<Candidate>({ !it.companion }, {
                    val dx = (it.tileX - viewerX).toLong()
                    val dy = (it.tileY - viewerY).toLong()
                    dx * dx + dy * dy
                }, { it.id })
            )
            .take(maxVisiblePlayers)
            .mapTo(LinkedHashSet()) { it.id }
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
        const val DEFAULT_CELL_TILES = 30
        const val DEFAULT_RADIUS_CELLS = 1
    }
}
