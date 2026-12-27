package com.morgana.script.luak

import com.morgana.domain.event.EventCommand
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import net.blueva.luak.LuaValue
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/**
 * Roadmap E11: event commands and Lua stay equal. Every event command has a Lua call, and every Lua `world` function is either a
 * query, the Lua side of an event command, or an effect events reach through a script-registered event command (`kotlin_hook`).
 * Adding a command or a Lua function without classifying it here fails this test.
 */
class EventLuaParityTest {

    /** Event command `_type` to the Lua call that does the same thing. */
    private val commandToLua = mapOf(
        "dialogue" to "show_dialogue", "give_item" to "give_item", "take_item" to "remove_item", "give_xp" to "award_xp",
        "set_switch" to "set_switch", "add_variable" to "add_variable", "start_quest" to "start_quest", "complete_quest" to "complete_quest",
        "warp_player" to "warp_player", "heal_player" to "heal_player", "open_shop" to "open_shop", "open_bank" to "open_bank",
        "open_crafting" to "open_crafting", "play_animation" to "animation", "set_variable" to "set_variable", "message" to "show_message",
        "upgrade_gear" to "upgrade_gear", "rebirth" to "rebirth", "guild_donate" to "guild_donate", "guild_contributions" to "guild_contributions",
        "promote" to "promote", "repair_gear" to "repair_gear", "respec_attributes" to "respec_attributes", "change_class" to "change_class",
        "arena_queue" to "arena_queue", "teach_spell" to "teach_spell", "run_common_event" to "run_common_event", "wait" to "wait_ticks",
        "play_sound" to "play_sound", "play_music" to "play_music", "play_ambient" to "play_ambient", "show_picture" to "show_picture",
        "screen_effect" to "screen_effect", "camera_control" to "camera_control",
        "move_npc" to "move_npc", "text_input" to "text_input",
        "floating_text" to "floating_text", "damage_player" to "damage_player",
        "consume_vital" to "consume_vital", "set_tile" to "set_tile", "restore_tile" to "restore_tile"
    )

    /** Commands that only make sense inside an event (Lua has its own control flow; self switches belong to one event instance). */
    private val eventOnly = setOf("if", "label", "jump_to_label", "loop", "break_loop", "stop", "set_self_switch", "set_self_variable", "kotlin_hook")

    private val queries = setOf(
        "bag", "claim_allows", "equipped_gear", "find_path", "flag", "flow_step", "friendship", "get_action_skill", "get_entities_in_range", "get_home",
        "get_item", "get_map", "get_npc", "get_object", "get_player", "get_state", "get_tile", "get_weapon_set", "get_world_text", "gift_preview",
        "home_owner", "in_region", "is_walkable", "item_count", "line_of_sight", "next_step", "npc_schedule", "npcs_on_map", "objects_near",
        "objects_on_map", "physics_state", "players", "players_on_map", "population_percent", "random", "raycast", "reachable_tiles", "regions_at", "state_keys", "swarm_count", "turn_state", "visible_tiles", "weather", "world_text_keys"
    )

    /** Lua effects with no event command of their own: an event runs them through `kotlin_hook` and `register.event_command`. */
    private val luaOnlyEffects = setOf(
        "add_friendship", "advance_turn", "broadcast", "cancel_schedule", "clear_swarm", "clear_tile_highlights", "close_window", "damage_npc", "damage_object",
        "despawn_npcs", "end_turns", "ensure_home", "enter_home", "give_gift", "grapple", "heal_npc", "heal_object", "invite_to_home",
        "leave_home", "npc_say", "open_window", "place_object", "remove_npc", "remove_object", "reset_map", "schedule_once",
        "send_mail", "send_message", "set_companions", "set_flag", "set_home_access", "set_object_data", "set_run_seed", "set_state",
        "physics_impulse", "set_tile_attribute", "set_tile_highlights", "set_world_text", "skill_effect", "spawn_bullet_pattern", "spawn_npc", "spawn_projectile", "spawn_swarm", "start_turns", "stun_npc", "uninvite_from_home", "upgrade_home",
        "water_soil", "run_command"
    )

    private fun commandNames(): Set<String> {
        val d = EventCommand.serializer().descriptor.getElementDescriptor(1)
        return (0 until d.elementsCount).map { d.getElementName(it) }.toSet()
    }

    private fun worldFunctions(): Set<String> {
        val sim = WorldSimulation(SeededRandomSource(1L), game = MorganaClassic.COMPILED)
        val world = LuakSandbox.bindWorld(LuakSandbox.createGlobals(), sim.asScriptWorldView(), mutableListOf())
        val names = sortedSetOf<String>()
        var k: LuaValue = LuaValue.NIL
        while (true) {
            val n = world.next(k) ?: break
            k = n.arg1() ?: break
            if (k.isnil()) break
            if (n.arg(2)?.isfunction() == true) names += k.tojstring()
        }
        return names
    }

    @Test
    fun `every event command has a Lua call`() {
        val functions = worldFunctions()
        val missing = commandNames().filter { it !in eventOnly && commandToLua[it] !in functions }
        assertEquals(emptyList<String>(), missing, "event commands with no Lua call (add one, or list it in commandToLua)")
        val stale = (commandToLua.keys + eventOnly) - commandNames()
        assertEquals(emptySet<String>(), stale, "listed commands that no longer exist")
    }

    @Test
    fun `every Lua world function is classified`() {
        val known = queries + luaOnlyEffects + commandToLua.values
        val unclassified = worldFunctions() - known
        assertEquals(emptySet<String>(), unclassified, "Lua functions to classify as a query, an event command's Lua side or a Lua-only effect")
        assertEquals(emptySet<String>(), known - worldFunctions(), "classified Lua functions that no longer exist")
    }

    @Test
    fun `run_command and the shorthands run real event commands, and a bad command is a script error`() {
        val sim = WorldSimulation(SeededRandomSource(2L), game = MorganaClassic.COMPILED)
        val effects = mutableListOf<ScriptEffect>()
        val g = LuakSandbox.createGlobals()
        g.set("world", LuakSandbox.bindWorld(g, sim.asScriptWorldView(), effects))
        g.load(
            """
            world.start_quest('p1', 7)
            world.run_command('p1', { _type = 'give_item', itemId = 3, amount = 2 })
            world.run_command('p1', { { _type = 'set_variable', variableId = 'v', value = 5 }, { _type = 'dialogue', speakerName = 'Ann', text = 'Hi',
              choices = { { label = 'Yes', commands = { { _type = 'complete_quest', questId = 7 } } } } } })
            world.show_dialogue('p1', 'Bo', 'Hello')
            """.trimIndent(), "parity"
        )!!.call()
        val run = effects.filterIsInstance<ScriptEffect.RunEventCommands>()
        assertEquals(4, run.size)
        assertEquals(EventCommand.StartQuest(7), run[0].commands.single())
        assertEquals(EventCommand.GiveItem(3, 2), run[1].commands.single())
        val dialogue = run[2].commands[1] as EventCommand.ShowDialogue
        assertEquals(EventCommand.CompleteQuest(7), dialogue.choices.single().commands.single())
        assertEquals(EventCommand.ShowDialogue("Bo", "Hello"), run[3].commands.single())
        val bad = runCatching { g.load("world.run_command('p1', { _type = 'no_such_step' })", "bad")!!.call() }
        assertTrue(bad.isFailure)
        assertFalse(bad.exceptionOrNull()?.message.isNullOrBlank())
    }
}
