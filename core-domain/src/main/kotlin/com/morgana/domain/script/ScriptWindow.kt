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
    val cardColumns: Int = 0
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
        cardColumns = cardColumns.coerceIn(0, MAX_CARD_COLUMNS)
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
        val LAYOUTS: Set<String> = setOf("modal", "wide", "fullscreen")
        private val COLOR_RE = Regex("#[0-9a-fA-F]{6}")

        /** Letters, digits, `_` and `-` only, at most [MAX_NAME]; anything else becomes `_` ("" becomes "window"). */
        fun safeName(raw: String): String =
            raw.take(MAX_NAME).map { if (it.isLetterOrDigit() && it.code < 128 || it == '_' || it == '-') it else '_' }.joinToString("").ifEmpty { "window" }

        /** Returns [raw] when it is a `#rrggbb` hex colour, otherwise `""`. */
        fun safeColor(raw: String): String = if (COLOR_RE.matches(raw)) raw else ""
    }
}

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
