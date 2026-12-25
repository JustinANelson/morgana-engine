package com.morgana.domain

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.replay.SimInput
import com.morgana.domain.script.ScriptCapability
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.script.ScriptWindow
import com.morgana.domain.script.ScriptWindowButton
import com.morgana.domain.script.ScriptWindowRow
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** Script windows (`world.open_window`) and world text (`world.set_world_text`). */
class ScriptWindowTest {
    private fun sim(): WorldSimulation {
        val s = WorldSimulation(SeededRandomSource(5L), game = CompiledGame.compile(MorganaClassic.definition))
        s.registerMap(MapDefinition(id = 1, name = "Plaza", width = 12, height = 8))
        s.spawnOrUpdatePlayer(CharacterState(id = "p1", accountId = "a", name = "Ash", position = WorldPosition.fromTile(1, 2, 2, Direction.DOWN)))
        return s
    }

    @Test
    fun `world text is set, read back through the script view and deleted with an empty value`() {
        val s = sim()
        s.applyScriptEffect(ScriptEffect.SetWorldText("forum.t1", "Where do the silent gates go?"))
        s.applyScriptEffect(ScriptEffect.SetWorldText("forum.t2", "x".repeat(5000)))
        s.applyScriptEffect(ScriptEffect.SetWorldText("   ", "ignored"))
        s.applyScriptEffect(ScriptEffect.SetWorldText("k".repeat(65), "ignored"))
        val view = s.asScriptWorldView()
        assertEquals("Where do the silent gates go?", view.getWorldText("forum.t1"))
        assertEquals(ScriptEffect.SetWorldText.MAX_VALUE, view.getWorldText("forum.t2")!!.length)
        assertEquals(listOf("forum.t1", "forum.t2"), view.worldTextKeys("forum."))
        assertEquals(2, s.worldStringVariables.size, "a blank or too-long key is ignored")
        s.applyScriptEffect(ScriptEffect.SetWorldText("forum.t1", ""))
        assertNull(view.getWorldText("forum.t1"))
        assertEquals(ScriptCapability.STATE, ScriptCapability.requiredCapability(ScriptEffect.SetWorldText("a", "b")))
    }

    @Test
    fun `opening a window emits it clipped to the limits, and only for a player in the world`() {
        val s = sim()
        val big = ScriptWindow(
            name = "the board!", title = "T".repeat(100), lines = List(40) { "line $it" },
            rows = List(70) { ScriptWindowRow("r$it", action = "open:$it") },
            buttons = List(15) { ScriptWindowButton("b$it", "B$it") } + ScriptWindowButton("b0", "dup"),
            hook = "forum"
        )
        val ev = s.applyScriptEffect(ScriptEffect.OpenWindow("p1", big)).filterIsInstance<WorldSimulationEvent.ScriptWindowOpened>().single()
        assertEquals("p1", ev.characterId)
        assertEquals("the_board_", ev.window.name)
        assertEquals(ScriptWindow.MAX_TITLE, ev.window.title.length)
        assertEquals(ScriptWindow.MAX_LINES, ev.window.lines.size)
        assertEquals(ScriptWindow.MAX_ROWS, ev.window.rows.size)
        assertEquals(ScriptWindow.MAX_BUTTONS, ev.window.buttons.size)
        assertEquals("B0", ev.window.buttons[0].label, "a duplicate id keeps the first")
        assertEquals("forum", ev.window.hook)
        assertTrue(s.applyScriptEffect(ScriptEffect.OpenWindow("nobody", big)).isEmpty())
        val closed = s.applyScriptEffect(ScriptEffect.CloseWindow("p1", "the board!")).single() as WorldSimulationEvent.ScriptWindowClosed
        assertEquals("the_board_", closed.name)
        assertEquals(ScriptCapability.MESSAGE, ScriptCapability.requiredCapability(ScriptEffect.OpenWindow("p1", big)))
    }

    @Test
    fun `a press runs the window's hook with window, button and the inputs, as a recorded input`() {
        val s = sim()
        var seen: Map<String, String> = emptyMap()
        s.scripts.registry.registerEventCommand("forum") { player, _, params, _ ->
            seen = params
            listOf(ScriptEffect.SetWorldText("last_press", player.name + ":" + params["button"]))
        }
        val input = SimInput.ScriptWindowAction("p1", "forum", "board", "post", mapOf("text" to "hello", "button" to "spoofed"))
        input.applyTo(s)
        assertEquals(mapOf("text" to "hello", "window" to "board", "button" to "post"), seen, "window and button cannot be spoofed by an input")
        assertEquals("Ash:post", s.worldStringVariables["last_press"])
        assertTrue(s.scriptWindowAction("p1", "unknown_hook", "board", "x", emptyMap()).isEmpty())
        assertTrue(s.scriptWindowAction("ghost", "forum", "board", "x", emptyMap()).isEmpty())
    }

    @Test
    fun `rich window fields are clipped and invalid colors and layouts fall back safely`() {
        val w = ScriptWindow(
            name = "cards",
            title = "Deck",
            layout = "bogus",
            closable = false,
            cardColumns = 99,
            tabs = List(10) { com.morgana.domain.script.ScriptWindowTab("t$it", "Tab $it", it == 0) } + com.morgana.domain.script.ScriptWindowTab("t0", "Dup"),
            bars = List(8) { com.morgana.domain.script.ScriptWindowBar("HP", -5, -1, "red", "ok") },
            cards = List(30) { com.morgana.domain.script.ScriptWindowCard("c$it", "Card $it", badge = "x".repeat(25), badgeColor = "#38bdf8", color = "bad", action = "pick:$it") },
            rows = listOf(com.morgana.domain.script.ScriptWindowRow("Row", "Val", iconId = -2, barColor = "#ff00aa", badge = "NEW", badgeColor = "nope")),
            buttons = listOf(com.morgana.domain.script.ScriptWindowButton("go", "Go", color = "#22c55e", iconId = -1))
        ).clipped()
        assertEquals("modal", w.layout)
        assertEquals(false, w.closable)
        assertEquals(ScriptWindow.MAX_CARD_COLUMNS, w.cardColumns)
        assertEquals(ScriptWindow.MAX_TABS, w.tabs.size)
        assertEquals("Tab 0", w.tabs[0].label)
        assertEquals(ScriptWindow.MAX_BARS, w.bars.size)
        assertEquals(0, w.bars[0].value)
        assertEquals(0, w.bars[0].max)
        assertEquals("", w.bars[0].color)
        assertEquals(ScriptWindow.MAX_CARDS, w.cards.size)
        assertEquals(ScriptWindow.MAX_BADGE, w.cards[0].badge.length)
        assertEquals("#38bdf8", w.cards[0].badgeColor)
        assertEquals("", w.cards[0].color)
        assertEquals(0, w.rows[0].iconId)
        assertEquals("#ff00aa", w.rows[0].barColor)
        assertEquals("", w.rows[0].badgeColor)
        assertEquals("#22c55e", w.buttons[0].color)
        assertEquals(0, w.buttons[0].iconId)
    }

    @Test
    fun `canvas nodes are clipped and invalid kinds, easings, backdrops and picture paths fall back`() {
        val w = ScriptWindow(
            name = "stage",
            title = "Battle",
            canvasWidth = 50,
            canvasHeight = 9999,
            backdrop = "invalid",
            canvasNodes = listOf(
                com.morgana.domain.script.ScriptWindowCanvasNode(
                    id = "n1",
                    kind = "bogus_kind",
                    x = Float.NaN,
                    w = 0f,
                    alpha = 2f,
                    rotationDeg = 999f,
                    tweenMs = 9999,
                    easing = "bounce",
                    hoverScale = 5f,
                    picture = "../secrets/evil.png",
                    color = "blue",
                    bgColor = "#112233",
                    draggable = true,
                    dragGroup = "hand"
                ),
                com.morgana.domain.script.ScriptWindowCanvasNode(id = "n1", kind = "text", text = "dup"),
                com.morgana.domain.script.ScriptWindowCanvasNode(id = "", kind = "text")
            ) + List(70) { com.morgana.domain.script.ScriptWindowCanvasNode(id = "c$it", kind = "card") }
        ).clipped()
        assertEquals(ScriptWindow.MIN_CANVAS_DIM, w.canvasWidth)
        assertEquals(ScriptWindow.MAX_CANVAS_DIM, w.canvasHeight)
        assertEquals("window", w.backdrop)
        assertEquals(ScriptWindow.MAX_CANVAS_NODES, w.canvasNodes.size)
        val n1 = w.canvasNodes[0]
        assertEquals("n1", n1.id)
        assertEquals("panel", n1.kind)
        assertEquals(0f, n1.x)
        assertEquals(1f, n1.w)
        assertEquals(1f, n1.alpha)
        assertEquals(360f, n1.rotationDeg)
        assertEquals(ScriptWindow.MAX_TWEEN_MS, n1.tweenMs)
        assertEquals("ease_out", n1.easing)
        assertEquals(2.0f, n1.hoverScale)
        assertEquals("", n1.picture)
        assertEquals("", n1.color)
        assertEquals("#112233", n1.bgColor)
    }
}
