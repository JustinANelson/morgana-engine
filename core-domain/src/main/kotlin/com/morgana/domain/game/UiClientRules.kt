package com.morgana.domain.game

import kotlinx.serialization.Serializable

/**
 * Where on the world a client feature works, by map moral: `town` is a `SAFE_ZONE` map, `wilds` is every other map.
 * Values of [UiProfile.fightOn], [UiProfile.chatOn], [UiProfile.tapToWalkOn] and [UiMenu.marketOn].
 */
object UiMapArea {
    const val EVERYWHERE = "everywhere"
    const val TOWN = "town"
    const val WILDS = "wilds"
    const val NEVER = "never"

    /** `wilds`, and on a town map while a living monster is within [UiProfile.fightRangeTiles]. Only for `fightOn`. */
    const val NEAR_ENEMIES = "near_enemies"
    val PLACES = listOf(EVERYWHERE, TOWN, WILDS, NEVER)
    val FIGHT = listOf(WILDS, NEAR_ENEMIES, EVERYWHERE, NEVER)
}

/** The values of [UiProfile.zoom]: how close the camera starts until the player picks another zoom. */
object UiZoom {
    const val AUTO = "auto"
    val ALL = listOf(AUTO, "fit", "half", "0.75x", "1x", "1.5x", "2x", "2.5x", "3x")
}

/** The keys of [UiProfile.buttonLabels]: the built-in action buttons a game may word its own way. */
object UiButtonName {
    val ALL = listOf("attack", "target", "talk", "open", "shop", "loot", "use", "dash", "ultimate", "locked", "menu")

    /** The keys of [UiProfile.buttonIcons]: what the context button by the right thumb can do. */
    val CONTEXT = listOf("target", "talk", "open", "shop", "loot", "use")
}

/** The Menu (phone drawer, controller menu and the desktop button dock). */
@Serializable
data class UiMenu(
    /** Entries the game does not use (see [ENTRIES]). Settings and Log Out always stay. */
    val hide: Set<String> = emptySet(),
    /** Other words for entries ([ENTRIES], `settings`, `logout`) and headings ([HEADINGS]). */
    val labels: Map<String, String> = emptyMap(),
    /** Where the player market can be opened from the Menu ([UiMapArea.PLACES]). */
    val marketOn: String = UiMapArea.EVERYWHERE
) {
    companion object {
        val ENTRIES = listOf(
            "items", "skills", "status", "quests", "crafting", "social", "market", "map", "chat", "commands", "zoom", "mute",
            "fullscreen", "touch", "unstuck"
        )
        val HEADINGS = listOf("heading_character", "heading_world", "heading_system")
        val LABELS = ENTRIES + HEADINGS + listOf("settings", "logout", "desktop")
    }
}

/** One command of the [UiCommandWheel]. */
@Serializable
data class UiCommand(
    val label: String,
    /** The slash command it sends, such as `/order attack`. */
    val command: String,
    /** The word on the small round button; empty uses [label]. */
    val short: String = "",
    /** `#rrggbb` tint; empty uses the interface colour. */
    val color: String = ""
)

/** A button that opens up to [MAX] quick commands (touch wheel, key [key], and the controller's command list). */
@Serializable
data class UiCommandWheel(
    val label: String = "CMD",
    /** Keyboard key that opens it (`A` to `Z`); the number keys then pick. Empty has none. */
    val key: String = "",
    /** Shown only while this condition holds (see [HudCondition]), such as `combat`; empty always shows. */
    val showWhen: String = "",
    /** Shown only while a companion is near. */
    val needsCompanion: Boolean = false,
    /** Character variable whose value (from 0) picks the word of [badges] written on the button; empty shows [key]. */
    val badgeVariable: String = "",
    val badges: List<String> = emptyList(),
    val commands: List<UiCommand> = emptyList()
) {
    companion object {
        const val MAX = 6
    }
}

/** A news card of the [UiDesktop], shown once the stage variable has reached [stage]. */
@Serializable
data class UiDesktopNews(val title: String, val body: String, val stage: Int = 0)

@Serializable
data class UiDesktopPost(val author: String, val text: String, val color: String = "")

@Serializable
data class UiDesktopThread(
    val id: String,
    val title: String,
    val category: String = "",
    val color: String = "",
    val stage: Int = 0,
    val posts: List<UiDesktopPost> = emptyList()
)

/** Adds a reply button to mail from [sender] (and with [subject], when given): it sends `replyCommand topic`. */
@Serializable
data class UiMailReply(val sender: String, val topic: String, val label: String, val subject: String = "")

/** An item count on the desktop's data page, shown while the player has any. */
@Serializable
data class UiDesktopCounter(val label: String, val itemId: Int)

/**
 * An in-game "computer desktop" over the browser client (mail, news, a notice board, settings), for a game whose story
 * has one. A game without this section has no desktop, and no mail pop-up that leads to it.
 */
@Serializable
data class UiDesktop(
    /** Written large on the wallpaper. */
    val watermark: String = "",
    /** Opens by itself when the player enters the world. */
    val openOnEnter: Boolean = false,
    /** Before the game's name on the button that returns to the world. */
    val enterLabel: String = "",
    /** `amber`, `cyan`, `midnight` or `violet` until the player picks another. */
    val wallpaper: String = "midnight",
    /** Words for the tabs (`mail`, `news`, `board`, `wallpaper`, `settings`, `data`) and window titles (`<tab>_title`). */
    val labels: Map<String, String> = emptyMap(),
    /** Character variable that counts the story's progress, for `stage` and [objectives]. */
    val stageVariable: String = "",
    /** The current goal at each value of the stage variable, from 0. */
    val objectives: List<String> = emptyList(),
    val news: List<UiDesktopNews> = emptyList(),
    val threads: List<UiDesktopThread> = emptyList(),
    /** Command that posts to the board as `<command> title | text`; empty has no posting form. */
    val postCommand: String = "",
    val replies: List<UiMailReply> = emptyList(),
    val replyCommand: String = "",
    /** A variable `<prefix><topic>` above zero means that reply was sent. */
    val replyVariablePrefix: String = "reply_",
    val counters: List<UiDesktopCounter> = emptyList()
) {
    companion object {
        val WALLPAPERS = listOf("amber", "cyan", "midnight", "violet")
        val TABS = listOf("mail", "news", "board", "wallpaper", "settings", "data")
        val LABELS = TABS + TABS.map { "${it}_title" }
    }
}

/** The checks for `ui` in `game.json`; [error] takes the JSON pointer and the message. */
internal fun validateUiProfile(ui: UiProfile, hud: HudDefinition?, error: (String, String) -> Unit) {
    fun oneOf(pointer: String, value: String, allowed: List<String>) {
        if (value !in allowed) error(pointer, "'$value' must be one of ${allowed.joinToString()}")
    }
    fun command(pointer: String, text: String) {
        if (HudAction.parse("command:$text") == null) error(pointer, "'$text' must be a slash command, such as '/wave'")
    }
    fun colour(pointer: String, text: String) {
        if (text.isNotEmpty() && !UI_COLOUR.matches(text)) error(pointer, "'$text' must be a colour like #38bdf8")
    }
    oneOf("/ui/layout", ui.layout, UiLayout.ALL)
    oneOf("/ui/sceneMode", ui.sceneMode, UiSceneMode.ALL)
    oneOf("/ui/cameraMode", ui.cameraMode, UiCameraMode.ALL)
    if (!ui.freePanSpeedTilesPerSec.isFinite() || ui.freePanSpeedTilesPerSec !in 1.0f..64.0f) {
        error("/ui/freePanSpeedTilesPerSec", "must be between 1 and 64 (got ${ui.freePanSpeedTilesPerSec})")
    }
    oneOf("/ui/camera", ui.camera, UiCamera.ALL)
    if (!ui.cameraYawDeg.isFinite() || ui.cameraYawDeg < -180.0 || ui.cameraYawDeg > 180.0) {
        error("/ui/cameraYawDeg", "must be between -180 and 180 degrees (got ${ui.cameraYawDeg})")
    }
    if (!ui.cameraYawSnapDeg.isFinite() || ui.cameraYawSnapDeg !in 0.0..180.0) {
        error("/ui/cameraYawSnapDeg", "must be 0 (never) to 180 degrees (got ${ui.cameraYawSnapDeg})")
    }
    if (ui.cameraPerspective !in 0..100) error("/ui/cameraPerspective", "must be 0 (none) to 100 percent (got ${ui.cameraPerspective})")
    if (ui.backdropHex.isNotEmpty() && !UI_COLOUR.matches(ui.backdropHex)) error("/ui/backdropHex", "'${ui.backdropHex}' must be a colour like #7fc257")
    oneOf("/ui/cameraYawFollow", ui.cameraYawFollow, UiCameraYawFollow.ALL)
    if (!ui.cameraYawFollowSpeed.isFinite() || ui.cameraYawFollowSpeed !in 0.2f..10.0f) {
        error("/ui/cameraYawFollowSpeed", "must be between 0.2 and 10.0 (got ${ui.cameraYawFollowSpeed})")
    }
    oneOf("/ui/mapTransition", ui.mapTransition, UiMapTransition.ALL)
    if (ui.nameRangeTiles !in 0..64) error("/ui/nameRangeTiles", "must be 0 (every name) to 64 (got ${ui.nameRangeTiles})")
    oneOf("/ui/skin", ui.skin, UiSkinStyle.ALL)
    oneOf("/ui/zoom", ui.zoom, UiZoom.ALL)
    oneOf("/ui/fightOn", ui.fightOn, UiMapArea.FIGHT)
    if (ui.fightRangeTiles !in 1..32) error("/ui/fightRangeTiles", "must be 1 to 32 (got ${ui.fightRangeTiles})")
    oneOf("/ui/chatOn", ui.chatOn, UiMapArea.PLACES)
    oneOf("/ui/tapToWalkOn", ui.tapToWalkOn, UiMapArea.PLACES)
    if (ui.minimapSightTiles !in 0..64) error("/ui/minimapSightTiles", "must be 0 (everything) to 64 (got ${ui.minimapSightTiles})")
    ui.buttonLabels.keys.forEach { oneOf("/ui/buttonLabels/$it", it, UiButtonName.ALL) }
    ui.buttonIcons.forEach { (name, icon) ->
        oneOf("/ui/buttonIcons/$name", name, UiButtonName.CONTEXT)
        if (icon < 1) error("/ui/buttonIcons/$name", "must be an item icon id, 1 or more (got $icon)")
    }
    ui.menu.hide.forEach { oneOf("/ui/menu/hide", it, UiMenu.ENTRIES) }
    ui.menu.labels.keys.forEach { oneOf("/ui/menu/labels/$it", it, UiMenu.LABELS) }
    oneOf("/ui/menu/marketOn", ui.menu.marketOn, UiMapArea.PLACES)
    if (ui.ghostReturnButton.isNotEmpty() && hud?.buttons.orEmpty().none { it.id == ui.ghostReturnButton }) {
        error("/ui/ghostReturnButton", "'${ui.ghostReturnButton}' is not the id of a hud button")
    }
    ui.commandWheel?.let { wheel ->
        if (wheel.commands.size !in 1..UiCommandWheel.MAX) {
            error("/ui/commandWheel/commands", "must list 1 to ${UiCommandWheel.MAX} commands (got ${wheel.commands.size})")
        }
        wheel.commands.forEachIndexed { i, c ->
            if (c.label.isBlank()) error("/ui/commandWheel/commands/$i/label", "must not be blank")
            command("/ui/commandWheel/commands/$i/command", c.command)
            colour("/ui/commandWheel/commands/$i/color", c.color)
        }
        if (wheel.key.isNotEmpty() && !UI_LETTER.matches(wheel.key)) {
            error("/ui/commandWheel/key", "'${wheel.key}' must be a letter from A to Z")
        }
        if (wheel.showWhen.isNotEmpty() && HudCondition.parse(wheel.showWhen) == null) {
            error("/ui/commandWheel/showWhen", "'${wheel.showWhen}' is not a condition")
        }
    }
    ui.desktop?.let { desk ->
        oneOf("/ui/desktop/wallpaper", desk.wallpaper, UiDesktop.WALLPAPERS)
        desk.labels.keys.forEach { oneOf("/ui/desktop/labels/$it", it, UiDesktop.LABELS) }
        if (desk.postCommand.isNotEmpty()) command("/ui/desktop/postCommand", desk.postCommand)
        if (desk.replies.isNotEmpty()) command("/ui/desktop/replyCommand", desk.replyCommand)
        if (desk.threads.map { it.id }.toSet().size != desk.threads.size) error("/ui/desktop/threads", "thread ids must be unique")
        desk.threads.forEachIndexed { i, t ->
            colour("/ui/desktop/threads/$i/color", t.color)
            t.posts.forEachIndexed { p, post -> colour("/ui/desktop/threads/$i/posts/$p/color", post.color) }
        }
        val staged = desk.objectives.size > 1 || desk.news.any { it.stage > 0 } || desk.threads.any { it.stage > 0 }
        if (staged && desk.stageVariable.isBlank()) {
            error("/ui/desktop/stageVariable", "is needed by objectives, news or threads with a stage")
        }
    }
}

private val UI_COLOUR = Regex("#[0-9a-fA-F]{6}")
private val UI_LETTER = Regex("[A-Z]")
