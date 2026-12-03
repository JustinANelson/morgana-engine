package com.morgana.client.ui

import com.badlogic.gdx.Input.Keys
import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.HudAnchor
import com.morgana.domain.game.HudKeys
import com.morgana.domain.game.HudSource

/** What the game's own HUD can read: the character and the few facts that live outside it. */
data class HudData(
    val character: CharacterState,
    val xp: Long,
    /** Experience needed for the next level, 0 at the cap. */
    val xpToNext: Long,
    val mapName: String,
    val ping: Long = 0L,
    val fps: Int = 0
)

/** One source read: [text] to write, [current] for bars and conditions, and [max] when the source has one. */
data class HudValue(val text: String, val current: Long, val max: Long? = null) {
    /** What `showWhen` and `enableWhen` ask. */
    val isOn: Boolean get() = current > 0L
}

/** The pure rules of the game's own HUD, so they are tested without a screen. */
object CustomHudModel {
    /** The value of [source]; something the character does not have yet reads as 0 or empty. */
    fun read(source: String, data: HudData): HudValue {
        val ch = data.character
        val parsed = HudSource.parse(source) ?: return HudValue("", 0L)
        fun number(n: Long, max: Long? = null) = HudValue(n.toString(), n, max)
        fun words(s: String) = HudValue(s, if (s.isEmpty()) 0L else 1L)
        return when (parsed.kind) {
            "level" -> number(ch.level.toLong())
            "xp" -> HudValue("${data.xp}/${data.xpToNext}", data.xp, data.xpToNext)
            "points" -> number(ch.unspentStatPoints.toLong())
            "name" -> words(ch.name)
            "map" -> words(data.mapName)
            "position" -> HudValue("${ch.position.tileX}, ${ch.position.tileY}", 1L)
            "ping" -> HudValue(if (data.ping > 0L) "${data.ping}ms" else "--", data.ping)
            "fps" -> number(data.fps.toLong())
            "vital" -> ch.vitals[parsed.name].let { v ->
                HudValue("${v?.cur ?: 0}/${v?.max ?: 0}", (v?.cur ?: 0).toLong(), (v?.max ?: 0).toLong())
            }
            "attribute" -> number((ch.attributes[parsed.name] ?: 0).toLong())
            "var" -> number((ch.variables[parsed.name] ?: 0).toLong())
            "switch" -> (ch.switches[parsed.name] == true).let { HudValue(if (it) "On" else "Off", if (it) 1L else 0L) }
            "text" -> words(ch.stringVariables[parsed.name].orEmpty())
            "item" -> number(ch.inventory.totalCountOf(parsed.name.toInt()).toLong())
            else -> HudValue("", 0L)
        }
    }

    /** Whether a `showWhen` / `enableWhen` condition holds; an empty one always does. */
    fun holds(condition: String, data: HudData): Boolean = condition.isEmpty() || read(condition, data).isOn

    /** The bottom-left corner of a [w] x [h] panel hung from [anchor], kept on a [stageW] x [stageH] screen. */
    fun place(anchor: String, x: Int, y: Int, w: Float, h: Float, stageW: Float, stageH: Float): Pair<Float, Float> {
        val px = when (anchor) {
            HudAnchor.TOP_LEFT, HudAnchor.LEFT, HudAnchor.BOTTOM_LEFT -> x.toFloat()
            HudAnchor.TOP_RIGHT, HudAnchor.RIGHT, HudAnchor.BOTTOM_RIGHT -> stageW - w - x
            else -> (stageW - w) / 2f + x
        }
        val py = when (anchor) {
            HudAnchor.TOP_LEFT, HudAnchor.TOP, HudAnchor.TOP_RIGHT -> stageH - h - y
            HudAnchor.BOTTOM_LEFT, HudAnchor.BOTTOM, HudAnchor.BOTTOM_RIGHT -> y.toFloat()
            else -> (stageH - h) / 2f + y
        }
        return px.coerceIn(0f, (stageW - w).coerceAtLeast(0f)) to py.coerceIn(0f, (stageH - h).coerceAtLeast(0f))
    }

    /** The libGDX key code of a [com.morgana.domain.game.HudButton.key], or null for none. */
    fun keycode(name: String): Int? {
        val key = HudKeys.canonical(name) ?: return null
        if (key.length == 1) {
            val c = key[0]
            return if (c in 'A'..'Z') Keys.A + (c - 'A') else Keys.NUM_0 + (c - '0')
        }
        if (key[0] == 'F') key.drop(1).toIntOrNull()?.let { return Keys.F1 + (it - 1) }
        return when (key) {
            "SPACE" -> Keys.SPACE
            "TAB" -> Keys.TAB
            "ENTER" -> Keys.ENTER
            "BACKSPACE" -> Keys.BACKSPACE
            "INSERT" -> Keys.INSERT
            "DELETE" -> Keys.FORWARD_DEL
            "HOME" -> Keys.HOME
            "END" -> Keys.END
            "PAGE_UP" -> Keys.PAGE_UP
            "PAGE_DOWN" -> Keys.PAGE_DOWN
            "MINUS" -> Keys.MINUS
            "EQUALS" -> Keys.EQUALS
            "COMMA" -> Keys.COMMA
            "PERIOD" -> Keys.PERIOD
            "SLASH" -> Keys.SLASH
            "SEMICOLON" -> Keys.SEMICOLON
            else -> null
        }
    }
}
