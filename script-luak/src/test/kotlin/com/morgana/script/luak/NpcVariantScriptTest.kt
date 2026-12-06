package com.morgana.script.luak

import com.morgana.domain.content.SpellDefinition
import com.morgana.domain.stats.VitalState
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.script.ScriptCompilationResult
import com.morgana.domain.script.ScriptEntitySnapshot
import com.morgana.domain.script.ScriptMapSnapshot
import com.morgana.domain.script.ScriptNpcSnapshot
import com.morgana.domain.script.ScriptPlayerSnapshot
import com.morgana.domain.script.ScriptWorldView
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** A script tells an elite or corrupted monster from a plain one by `npc.variant` (nil for a plain monster). */
class NpcVariantScriptTest {
    private fun npc(id: String, variant: String?) = ScriptNpcSnapshot(
        instanceId = id, npcId = 10, name = "Rat", mapId = 3, x = 1, y = 1,
        vitals = mapOf("hp" to VitalState(5, 20)), isAlive = true, variant = variant
    )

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
    fun `npcs_on_map carries each monster's variant`() {
        val view = object : ScriptWorldView by View {
            override fun npcsOnMap(mapId: Int) = listOf(npc("a", null), npc("b", "corrupted"))
        }
        val runtime = LuakScriptRuntime()
        val script = """
            register.command("scan", "test", 0, function(player, args, world)
              local out = {}
              for _, n in ipairs(world.npcs_on_map(3)) do out[#out + 1] = n.instance_id .. "=" .. tostring(n.variant) end
              return table.concat(out, ",")
            end)
        """
        assertTrue(runtime.loadModule("variant_test", script, view) is ScriptCompilationResult.Success)
        val player = ScriptPlayerSnapshot(id = "p", name = "P", mapId = 3, x = 1, y = 1, level = 1, attributes = emptyMap(), vitals = emptyMap(), accessLevel = 0)
        assertEquals("a=nil,b=corrupted", runtime.registry.getCommand("scan")!!.handler(player, emptyList(), view).feedbackMessage)
    }
}
