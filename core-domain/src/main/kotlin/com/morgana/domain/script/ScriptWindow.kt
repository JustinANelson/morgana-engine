package com.morgana.domain.script

import kotlinx.serialization.Serializable

/**
 * A window a Lua script opens for one player (`world.open_window`): a title, lines of text the client word-wraps, a table
 * of rows (a row with an [ScriptWindowRow.action] is something the player can tap), text inputs and buttons. Pressing a
 * button or tapping a row runs the script's `event_command` [hook] with `window`, `button` and the inputs' text as params.
 * The server shows it with the standard client's plugin window (id `script:<name>`); [clipped] keeps it inside the limits
 * that window accepts.
 */
@Serializable
data class ScriptWindow(
    val name: String,
    val title: String = "",
    val lines: List<String> = emptyList(),
    val rows: List<ScriptWindowRow> = emptyList(),
    val buttons: List<ScriptWindowButton> = emptyList(),
    val inputs: List<ScriptWindowInput> = emptyList(),
    val hook: String = "",
    val layout: String = "modal",
    val closable: Boolean = true,
    val tabs: List<ScriptWindowTab> = emptyList(),
    val bars: List<ScriptWindowBar> = emptyList(),
    val cards: List<ScriptWindowCard> = emptyList(),
    val cardColumns: Int = 0,
    val canvasNodes: List<ScriptWindowCanvasNode> = emptyList(),
    val canvasWidth: Int = DEFAULT_CANVAS_WIDTH,
    val canvasHeight: Int = DEFAULT_CANVAS_HEIGHT,
    val backdrop: String = "window"
) {
    /** This window cut to the limits: a safe [name], valid layout/colors, at most [MAX_LINES] lines, etc.; duplicate ids dropped. */
    fun clipped(): ScriptWindow = ScriptWindow(
        name = safeName(name),
        title = title.take(MAX_TITLE),
        lines = lines.take(MAX_LINES).map { it.take(MAX_LINE) },
        rows = rows.take(MAX_ROWS).map {
            ScriptWindowRow(
                label = it.label.take(MAX_CELL),
                value = it.value.take(MAX_CELL),
                action = it.action.take(MAX_ID),
                iconId = it.iconId.coerceAtLeast(0),
                spriteId = it.spriteId.coerceAtLeast(0),
                barValue = it.barValue.coerceAtLeast(-1),
                barMax = it.barMax.coerceAtLeast(0),
                barColor = safeColor(it.barColor),
                badge = it.badge.take(MAX_BADGE),
                badgeColor = safeColor(it.badgeColor),
                color = safeColor(it.color)
            )
        },
        buttons = buttons.filter { it.id.isNotBlank() }.distinctBy { it.id.take(MAX_ID) }.take(MAX_BUTTONS).map {
            ScriptWindowButton(it.id.take(MAX_ID), it.label.take(MAX_LABEL), it.enabled, safeColor(it.color), it.iconId.coerceAtLeast(0))
        },
        inputs = inputs.filter { it.id.isNotBlank() }.distinctBy { it.id.take(MAX_ID) }.take(MAX_INPUTS).map {
            ScriptWindowInput(it.id.take(MAX_ID), it.label.take(MAX_LABEL), it.hint.take(MAX_LABEL), it.initial.take(MAX_INPUT_TEXT), it.maxLength.coerceIn(1, MAX_INPUT_TEXT))
        },
        hook = hook.take(MAX_ID),
        layout = if (layout in LAYOUTS) layout else "modal",
        closable = closable,
        tabs = tabs.filter { it.id.isNotBlank() }.distinctBy { it.id.take(MAX_ID) }.take(MAX_TABS).map {
            ScriptWindowTab(it.id.take(MAX_ID), it.label.take(MAX_LABEL), it.active)
        },
        bars = bars.take(MAX_BARS).map {
            ScriptWindowBar(it.label.take(MAX_LABEL), it.value.coerceAtLeast(0), it.max.coerceAtLeast(0), safeColor(it.color), it.text.take(MAX_LABEL))
        },
        cards = cards.filter { it.id.isNotBlank() }.distinctBy { it.id.take(MAX_ID) }.take(MAX_CARDS).map {
            ScriptWindowCard(
                id = it.id.take(MAX_ID),
                title = it.title.take(MAX_LABEL),
                subtitle = it.subtitle.take(MAX_SUBTITLE),
                badge = it.badge.take(MAX_BADGE),
                badgeColor = safeColor(it.badgeColor),
                iconId = it.iconId.coerceAtLeast(0),
                spriteId = it.spriteId.coerceAtLeast(0),
                barValue = it.barValue.coerceAtLeast(-1),
                barMax = it.barMax.coerceAtLeast(0),
                barColor = safeColor(it.barColor),
                color = safeColor(it.color),
                action = it.action.take(MAX_ID),
                selected = it.selected,
                enabled = it.enabled
            )
        },
        cardColumns = cardColumns.coerceIn(0, MAX_CARD_COLUMNS),
        canvasNodes = canvasNodes.filter { it.id.isNotBlank() }.distinctBy { it.id.take(MAX_ID) }.take(MAX_CANVAS_NODES).map {
            ScriptWindowCanvasNode(
                id = it.id.take(MAX_ID),
                kind = if (it.kind in CANVAS_KINDS) it.kind else "panel",
                x = if (it.x.isFinite()) it.x.coerceIn(-4096f, 8192f) else 0f,
                y = if (it.y.isFinite()) it.y.coerceIn(-4096f, 8192f) else 0f,
                w = if (it.w.isFinite()) it.w.coerceIn(1f, 4096f) else 120f,
                h = if (it.h.isFinite()) it.h.coerceIn(1f, 4096f) else 80f,
                zIndex = it.zIndex.coerceIn(-100, 1000),
                alpha = if (it.alpha.isFinite()) it.alpha.coerceIn(0f, 1f) else 1f,
                rotationDeg = if (it.rotationDeg.isFinite()) it.rotationDeg.coerceIn(-360f, 360f) else 0f,
                text = it.text.take(MAX_LINE),
                subtitle = it.subtitle.take(MAX_SUBTITLE),
                color = safeColor(it.color),
                bgColor = safeColor(it.bgColor),
                picture = safePicturePath(it.picture),
                iconId = it.iconId.coerceAtLeast(0),
                spriteId = it.spriteId.coerceAtLeast(0),
                barValue = it.barValue.coerceAtLeast(-1),
                barMax = it.barMax.coerceAtLeast(0),
                badge = it.badge.take(MAX_BADGE),
                badgeColor = safeColor(it.badgeColor),
                action = it.action.take(MAX_ID),
                draggable = it.draggable,
                dragGroup = it.dragGroup.take(MAX_ID),
                dropTarget = it.dropTarget,
                acceptGroup = it.acceptGroup.take(MAX_ID),
                dropAction = it.dropAction.take(MAX_ID),
                tweenMs = it.tweenMs.coerceIn(0, MAX_TWEEN_MS),
                easing = if (it.easing in EASINGS) it.easing else "ease_out",
                hoverScale = if (it.hoverScale.isFinite()) it.hoverScale.coerceIn(0.5f, 2.0f) else 1f,
                enabled = it.enabled,
                selected = it.selected
            )
        },
        canvasWidth = canvasWidth.coerceIn(MIN_CANVAS_DIM, MAX_CANVAS_DIM),
        canvasHeight = canvasHeight.coerceIn(MIN_CANVAS_DIM, MAX_CANVAS_DIM),
        backdrop = if (backdrop in BACKDROPS) backdrop else "window"
    )

    companion object {
        const val MAX_NAME = 40
        const val MAX_ID = 40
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
        const val DEFAULT_CANVAS_WIDTH = 1000
        const val DEFAULT_CANVAS_HEIGHT = 600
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

        /** Letters, digits, `_` and `-` only, at most [MAX_NAME]; anything else becomes `_` ("" becomes "window"). */
        fun safeName(raw: String): String =
            raw.take(MAX_NAME).map { if (it.isLetterOrDigit() && it.code < 128 || it == '_' || it == '-') it else '_' }.joinToString("").ifEmpty { "window" }

        /** Returns [raw] when it is a `#rrggbb` hex colour, otherwise `""`. */
        fun safeColor(raw: String): String = if (COLOR_RE.matches(raw)) raw else ""

        /** Returns [raw] when it is a safe relative picture path (no `..`, leading `/` or backslash), otherwise `""`. */
        fun safePicturePath(raw: String): String =
            if (raw.isNotEmpty() && raw.length <= MAX_PICTURE_PATH && !raw.startsWith("/") && ".." !in raw && '\\' !in raw && PICTURE_PATH_RE.matches(raw)) raw else ""
    }
}

/** A positioned, tweenable, optionally draggable/drop-target node on a script window's retained 2D canvas. */
@Serializable
data class ScriptWindowCanvasNode(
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

/** A selectable tab along the top of a script window; tapping sends its [id] as the button id. */
@Serializable
data class ScriptWindowTab(val id: String, val label: String, val active: Boolean = false)

/** A progress or resource bar displayed at the top of a script window. */
@Serializable
data class ScriptWindowBar(val label: String, val value: Int, val max: Int = 100, val color: String = "", val text: String = "")

/** A visual card in a responsive grid; when [action] is non-empty, tapping sends [action] as the button id. */
@Serializable
data class ScriptWindowCard(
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

/** A table row: [label] and [value]; with an [action] the player can tap it, which works like a button with that id. */
@Serializable
data class ScriptWindowRow(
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

@Serializable
data class ScriptWindowButton(
    val id: String,
    val label: String,
    val enabled: Boolean = true,
    val color: String = "",
    val iconId: Int = 0
)

/** A text field; its text travels with every button press, as the param named [id]. */
@Serializable
data class ScriptWindowInput(val id: String, val label: String = "", val hint: String = "", val initial: String = "", val maxLength: Int = 100)
