package com.morgana.client.ui

import com.badlogic.gdx.scenes.scene2d.Actor
import com.badlogic.gdx.scenes.scene2d.Stage
import com.badlogic.gdx.scenes.scene2d.utils.ChangeListener
import com.kotcrab.vis.ui.widget.VisLabel
import com.kotcrab.vis.ui.widget.VisScrollPane
import com.kotcrab.vis.ui.widget.VisTable
import com.kotcrab.vis.ui.widget.VisTextButton
import com.morgana.client.state.ClientWorldState
import com.morgana.domain.explore.Exploration

/**
 * The vendor finder (Menu > Services): every shop, bank, trainer and service in the places the character has discovered, nearest
 * first, from [WorldMapServices]. Tapping Track pins one on the minimap (an arrow at the rim when it is out of view) and on the
 * world map until the character gets there, then returns to the game. [requestWorldMap] asks the server for the spawn points
 * of the explored maps, which is what the list is built from.
 */
class ServicesWindow(
    private val stage: Stage,
    private val worldState: ClientWorldState,
    private val requestWorldMap: () -> Unit
) {
    private val theme = GameTheme.shared
    private var window: HudWindow? = null
    private var content: VisTable? = null
    private var shown: List<Any?>? = null

    val isOpen: Boolean get() = window?.stage != null

    fun toggle() {
        if (isOpen) { close(); return }
        open()
    }

    fun close() {
        window?.remove()
        window = null
        content = null
        shown = null
    }

    private fun open() {
        if (!worldState.isModuleEnabled("exploration")) return
        val win = HudWindow("Services")
        win.addCloseButton()
        win.isMovable = true
        val table = VisTable().apply { top().left(); defaults().left().padBottom(3f) }
        content = table
        // Sized to the screen so the title bar and the buttons below always fit (see WindowPlacement.fit).
        val listWidth = WindowPlacement.fit(400f, stage.width, chrome = 24f)
        val buttonH = if (HudWindow.touchMode) 52f else 28f
        val chrome = (if (HudWindow.touchMode) 50f else 28f) + buttonH + 64f
        win.add(VisLabel("Shops, banks and trainers in the places you have discovered. Track one to be guided to it.", theme.mutedLabelStyle).apply { setWrap(true) })
            .width(listWidth).pad(4f).colspan(2).row()
        win.add(VisScrollPane(table).apply {
            setFadeScrollBars(false)
            setScrollingDisabled(true, false)
        }).width(listWidth + 10f).height(WindowPlacement.fit(300f, stage.height, chrome = chrome)).pad(4f).colspan(2).row()
        win.add(VisTextButton("Stop tracking", theme.buttonStyle).apply {
            addListener(object : ChangeListener() {
                override fun changed(event: ChangeEvent?, actor: Actor?) { worldState.trackedPlace = null }
            })
        }).height(buttonH).growX().pad(4f)
        win.add(VisTextButton("Close", theme.buttonStyle).apply {
            addListener(object : ChangeListener() {
                override fun changed(event: ChangeEvent?, actor: Actor?) { close() }
            })
        }).height(buttonH).growX().pad(4f)
        // The list rebuilds itself when the server's answer arrives or the tracked place changes.
        win.addActor(object : Actor() {
            override fun act(delta: Float) { refresh() }
        })
        win.pack()
        win.setPosition((stage.width - win.width) / 2f, (stage.height - win.height) / 2f)
        stage.addActor(win)
        window = win
        requestWorldMap()
        refresh()
    }

    private fun refresh() {
        val table = content ?: return
        val me = worldState.localCharacter
        val key = listOf(worldState.worldMapDetail, worldState.explored, worldState.trackedPlace, me?.position?.mapId)
        if (key == shown) return
        shown = key
        table.clearChildren()

        val explored = worldState.explored
        val found = WorldMapServices.services(worldState.worldMapDetail.values, worldState.catalog.npcs.associateBy { it.id }) { mapId, x, y ->
            val info = explored[mapId]
            info != null && Exploration.isTileExplored(info.explored, info.width, x, y)
        }
        if (found.isEmpty()) {
            table.add(VisLabel("Nothing found yet. Walk into a town and its shops and trainers appear here.", theme.mutedLabelStyle).apply { setWrap(true) }).width(380f).pad(6f).row()
            return
        }
        val pos = me?.position
        val tracked = worldState.trackedPlace
        var lastMap = -1
        for (s in WorldMapServices.ordered(found, pos?.mapId, pos?.tileX, pos?.tileY)) {
            if (s.mapId != lastMap) {
                lastMap = s.mapId
                table.add(VisLabel(explored[s.mapId]?.name ?: "Map ${s.mapId}")).padTop(if (table.children.size == 0) 0f else 8f).row()
            }
            val isTracked = tracked != null && tracked.mapId == s.mapId && tracked.x == s.x && tracked.y == s.y
            val away = WorldMapServices.distance(s, pos?.mapId, pos?.tileX, pos?.tileY)
            val row = VisTable().apply { defaults().left().padRight(6f) }
            row.add(VisLabel("[${s.kind.label}]", theme.mutedLabelStyle)).width(58f)
            row.add(VisLabel(s.caption).apply { setWrap(true) }).width(190f)
            row.add(VisLabel(if (away == Int.MAX_VALUE) "" else "$away tiles", theme.mutedLabelStyle)).width(62f)
            row.add(VisTextButton(if (isTracked) "Tracking" else "Track", theme.buttonStyle).apply {
                addListener(object : ChangeListener() {
                    override fun changed(event: ChangeEvent?, actor: Actor?) {
                        worldState.trackedPlace = if (isTracked) null else ClientWorldState.TrackedPlace(s.mapId, s.x, s.y, s.name)
                        if (!isTracked) close()
                    }
                })
            }).width(78f).height(if (HudWindow.touchMode) 44f else 28f)
            table.add(row).row()
        }
    }
}
