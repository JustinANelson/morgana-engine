package com.morgana.script.luak

import com.morgana.domain.script.ScriptWindow
import com.morgana.domain.script.ScriptWindowCanvasNode
import net.blueva.luak.LuaValue

/** Helper that parses optional retained-canvas nodes for `world.open_window` (snake_case or camelCase keys). */
internal object LuakSandboxWindowParser {
    private fun str(v: LuaValue, k1: String, k2: String = "", def: String = ""): String {
        val x = v.get(k1)?.takeUnless { it.isnil() } ?: if (k2.isNotEmpty()) v.get(k2) else null
        return if (x == null || x.isnil()) def else x.tojstring() ?: def
    }

    private fun int(v: LuaValue, k1: String, k2: String = "", def: Int = 0): Int {
        val x = v.get(k1)?.takeUnless { it.isnil() } ?: if (k2.isNotEmpty()) v.get(k2) else null
        return if (x == null || x.isnil()) def else x.tojstring()?.toDoubleOrNull()?.toInt() ?: def
    }

    private fun flt(v: LuaValue, k1: String, k2: String = "", def: Float = 0f): Float {
        val x = v.get(k1)?.takeUnless { it.isnil() } ?: if (k2.isNotEmpty()) v.get(k2) else null
        return if (x == null || x.isnil()) def else x.tojstring()?.toFloatOrNull() ?: def
    }

    private fun bool(v: LuaValue, k1: String, k2: String = "", def: Boolean = false): Boolean {
        val x = v.get(k1)?.takeUnless { it.isnil() } ?: if (k2.isNotEmpty()) v.get(k2) else null
        return if (x == null || x.isnil()) def else x.toboolean()
    }

    fun parseCanvasNodes(windowTable: LuaValue): List<ScriptWindowCanvasNode> {
        val arr = windowTable.get("canvas_nodes")?.takeUnless { it.isnil() }
            ?: windowTable.get("canvasNodes")?.takeUnless { it.isnil() }
            ?: return emptyList()
        if (!arr.istable()) return emptyList()
        return (1..arr.length()).mapNotNull { arr.get(it) }.filter { it.istable() }.map { n ->
            ScriptWindowCanvasNode(
                id = str(n, "id"),
                kind = str(n, "kind", "", "panel"),
                x = flt(n, "x", "", 0f),
                y = flt(n, "y", "", 0f),
                w = flt(n, "w", "width", 120f),
                h = flt(n, "h", "height", 80f),
                zIndex = int(n, "z_index", "zIndex", 0),
                alpha = flt(n, "alpha", "", 1f),
                rotationDeg = flt(n, "rotation_deg", "rotationDeg", 0f),
                text = str(n, "text"),
                subtitle = str(n, "subtitle"),
                color = str(n, "color"),
                bgColor = str(n, "bg_color", "bgColor"),
                picture = str(n, "picture"),
                iconId = int(n, "icon_id", "iconId", 0),
                spriteId = int(n, "sprite_id", "spriteId", 0),
                barValue = int(n, "bar_value", "barValue", -1),
                barMax = int(n, "bar_max", "barMax", 0),
                badge = str(n, "badge"),
                badgeColor = str(n, "badge_color", "badgeColor"),
                action = str(n, "action"),
                draggable = bool(n, "draggable", "", false),
                dragGroup = str(n, "drag_group", "dragGroup"),
                dropTarget = bool(n, "drop_target", "dropTarget", false),
                acceptGroup = str(n, "accept_group", "acceptGroup"),
                dropAction = str(n, "drop_action", "dropAction"),
                tweenMs = int(n, "tween_ms", "tweenMs", 0),
                easing = str(n, "easing", "", "ease_out"),
                hoverScale = flt(n, "hover_scale", "hoverScale", 1f),
                enabled = bool(n, "enabled", "", true),
                selected = bool(n, "selected", "", false)
            )
        }
    }

    fun canvasWidth(t: LuaValue): Int = int(t, "canvas_width", "canvasWidth", ScriptWindow.DEFAULT_CANVAS_WIDTH)
    fun canvasHeight(t: LuaValue): Int = int(t, "canvas_height", "canvasHeight", ScriptWindow.DEFAULT_CANVAS_HEIGHT)
    fun backdrop(t: LuaValue): String = str(t, "backdrop", "", "window")
}
