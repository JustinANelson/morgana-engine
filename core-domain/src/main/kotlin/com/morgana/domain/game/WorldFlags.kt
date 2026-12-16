package com.morgana.domain.game

import com.morgana.domain.map.MapLayer
import kotlinx.serialization.Serializable

/**
 * Server-wide flags and the parts of maps that wait for them (`game.json` `worldFlags`). A flag is the world switch of the same id,
 * so it is saved with the server, replayed, and readable and settable by events as well as by Lua (`world.flag`, `world.set_flag`).
 * A [WorldFlagArea] is a rectangle of one map shown differently while its flag is off: layers hidden, a cover tile laid over it,
 * the tiles blocked. The map file holds the finished area; the system puts the locked look on at run time and takes it off once the
 * flag is set, so a server-wide goal (a bridge rebuilt, a road cleared) can open a place for everyone at once.
 */
@Serializable
data class WorldFlagsDefinition(
    val flags: List<WorldFlagDefinition> = emptyList(),
    val areas: List<WorldFlagArea> = emptyList()
) {
    val flagIds: Set<String> get() = flags.mapTo(LinkedHashSet()) { it.id }

    fun flag(id: String): WorldFlagDefinition? = flags.firstOrNull { it.id == id }

    companion object {
        const val MAX_FLAGS = 256
        const val MAX_AREAS = 256
        const val MAX_AREA_TILES = 4096
        val ID_PATTERN = Regex("^[a-z0-9_.:-]{1,64}$")
    }
}

/** A named server-wide flag; its state is the world switch [id]. */
@Serializable
data class WorldFlagDefinition(
    val id: String,
    val name: String = "",
    val description: String = ""
)

/**
 * A rectangle ([x], [y], [width] x [height]) of map [mapId] that is locked while [flag] is off, or, with [lockedWhenSet], while it
 * is on (rubble cleared away when a flag is set is the usual case; a road closed by a flag the other). While locked each tile
 * drops its layers named in [hideLayers] and those drawn from a tileset in [hideTilesets], gets [cover] laid on it, and, when
 * [blocked], becomes a blocked tile (any warp on it is closed too). Unlocked tiles are as the map file has them.
 */
@Serializable
data class WorldFlagArea(
    val flag: String,
    val mapId: Int,
    val x: Int,
    val y: Int,
    val width: Int = 1,
    val height: Int = 1,
    val lockedWhenSet: Boolean = false,
    val hideLayers: List<MapLayer> = emptyList(),
    val hideTilesets: List<Int> = emptyList(),
    val cover: WorldFlagCover? = null,
    val blocked: Boolean = true
) {
    fun contains(tileX: Int, tileY: Int): Boolean = tileX in x until x + width && tileY in y until y + height
}

/** One tile laid on [layer] of every tile of an area while it is locked: a barricade, rubble, boards. */
@Serializable
data class WorldFlagCover(
    val layer: MapLayer = MapLayer.MASK_2,
    val tilesetId: Int,
    val srcTileX: Int = 0,
    val srcTileY: Int = 0
)
