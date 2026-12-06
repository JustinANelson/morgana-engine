package com.morgana.script.luak

import com.morgana.domain.script.ScriptCompilationResult
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.script.ScriptEntitySnapshot
import com.morgana.domain.script.ScriptPlayerSnapshot
import com.morgana.domain.script.ScriptWorldView
import com.morgana.domain.content.SpellDefinition
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.script.ScriptMapSnapshot
import com.morgana.domain.script.ScriptNpcSnapshot
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** A script reads `player.variables` and writes them with `world.set_variable` (what a game's own HUD shows). */
class PlayerVariableScriptTest {
    private object View : ScriptWorldView {
        override val currentTick = 0L
        override fun random(min: Int, max: Int) = min
        override fun getPlayer(playerId: String): ScriptPlayerSnapshot? = null
        override fun getNpc(mapId: Int, instanceId: String): ScriptNpcSnapshot? = null
        override fun getMap(mapId: Int): ScriptMapSnapshot? = null
        override fun getItem(itemId: Int): ItemDefinition? = null
        override fun getSpell(spellId: Int): SpellDefinition? = null
        override fun getEntitiesInRange(mapId: Int, x: Int, y: Int, radius: Int): List<ScriptEntitySnapshot> = emptyList()
    }

    @Test
    fun `a command spends a variable the player carries`() {
        val runtime = LuakScriptRuntime()
        val script = """
            register.command("fire", "test", 0, function(player, args, world)
              local ammo = player.variables.ammo or 0
              world.set_variable(player.id, "ammo", ammo - 1)
              return "had " .. ammo
            end)
        """
        assertTrue(runtime.loadModule("ammo_test", script, View) is ScriptCompilationResult.Success)
        val player = ScriptPlayerSnapshot(
            id = "p", name = "P", mapId = 1, x = 1, y = 1, level = 1, attributes = emptyMap(), vitals = emptyMap(),
            accessLevel = 0, variables = mapOf("ammo" to 6)
        )
        val result = runtime.registry.getCommand("fire")!!.handler(player, emptyList(), View)
        assertEquals("had 6", result.feedbackMessage)
        assertEquals(listOf<ScriptEffect>(ScriptEffect.SetPlayerVariable("p", "ammo", 5)), result.effects)
    }

    @Test
    fun `a command sets and clears the player's next run seed`() {
        val runtime = LuakScriptRuntime()
        val script = """
            register.command("addr", "test", 0, function(player, args, world)
              world.set_run_seed(player.id, 2147483646)
              world.set_run_seed(player.id, 0)
              return true
            end)
        """
        assertTrue(runtime.loadModule("seed_test", script, View) is ScriptCompilationResult.Success)
        val player = ScriptPlayerSnapshot(
            id = "p", name = "P", mapId = 1, x = 1, y = 1, level = 1, attributes = emptyMap(), vitals = emptyMap(), accessLevel = 0
        )
        val result = runtime.registry.getCommand("addr")!!.handler(player, emptyList(), View)
        assertEquals(listOf<ScriptEffect>(ScriptEffect.SetRunSeed("p", 2147483646L), ScriptEffect.SetRunSeed("p", 0L)), result.effects)
    }

    @Test
    fun `world send_mail sends a letter, with one item when only an item id is given`() {
        val runtime = LuakScriptRuntime()
        val script = """
            register.command("post", "test", 0, function(player, args, world)
              world.send_mail(player.id, "Archivist", "Hello", "Body")
              world.send_mail(player.id, "Archivist", "Gift", "Body", 42)
              world.send_mail(player.id, "Archivist", "Gifts", "Body", 42, 5)
              return true
            end)
        """
        assertTrue(runtime.loadModule("mail_test", script, View) is ScriptCompilationResult.Success)
        val player = ScriptPlayerSnapshot(id = "p", name = "P", mapId = 1, x = 1, y = 1, level = 1, attributes = emptyMap(), vitals = emptyMap(), accessLevel = 0)
        assertEquals(
            listOf<ScriptEffect>(
                ScriptEffect.SendMail("p", "Archivist", "Hello", "Body", 0, 0),
                ScriptEffect.SendMail("p", "Archivist", "Gift", "Body", 42, 1),
                ScriptEffect.SendMail("p", "Archivist", "Gifts", "Body", 42, 5)
            ),
            runtime.registry.getCommand("post")!!.handler(player, emptyList(), View).effects
        )
    }
}
