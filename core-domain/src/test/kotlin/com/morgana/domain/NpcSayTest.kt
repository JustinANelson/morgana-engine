package com.morgana.domain

import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.entity.MapNpcInstance
import com.morgana.domain.game.CompiledGame
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.script.ScriptCapability
import com.morgana.domain.script.ScriptEffect
import com.morgana.domain.sim.SeededRandomSource
import com.morgana.domain.sim.WorldSimulation
import com.morgana.domain.sim.WorldSimulationEvent
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** `world.npc_say`: an NPC speaks in map chat, under its own name, with a bubble over it. */
class NpcSayTest {
    private fun sim(): WorldSimulation {
        val s = WorldSimulation(SeededRandomSource(3L), game = CompiledGame.compile(MorganaClassic.definition))
        s.registerMap(MapDefinition(id = 1, name = "Plaza", width = 12, height = 8))
        s.npcs[7] = NpcDefinition(id = 7, name = "Wren", behavior = NpcBehavior.PASSIVE)
        s.mapNpcs[1] = mutableListOf(MapNpcInstance("n7", 0, 7, 1, 3, 4, 3, 4))
        return s
    }

    @Test
    fun `an npc line is map chat from the npc, with a bubble`() {
        val events = sim().applyScriptEffect(ScriptEffect.NpcSay(1, "n7", "  anyone up for a gate?  ", "#A7F3D0"))
        val chat = events.filterIsInstance<WorldSimulationEvent.ChatEmitted>().single()
        assertEquals("MAP", chat.channel)
        assertEquals(1, chat.mapId)
        assertEquals("n7", chat.senderId, "the bubble goes over the npc")
        assertEquals("Wren", chat.senderName)
        assertEquals("anyone up for a gate?", chat.message)
        assertTrue(chat.showOverheadBubble)
        assertEquals("#A7F3D0", chat.colorHex)
        assertEquals(null, chat.targetCharacterId)
    }

    @Test
    fun `an unknown npc, another map or an empty line says nothing, and long lines are cut`() {
        val s = sim()
        assertTrue(s.applyScriptEffect(ScriptEffect.NpcSay(1, "nobody", "hi")).isEmpty())
        assertTrue(s.applyScriptEffect(ScriptEffect.NpcSay(2, "n7", "hi")).isEmpty())
        assertTrue(s.applyScriptEffect(ScriptEffect.NpcSay(1, "n7", "   ")).isEmpty())
        val long = s.applyScriptEffect(ScriptEffect.NpcSay(1, "n7", "x".repeat(500)))
            .filterIsInstance<WorldSimulationEvent.ChatEmitted>().single()
        assertEquals(ScriptEffect.NpcSay.MAX_NPC_SAY, long.message.length)
    }

    @Test
    fun `npc speech needs the message capability`() {
        assertEquals(ScriptCapability.MESSAGE, ScriptCapability.requiredCapability(ScriptEffect.NpcSay(1, "n7", "hi")))
    }
}
