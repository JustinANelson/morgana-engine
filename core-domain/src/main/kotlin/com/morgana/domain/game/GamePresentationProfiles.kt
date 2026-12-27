package com.morgana.domain.game

import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable

/**
 * Which parts of the client HUD a game wants shown (`ui` section in `game.json`).
 * Every switch defaults to `true`, so a game that omits `ui` gets the full Classic HUD unchanged.
 */
@Serializable
data class UiProfile(
    /** Attack button, Spells button/window, and empty hotbar slots. */
    val combat: Boolean = true,
    /** Spell button, Spells window (`K`), and `Spl` touch hotkey. Also treated as false when [combat] is false or the game has no spells. */
    val spells: Boolean = true,
    /** Bottom quickbar (`1..0`) and numbered touch hotkeys (`1..5`). */
    val hotbar: Boolean = true,
    /** Top-right minimap radar (`M`). */
    val minimap: Boolean = true,
    /** Bottom-left chat window. */
    val chat: Boolean = true,
    /** Party button and window (`P`). */
    val party: Boolean = true,
    /** Floating essence/spirit orbs fly from slain enemies to the player and visually accrue XP on arrival. */
    val xpOrbs: Boolean = false,
    /**
     * Where the action buttons go: `classic` (the bottom hotbar on a keyboard, a button grid on touch) or `ring` (a large
     * Attack button with four round skill buttons in an arc, a potion and a Dodge button, the same on every platform).
     */
    val layout: String = UiLayout.CLASSIC,
    /**
     * How the client's camera looks at the map until the player picks another view in Settings: `flat` (straight down),
     * `tilted` (a perspective tilt, upright characters and props, a sky at the horizon) or `steep`.
     */
    val camera: String = UiCamera.FLAT,
    /**
     * Default camera yaw angle in degrees (`-180..180`), applied when [camera] is `tilted` or `steep`.
     */
    val cameraYawDeg: Double = 0.0,
    /**
     * How strongly the tilted views shrink with distance, in percent (`0..100`): 100 is a wide lens, 0 has no perspective,
     * so parallel lines stay parallel as in an isometric picture (best with standees drawn from a fixed angle).
     */
    val cameraPerspective: Int = 100,
    /**
     * When the player lets go after turning a tilted camera, it settles on the nearest multiple of this many degrees from
     * [cameraYawDeg] (`0..180`; 0: it stays where it is). Use the step of the tilesets' `standeeTurns`, so that at rest
     * every picture is seen from exactly its own side.
     */
    val cameraYawSnapDeg: Double = 0.0,
    /** Colour (`#RRGGBB`) shown beyond the edge of outdoor maps in the tilted views; empty shows the sky and empty space. */
    val backdropHex: String = "",
    /**
     * When true, locks the camera tilt and yaw to [camera] and [cameraYawDeg], disabling player camera drag/rotation
     * and the Settings camera-tilt toggle.
     */
    val cameraLock: Boolean = false,
    /**
     * What the client shows when the player changes map: `none` (a cut), `fade` (a short fade through black) or `data` (the
     * scene breaks into scanlines and streaks of light, then resolves on the new map, for a warp between digital areas).
     */
    val mapTransition: String = UiMapTransition.NONE,
    /**
     * How far, in tiles from the player, the names over other players, friendly characters and monsters are shown; they
     * fade out over the next two tiles. Your own name, your target, your party and anyone with a quest marker always show.
     * 0 (default): every name in view.
     */
    val nameRangeTiles: Int = 0,
    /** HUD panel/bar theme: `classic` (antique bronze/gold), `terminal` (translucent navy with cyan/amber lines), `cozy` (warm sunlit wood and parchment), or `tactical` (matte carbon-obsidian with chamfered corners and signal-orange rails). */
    val skin: String = UiSkinStyle.CLASSIC,
    /** How close the camera starts until the player picks another zoom ([UiZoom]). */
    val zoom: String = UiZoom.AUTO,
    /**
     * Where the attack, skill and potion buttons (and the `combat` HUD condition) are on: `wilds` (every map but a safe
     * zone), `near_enemies` (also on a safe map while a monster is within [fightRangeTiles]), `everywhere` or `never`.
     */
    val fightOn: String = UiMapArea.WILDS,
    val fightRangeTiles: Int = 8,
    /** Where the chat box works: `everywhere`, `town` (safe maps only), `wilds` or `never`. */
    val chatOn: String = UiMapArea.EVERYWHERE,
    /** Where a tap or click on the ground walks there: `everywhere`, `town`, `wilds` or `never`. */
    val tapToWalkOn: String = UiMapArea.TOWN,
    /** On maps that are not safe the minimap shows monsters, resources and exits only this near; 0 shows them all. */
    val minimapSightTiles: Int = 0,
    /** Character variable that holds a map id whose minimap is shown whole despite [minimapSightTiles]; empty has none. */
    val minimapRevealVariable: String = "",
    /**
     * The line under a map's name on arrival, for a safe map and for any other; empty says "Town" and "Wilds". A game with
     * a clock shows the date instead.
     */
    val townLabel: String = "",
    val wildsLabel: String = "",
    /** The heading and advice shown to a fallen player; empty uses the client's own words. */
    val ghostTitle: String = "",
    val ghostText: String = "",
    /** Other words for the built-in action buttons ([UiButtonName]). */
    val buttonLabels: Map<String, String> = emptyMap(),
    /**
     * Item icon ids for what the touch layout's one context button can do ([UiButtonName.CONTEXT]). The `cozy` skin draws
     * the button as an icon card, like the game's HUD buttons; the others put the icon on the disc.
     */
    val buttonIcons: Map<String, Int> = emptyMap(),
    val menu: UiMenu = UiMenu(),
    /** Quick commands on one button; null has none. */
    val commandWheel: UiCommandWheel? = null,
    /** The browser client's in-game desktop; null has none. */
    val desktop: UiDesktop? = null,
    /** Id of the `hud` button a fallen player's "return" button presses; empty opens the bag (for a return item). */
    val ghostReturnButton: String = "",
    /** Primary viewport mode: `world` (standard rendered map) or `ui_only` (dark backdrop, map/world HUD hidden for menu/card/VN games). */
    val sceneMode: String = UiSceneMode.WORLD,
    /** Default camera tracking mode: `follow` (tracks player) or `free_pan` (pans independently with WASD/arrows or drag). */
    val cameraMode: String = UiCameraMode.FOLLOW,
    /** Pan speed in tiles per second when camera is in free-pan mode (`1..64`). */
    val freePanSpeedTilesPerSec: Float = 12.0f,
    /** Enables RTS/tactics marquee box selection and multi-unit `c_unit_order` issuing on the client. */
    val multiSelect: Boolean = false,
    /** Enables twin-stick gamepad right-stick aiming and auto-fire on right-stick deflection. */
    val twinStickAim: Boolean = false,
    /** Automatic camera yaw following in tilted/steep views: `none` (default), `move`, `aim`, or `hybrid` (aim while firing, else move). */
    val cameraYawFollow: String = UiCameraYawFollow.NONE,
    /** Maximum automatic camera yaw turn speed in radians per second (`0.2..10.0`). */
    val cameraYawFollowSpeed: Float = 1.8f
)

/** The values of [UiProfile.cameraYawFollow]. */
object UiCameraYawFollow {
    const val NONE = "none"
    const val MOVE = "move"
    const val AIM = "aim"
    const val HYBRID = "hybrid"
    val ALL = listOf(NONE, MOVE, AIM, HYBRID)
}

/** The values of [UiProfile.cameraMode]. */
object UiCameraMode {
    const val FOLLOW = "follow"
    const val FREE_PAN = "free_pan"
    val ALL = listOf(FOLLOW, FREE_PAN)
}

/** The values of [UiProfile.sceneMode]. */
object UiSceneMode {
    const val WORLD = "world"
    const val UI_ONLY = "ui_only"
    val ALL = listOf(WORLD, UI_ONLY)
}

/** The values of [UiProfile.skin]. */
object UiSkinStyle {
    const val CLASSIC = "classic"
    const val TERMINAL = "terminal"
    const val COZY = "cozy"
    const val TACTICAL = "tactical"
    val ALL = listOf(CLASSIC, TERMINAL, COZY, TACTICAL)
}

/** The values of [UiProfile.mapTransition]. */
object UiMapTransition {
    const val NONE = "none"
    const val FADE = "fade"
    const val DATA = "data"
    val ALL = listOf(NONE, FADE, DATA)
}

/** The values of [UiProfile.camera]. */
object UiCamera {
    const val FLAT = "flat"
    const val TILTED = "tilted"
    const val STEEP = "steep"
    val ALL = listOf(FLAT, TILTED, STEEP)
}

/** The values of [UiProfile.layout]. */
object UiLayout {
    const val CLASSIC = "classic"
    const val RING = "ring"
    val ALL = listOf(CLASSIC, RING)

    /** Genres whose default HUD and mobile controls use the ring layout (`ActionRing` + circular frames + floating joystick). */
    val RING_GENRES: Set<String> = setOf(
        com.morgana.domain.sim.SystemTags.RPG,
        com.morgana.domain.sim.SystemTags.ROGUELIKE
    )

    /** Game tags that imply the ring layout when a `game.json` omits its `ui` section. */
    val RING_DEFAULT_TAGS: Set<String> = setOf(
        "rpg", "orpg", "mmorpg", "roguelike", "dungeon-crawler", "dungeon_crawler", "dungeon"
    )

    /** Default HUD layout for a genre tag ([com.morgana.domain.sim.SystemTags]). */
    fun defaultForGenre(genre: String?): String = if (genre in RING_GENRES) RING else CLASSIC

    /** Default HUD layout inferred from a game's `tags` when `ui` is omitted. */
    fun defaultForTags(tags: Iterable<String>): String =
        if (tags.any { it.lowercase() in RING_DEFAULT_TAGS }) RING else CLASSIC
}

/** Logical animation states supported by multi-state character and NPC sprite sheets. */
@Serializable
enum class SpriteState {
    @SerialName("idle")
    IDLE,

    @SerialName("walk")
    WALK,

    @SerialName("attack")
    ATTACK,

    @SerialName("cast")
    CAST,

    @SerialName("harvest")
    HARVEST,

    /** A jump: plays once across the leap (the hop arc). Columns follow [HARVEST]; 0 frames falls back to walk. */
    @SerialName("jump")
    JUMP,

    /** A short flinch when the character takes damage. 0 frames falls back to idle. */
    @SerialName("hurt")
    HURT,

    /** Reaching down to pick up ground loot. 0 frames falls back to walk/harvest. */
    @SerialName("pickup")
    PICKUP,

    /** Mounted riding pose (frame 0 = seated idle, full range = riding gait). 0 frames falls back to walk. */
    @SerialName("ride")
    RIDE
}

/** Where a sprite cell attaches to the map tile an entity occupies. */
@Serializable
enum class SpriteAnchor {
    @SerialName("bottom_center")
    BOTTOM_CENTER
}

/**
 * Opt-in character/NPC sprite cell dimensions and animation layout (`sprites` section in `game.json`).
 *
 * When omitted (`GameDefinition.sprites == null`), every sprite uses classic `32 x 32` cells with `3 x 4` sheets.
 * When present, sheets are sliced into `totalFrames` columns x `4` direction rows (`DOWN, LEFT, RIGHT, UP`) of size
 * `[cellWidth] x [cellHeight]` and drawn anchored bottom-center at the entity's feet so taller characters extend upward.
 */
@Serializable
data class SpriteProfile(
    val cellWidth: Int = CLASSIC_CELL_SIZE,
    val cellHeight: Int = CLASSIC_CELL_SIZE,
    /** Frames per direction row for each state, laid out left-to-right in [SpriteState.entries] order. */
    val stateFrames: Map<SpriteState, Int> = DEFAULT_STATE_FRAMES,
    val anchor: SpriteAnchor = SpriteAnchor.BOTTOM_CENTER,
    /** Enables slot-based directional, tinted, and composited paperdoll layers when true. */
    val paperdollingV2: Boolean = false,
    /**
     * Draw scale per sprite id (default 1). A character whose art is drawn small in its cell can be shown larger
     * without redrawing the sheet: `{"3": 2}` draws sprite 3 at twice the cell size, feet still on the tile, with
     * name plates and bars following its height. Use whole numbers to keep pixels even.
     */
    val scales: Map<Int, Float> = emptyMap(),
    /**
     * Visible height in cell pixels per sprite id, for sprites whose art is shorter than the cell (a 32 px enemy in a
     * 48 px cell). Name plates, bars, chat bubbles and damage text rise to this height instead of the whole cell, so
     * short sprites do not float their labels above empty space. Default: the cell height.
     */
    val uiHeights: Map<Int, Int> = emptyMap(),
    /**
     * Sprite ids whose art already shows the character's weapons and armour (a hand-drawn hero holding its own
     * blades). Worn gear is not drawn over them as paperdoll layers, since layers made for another body would not line
     * up; the gear still counts. Default: none, so every sprite gets its gear layers.
     */
    val bakedGear: Set<Int> = emptySet(),
    /** Number of direction rows in each sprite sheet: `4` (cardinal, default) or `8` (cardinal + diagonal in [com.morgana.domain.spatial.Direction] order). */
    val directions: Int = DIRECTIONS
) {
    /** True when [spriteId]'s art includes its gear, so no equipment paperdoll layers are drawn on it. */
    fun hasBakedGear(spriteId: Int): Boolean = spriteId in bakedGear

    /** Draw scale of [spriteId]: its entry in [scales], or 1. */
    fun scaleOf(spriteId: Int): Float = scales[spriteId] ?: 1f

    /** Pixels from the feet to where world labels for [spriteId] start, as drawn (visible height times scale). */
    fun uiHeightOf(spriteId: Int): Float = (uiHeights[spriteId] ?: cellHeight) * scaleOf(spriteId)

    /** Total columns in each of the 4 direction rows. */
    val totalFrames: Int
        get() = SpriteState.entries.sumOf { (stateFrames[it] ?: 0).coerceAtLeast(0) }.coerceAtLeast(1)

    /** Expected PNG width in pixels: `cellWidth * totalFrames`. */
    val sheetWidth: Int get() = cellWidth * totalFrames

    /** Expected PNG height in pixels: `cellHeight * directions`. */
    val sheetHeight: Int get() = cellHeight * directions

    /** Sheet row index (0-based) for [direction], falling back to cardinal row order for 4-direction sheets. */
    fun rowFor(direction: com.morgana.domain.spatial.Direction): Int =
        if (directions == DIRECTIONS_8) direction.ordinal
        else direction.primaryCardinal().ordinal

    /**
     * Sheet column range `[start..endInclusive]` for [state].
     * When [state] has 0 configured frames, falls back to [SpriteState.WALK] (frame 0 for idle, full walk for unconfigured states);
     * [SpriteState.HURT] falls back to the idle frames instead, so a character without a flinch simply stands.
     */
    fun columnRange(state: SpriteState): IntRange {
        var cursor = 0
        var walkRange: IntRange? = null
        for (entry in SpriteState.entries) {
            val count = (stateFrames[entry] ?: 0).coerceAtLeast(0)
            val range = if (count > 0) cursor until (cursor + count) else null
            if (entry == SpriteState.WALK) walkRange = range
            if (entry == state && range != null) return range
            cursor += count
        }
        val fallbackWalk = walkRange ?: 0..0
        if (state == SpriteState.HURT) {
            val idleCount = (stateFrames[SpriteState.IDLE] ?: 0).coerceAtLeast(0)
            if (idleCount > 0) return 0 until idleCount
        }
        return if (state == SpriteState.IDLE || state == SpriteState.HURT) fallbackWalk.first..fallbackWalk.first else fallbackWalk
    }

    companion object {
        const val CLASSIC_CELL_SIZE = 32
        const val CLASSIC_WALK_FRAMES = 3
        const val DIRECTIONS = 4
        const val DIRECTIONS_8 = 8
        val VALID_DIRECTIONS: Set<Int> = setOf(DIRECTIONS, DIRECTIONS_8)
        const val MIN_CELL = 8
        const val MAX_CELL = 256
        const val MAX_FRAMES_PER_STATE = 16
        const val MAX_SHEET_EDGE = 4096
        const val MIN_SCALE = 0.25f
        const val MAX_SCALE = 8f

        val DEFAULT_STATE_FRAMES: Map<SpriteState, Int> = mapOf(SpriteState.WALK to CLASSIC_WALK_FRAMES)
        val CLASSIC = SpriteProfile()
        val MODERN_TALL = SpriteProfile(
            cellWidth = 32,
            cellHeight = 64,
            stateFrames = mapOf(
                SpriteState.IDLE to 1,
                SpriteState.WALK to 3,
                SpriteState.ATTACK to 3,
                SpriteState.CAST to 3,
                SpriteState.HARVEST to 3
            ),
            anchor = SpriteAnchor.BOTTOM_CENTER
        )
    }
}

/** Default size of one tile in a game's tileset PNGs: the engine's world tile, 32 px. */
const val DEFAULT_TILE_ART_SIZE = 32
/** Smallest and largest tile art sizes a game may declare ([GameDefinition.tileArtSize]). */
const val TILE_ART_MIN = 8
const val TILE_ART_MAX = 128

/** Optional progressive GPU lighting & post-processing profile (`lighting` in `game.json`). */
@Serializable
data class LightingProfile(
    /** Enables 2D raycast shadow-casting polygons composited through an offscreen multiplicative lightmap. */
    val dynamicShadows: Boolean = false,
    /** Ambient floor brightness inside shadow areas (`0..1`). */
    val shadowSoftness: Float = 0.35f,
    /** Soft multi-scale additive bloom intensity around emissive lights and FX (`0..1`). */
    val bloomIntensity: Float = 0.0f,
    /** Enables translucent vertically-flipped entity reflections over adjacent water tiles. */
    val waterReflections: Boolean = false,
    /** Requests SDL3's `"gpu"` renderer backend on desktop with automatic graceful fallback. */
    val gpuPreferred: Boolean = false
)
