package com.morgana.domain.game

import kotlinx.serialization.Serializable

/**
 * The game's own HUD (`hud` in `game.json`): any number of [readouts] (what the player sees) and [buttons] (what the player
 * does), each placed in one of any number of [panels]. The two lists are independent: a readout never does anything and a
 * button only shows data by naming a [HudSource]. [hide] switches off the built-in HUD pieces the game replaces.
 *
 * Null (no `hud` section) keeps the built-in HUD unchanged. See `docs/GAME_DEFINITION.md`.
 */
@Serializable
data class HudDefinition(
    /** Built-in pieces not to show (see [HudBuiltin]); [HudBuiltin.ALL_PIECES] hides every one of them. */
    val hide: Set<String> = emptySet(),
    val panels: List<HudPanel> = emptyList(),
    val readouts: List<HudReadout> = emptyList(),
    val buttons: List<HudButton> = emptyList()
) {
    /** Whether the built-in piece [name] is switched off. */
    fun hides(name: String): Boolean =
        name in hide || (HudBuiltin.ALL_PIECES in hide && name != HudBuiltin.MOVEMENT_STICK)
}

/** A box on the screen that lays out the readouts and buttons naming it, in the order they are listed. */
@Serializable
data class HudPanel(
    val id: String,
    /**
     * Which edge or corner of the screen the panel hangs from (see [HudAnchor]), or [HudAnchor.UNIT_FRAME]: just under the
     * player's own status frame, pushing the party frames and quest tracker below it.
     */
    val anchor: String = HudAnchor.TOP_LEFT,
    /** Distance from the anchor towards the middle of the screen, in interface units (for a centred axis: right or up). */
    val x: Int = 8,
    val y: Int = 8,
    /** `column` stacks the widgets, `row` puts them side by side. */
    val direction: String = HudFlow.COLUMN,
    /** Widgets per row (for `row`) or per column (for `column`) before starting another; 0 never wraps. */
    val wrap: Int = 0,
    val spacing: Int = 4,
    /** Draws the panel frame behind the widgets. */
    val background: Boolean = true,
    /** `all`, `desktop` or `touch` (see [HudPlatform]). */
    val showOn: String = HudPlatform.ALL
)

/** One piece of information on screen. It never reacts to input. */
@Serializable
data class HudReadout(
    val id: String,
    val panel: String,
    /** What it shows (see [HudSource]), such as `vital:hp` or `var:ammo`. */
    val source: String,
    /** Text before the value; may be empty. */
    val label: String = "",
    /** `text`, `bar`, `gauge` (a slim bar with the label and value written inside it) or `pips` (see [HudStyleName]). */
    val style: String = HudStyleName.TEXT,
    /** The full amount of a bar or pip row, for a source that has none of its own. */
    val max: Int? = null,
    /** Reads the full amount from another source instead (for example `var:ammo_max`). */
    val maxSource: String = "",
    /** `#rrggbb` for a bar, pips or the text; empty uses the interface colour. */
    val color: String = "",
    val width: Int = 160,
    val height: Int = 16,
    /** Shown only while this condition holds (see [HudCondition]); empty always shows. */
    val showWhen: String = "",
    /** Optional threshold at which [warnEffect] activates (null = none). */
    val warnAt: Int? = null,
    /** Optional screen warning effect when value >= [warnAt] (e.g. `"glitch_edges"`). */
    val warnEffect: String = "",
    /** Optional hover tooltip text for desktop mouseovers. */
    val tooltip: String = "",
    /**
     * Words for a `text` readout to show in place of its number: the first for 0, the next for 1 and so on
     * (`["Normal", "Hard"]`). A value with no word shows as the number.
     */
    val valueNames: List<String> = emptyList()
)

/** One thing the player can press, by touch, mouse or [key]. */
@Serializable
data class HudButton(
    val id: String,
    val panel: String,
    val label: String,
    /** What pressing it does (see [HudAction]), such as `command:/reload` or `open:inventory`. */
    val action: String,
    /** A keyboard key that does the same (see [HudKeys]); empty has none. It takes the key from the engine's own binding. */
    val key: String = "",
    /** An item icon id drawn on the button; 0 shows only the label. */
    val icon: Int = 0,
    /** A source whose value is written on the button (a count, a charge); empty shows none. */
    val badge: String = "",
    /** Shown only while this condition holds (see [HudCondition]); empty always shows. */
    val showWhen: String = "",
    /** Can be pressed only while this condition holds (see [HudCondition]); empty is always. It is drawn dimmed otherwise. */
    val enableWhen: String = "",
    val width: Int = 64,
    val height: Int = 44,
    /** `#rrggbb` tint; empty uses the interface colour. */
    val color: String = "",
    /** `rect` or `round` (see [HudButtonShape]); a round button is a disc as wide as the smaller of [width] and [height]. */
    val shape: String = HudButtonShape.RECT,
    /**
     * On touch screens the button is not drawn: it is a row in the phone Menu instead (for things used now and then, such
     * as a notice board). Its `showWhen` and `enableWhen` still apply. Keyboard and mouse layouts draw it as usual.
     */
    val menu: Boolean = false,
    /** Optional hover tooltip text for desktop mouseovers. */
    val tooltip: String = ""
)

/** The built-in HUD pieces a game can switch off with `hud.hide`. */
object HudBuiltin {
    /** The unit frame, vital bars and portrait (classic, ring and phone versions). */
    const val STATUS = "status"

    /** The desktop button dock at the bottom right. */
    const val MENU_DOCK = "menu_dock"

    /** The ring layout's Menu and Bag corner buttons. */
    const val CORNER_BUTTONS = "corner_buttons"

    /** The phone's Menu button. */
    const val MENU_BUTTON = "menu_button"
    const val HOTBAR = "hotbar"
    const val ACTION_RING = "action_ring"

    /** The touch button cluster and hotkey column (the movement stick is [MOVEMENT_STICK]). */
    const val TOUCH_BUTTONS = "touch_buttons"
    const val MINIMAP = "minimap"
    const val CHAT = "chat"
    const val TARGET_FRAME = "target_frame"
    const val QUEST_TRACKER = "quest_tracker"
    const val PARTY_FRAMES = "party_frames"
    const val DUNGEON_HUD = "dungeon_hud"
    const val GM_BAR = "gm_bar"

    /** The short messages at the bottom of the screen (loot, warnings, level ups). */
    const val TOASTS = "toasts"

    /** The new-player tip cards. */
    const val TIPS = "tips"

    /** The signal bars and ping at the top of the screen (the lost-connection banner always shows). */
    const val LINK_QUALITY = "link_quality"

    /** The red screen edge when health is critical. */
    const val LOW_HP_WARNING = "low_hp_warning"

    /** The touch movement stick, for a game that is not walked with it. [ALL_PIECES] leaves it on. */
    const val MOVEMENT_STICK = "movement_stick"

    /** Every piece above except [MOVEMENT_STICK]. */
    const val ALL_PIECES = "all"

    val NAMES: List<String> = listOf(
        STATUS, MENU_DOCK, CORNER_BUTTONS, MENU_BUTTON, HOTBAR, ACTION_RING, TOUCH_BUTTONS, MINIMAP, CHAT, TARGET_FRAME,
        QUEST_TRACKER, PARTY_FRAMES, DUNGEON_HUD, GM_BAR, TOASTS, TIPS, LINK_QUALITY, LOW_HP_WARNING, MOVEMENT_STICK,
        ALL_PIECES
    )

    /** The pieces that open the Menu; a game that hides one needs its own `open:menu` button. */
    val MENU_PIECES: List<String> = listOf(MENU_DOCK, CORNER_BUTTONS, MENU_BUTTON)
}

object HudAnchor {
    const val TOP_LEFT = "top_left"
    const val TOP = "top"
    const val TOP_RIGHT = "top_right"
    const val LEFT = "left"
    const val CENTER = "center"
    const val RIGHT = "right"
    const val BOTTOM_LEFT = "bottom_left"
    const val BOTTOM = "bottom"
    const val BOTTOM_RIGHT = "bottom_right"

    /** Under the player's status frame, before the party frames and quest tracker ([HudPanel.x], [HudPanel.y] nudge it). */
    const val UNIT_FRAME = "unit_frame"
    val ALL: List<String> = listOf(TOP_LEFT, TOP, TOP_RIGHT, LEFT, CENTER, RIGHT, BOTTOM_LEFT, BOTTOM, BOTTOM_RIGHT, UNIT_FRAME)
}

object HudButtonShape {
    const val RECT = "rect"
    const val ROUND = "round"
    val ALL: List<String> = listOf(RECT, ROUND)
}

object HudFlow {
    const val ROW = "row"
    const val COLUMN = "column"
    val ALL: List<String> = listOf(ROW, COLUMN)
}

object HudPlatform {
    const val ALL = "all"
    const val DESKTOP = "desktop"
    const val TOUCH = "touch"
    val NAMES: List<String> = listOf(ALL, DESKTOP, TOUCH)
}

object HudStyleName {
    const val TEXT = "text"
    const val BAR = "bar"
    const val PIPS = "pips"
    const val GAUGE = "gauge"
    val ALL: List<String> = listOf(TEXT, BAR, PIPS, GAUGE)
}

/**
 * A `showWhen` / `enableWhen`: a [HudSource] alone holds while it is above zero (on, or non-empty text); a source compared
 * with a whole number (`var:link>=100`, `vital:mp<10`, `level==5`; operators [OPERATORS]) holds while the comparison does.
 */
data class HudCondition(val source: HudSource, val operator: String, val value: Long) {
    companion object {
        /** Two-character operators first, so `>=` is not read as `>`. */
        val OPERATORS: List<String> = listOf(">=", "<=", "==", "!=", ">", "<")

        /** The parsed condition, or null when [text] is not one. A bare source compares `> 0`. */
        fun parse(text: String): HudCondition? {
            for (op in OPERATORS) {
                val at = text.indexOf(op)
                if (at <= 0) continue
                val source = HudSource.parse(text.substring(0, at).trim()) ?: return null
                val number = text.substring(at + op.length).trim().toLongOrNull() ?: return null
                return HudCondition(source, op, number)
            }
            return HudSource.parse(text.trim())?.let { HudCondition(it, ">", 0) }
        }
    }
}

/**
 * Where a readout gets its value: `kind` or `kind:name`.
 *
 * Plain kinds: `level`, `xp` (with the amount to the next level), `points` (unspent stat points), `name`, `map`,
 * `position`, `ping`, `fps`, `combat` (1 on a map for fighting: not a safe zone, or one with monsters), `town` (its
 * opposite). Named kinds: `vital:<id>` (current and maximum), `attribute:<id>`, `var:<name>` (a character
 * variable, set by events or Lua), `switch:<name>`, `text:<name>` (a character string variable), `item:<id>` (how many the
 * bag holds), `spell:<id>` (1 when the character knows that spell), `clock:<part>` (the game clock, [CLOCK_PARTS]; needs a `clock` section).
 */
data class HudSource(val kind: String, val name: String) {
    companion object {
        val PLAIN: List<String> = listOf("level", "xp", "points", "name", "map", "position", "ping", "fps", "combat", "town")
        val NAMED: List<String> = listOf("vital", "attribute", "var", "switch", "text", "item", "spell", "clock")

        /**
         * `clock:` parts: `date` ("Spring 3"), `season` (its name; as a number 1 for the first), `day` (of the season, from 1),
         * `year` (from 1), `time` ("07:30"; as a number minutes since midnight), `hour` (0-23), `phase` (Night, Dawn, Day,
         * Dusk), `light` (0-1000), `night` (1 at night).
         */
        val CLOCK_PARTS: List<String> = listOf("date", "season", "day", "year", "time", "hour", "phase", "light", "night")

        /** The parsed source, or null when [text] is not one. */
        fun parse(text: String): HudSource? {
            val kind = text.substringBefore(':')
            val name = text.substringAfter(':', "")
            return when {
                kind in PLAIN && ':' !in text -> HudSource(kind, "")
                kind in NAMED && name.isNotBlank() -> when {
                    (kind == "item" || kind == "spell") && name.toIntOrNull() == null -> null
                    kind == "clock" && name !in CLOCK_PARTS -> null
                    else -> HudSource(kind, name)
                }
                else -> null
            }
        }
    }
}

/**
 * What a button does: `kind:argument`.
 *
 * - `command:/name args` sends a slash command (an engine command or a Lua `register.command`).
 * - `do:<verb>` is a built-in action ([DO]).
 * - `open:<window>` opens or closes a window ([OPEN]).
 * - `spell:<id>` casts a spell, `item:<id>` uses an item from the bag, `hotbar:<1-10>` presses a quickbar slot.
 * - `input:<token>` sends an action-combat input ([INPUTS]).
 */
data class HudAction(val kind: String, val argument: String) {
    companion object {
        val DO: List<String> = listOf("attack", "interact", "pickup", "jump", "run", "potion", "target", "stance", "more")
        val OPEN: List<String> = listOf(
            "menu", "character", "inventory", "spells", "quests", "crafting", "party", "guild", "friends", "mail", "market",
            "mastery", "bestiary", "pets", "minimap", "world_map", "settings", "controls", "chat"
        )
        val INPUTS: List<String> = listOf("LMB", "RMB", "SPACE", "Q", "TAB", "F")
        val KINDS: List<String> = listOf("command", "do", "open", "spell", "item", "hotbar", "input")

        /** The longest command a button may send (the chat box's own limit). */
        const val MAX_COMMAND = 300

        /** The parsed action, or null when [text] is not one. */
        fun parse(text: String): HudAction? {
            val kind = text.substringBefore(':')
            val arg = text.substringAfter(':', "")
            val ok = when (kind) {
                "command" -> arg.startsWith("/") && arg.length in 2..MAX_COMMAND && '\n' !in arg
                "do" -> arg in DO
                "open" -> arg in OPEN
                "spell", "item" -> (arg.toIntOrNull() ?: 0) > 0
                "hotbar" -> (arg.toIntOrNull() ?: 0) in 1..10
                "input" -> arg in INPUTS
                else -> false
            }
            return if (ok) HudAction(kind, arg) else null
        }
    }
}

/** The key names a [HudButton.key] may use. `F1` (editor) and `Esc` are the engine's and not listed. */
object HudKeys {
    val NAMES: List<String> =
        ('A'..'Z').map { it.toString() } + ('0'..'9').map { it.toString() } + (2..12).map { "F$it" } +
            listOf("SPACE", "TAB", "ENTER", "BACKSPACE", "INSERT", "DELETE", "HOME", "END", "PAGE_UP", "PAGE_DOWN", "MINUS", "EQUALS", "COMMA", "PERIOD", "SLASH", "SEMICOLON")

    /** [text] in its listed spelling, or null when it is not a usable key. */
    fun canonical(text: String): String? = text.trim().uppercase().takeIf { it in NAMES }
}
