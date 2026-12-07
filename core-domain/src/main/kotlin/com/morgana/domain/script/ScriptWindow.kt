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
    val hook: String = ""
) {
    /** This window cut to the limits: a safe [name], at most [MAX_LINES] lines, [MAX_ROWS] rows and so on; duplicate ids dropped. */
    fun clipped(): ScriptWindow = ScriptWindow(
        name = safeName(name),
        title = title.take(MAX_TITLE),
        lines = lines.take(MAX_LINES).map { it.take(MAX_LINE) },
        rows = rows.take(MAX_ROWS).map { ScriptWindowRow(it.label.take(MAX_CELL), it.value.take(MAX_CELL), it.action.take(MAX_ID)) },
        buttons = buttons.filter { it.id.isNotBlank() }.distinctBy { it.id.take(MAX_ID) }.take(MAX_BUTTONS)
            .map { ScriptWindowButton(it.id.take(MAX_ID), it.label.take(MAX_LABEL), it.enabled) },
        inputs = inputs.filter { it.id.isNotBlank() }.distinctBy { it.id.take(MAX_ID) }.take(MAX_INPUTS)
            .map { ScriptWindowInput(it.id.take(MAX_ID), it.label.take(MAX_LABEL), it.hint.take(MAX_LABEL), it.initial.take(MAX_INPUT_TEXT), it.maxLength.coerceIn(1, MAX_INPUT_TEXT)) },
        hook = hook.take(MAX_ID)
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

        /** Letters, digits, `_` and `-` only, at most [MAX_NAME]; anything else becomes `_` ("" becomes "window"). */
        fun safeName(raw: String): String =
            raw.take(MAX_NAME).map { if (it.isLetterOrDigit() && it.code < 128 || it == '_' || it == '-') it else '_' }.joinToString("").ifEmpty { "window" }
    }
}

/** A table row: [label] and [value]; with an [action] the player can tap it, which works like a button with that id. */
@Serializable
data class ScriptWindowRow(val label: String, val value: String = "", val action: String = "")

@Serializable
data class ScriptWindowButton(val id: String, val label: String, val enabled: Boolean = true)

/** A text field; its text travels with every button press, as the param named [id]. */
@Serializable
data class ScriptWindowInput(val id: String, val label: String = "", val hint: String = "", val initial: String = "", val maxLength: Int = 100)
