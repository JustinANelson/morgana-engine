package com.morgana.client.ui

import com.badlogic.gdx.graphics.Color
import com.badlogic.gdx.graphics.Pixmap
import com.badlogic.gdx.graphics.Texture
import com.badlogic.gdx.graphics.g2d.TextureRegion
import com.badlogic.gdx.scenes.scene2d.Actor
import com.badlogic.gdx.scenes.scene2d.ui.Image
import com.badlogic.gdx.scenes.scene2d.utils.ChangeListener
import com.badlogic.gdx.scenes.scene2d.utils.TextureRegionDrawable
import com.badlogic.gdx.utils.Scaling
import com.kotcrab.vis.ui.widget.VisLabel
import com.kotcrab.vis.ui.widget.VisTable
import com.kotcrab.vis.ui.widget.VisTextButton
import com.morgana.domain.game.AppearanceColorOption
import com.morgana.domain.game.AppearanceLayerOption
import com.morgana.domain.game.CharacterAppearanceCatalog
import com.morgana.domain.game.CharacterAppearanceChoice
import com.morgana.domain.spatial.Direction
import kotlin.random.Random

/**
 * Reusable character appearance picker for both character creation and the in-game Style tab.
 *
 * Shows `<` / value / `>` cycle rows (with colour swatches for tint options), a Randomize button,
 * and an optional live rotatable 2x character preview when [previewRenderer] is supplied.
 */
class AppearancePickerPanel(
    private val catalog: CharacterAppearanceCatalog,
    initial: CharacterAppearanceChoice = catalog.defaultChoice(),
    private val previewRenderer: ((CharacterAppearanceChoice, Direction) -> TextureRegion?)? = null,
    private val onChange: (CharacterAppearanceChoice) -> Unit = {}
) : VisTable() {

    var choice: CharacterAppearanceChoice = catalog.normalize(initial)
        private set

    private var previewDir: Direction = Direction.DOWN
    private var previewImage: Image? = null
    private var dirLabel: VisLabel? = null
    private val rowsTable = VisTable()

    init {
        defaults().pad(2f)
        if (previewRenderer != null) {
            val leftCol = VisTable()
            leftCol.background = GameTheme.shared.insetWellBackground
            leftCol.defaults().pad(4f)
            val img = Image().also { it.setScaling(Scaling.fit) }
            previewImage = img
            leftCol.add(img).size(128f, 128f).row()
            val turnRow = VisTable()
            turnRow.add(btn("<") { turn(-1) }).width(28f).padRight(4f)
            val dl = VisLabel(dirName(previewDir)).also { it.color = GameTheme.shared.palette.textMuted }
            dirLabel = dl
            turnRow.add(dl).width(48f)
            turnRow.add(btn(">") { turn(+1) }).width(28f).padLeft(4f)
            leftCol.add(turnRow).row()
            add(leftCol).top().padRight(8f)
        }
        add(rowsTable).top().growX().row()
        rebuildRows()
        refreshPreview()
    }

    private fun btn(text: String, action: () -> Unit): VisTextButton =
        VisTextButton(text).also { b ->
            b.addListener(object : ChangeListener() {
                override fun changed(event: ChangeEvent?, actor: Actor?) = action()
            })
        }

    private fun turn(delta: Int) {
        val order = listOf(Direction.DOWN, Direction.LEFT, Direction.UP, Direction.RIGHT)
        val idx = (order.indexOf(previewDir) + delta).mod(order.size)
        previewDir = order[idx]
        dirLabel?.setText(dirName(previewDir))
        refreshPreview()
    }

    private fun dirName(d: Direction): String = when (d) {
        Direction.DOWN -> "Front"
        Direction.LEFT -> "Left"
        Direction.UP -> "Back"
        Direction.RIGHT -> "Right"
        else -> "Front"
    }

    private fun refreshPreview() {
        val region = previewRenderer?.invoke(choice, previewDir) ?: return
        previewImage?.drawable = TextureRegionDrawable(region)
    }

    private fun updateChoice(next: CharacterAppearanceChoice) {
        choice = catalog.normalize(next)
        rebuildRows()
        refreshPreview()
        onChange(choice)
    }

    private fun randomize() {
        fun <T> pick(list: List<T>, fallback: String, idOf: (T) -> String): String =
            if (list.isEmpty()) fallback else idOf(list[Random.nextInt(list.size)])
        updateChoice(
            CharacterAppearanceChoice(
                skinColorId = pick(catalog.skinTones, choice.skinColorId) { it.id },
                hairStyleId = pick(catalog.hairStyles, choice.hairStyleId) { it.id },
                hairColorId = pick(catalog.hairColors, choice.hairColorId) { it.id },
                shirtStyleId = pick(catalog.shirtStyles, choice.shirtStyleId) { it.id },
                shirtColorId = pick(catalog.shirtColors, choice.shirtColorId) { it.id },
                pantsStyleId = pick(catalog.pantsStyles, choice.pantsStyleId) { it.id },
                pantsColorId = pick(catalog.pantsColors, choice.pantsColorId) { it.id }
            )
        )
    }

    private fun rebuildRows() {
        rowsTable.clearChildren()
        rowsTable.defaults().pad(2f).left()

        fun addLayerRow(label: String, options: List<AppearanceLayerOption>, currentId: String, apply: (String) -> CharacterAppearanceChoice) {
            if (options.isEmpty()) return
            val idx = options.indexOfFirst { it.id == currentId }.coerceAtLeast(0)
            rowsTable.add(VisLabel(label).also { it.color = GameTheme.shared.palette.textMuted }).width(76f)
            rowsTable.add(btn("<") {
                val next = options[(idx - 1).mod(options.size)].id
                updateChoice(apply(next))
            }).width(26f).padRight(3f)
            rowsTable.add(VisLabel(options[idx].name)).width(136f)
            rowsTable.add(btn(">") {
                val next = options[(idx + 1).mod(options.size)].id
                updateChoice(apply(next))
            }).width(26f).row()
        }

        fun addColorRow(label: String, options: List<AppearanceColorOption>, currentId: String, apply: (String) -> CharacterAppearanceChoice) {
            if (options.isEmpty()) return
            val idx = options.indexOfFirst { it.id == currentId }.coerceAtLeast(0)
            val cur = options[idx]
            rowsTable.add(VisLabel(label).also { it.color = GameTheme.shared.palette.textMuted }).width(76f)
            rowsTable.add(btn("<") {
                val next = options[(idx - 1).mod(options.size)].id
                updateChoice(apply(next))
            }).width(26f).padRight(3f)
            val valCell = VisTable()
            val swatch = Image(swatchDrawable(cur.hex))
            valCell.add(swatch).size(12f, 12f).padRight(5f)
            valCell.add(VisLabel(cur.name)).growX().left()
            rowsTable.add(valCell).width(136f)
            rowsTable.add(btn(">") {
                val next = options[(idx + 1).mod(options.size)].id
                updateChoice(apply(next))
            }).width(26f).row()
        }

        addColorRow("Skin", catalog.skinTones, choice.skinColorId) { choice.copy(skinColorId = it) }
        addLayerRow("Hair", catalog.hairStyles, choice.hairStyleId) { choice.copy(hairStyleId = it) }
        addColorRow("Hair Color", catalog.hairColors, choice.hairColorId) { choice.copy(hairColorId = it) }
        addLayerRow("Shirt", catalog.shirtStyles, choice.shirtStyleId) { choice.copy(shirtStyleId = it) }
        addColorRow("Shirt Color", catalog.shirtColors, choice.shirtColorId) { choice.copy(shirtColorId = it) }
        addLayerRow("Pants", catalog.pantsStyles, choice.pantsStyleId) { choice.copy(pantsStyleId = it) }
        addColorRow("Pants Color", catalog.pantsColors, choice.pantsColorId) { choice.copy(pantsColorId = it) }

        rowsTable.add().width(76f)
        rowsTable.add(btn("Randomize") { randomize() }).colspan(3).left().padTop(4f).row()
    }

    private fun swatchDrawable(hex: String): TextureRegionDrawable {
        val cached = SWATCH_CACHE[hex]
        if (cached != null) return cached
        val c = runCatching { Color.valueOf(hex.removePrefix("#")) }.getOrDefault(Color.WHITE)
        val pm = Pixmap(1, 1, Pixmap.Format.RGBA8888)
        pm.setColor(c)
        pm.fill()
        val tex = Texture(pm)
        pm.dispose()
        return TextureRegionDrawable(TextureRegion(tex)).also { SWATCH_CACHE[hex] = it }
    }

    companion object {
        private val SWATCH_CACHE = HashMap<String, TextureRegionDrawable>()
    }
}
