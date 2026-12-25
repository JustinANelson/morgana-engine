package com.morgana.protocol

import com.morgana.domain.content.AnimationDefinition
import com.morgana.domain.content.ClassDefinition
import com.morgana.domain.content.CraftingStationType
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.content.RecipeDefinition
import com.morgana.domain.content.ResourceDefinition
import com.morgana.domain.content.ShopDefinition
import com.morgana.domain.content.SpellDefinition
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.entity.GuildDocument
import com.morgana.domain.entity.MailMessageDocument
import com.morgana.domain.entity.MarketListingDocument
import com.morgana.domain.entity.HotbarBindingType
import com.morgana.domain.entity.MapGroundItem
import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.entity.MapProjectile
import com.morgana.domain.entity.MapResourceState
import com.morgana.domain.entity.PartyState
import com.morgana.domain.entity.TradeSessionState
import com.morgana.domain.event.CommonEventDefinition
import com.morgana.domain.event.EventCommand
import com.morgana.domain.event.EventDefinition
import com.morgana.domain.event.QuestDefinition
import com.morgana.domain.game.CharacterAppearanceCatalog
import com.morgana.domain.game.CharacterAppearanceChoice
import com.morgana.domain.game.GameDefinition
import com.morgana.domain.item.EquipmentSlot
import com.morgana.domain.item.PaperdollLayer
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.MovementMode
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.stats.VitalState
import com.morgana.domain.chat.ChatStyle
import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable

/**
 * Multi-channel chat categories.
 */
@Serializable
enum class ChatChannel(val prefixLabel: String, val defaultColorHex: String) {
    MAP("Map", "#E2E8F0"),
    GLOBAL("Global", "#38BDF8"),
    PARTY("Party", "#4ADE80"),
    GUILD("Guild", "#A78BFA"),
    WHISPER("Whisper", "#F472B6"),
    EMOTE("Emote", "#FDE047"),
    BROADCAST("Broadcast", "#FACC15"),
    SYSTEM("System", "#FB923C")
}

/**
 * Visual floating action text styles rendered over map tiles/entities.
 */
/**
 * What a system message is, so a client can give it a matching on-screen notice (a "toast") without guessing from its
 * words: [INFO] neutral, [GOOD] something gained or done, [WARNING] a refusal or a failed attempt, [LEVEL] a level gained.
 */
@Serializable
enum class NoticeKind { INFO, GOOD, WARNING, LEVEL }

@Serializable
enum class FloatingTextCategory(val defaultColorHex: String) {
    DAMAGE("#EF4444"),
    CRIT_DAMAGE("#F97316"),
    HEAL("#22C55E"),
    MISS_DODGE("#94A3B8"),
    STATUS("#C084FC"),
    XP_GAIN("#38BDF8"),
    LEVEL_UP("#FACC15"),
    RESOURCE("#A3E635")
}

/** What a [ClientPacket.TipsControl] asks for. */
@Serializable
enum class TipsAction {
    /** Stop showing tips. */
    OFF,

    /** Show tips again (the ones already seen stay seen). */
    ON,

    /** Forget which tips were seen and turn tips on, so all of them come round again. */
    RESET
}

/**
 * Party management actions.
 */
@Serializable
enum class PartyActionType {
    INVITE,
    ACCEPT,
    LEAVE,
    TOGGLE_XP_SHARE
}

/**
 * Guild management actions.
 */
@Serializable
enum class GuildActionType {
    CREATE,
    INVITE,
    LEAVE,
    SET_MOTD,
    /** Join the guild that invited you. */
    ACCEPT,
    /** Remove a member (`primaryArg` is their name). */
    KICK,
    /** Founder: make a member an officer (`primaryArg` is their name). */
    PROMOTE,
    /** Founder: make an officer a plain member again. */
    DEMOTE,
    /** Ask for the guild and its roster again (opening the window). */
    REFRESH
}

/**
 * What one explored map looks like to its explorer: its name and size, the maps its borders lead to (ids only: a neighbour
 * is named once it is explored too) and which chunks have been seen.
 */
@Serializable
data class ExploredMapInfo(
    val mapId: Int,
    val name: String,
    val width: Int,
    val height: Int,
    val north: Int = 0,
    val south: Int = 0,
    val east: Int = 0,
    val west: Int = 0,
    val explored: com.morgana.domain.explore.ExploredMap = com.morgana.domain.explore.ExploredMap()
)

/** Where one monster (or other NPC) spawns on a map, for the world map. The client knows what [npcId] is from its catalog. */
@Serializable
data class WorldMapSpawn(val npcId: Int, val x: Int, val y: Int)

/**
 * A picture of one explored map for the world map window: [terrain] is [rows] rows of [cols] characters
 * (see [com.morgana.domain.explore.WorldMapTerrain]), each standing for [scale] x [scale] tiles, plus the map's NPC spawn points.
 */
@Serializable
data class WorldMapDetailEntry(
    val mapId: Int,
    val scale: Int,
    val cols: Int,
    val rows: Int,
    val terrain: String,
    val spawns: List<WorldMapSpawn> = emptyList()
)

/** Summary of one overworld map tile in the full world grid (level band, hub badge, dungeon links), even before explored. */
@Serializable
data class WorldMapOverviewEntry(
    val mapId: Int,
    val name: String,
    val gridX: Int,
    val gridY: Int,
    val minLevel: Int = 0,
    val maxLevel: Int = 0,
    val hubName: String? = null,
    val dungeons: List<String> = emptyList()
)

/** What a player does with their ignore list. */
@Serializable
enum class IgnoreActionType {
    REFRESH,
    ADD,
    REMOVE
}

/** One line of a guild roster. [level] is only known for online members. */
@Serializable
data class GuildMemberEntry(val name: String, val rank: String, val online: Boolean, val level: Int = 0)

/** What a player does at the player market. */
@Serializable
enum class MarketActionType {
    /** Ask for the listings again (opening the window). */
    BROWSE,
    /** List [ClientPacket.MarketAction.amount] of the bag stack in `inventorySlotIndex` for `price`. */
    LIST,
    BUY,
    /** Take back one of your own listings. */
    CANCEL
}

/** What a player does with their friends list. */
@Serializable
enum class FriendActionType {
    /** Ask for the list again (opening the window). */
    REFRESH,
    ADD,
    REMOVE
}

/** One line of the friends list: [online] friends also carry their level and the map they stand on. */
@Serializable
data class FriendEntry(val name: String, val online: Boolean, val level: Int = 0, val mapId: Int = 0)

/** What a player does with a letter in their mailbox. */
@Serializable
enum class MailActionType {
    /** Ask for the mailbox again (opening the window). */
    REFRESH,
    /** Mark a letter read. */
    READ,
    /** Move the letter's attachment into the bag. */
    CLAIM,
    /** Remove a letter (refused while it still holds an unclaimed attachment). */
    DELETE
}

/**
 * Player-to-player trade actions.
 */
@Serializable
enum class TradeActionType {
    REQUEST,
    ADD_ITEM,
    LOCK,
    CONFIRM,
    CANCEL
}

/**
 * Client modal / window triggers instructed by the server.
 */
@Serializable
enum class ServerUiWindowType {
    SHOP,
    BANK,
    GUILD_BANK,
    CRAFTING,
    DIALOGUE,
    F1_ADMIN_PANEL
}

/**
 * A window a server plugin describes with data, so a game can show its own screen (a stock market, a crop-breeding bench)
 * with the standard client. The client draws [title], the [lines] of text, a two-column table of [rows] and the [buttons]; a
 * button press (or a tap on a row that has an action) goes back as [ClientPacket.PluginAction]. Sending a window with an id that is already open replaces it.
 * Needs the [ProtocolCapabilities.PLUGIN_UI] capability.
 */
@Serializable
data class PluginWindowDto(
    /** `<pluginId>:<name>`; the server refuses ids outside the plugin's own namespace. */
    val id: String,
    val title: String,
    val lines: List<String> = emptyList(),
    val rows: List<PluginWindowRow> = emptyList(),
    val buttons: List<PluginWindowButton> = emptyList(),
    /** Text fields shown above the buttons; their current text travels with every [ClientPacket.PluginAction]. */
    val inputs: List<PluginWindowInput> = emptyList(),
    /** Window size preset: `modal`, `wide`, or `fullscreen`. */
    val layout: String = "modal",
    /** When false, hides the close button and blocks Escape/gamepad cancel. */
    val closable: Boolean = true,
    val tabs: List<PluginWindowTab> = emptyList(),
    val bars: List<PluginWindowBar> = emptyList(),
    val cards: List<PluginWindowCard> = emptyList(),
    /** Grid columns for [cards]; 0 lets the client choose responsively. */
    val cardColumns: Int = 0,
    /** Retained 2D canvas nodes with optional tweens, hover scaling, and drag-and-drop. */
    val canvasNodes: List<PluginWindowCanvasNode> = emptyList(),
    /** Virtual canvas dimensions for aspect-preserving fit. */
    val canvasWidth: Int = 1000,
    val canvasHeight: Int = 600,
    /** `window` (draws modal frame) or `transparent` (direct overlay for VN/card stages). */
    val backdrop: String = "window"
) {
    companion object {
        const val MAX_ID = 64
        const val MAX_TITLE = 60
        const val MAX_LINES = 30
        const val MAX_LINE = 300
        const val MAX_ROWS = 60
        const val MAX_CELL = 80
        const val MAX_BUTTONS = 12
        const val MAX_LABEL = 40
        const val MAX_INPUTS = 6
        const val MAX_INPUT_TEXT = 500
        const val MAX_TABS = 8
        const val MAX_BARS = 6
        const val MAX_CARDS = 24
        const val MAX_SUBTITLE = 60
        const val MAX_BADGE = 16
        const val MAX_CARD_COLUMNS = 6
        const val MAX_CANVAS_NODES = 64
        const val MIN_CANVAS_DIM = 100
        const val MAX_CANVAS_DIM = 4096
        const val MAX_TWEEN_MS = 5000
        const val MAX_PICTURE_PATH = 120
        val LAYOUTS: Set<String> = setOf("modal", "wide", "compact", "fullscreen")
        val BACKDROPS: Set<String> = setOf("window", "transparent")
        val CANVAS_KINDS: Set<String> = setOf("panel", "rect", "text", "picture", "icon", "sprite", "card", "bar", "drop_zone")
        val EASINGS: Set<String> = setOf("linear", "ease_out", "ease_in_out")
        private val COLOR_RE = Regex("#[0-9a-fA-F]{6}")
        private val PICTURE_PATH_RE = Regex("[a-zA-Z0-9_./-]+")
        fun validColor(raw: String): Boolean = raw.isEmpty() || COLOR_RE.matches(raw)
        fun validPicture(raw: String): Boolean =
            raw.isEmpty() || (raw.length <= MAX_PICTURE_PATH && !raw.startsWith("/") && ".." !in raw && '\\' !in raw && PICTURE_PATH_RE.matches(raw))
    }

    /** A plain-language reason this window is too big or malformed, or null when it is acceptable. */
    fun problem(): String? = when {
        id.isEmpty() || id.length > MAX_ID -> "window id must be 1-$MAX_ID characters"
        title.length > MAX_TITLE -> "title is longer than $MAX_TITLE characters"
        layout !in LAYOUTS -> "layout must be one of modal, wide, fullscreen"
        cardColumns !in 0..MAX_CARD_COLUMNS -> "cardColumns must be 0-$MAX_CARD_COLUMNS"
        lines.size > MAX_LINES || lines.any { it.length > MAX_LINE } -> "at most $MAX_LINES lines of $MAX_LINE characters"
        rows.size > MAX_ROWS || rows.any {
            it.label.length > MAX_CELL || it.value.length > MAX_CELL || it.action.length > MAX_ID ||
                it.badge.length > MAX_BADGE || it.iconId < 0 || it.spriteId < 0 || it.barMax < 0 ||
                !validColor(it.barColor) || !validColor(it.badgeColor) || !validColor(it.color)
        } -> "at most $MAX_ROWS rows with cells up to $MAX_CELL characters and valid #rrggbb colours"
        buttons.size > MAX_BUTTONS || buttons.any {
            it.id.isEmpty() || it.id.length > MAX_ID || it.label.length > MAX_LABEL || it.iconId < 0 || !validColor(it.color)
        } -> "at most $MAX_BUTTONS buttons with labels up to $MAX_LABEL characters and valid #rrggbb colours"
        buttons.map { it.id }.toSet().size != buttons.size -> "button ids must be unique"
        inputs.size > MAX_INPUTS || inputs.any { it.id.isEmpty() || it.id.length > MAX_ID || it.label.length > MAX_LABEL || it.hint.length > MAX_LABEL || it.initial.length > MAX_INPUT_TEXT || it.maxLength !in 1..MAX_INPUT_TEXT } -> "at most $MAX_INPUTS inputs, with a text limit between 1 and $MAX_INPUT_TEXT"
        inputs.map { it.id }.toSet().size != inputs.size -> "input ids must be unique"
        tabs.size > MAX_TABS || tabs.any { it.id.isEmpty() || it.id.length > MAX_ID || it.label.length > MAX_LABEL } -> "at most $MAX_TABS tabs with labels up to $MAX_LABEL characters"
        tabs.map { it.id }.toSet().size != tabs.size -> "tab ids must be unique"
        bars.size > MAX_BARS || bars.any { it.label.length > MAX_LABEL || it.text.length > MAX_LABEL || it.max < 0 || !validColor(it.color) } -> "at most $MAX_BARS bars with max >= 0 and valid #rrggbb colours"
        cards.size > MAX_CARDS || cards.any {
            it.id.isEmpty() || it.id.length > MAX_ID || it.title.length > MAX_LABEL || it.subtitle.length > MAX_SUBTITLE ||
                it.badge.length > MAX_BADGE || it.action.length > MAX_ID || it.iconId < 0 || it.spriteId < 0 || it.barMax < 0 ||
                !validColor(it.badgeColor) || !validColor(it.barColor) || !validColor(it.color)
        } -> "at most $MAX_CARDS cards with valid fields and #rrggbb colours"
        cards.map { it.id }.toSet().size != cards.size -> "card ids must be unique"
        canvasWidth !in MIN_CANVAS_DIM..MAX_CANVAS_DIM || canvasHeight !in MIN_CANVAS_DIM..MAX_CANVAS_DIM -> "canvas dimensions must be $MIN_CANVAS_DIM-$MAX_CANVAS_DIM"
        backdrop !in BACKDROPS -> "backdrop must be one of window, transparent"
        canvasNodes.size > MAX_CANVAS_NODES || canvasNodes.any {
            it.id.isEmpty() || it.id.length > MAX_ID || it.kind !in CANVAS_KINDS || it.easing !in EASINGS ||
                !it.x.isFinite() || !it.y.isFinite() || !it.w.isFinite() || !it.h.isFinite() || it.w < 1f || it.h < 1f ||
                !it.alpha.isFinite() || it.alpha !in 0f..1f || !it.rotationDeg.isFinite() || it.rotationDeg !in -360f..360f ||
                it.tweenMs !in 0..MAX_TWEEN_MS || !it.hoverScale.isFinite() || it.hoverScale !in 0.5f..2.0f ||
                it.text.length > MAX_LINE || it.subtitle.length > MAX_SUBTITLE || it.badge.length > MAX_BADGE ||
                it.action.length > MAX_ID || it.dragGroup.length > MAX_ID || it.acceptGroup.length > MAX_ID || it.dropAction.length > MAX_ID ||
                it.iconId < 0 || it.spriteId < 0 || it.barMax < 0 ||
                !validColor(it.color) || !validColor(it.bgColor) || !validColor(it.badgeColor) || !validPicture(it.picture)
        } -> "at most $MAX_CANVAS_NODES valid canvasNodes with allowed kinds, easings, ranges, picture paths and #rrggbb colours"
        canvasNodes.map { it.id }.toSet().size != canvasNodes.size -> "canvasNode ids must be unique"
        else -> null
    }
}

/** A positioned, tweenable, optionally draggable/drop-target node on a plugin window's retained 2D canvas. */
@Serializable
data class PluginWindowCanvasNode(
    val id: String,
    val kind: String = "panel",
    val x: Float = 0f,
    val y: Float = 0f,
    val w: Float = 120f,
    val h: Float = 80f,
    val zIndex: Int = 0,
    val alpha: Float = 1f,
    val rotationDeg: Float = 0f,
    val text: String = "",
    val subtitle: String = "",
    val color: String = "",
    val bgColor: String = "",
    val picture: String = "",
    val iconId: Int = 0,
    val spriteId: Int = 0,
    val barValue: Int = -1,
    val barMax: Int = 0,
    val badge: String = "",
    val badgeColor: String = "",
    val action: String = "",
    val draggable: Boolean = false,
    val dragGroup: String = "",
    val dropTarget: Boolean = false,
    val acceptGroup: String = "",
    val dropAction: String = "",
    val tweenMs: Int = 0,
    val easing: String = "ease_out",
    val hoverScale: Float = 1f,
    val enabled: Boolean = true,
    val selected: Boolean = false
)

/** A selectable tab along the top of a plugin window. */
@Serializable
data class PluginWindowTab(val id: String, val label: String, val active: Boolean = false)

/** A progress or resource bar displayed inside a plugin window. */
@Serializable
data class PluginWindowBar(val label: String, val value: Int, val max: Int = 100, val color: String = "", val text: String = "")

/** A visual card inside a plugin window grid; when [action] is non-empty, tapping sends it as the button id. */
@Serializable
data class PluginWindowCard(
    val id: String,
    val title: String,
    val subtitle: String = "",
    val badge: String = "",
    val badgeColor: String = "",
    val iconId: Int = 0,
    val spriteId: Int = 0,
    val barValue: Int = -1,
    val barMax: Int = 0,
    val barColor: String = "",
    val color: String = "",
    val action: String = "",
    val selected: Boolean = false,
    val enabled: Boolean = true
)

/** A table row; a row with an [action] can be tapped, which sends a [ClientPacket.PluginAction] with that id as its button id. */
@Serializable
data class PluginWindowRow(
    val label: String,
    val value: String = "",
    val action: String = "",
    val iconId: Int = 0,
    val spriteId: Int = 0,
    val barValue: Int = -1,
    val barMax: Int = 0,
    val barColor: String = "",
    val badge: String = "",
    val badgeColor: String = "",
    val color: String = ""
)

/** A text field in a plugin window. [hint] is the grey text shown while it is empty; the player can type at most [maxLength] characters. */
@Serializable
data class PluginWindowInput(
    val id: String,
    val label: String = "",
    val hint: String = "",
    val initial: String = "",
    val maxLength: Int = 100
)

@Serializable
data class PluginWindowButton(
    val id: String,
    val label: String,
    val enabled: Boolean = true,
    val color: String = "",
    val iconId: Int = 0
)

/**
 * Public summary of another player visible on the map.
 */
@Serializable
data class PublicPlayerSnapshot(
    val characterId: String,
    val name: String,
    val level: Int,
    val spriteId: Int,
    val accessRank: Int,
    val nameplateColorHex: String,
    val guildTag: String = "",
    val isRoguePk: Boolean = false,
    /** True while the player is a ghost (dead, walking until revived or released); drawn faded. */
    val isGhost: Boolean = false,
    /** True while the player has online AFK mastery training active. */
    val isAfkTraining: Boolean = false,
    /** The title of the player's open stall (see `StallDefinition`), shown by their name; blank when they have none. */
    val stallTitle: String = "",
    val pkPoints: Int = 0,
    val vitals: Map<String, VitalState> = emptyMap(),
    val position: WorldPosition,
    val paperdollSpriteIds: List<Int> = emptyList(),
    /** Opt-in Paperdolling v2 slot layers (with tint & hide rules); empty when `sprites.paperdollingV2` is false. */
    val paperdollLayers: List<PaperdollLayer> = emptyList(),
    val castingSpellId: Int? = null,
    val castFinishTick: Long = 0L,
    val castTotalTicks: Int = 0,
    val castRemainingTicks: Int = 0
) {
    val hp: Int get() = vitals["hp"]?.cur ?: 0
    val maxHp: Int get() = vitals["hp"]?.max ?: 0
}

/**
 * The entities of one neighbouring map that are near the border it shares with the viewer's map.
 */
@Serializable
data class NeighborMapEntities(
    val mapId: Int,
    val npcs: List<MapNpcInstance> = emptyList(),
    val players: List<PublicPlayerSnapshot> = emptyList(),
    val groundItems: List<MapGroundItem> = emptyList(),
    val resources: List<MapResourceState> = emptyList()
)

/**
 * Complete catalog of world content definitions synced to clients and F1 Live Editors.
 */
@Serializable
data class WorldContentCatalogDto(
    val classes: List<ClassDefinition> = emptyList(),
    val items: List<ItemDefinition> = emptyList(),
    val npcs: List<NpcDefinition> = emptyList(),
    val spells: List<SpellDefinition> = emptyList(),
    val shops: List<ShopDefinition> = emptyList(),
    val resources: List<ResourceDefinition> = emptyList(),
    val recipes: List<RecipeDefinition> = emptyList(),
    val quests: List<QuestDefinition> = emptyList(),
    val events: List<EventDefinition> = emptyList(),
    val commonEvents: List<CommonEventDefinition> = emptyList(),
    val animations: List<AnimationDefinition> = emptyList(),
    val actionSkills: List<com.morgana.domain.content.ActionSkillDefinition> = emptyList(),
    val weaponSets: List<com.morgana.domain.content.WeaponSetDefinition> = emptyList(),
    /** What each tileset's tiles are (blocking, material, flat, tags): footsteps, shadows and the map editor read it. */
    val tilesets: List<com.morgana.domain.map.TilesetDefinition> = emptyList(),
    /** One line per map in the world, for the editor's map list. */
    val maps: List<MapSummary> = emptyList()
)

/** What the editor's map list needs to know about a map without sending its cells. */
@Serializable
data class MapSummary(val id: Int, val name: String, val width: Int, val height: Int, val revision: Int)

/** Identifies one revision of a map; two refs with the same id and revision always mean identical map content. */
@Serializable
data class MapRef(val id: Int, val revision: Int)

/** One entry of [ServerPacket.CharacterList]. */
@Serializable
data class CharacterSlot(
    val id: String,
    val name: String,
    val classId: Int,
    val className: String,
    val level: Int,
    val spriteId: Int = 1
)
