package com.morgana.domain

import com.morgana.domain.game.GameDefinitionValidator
import com.morgana.domain.game.MorganaClassic
import com.morgana.domain.game.WorldObjectKind
import com.morgana.domain.game.WorldObjectKindLook
import com.morgana.domain.game.WorldObjectsDefinition
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

/** A world object kind's extra sprites (`looks`), picked by the object's data (`look`, `lookAt`). */
class WorldObjectLooksTest {
    @Test
    fun `the look shown follows look and then lookAt by tick`() {
        assertEquals("", WorldObjectKind.lookIdAt(emptyMap(), 100))
        val data = mapOf("look" to "working", "lookAt" to "500:ready")
        assertEquals("working", WorldObjectKind.lookIdAt(data, 499))
        assertEquals("ready", WorldObjectKind.lookIdAt(data, 500))
        // Out of order and malformed entries: the latest tick at or before now wins; bad ones are skipped.
        val messy = mapOf("lookAt" to "900:hidden, 300:ready,bad,:x,abc:y")
        assertEquals("", WorldObjectKind.lookIdAt(messy, 299))
        assertEquals("ready", WorldObjectKind.lookIdAt(messy, 400))
        assertEquals("hidden", WorldObjectKind.lookIdAt(messy, 900))
    }

    @Test
    fun `the validator checks look ids and sprites`() {
        val kind = WorldObjectKind(
            id = "jar",
            spriteTilesetId = 7,
            looks = listOf(
                WorldObjectKindLook("working", 7, 1),
                WorldObjectKindLook("working", 7, 2),
                WorldObjectKindLook("Bad Id", 7, 3),
                WorldObjectKindLook("ready", -1, 0)
            )
        )
        val definition = MorganaClassic.definition.copy(worldObjects = WorldObjectsDefinition(kinds = listOf(kind)))
        val issues = GameDefinitionValidator.validate(definition).map { it.pointer to it.message }
        assertTrue(issues.any { it.first == "/worldObjects/kinds/0/looks/1/id" && "used twice" in it.second }, issues.toString())
        assertTrue(issues.any { it.first == "/worldObjects/kinds/0/looks/2/id" }, issues.toString())
        assertTrue(issues.any { it.first == "/worldObjects/kinds/0/looks/3" }, issues.toString())
        assertEquals(3, issues.count { it.first.startsWith("/worldObjects/kinds/0/looks") }, issues.toString())

        val fine = kind.copy(looks = listOf(WorldObjectKindLook("working", 7, 1), WorldObjectKindLook("ready", 7, 2)))
        val clean = GameDefinitionValidator.validate(MorganaClassic.definition.copy(worldObjects = WorldObjectsDefinition(kinds = listOf(fine))))
        assertTrue(clean.none { it.pointer.startsWith("/worldObjects") }, clean.toString())
        assertEquals(fine.looks[1], fine.look("ready"))
    }
}
