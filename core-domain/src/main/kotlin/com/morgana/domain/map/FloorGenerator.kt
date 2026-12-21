package com.morgana.domain.map

import kotlinx.serialization.Serializable

/**
 * A recipe for procedurally generated dungeon floors (roguelike runs). Set on an `instanced` map, it makes the map a
 * **floor template**: every private copy the map opens is built by [FloorGeneration.generate] from this recipe and a
 * seed, instead of copying the map's own tiles. The template's name, rules, music and lighting carry over.
 *
 * A floor is rooms joined by corridors. The player arrives in the first room; the room farthest from it holds the
 * **stairs**, a warp to [nextMapId] (the next floor's template, so the party moves on to a fresh, deeper floor), or on
 * the last floor ([nextMapId] = 0) the **exit**, a warp back to [exitMapId] at ([exitX], [exitY]). A [bossNpcId] stands
 * beside the stairs or the exit, so a middle floor can end in a mini-boss as well as the last one. Monsters placed by the
 * generator never respawn; loot lies on the floor.
 *
 * Authorable as JSON on the map (`"generator": { ... }`) and validated with the map ([FloorGeneration.problems]).
 */
/** Layout algorithm used by [FloorGeneration.generate]. */
@Serializable
enum class FloorAlgorithm {
    /** Classic rectangular rooms connected by L-shaped corridors (default). */
    ROOMS_AND_CORRIDORS,
    /** Organic caverns carved via seeded cellular automata with guaranteed flood-fill connectivity. */
    CELLULAR_CAVES,
    /** Binary-space-partitioned dungeon rooms connected by structured corridors. */
    BSP_DUNGEON,
    /** Open courtyard or wilderness arena with perimeter walls and seeded obstacle pillars. */
    OPEN_ARENA
}

@Serializable
data class FloorGenerator(
    val width: Int = 40,
    val height: Int = 30,
    /** Layout algorithm for this floor (default `ROOMS_AND_CORRIDORS` keeps legacy seed layouts identical). */
    val algorithm: FloorAlgorithm = FloorAlgorithm.ROOMS_AND_CORRIDORS,
    /** Corridor width in tiles (1..3); wider corridors prevent body-blocking in 2-4 player co-op. */
    val corridorWidth: Int = 1,
    /** Initial wall density percent (25..65) for `CELLULAR_CAVES`. */
    val caveFillPercent: Int = 45,
    val roomsMin: Int = 5,
    val roomsMax: Int = 8,
    /** Smallest and largest side of a room, in tiles (walls not included). */
    val roomSizeMin: Int = 4,
    val roomSizeMax: Int = 8,
    /** GROUND tile of rooms and corridors. */
    val floorTile: TilePlacement = TilePlacement(),
    /** GROUND tile of everything else; those cells are also blocked. */
    val wallTile: TilePlacement = TilePlacement(srcTileX = 1),
    /**
     * Optional GROUND tile for the visible face of a wall: a wall cell with floor directly below it (south) gets this
     * tile instead of [wallTile], so tilesets with a brick face and a dark wall top read as walls seen from the front.
     * Blocked like any wall. `null` (default): every wall cell uses [wallTile].
     */
    val wallFaceTile: TilePlacement? = null,
    /**
     * Optional wall set in the RPG Maker style: rounded wall tops from a 47-tile autotile and a one or two row face above
     * the floor ([FloorWallSet]). When set it replaces [wallTile] and [wallFaceTile]. Draws no random numbers.
     */
    val wallSet: FloorWallSet? = null,
    /**
     * Optional GROUND tiles for rooms and corridors in place of [floorTile], picked per tile by weight from a hash of the
     * seed and the position (so a floor reads as worn stone, not wallpaper). List the plain tile too, with the most
     * weight. Draws no random numbers, so layouts are unchanged.
     */
    val floorVariants: List<WeightedTile> = emptyList(),
    /** MASK_1 tiles scattered over the floor (passable): rubble, bones, moss. */
    val decorations: List<WeightedTile> = emptyList(),
    /** Chance in basis points (10000 = every tile) that a floor tile gets a decoration. */
    val decorationChanceBp: Int = 500,
    /** MASK_1 tile drawn on the stairs or exit. */
    val stairsTile: TilePlacement = TilePlacement(srcTileX = 2),
    val monsters: List<WeightedSpawn> = emptyList(),
    /** Monsters in each room except the first (where the party arrives). */
    val monstersPerRoomMin: Int = 0,
    val monstersPerRoomMax: Int = 2,
    val loot: List<WeightedLoot> = emptyList(),
    /** Loot piles on the floor. */
    val lootMin: Int = 1,
    val lootMax: Int = 3,
    /** Optional player variable (> 0) that overrides [lootMin]..[lootMax] with [bonusLootMin]..[bonusLootMax] when set. */
    val bonusLootVariable: String = "",
    val bonusLootMin: Int = 0,
    val bonusLootMax: Int = 0,
    /** Item level of the gear lying on this floor, for games with `loot` rules (deeper floors, better rolls). */
    val itemLevel: Int = 1,
    /**
     * Room features: NPCs with a dialogue event (a healing shrine, a merchant, a cursed altar) placed once each in the rooms
     * after the arrival room, `featuresMin..featuresMax` of them per floor, weighted. They never respawn. Draws random numbers
     * only when this list is not empty, so recipes without features generate exactly the floors they always did.
     */
    val features: List<WeightedSpawn> = emptyList(),
    val featuresMin: Int = 0,
    val featuresMax: Int = 1,
    /**
     * Optional statue the first [FloorShrine.featureNpcId] feature of a floor sits in front of (the treasure room's
     * shrine), lit by its own light; see [FloorShrine]. Draws no random numbers, so layouts are unchanged.
     */
    val shrine: FloorShrine? = null,
    /** NPC placed beside the stairs (or the exit, on the last floor): a mini-boss or the final boss (0 = none). */
    val bossNpcId: Int = 0,
    /** The next floor's template map (instanced, with a generator), or 0 when this is the last floor. */
    val nextMapId: Int = 0,
    /** Where the last floor's exit leads (a normal map, usually the hub). */
    val exitMapId: Int = 0,
    val exitX: Int = 0,
    val exitY: Int = 0,
    /** When true, stairs only appear when [nextMapId] != 0 (no exit stair in the boss room); an entrance return warp is placed in the arrival room instead. */
    val exitAtEntrance: Boolean = false,
    /** Optional tile for the entrance return warp when [exitAtEntrance] is true; falls back to [stairsTile]. */
    val entranceTile: TilePlacement? = null,
    /** When true, no walk-on exit warp is placed on this floor (neither in the boss room nor beside the arrival point). */
    val noExitWarp: Boolean = false,
    /** 0: a new floor every run. Anything else: always the same floor (for testing, or a shared "daily" layout). */
    val fixedSeed: Long = 0L,
    /**
     * Alternative looks for this floor (tiles, monsters, loot, boss, light, music). The player who opens a copy picks one
     * with their [themeVariable]: value `n` (1..themes.size) uses `themes[n - 1]`; 0 or anything else keeps the recipe as
     * written. So one template per layout can wear many looks, as `scaling.tierVariable` picks a difficulty.
     */
    val themes: List<FloorTheme> = emptyList(),
    /** The player variable that picks a [themes] entry (required when [themes] is not empty). */
    val themeVariable: String = ""
) {
    /** This recipe with [theme]'s fields laid over it (a null field keeps the recipe's own). */
    fun withTheme(theme: FloorTheme): FloorGenerator = copy(
        floorTile = theme.floorTile ?: floorTile,
        wallTile = theme.wallTile ?: wallTile,
        wallFaceTile = theme.wallFaceTile ?: wallFaceTile,
        wallSet = theme.wallSet ?: wallSet,
        floorVariants = theme.floorVariants ?: floorVariants,
        stairsTile = theme.stairsTile ?: stairsTile,
        decorations = theme.decorations ?: decorations,
        decorationChanceBp = theme.decorationChanceBp ?: decorationChanceBp,
        monsters = theme.monsters ?: monsters,
        features = theme.features ?: features,
        shrine = theme.shrine ?: shrine,
        loot = theme.loot ?: loot,
        bossNpcId = theme.bossNpcId ?: bossNpcId
    )

    /** The theme a player variable [value] picks, or null for the recipe as written. */
    fun themeFor(value: Int): FloorTheme? = themes.getOrNull(value - 1)
}

/**
 * One look a [FloorGenerator] can wear ([FloorGenerator.themes]). Every field is optional: null keeps the template's own.
 * [ambientLightHex] and [bgmTrackId] replace the template map's lighting and music on the generated floor, and [weather]
 * with [weatherIntensity] its fixed weather (shown in games without weather zones, indoors too: snow, rain, ash or fog).
 */
@Serializable
data class FloorTheme(
    /** A label for editors and the game wiki. */
    val name: String = "",
    val floorTile: TilePlacement? = null,
    val wallTile: TilePlacement? = null,
    val wallFaceTile: TilePlacement? = null,
    val wallSet: FloorWallSet? = null,
    val floorVariants: List<WeightedTile>? = null,
    val stairsTile: TilePlacement? = null,
    val decorations: List<WeightedTile>? = null,
    val decorationChanceBp: Int? = null,
    val monsters: List<WeightedSpawn>? = null,
    val features: List<WeightedSpawn>? = null,
    val loot: List<WeightedLoot>? = null,
    val bossNpcId: Int? = null,
    val ambientLightHex: String? = null,
    val bgmTrackId: String? = null,
    val ambientTrackId: String? = null,
    val weather: WeatherType? = null,
    /** 0 to 1; null keeps the template's. */
    val weatherIntensity: Float? = null,
    /** Ambient particles on the generated floor (see [MapMotes]); null keeps the template's. */
    val motes: MapMotes? = null,
    /** The treasure room's statue in this look (its own art and light colour); null keeps the recipe's. */
    val shrine: FloorShrine? = null,
    /** The colour grade of the generated floor (see [MapGrade]); null keeps the template's. */
    val grade: MapGrade? = null
)

/**
 * A statue at the back of the room holding a floor's [featureNpcId] feature (a treasure chest, a cache), with that feature
 * moved to stand right in front of it. The statue goes against the room's north wall (as near its middle as a corridor
 * allows) on a blocked floor tile: [tile] (its base) on its MASK layer, so a tilted camera stands it up, and [above]
 * (optional, up to [MAX_ABOVE], the nearest first) on FRINGE_1 of the cells straight above, for a statue taller than one
 * tile. A light ([lightHex], [lightRadiusPixels],
 * [lightIntensity], steady) shines from it. Nothing is placed when the floor has no such feature or the room has no
 * spot for it (an open field, a room whose whole north side is doorways).
 */
@Serializable
data class FloorShrine(
    val featureNpcId: Int,
    val tile: TilePlacement,
    val above: List<TilePlacement> = emptyList(),
    val lightHex: String = "#FFD27A",
    val lightRadiusPixels: Float = 112f,
    val lightIntensity: Float = 0.9f
) {
    companion object {
        const val MAX_ABOVE = 3
        val LIGHT_RADIUS = 16f..512f
        val LIGHT_INTENSITY = 0f..1.5f

        /** What is wrong with [s], as (field, message) pairs; empty when it is valid. */
        fun problems(s: FloorShrine): List<Pair<String, String>> = buildList {
            if (s.featureNpcId <= 0) add("featureNpcId" to "featureNpcId must be the NPC id of one of the floor's features")
            if (!Regex("^#[0-9a-fA-F]{6}$").matches(s.lightHex)) add("lightHex" to "Expected #RRGGBB, got '${s.lightHex}'")
            if (s.lightRadiusPixels !in LIGHT_RADIUS) add("lightRadiusPixels" to "lightRadiusPixels must be 16 to 512")
            if (s.lightIntensity !in LIGHT_INTENSITY) add("lightIntensity" to "lightIntensity must be 0 to 1.5")
            if (s.above.size > MAX_ABOVE) add("above" to "at most $MAX_ABOVE tiles above the base")
        }
    }
}

/**
 * Walls drawn the way RPG Maker draws them (the A4 wall sheets): a wall cell with floor right below it is the face's
 * base, the wall cell above that is the face's upper row ([faceRows] 2), and every other wall cell is a wall top.
 *
 * - [top] is the first tile of a 47-tile blob autotile (tilegen `BLOB_47`, [topColumns] tiles a row, canonical masks
 *   in ascending order): a top joins wall tops beside it and shows its rim towards floor and faces.
 * - [face] is the top-left tile of a 3 x [faceRows] block: columns left end, middle, right end; rows upper face, then
 *   the base (with one row, just the base). tilegen's A4 wall sets put this block one row under the set's top row.
 * - [shadow] (optional) goes on MASK_1 of floor tiles right below a wall, the shade a wall casts; a decoration on such
 *   a tile (and the stairs) moves to MASK_2.
 */
@Serializable
data class FloorWallSet(
    val top: TilePlacement,
    val topColumns: Int = 8,
    val face: TilePlacement,
    val faceRows: Int = 2,
    val shadow: TilePlacement? = null
)

@Serializable
data class WeightedTile(val tile: TilePlacement, val weight: Int = 1, val standing: Boolean = false)

@Serializable
data class WeightedSpawn(val npcId: Int, val weight: Int = 1)

@Serializable
data class WeightedLoot(val itemId: Int, val minAmount: Int = 1, val maxAmount: Int = 1, val weight: Int = 1)

/** A loot pile placed by the generator. */
data class PlacedLoot(val x: Int, val y: Int, val itemId: Int, val amount: Int)

/** A rectangle of floor tiles (walls not included). */
data class FloorRoom(val x: Int, val y: Int, val width: Int, val height: Int) {
    val centerX: Int get() = x + width / 2
    val centerY: Int get() = y + height / 2

    fun contains(px: Int, py: Int): Boolean = px in x until x + width && py in y until y + height

    /** True when the two rooms, each grown by [margin] tiles, overlap. */
    fun overlaps(other: FloorRoom, margin: Int = 1): Boolean =
        x - margin < other.x + other.width && other.x - margin < x + width &&
            y - margin < other.y + other.height && other.y - margin < y + height
}

/**
 * One generated floor: the map (with id [mapId] as asked), where arriving players stand, where the stairs or exit are,
 * the rooms (first = arrival, [exitRoom] = stairs), and the loot to lay on the floor.
 */
data class GeneratedFloor(
    val map: MapDefinition,
    val entryX: Int,
    val entryY: Int,
    val stairsX: Int,
    val stairsY: Int,
    val rooms: List<FloorRoom>,
    val exitRoom: Int,
    val loot: List<PlacedLoot>
)
