package com.morgana.domain.game

import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** `ui` in `game.json`: what each game tells the client about its controls, menus and optional screens. */
class UiClientRulesTest {
    private fun pointers(ui: UiProfile, hud: HudDefinition? = null): List<String> {
        val out = mutableListOf<String>()
        validateUiProfile(ui, hud) { pointer, _ -> out += pointer }
        return out
    }

    @Test
    fun `a game that sets nothing gets a plain client`() {
        val ui = UiProfile()
        assertEquals(emptyList<String>(), pointers(ui))
        assertNull(ui.commandWheel)
        assertNull(ui.desktop)
        assertEquals(UiMapArea.WILDS, ui.fightOn)
        assertEquals(UiMapArea.EVERYWHERE, ui.chatOn)
        assertEquals(0, ui.minimapSightTiles)
        assertEquals(100, ui.cameraPerspective)
        assertEquals(0.0, ui.cameraYawSnapDeg)
        assertEquals("", ui.backdropHex)
        assertTrue(ui.menu.hide.isEmpty() && ui.menu.labels.isEmpty() && ui.buttonLabels.isEmpty())
    }

    @Test
    fun `unknown names and out of range numbers are reported where they are`() {
        assertEquals(listOf("/ui/fightOn"), pointers(UiProfile(fightOn = "town")))
        assertEquals(listOf("/ui/chatOn"), pointers(UiProfile(chatOn = "near_enemies")))
        assertEquals(listOf("/ui/tapToWalkOn"), pointers(UiProfile(tapToWalkOn = "x")))
        assertEquals(listOf("/ui/zoom"), pointers(UiProfile(zoom = "9x")))
        assertEquals(listOf("/ui/cameraPerspective"), pointers(UiProfile(cameraPerspective = 101)))
        assertEquals(listOf("/ui/cameraYawSnapDeg"), pointers(UiProfile(cameraYawSnapDeg = 181.0)))
        assertEquals(emptyList<String>(), pointers(UiProfile(cameraYawSnapDeg = 45.0)))
        assertEquals(listOf("/ui/backdropHex"), pointers(UiProfile(backdropHex = "green")))
        assertEquals(emptyList<String>(), pointers(UiProfile(cameraPerspective = 0, backdropHex = "#7FC257")))
        assertEquals(listOf("/ui/fightRangeTiles"), pointers(UiProfile(fightRangeTiles = 0)))
        assertEquals(listOf("/ui/minimapSightTiles"), pointers(UiProfile(minimapSightTiles = 65)))
        assertEquals(listOf("/ui/buttonLabels/kick"), pointers(UiProfile(buttonLabels = mapOf("kick" to "K"))))
        assertEquals(listOf("/ui/buttonIcons/attack", "/ui/buttonIcons/talk"), pointers(UiProfile(buttonIcons = mapOf("attack" to 5, "talk" to 0))))
        assertEquals(emptyList<String>(), pointers(UiProfile(buttonIcons = mapOf("talk" to 907))))
        assertEquals(listOf("/ui/menu/hide"), pointers(UiProfile(menu = UiMenu(hide = setOf("logout")))))
        assertEquals(listOf("/ui/menu/labels/bag"), pointers(UiProfile(menu = UiMenu(labels = mapOf("bag" to "Bag")))))
        assertEquals(listOf("/ui/menu/marketOn"), pointers(UiProfile(menu = UiMenu(marketOn = "shop"))))
    }

    @Test
    fun `the command wheel needs one to six slash commands`() {
        val ok = UiCommandWheel(key = "C", showWhen = "combat", commands = listOf(UiCommand("Heal!", "/cmd heal", color = "#4ade80")))
        assertEquals(emptyList<String>(), pointers(UiProfile(commandWheel = ok)))
        assertEquals(listOf("/ui/commandWheel/commands"), pointers(UiProfile(commandWheel = UiCommandWheel())))
        assertEquals(
            listOf("/ui/commandWheel/commands"),
            pointers(UiProfile(commandWheel = ok.copy(commands = List(7) { UiCommand("A", "/a") })))
        )
        assertEquals(
            listOf("/ui/commandWheel/commands/0/command", "/ui/commandWheel/key", "/ui/commandWheel/showWhen"),
            pointers(UiProfile(commandWheel = UiCommandWheel(key = "F2", showWhen = "nonsense", commands = listOf(UiCommand("A", "a")))))
        )
    }

    @Test
    fun `the ghost return button names a hud button`() {
        val hud = HudDefinition(
            panels = listOf(HudPanel("p")),
            buttons = listOf(HudButton("leave", "p", "Leave", "command:/leave"))
        )
        assertEquals(emptyList<String>(), pointers(UiProfile(ghostReturnButton = "leave"), hud))
        assertEquals(listOf("/ui/ghostReturnButton"), pointers(UiProfile(ghostReturnButton = "leave")))
    }

    @Test
    fun `desktop stages need a variable and threads need their own ids`() {
        val staged = UiDesktop(news = listOf(UiDesktopNews("T", "B", stage = 1)))
        assertEquals(listOf("/ui/desktop/stageVariable"), pointers(UiProfile(desktop = staged)))
        assertEquals(emptyList<String>(), pointers(UiProfile(desktop = staged.copy(stageVariable = "story"))))
        val twice = UiDesktop(threads = listOf(UiDesktopThread("a", "A"), UiDesktopThread("a", "B")))
        assertEquals(listOf("/ui/desktop/threads"), pointers(UiProfile(desktop = twice)))
        assertEquals(
            listOf("/ui/desktop/wallpaper", "/ui/desktop/labels/inbox", "/ui/desktop/replyCommand"),
            pointers(UiProfile(desktop = UiDesktop(wallpaper = "red", labels = mapOf("inbox" to "I"), replies = listOf(UiMailReply("A", "t", "Reply")))))
        )
    }

    @Test
    fun `sceneMode defaults to world and validates allowed values`() {
        assertEquals(UiSceneMode.WORLD, UiProfile().sceneMode)
        assertEquals(emptyList<String>(), pointers(UiProfile(sceneMode = UiSceneMode.UI_ONLY)))
        assertEquals(listOf("/ui/sceneMode"), pointers(UiProfile(sceneMode = "invalid")))
    }

    @Test
    fun `cameraYawFollow and cameraYawFollowSpeed validate allowed values and bounds`() {
        assertEquals(UiCameraYawFollow.NONE, UiProfile().cameraYawFollow)
        assertEquals(1.8f, UiProfile().cameraYawFollowSpeed)
        for (mode in listOf(UiCameraYawFollow.NONE, UiCameraYawFollow.MOVE, UiCameraYawFollow.AIM, UiCameraYawFollow.HYBRID)) {
            assertEquals(emptyList<String>(), pointers(UiProfile(cameraYawFollow = mode, cameraYawFollowSpeed = 2.5f)))
        }
        assertEquals(listOf("/ui/cameraYawFollow"), pointers(UiProfile(cameraYawFollow = "spin")))
        assertEquals(listOf("/ui/cameraYawFollowSpeed"), pointers(UiProfile(cameraYawFollowSpeed = 0f)))
        assertEquals(listOf("/ui/cameraYawFollowSpeed"), pointers(UiProfile(cameraYawFollowSpeed = -1f)))
        assertEquals(listOf("/ui/cameraYawFollowSpeed"), pointers(UiProfile(cameraYawFollowSpeed = 15f)))
        assertEquals(listOf("/ui/cameraYawFollowSpeed"), pointers(UiProfile(cameraYawFollowSpeed = Float.NaN)))
        assertEquals(emptyList<String>(), pointers(UiProfile(cameraYawFollowSpeed = 0.2f)))
        assertEquals(emptyList<String>(), pointers(UiProfile(cameraYawFollowSpeed = 10.0f)))
    }

    @Test
    fun `ui skin accepts tactical style`() {
        assertEquals(emptyList<String>(), pointers(UiProfile(skin = UiSkinStyle.TACTICAL)))
        assertEquals(listOf("/ui/skin"), pointers(UiProfile(skin = "neon_fake")))
    }
}
