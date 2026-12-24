package com.morgana.domain.game

import com.morgana.domain.spatial.TileCoord
import kotlinx.serialization.Serializable

/** Supported declarative tick behaviors for [WorldObjectKind.behavior]. */
object WorldObjectBehaviorKind {
    const val TURRET = "turret"
    const val AURA = "aura"
    const val PRODUCER = "producer"
    const val DECAY = "decay"
    val ALL: Set<String> = setOf(TURRET, AURA, PRODUCER, DECAY)
}

/** Supported target filters for `aura` behaviors. */
object WorldObjectBehaviorTarget {
    const val OWNER = "owner"
    const val ALLIES = "allies"
    const val PLAYERS = "players"
    const val ENEMIES = "enemies"
    val ALL: Set<String> = setOf(OWNER, ALLIES, PLAYERS, ENEMIES)
}

/**
 * Optional declarative behavior executed every [WorldObjectKind.tickIntervalTicks] ticks by `WorldStateSystem`.
 * All fields stay data-driven so games can configure turrets, healing/damage auras, resource producers, and decaying
 * structures without Kotlin code.
 */
@Serializable
data class WorldObjectBehavior(
    val kind: String,
    val rangeTiles: Int = 5,
    val damage: Int = 10,
    val amount: Int = 5,
    val vitalId: String = "hp",
    val target: String = WorldObjectBehaviorTarget.ALLIES,
    val animationId: Int = 0,
    val outputKey: String = "stock",
    val outputAmount: Int = 1,
    val outputCap: Int = 10,
    val readyLook: String = "ready"
)

/**
 * One kind of thing a game lets be placed in the world (`game.json` `worldObjects.kinds`): what it is called, whether it blocks
 * walking, how tough it is. An item that places it names the kind in `ItemDefinition.placesObject`.
 */
@Serializable
data class WorldObjectKind(
    /** Lower-case letters, digits and `_`, 1 to 32 characters. Unique. */
    val id: String,
    /** The name shown to players; [id] when blank. */
    val name: String = "",
    /** True when characters and monsters cannot walk onto its tile. */
    val blocksMovement: Boolean = true,
    /** Hit points a new one has; it is removed when they run out. */
    val maxHp: Int = DEFAULT_MAX_HP,
    /** True when weapons, projectiles and skills can hurt it (a wall can be breached; a sign cannot). */
    val attackable: Boolean = false,
    /** Percent of a weapon hit's damage it takes from ordinary weapons (the GDD's 5% rule is `5`); 1 to 1000. */
    val weaponDamagePercent: Int = 100,
    /** Percent it takes from a siege weapon (a weapon whose type is one of `worldObjects.siegeWeaponTypes`); 1 to 1000. */
    val siegeDamagePercent: Int = 100,
    /** Free labels a system or script can test (`wall`, `storage`, `claim`). */
    val tags: List<String> = emptyList(),
    /** The tileset the client draws it from and the tile in it; 0 draws no sprite (the client shows a placeholder box). */
    val spriteTilesetId: Int = 0,
    val spriteTileX: Int = 0,
    val spriteTileY: Int = 0,
    /**
     * Other sprites one of these can show, picked by its data: `look` names the look it shows now, and `lookAt`
     * (`"<tick>:<look id>,..."`) the look it shows from a world tick on, so a script can say "working until tick T, then
     * ready" once and clients switch the sprite on time without another packet. A blank or unknown id shows the kind's own
     * sprite. Clients draw them; the server only keeps the data.
     */
    val looks: List<WorldObjectKindLook> = emptyList(),
    /** Footprint width in tiles (1..[MAX_FOOTPRINT_TILES]); anchors at the object's top-left `(tileX, tileY)`. */
    val widthTiles: Int = 1,
    /** Footprint height in tiles (1..[MAX_FOOTPRINT_TILES]); anchors at the object's top-left `(tileX, tileY)`. */
    val heightTiles: Int = 1,
    /** Ticks between declarative [behavior] pulses (0 disables ticking). */
    val tickIntervalTicks: Int = 0,
    /** Optional declarative tick behavior (`turret`, `aura`, `producer`, `decay`). */
    val behavior: WorldObjectBehavior? = null
) {
    val displayName: String get() = name.ifBlank { id }

    fun look(id: String): WorldObjectKindLook? = looks.firstOrNull { it.id == id }

    /** All map tiles occupied by an instance anchored at ([anchorX], [anchorY]) in deterministic row-major order. */
    fun footprintTiles(anchorX: Int, anchorY: Int): List<TileCoord> {
        val w = widthTiles.coerceIn(1, MAX_FOOTPRINT_TILES)
        val h = heightTiles.coerceIn(1, MAX_FOOTPRINT_TILES)
        if (w == 1 && h == 1) return listOf(TileCoord(anchorX, anchorY))
        val tiles = ArrayList<TileCoord>(w * h)
        for (dy in 0 until h) {
            for (dx in 0 until w) {
                tiles.add(TileCoord(anchorX + dx, anchorY + dy))
            }
        }
        return tiles
    }

    companion object {
        const val DEFAULT_MAX_HP = 100
        const val MAX_HP = 10_000_000
        const val MAX_DAMAGE_PERCENT = 1000
        const val MAX_LOOKS = 16
        const val MAX_FOOTPRINT_TILES = 16
        const val MAX_TICK_INTERVAL = 72_000
        /** The object data key naming the look shown now. */
        const val LOOK_KEY = "look"
        /** The object data key listing looks that start at a world tick: `"<tick>:<look id>,..."`. */
        const val LOOK_AT_KEY = "lookAt"
        val ID_PATTERN = Regex("[a-z0-9_]{1,32}")

        /**
         * The look id an object with [data] shows at world tick [tick]: the `lookAt` entry with the latest tick at or before
         * [tick], else `look`, else blank (the kind's own sprite). Malformed `lookAt` entries are skipped. Clients do the same.
         */
        fun lookIdAt(data: Map<String, String>, tick: Long): String {
            var id = data[LOOK_KEY].orEmpty()
            var best = Long.MIN_VALUE
            for (part in data[LOOK_AT_KEY].orEmpty().split(',')) {
                val colon = part.indexOf(':')
                if (colon <= 0) continue
                val at = part.substring(0, colon).trim().toLongOrNull() ?: continue
                if (at <= tick && at >= best) {
                    best = at
                    id = part.substring(colon + 1).trim()
                }
            }
            return id
        }
    }
}

/** One extra sprite a [WorldObjectKind] can show (`looks`): an id the object's data names, and the tile to draw (tileset 0 = none). */
@Serializable
data class WorldObjectKindLook(
    /** Lower-case letters, digits and `_`, 1 to 32 characters; unique in its kind. */
    val id: String,
    val spriteTilesetId: Int = 0,
    val spriteTileX: Int = 0,
    val spriteTileY: Int = 0
)

/** The `worldObjects` section of `game.json`: the kinds of thing that can be placed, and how many a map may hold. */
@Serializable
data class WorldObjectsDefinition(
    val kinds: List<WorldObjectKind> = emptyList(),
    /** The most objects one map may hold, so a runaway script or a huge base cannot make a map unmanageable. */
    val maxPerMap: Int = DEFAULT_MAX_PER_MAP,
    /** Weapon types (`ItemDefinition.weaponType`) that count as siege weapons against objects; every other weapon is ordinary. */
    val siegeWeaponTypes: List<String> = emptyList()
) {
    fun kind(id: String): WorldObjectKind? = kinds.firstOrNull { it.id == id }

    companion object {
        const val DEFAULT_MAX_PER_MAP = 20_000
        const val MAX_PER_MAP = 500_000
        const val MAX_KINDS = 512
    }
}
