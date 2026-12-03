package com.morgana.client.ui

import com.badlogic.gdx.graphics.Color
import com.badlogic.gdx.graphics.g2d.Batch
import com.badlogic.gdx.graphics.g2d.TextureRegion
import com.badlogic.gdx.scenes.scene2d.Actor
import com.badlogic.gdx.scenes.scene2d.Group
import com.badlogic.gdx.scenes.scene2d.InputEvent
import com.badlogic.gdx.scenes.scene2d.InputListener
import com.badlogic.gdx.scenes.scene2d.Touchable
import com.badlogic.gdx.scenes.scene2d.ui.Image
import com.badlogic.gdx.scenes.scene2d.utils.ChangeListener
import com.badlogic.gdx.scenes.scene2d.utils.TextureRegionDrawable
import com.kotcrab.vis.ui.widget.VisLabel
import com.kotcrab.vis.ui.widget.VisTable
import com.kotcrab.vis.ui.widget.VisTextButton
import com.morgana.domain.game.HudAction
import com.morgana.domain.game.HudButton
import com.morgana.domain.game.HudDefinition
import com.morgana.domain.game.HudFlow
import com.morgana.domain.game.HudPanel
import com.morgana.domain.game.HudPlatform
import com.morgana.domain.game.HudReadout
import com.morgana.domain.game.HudStyleName

/**
 * Draws a game's own HUD (`hud` in `game.json`): its panels, readouts and buttons. It only shows data and reports presses;
 * what a press does is decided by [onPress] / [onRelease], and what a source reads by [CustomHudModel].
 */
class CustomHud(
    private val theme: GameTheme,
    private val shapes: HudShapes,
    private val touchDevice: Boolean,
    private val icon: (Int) -> TextureRegion?,
    private val onPress: (HudAction) -> Unit,
    private val onRelease: (HudAction) -> Unit,
    /** Whether an action is switched on right now (running), so its button stays lit. */
    private val isOn: (HudAction) -> Boolean = { false }
) : Group() {
    private var shown: HudDefinition? = null
    private var panels: List<PanelView> = emptyList()
    private var data: HudData? = null
    /** Keys held right now, so the release matches the press even if the button vanished in between. */
    private val heldKeys = HashMap<Int, HudAction>()

    init {
        touchable = Touchable.childrenOnly
    }

    /** Rebuilds when the game's HUD changed, then writes the latest values. Call every frame; a null [data] hides everything. */
    fun sync(definition: HudDefinition?, data: HudData?, stageW: Float, stageH: Float) {
        if (definition != shown) rebuild(definition)
        this.data = data
        isVisible = data != null && panels.isNotEmpty()
        if (data == null) {
            releaseAll()
            return
        }
        panels.forEach { it.update(data, stageW, stageH) }
    }

    /** Presses the button bound to [keycode]; false when the game binds nothing usable to it, so the engine's own key applies. */
    fun keyDown(keycode: Int): Boolean {
        val current = data ?: return false
        if (!isVisible) return false
        val button = bound(keycode) ?: return false
        if (!CustomHudModel.holds(button.showWhen, current)) return false
        // A disabled button still owns its key, or pressing it would suddenly do the engine's action instead.
        if (!CustomHudModel.holds(button.enableWhen, current)) return true
        val action = HudAction.parse(button.action) ?: return false
        heldKeys[keycode] = action
        onPress(action)
        return true
    }

    /** Whether the game's HUD has taken [keycode], so the engine's held-key polling must ignore it. */
    fun owns(keycode: Int): Boolean {
        if (keycode in heldKeys) return true
        val current = data ?: return false
        return isVisible && bound(keycode)?.let { CustomHudModel.holds(it.showWhen, current) } == true
    }

    private fun bound(keycode: Int): HudButton? =
        shown?.buttons?.firstOrNull { it.key.isNotEmpty() && CustomHudModel.keycode(it.key) == keycode }

    fun keyUp(keycode: Int): Boolean {
        val action = heldKeys.remove(keycode) ?: return false
        onRelease(action)
        return true
    }

    /** Lets go of every held button and key (the HUD was hidden or rebuilt mid-press). */
    fun releaseAll() {
        val keys = heldKeys.values.toList()
        heldKeys.clear()
        keys.forEach(onRelease)
        panels.forEach { panel -> panel.widgets.forEach { (it as? ButtonView)?.release() } }
    }

    private fun rebuild(definition: HudDefinition?) {
        releaseAll()
        shown = definition
        clearChildren()
        panels = definition?.panels.orEmpty()
            .filter { it.showOn == HudPlatform.ALL || it.showOn == if (touchDevice) HudPlatform.TOUCH else HudPlatform.DESKTOP }
            .map { panel ->
                // Readouts first, then buttons, each in the order the game lists them.
                val widgets: List<Widget> =
                    definition!!.readouts.filter { it.panel == panel.id }.map { ReadoutView(it) } +
                        definition.buttons.filter { it.panel == panel.id }.map { ButtonView(it) }
                PanelView(panel, widgets).also { addActor(it.table) }
            }
    }

    private fun colorOf(text: String): Color? = text.takeIf { it.isNotEmpty() }?.let { Color.valueOf(it.removePrefix("#")) }

    private inner class PanelView(private val def: HudPanel, val widgets: List<Widget>) {
        val table = VisTable()
        private var laidOut: List<Widget>? = null

        init {
            if (def.background) {
                table.background = theme.dynamic { t, p -> t.beveledPanel(p.panel, highlight = p.border, padX = 5f, padY = 5f) }
                table.touchable = Touchable.enabled
            } else {
                table.touchable = Touchable.childrenOnly
            }
        }

        fun update(data: HudData, stageW: Float, stageH: Float) {
            widgets.forEach { it.update(data) }
            val visible = widgets.filter { it.visible(data) }
            if (visible != laidOut) {
                laidOut = visible
                layout(visible)
            }
            table.isVisible = visible.isNotEmpty()
            // Text changes width, so size the panel to its content every frame before hanging it from its anchor.
            table.setSize(table.prefWidth, table.prefHeight)
            val (x, y) = CustomHudModel.place(def.anchor, def.x, def.y, table.width, table.height, stageW, stageH)
            table.setPosition(x, y)
            table.validate()
        }

        private fun layout(visible: List<Widget>) {
            table.clearChildren()
            val per = if (def.wrap > 0) def.wrap else visible.size.coerceAtLeast(1)
            val lines = visible.chunked(per)
            val half = def.spacing / 2f
            fun VisTable.place(w: Widget) = add(w.actor).size(w.width, w.height).pad(half).left()
            if (def.direction == HudFlow.ROW) {
                for (line in lines) {
                    val row = VisTable()
                    line.forEach { row.place(it) }
                    table.add(row).left().row()
                }
            } else {
                for (line in lines) {
                    val column = VisTable()
                    line.forEach { column.place(it).row() }
                    table.add(column).top()
                }
            }
        }
    }

    private abstract inner class Widget {
        abstract val actor: Actor
        abstract val width: Float
        abstract val height: Float
        abstract fun visible(data: HudData): Boolean
        abstract fun update(data: HudData)
    }

    private inner class ReadoutView(private val def: HudReadout) : Widget() {
        private val label = if (def.style == HudStyleName.TEXT) VisLabel("").apply {
            colorOf(def.color)?.let { color = it }
            setEllipsis(true)
        } else null
        private val bar = if (def.style == HudStyleName.BAR) {
            theme.vitalBar(colorOf(def.color) ?: Color(0.3f, 0.6f, 0.9f, 1f), width = def.width.toFloat(), height = def.height.toFloat())
        } else null
        private val pips = if (def.style == HudStyleName.PIPS) PipRow(colorOf(def.color) ?: Color(0.95f, 0.8f, 0.3f, 1f), def.label) else null

        override val actor: Actor = (label ?: bar ?: pips)!!.also { it.touchable = Touchable.disabled }
        override val width: Float get() = def.width.toFloat()
        override val height: Float get() = def.height.toFloat()
        override fun visible(data: HudData) = CustomHudModel.holds(def.showWhen, data)

        override fun update(data: HudData) {
            val value = CustomHudModel.read(def.source, data)
            val max = when {
                def.maxSource.isNotEmpty() -> CustomHudModel.read(def.maxSource, data).current
                def.max != null -> def.max!!.toLong()
                else -> value.max ?: 0L
            }
            // A max given by the game is written beside the value ("3/6"); a source with its own max already includes it.
            val shownValue = if (value.max == null && max > 0L) "${value.current}/$max" else value.text
            val text = if (def.label.isEmpty()) shownValue else "${def.label} $shownValue"
            label?.let { if (it.text.toString() != text) it.setText(text) }
            bar?.update(text, value.current, max)
            pips?.set(value.current, max)
        }
    }

    /** A label followed by one dot per unit of the maximum, filled up to the current value. */
    private inner class PipRow(private val fill: Color, private val caption: String) : Actor() {
        private var current = 0
        private var max = 0
        private val layout = com.badlogic.gdx.graphics.g2d.GlyphLayout()

        fun set(current: Long, max: Long) {
            this.max = max.coerceIn(0L, MAX_PIPS).toInt()
            this.current = current.coerceIn(0L, this.max.toLong()).toInt()
        }

        override fun draw(batch: Batch, parentAlpha: Float) {
            var left = x
            if (caption.isNotEmpty()) {
                val font = com.kotcrab.vis.ui.VisUI.getSkin().getFont("default-font")
                font.color = Color(1f, 1f, 1f, parentAlpha)
                layout.setText(font, caption)
                font.draw(batch, layout, left, y + (height + layout.height) / 2f)
                left += layout.width + 6f
                font.color = Color.WHITE
            }
            if (max > 0) {
                val step = minOf((x + width - left) / max, height)
                val r = (step / 2f - 1f).coerceAtLeast(1f)
                for (i in 0 until max) {
                    val cx = left + step * i + step / 2f
                    shapes.disc(batch, cx, y + height / 2f, r, HudStyle.rimDark, parentAlpha)
                    shapes.disc(batch, cx, y + height / 2f, (r - 1.5f).coerceAtLeast(0.5f), if (i < current) fill else HudStyle.well, parentAlpha)
                }
            }
            batch.setColor(Color.WHITE)
        }
    }

    private inner class ButtonView(private val def: HudButton) : Widget() {
        private val action = HudAction.parse(def.action)
        private var pressed = false
        override val actor = VisTextButton(def.label)
        override val width: Float get() = def.width.toFloat()
        override val height: Float get() = def.height.toFloat()

        init {
            // A click would otherwise toggle the button's checked look and leave it lit; only [isOn] lights it.
            actor.setProgrammaticChangeEvents(false)
            colorOf(def.color)?.let { actor.color = it }
            val region = if (def.icon > 0) icon(def.icon) else null
            if (region != null) {
                val text = actor.label
                actor.clearChildren()
                actor.add(Image(TextureRegionDrawable(region))).size(minOf(24f, height - 8f)).padRight(if (def.label.isEmpty()) 0f else 4f)
                actor.add(text)
            }
            // Attack, run and the action-combat inputs can be held, so they act on press and release; the rest on a click.
            if (action != null && isHeld(action)) {
                actor.addListener(object : InputListener() {
                    override fun touchDown(event: InputEvent, x: Float, y: Float, pointer: Int, button: Int): Boolean {
                        if (actor.isDisabled || pressed) return false
                        stage?.keyboardFocus = null
                        pressed = true
                        onPress(action)
                        return true
                    }

                    override fun touchUp(event: InputEvent, x: Float, y: Float, pointer: Int, button: Int) = release()
                })
            } else if (action != null) {
                actor.addListener(object : ChangeListener() {
                    override fun changed(event: ChangeEvent?, source: Actor?) {
                        stage?.keyboardFocus = null
                        onPress(action)
                        actor.isChecked = isOn(action)
                    }
                })
            }
        }

        fun release() {
            if (!pressed) return
            pressed = false
            action?.let(onRelease)
        }

        override fun visible(data: HudData): Boolean = CustomHudModel.holds(def.showWhen, data).also { if (!it) release() }

        override fun update(data: HudData) {
            val enabled = CustomHudModel.holds(def.enableWhen, data)
            if (actor.isDisabled == enabled) actor.isDisabled = !enabled
            val lit = action != null && isOn(action)
            if (actor.isChecked != lit) actor.isChecked = lit
            actor.color.a = if (enabled) 1f else 0.5f
            val badge = if (def.badge.isEmpty()) "" else CustomHudModel.read(def.badge, data).text
            val key = if (touchDevice) null else com.morgana.domain.game.HudKeys.canonical(def.key)
            val text = listOfNotNull(key?.let { "[$it]" }, def.label.ifEmpty { null }, badge.ifEmpty { null }).joinToString(" ")
            if (actor.text.toString() != text) actor.setText(text)
        }
    }

    private fun isHeld(action: HudAction): Boolean =
        action.kind == "input" || (action.kind == "do" && action.argument == "attack")

    private companion object {
        const val MAX_PIPS = 60L
    }
}
