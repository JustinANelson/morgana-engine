package com.morgana.domain.game

import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNotNull
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class HudDefinitionTest {
    private val base = BlankGame.definition

    private fun issues(hud: HudDefinition): List<String> =
        GameDefinitionValidator.validate(base.copy(hud = hud)).map { it.pointer }.filter { it.startsWith("/hud") }

    private val panel = HudPanel("main")
    private val menu = HudButton("menu", "main", "Menu", "open:menu")

    @Test
    fun `any number of readouts and buttons is accepted`() {
        val hud = HudDefinition(
            hide = setOf(HudBuiltin.ALL_PIECES),
            panels = listOf(panel, HudPanel("tools", anchor = HudAnchor.BOTTOM, direction = HudFlow.ROW, wrap = 20)),
            readouts = (1..200).map { HudReadout("r$it", "main", "var:v$it") },
            buttons = (1..200).map { HudButton("b$it", "tools", "B$it", "command:/use $it") } + menu
        )
        assertEquals(emptyList<String>(), issues(hud))
    }

    @Test
    fun `typos are reported where they are`() {
        val hud = HudDefinition(
            hide = setOf("minimpa"),
            panels = listOf(HudPanel("main", anchor = "middle")),
            readouts = listOf(
                HudReadout("a", "main", "vital:nope"),
                HudReadout("b", "gone", "var:x"),
                HudReadout("c", "main", "var:x", style = HudStyleName.BAR)
            ),
            buttons = listOf(
                HudButton("d", "main", "D", "open:nowhere", key = "F1"),
                HudButton("e", "main", "E", "do:jump", key = "g"),
                HudButton("e", "main", "F", "do:jump", key = "G", badge = "item:potion")
            )
        )
        val found = issues(hud)
        for (pointer in listOf(
            "/hud/hide", "/hud/panels/0/anchor", "/hud/readouts/0/source", "/hud/readouts/1/panel", "/hud/readouts/2/max",
            "/hud/buttons/0/action", "/hud/buttons/0/key", "/hud/buttons/2/id", "/hud/buttons/2/key", "/hud/buttons/2/badge"
        )) assertTrue(pointer in found, "expected an issue at $pointer, got $found")
    }

    @Test
    fun `hiding a way into the menu needs a menu button on every platform`() {
        val hide = setOf(HudBuiltin.MENU_DOCK)
        assertTrue("/hud/hide" in issues(HudDefinition(hide = hide)))
        val desktopOnly = HudDefinition(hide = hide, panels = listOf(HudPanel("main", showOn = HudPlatform.DESKTOP)), buttons = listOf(menu))
        assertTrue("/hud/hide" in issues(desktopOnly))
        assertEquals(emptyList<String>(), issues(HudDefinition(hide = hide, panels = listOf(panel), buttons = listOf(menu))))
    }

    @Test
    fun `hiding everything leaves the movement stick unless it is named`() {
        val all = HudDefinition(hide = setOf(HudBuiltin.ALL_PIECES))
        assertTrue(all.hides(HudBuiltin.TOASTS))
        assertEquals(false, all.hides(HudBuiltin.MOVEMENT_STICK))
        assertTrue(HudDefinition(hide = setOf(HudBuiltin.MOVEMENT_STICK)).hides(HudBuiltin.MOVEMENT_STICK))
    }

    @Test
    fun `clock sources name a known part and need a clock`() {
        assertNotNull(HudSource.parse("clock:date"))
        assertNull(HudSource.parse("clock:weekday"))
        val hud = HudDefinition(panels = listOf(panel), readouts = listOf(HudReadout("when", "main", "clock:date")), buttons = listOf(menu))
        val withoutClock = GameDefinitionValidator.validate(base.copy(hud = hud, clock = null)).map { it.pointer }
        assertTrue("/hud/readouts/0/source" in withoutClock, "a clock source without a clock section: $withoutClock")
        val withClock = GameDefinitionValidator.validate(base.copy(hud = hud, clock = ClockDefinition())).map { it.pointer }
        assertTrue(withClock.none { it.startsWith("/hud") }, "$withClock")
    }

    @Test
    fun `sources and actions parse`() {
        assertNotNull(HudSource.parse("level"))
        assertNotNull(HudSource.parse("var:ammo"))
        assertNull(HudSource.parse("level:3"))
        assertNull(HudSource.parse("var:"))
        assertNotNull(HudSource.parse("spell:4"))
        assertNull(HudSource.parse("spell:mend"))
        assertNotNull(HudAction.parse("command:/boon take 2"))
        assertNotNull(HudAction.parse("hotbar:10"))
        assertNull(HudAction.parse("command:boon"))
        assertNull(HudAction.parse("hotbar:11"))
        assertNull(HudAction.parse("spell:0"))
    }

    @Test
    fun `conditions compare a source with a number`() {
        assertEquals(HudCondition(HudSource("var", "link"), ">=", 100), HudCondition.parse("var:link>=100"))
        assertEquals(HudCondition(HudSource("vital", "mp"), "<", 10), HudCondition.parse("vital:mp < 10"))
        assertEquals(HudCondition(HudSource("level", ""), "!=", 5), HudCondition.parse("level!=5"))
        assertEquals(HudCondition(HudSource("var", "ready"), ">", 0), HudCondition.parse("var:ready"))
        assertNull(HudCondition.parse("var:link>=lots"))
        assertNull(HudCondition.parse(">=3"))
        assertNull(HudCondition.parse("nothing>1"))
    }

    @Test
    fun `round buttons, gauges, the unit frame anchor and compared conditions validate`() {
        val good = HudDefinition(
            panels = listOf(HudPanel("frame", anchor = HudAnchor.UNIT_FRAME), panel),
            readouts = listOf(HudReadout("link", "frame", "var:link", label = "Link", style = HudStyleName.GAUGE, max = 100)),
            buttons = listOf(
                HudButton("fin", "main", "Finisher", "command:/finisher", shape = HudButtonShape.ROUND, enableWhen = "var:link>=100"),
                HudButton("low", "main", "Low", "do:potion", showWhen = "vital:hp<50")
            )
        )
        assertEquals(emptyList<String>(), issues(good))
        val bad = good.copy(buttons = listOf(
            HudButton("fin", "main", "Finisher", "command:/finisher", shape = "oval", enableWhen = "var:link>=full"),
            HudButton("low", "main", "Low", "do:potion", showWhen = "vital:nope<50")
        ))
        val found = issues(bad)
        for (pointer in listOf("/hud/buttons/0/shape", "/hud/buttons/0/enableWhen", "/hud/buttons/1/showWhen")) {
            assertTrue(pointer in found, "expected an issue at $pointer, got $found")
        }
    }
}
