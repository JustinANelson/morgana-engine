package com.morgana.client.ui

import com.morgana.client.ui.HudMenuModel.Category
import com.morgana.client.ui.HudMenuModel.Context
import com.morgana.client.ui.HudMenuModel.Destination
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertFalse
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class HudMenuModelTest {
    @Test
    fun `a bare game still offers character inventory quests and settings`() {
        val all = HudMenuModel.sections(Context(spells = false)).flatMap { it.destinations }
        assertEquals(
            listOf(Destination.CHARACTER, Destination.INVENTORY, Destination.QUESTS, Destination.SETTINGS),
            all
        )
    }

    @Test
    fun `headings with nothing under them are left out and the order is fixed`() {
        val sections = HudMenuModel.sections(Context(friends = true, minimap = true))
        assertEquals(
            listOf(Category.CHARACTER, Category.JOURNAL, Category.WORLD, Category.SOCIAL, Category.SYSTEM),
            sections.map { it.category }
        )
        val none = HudMenuModel.sections(Context(spells = false)).map { it.category }
        assertFalse(Category.WORLD in none)
        assertFalse(Category.SOCIAL in none)
    }

    @Test
    fun `the ignore list is reached through friends and staff tools only show to staff`() {
        assertTrue(HudMenuModel.available(Destination.FRIENDS, Context(ignore = true)))
        assertFalse(HudMenuModel.available(Destination.FRIENDS, Context()))
        assertFalse(HudMenuModel.available(Destination.ADMIN, Context()))
        assertTrue(HudMenuModel.available(Destination.ADMIN, Context(staff = true)))
    }

    @Test
    fun `every destination sits under the heading it declares`() {
        val everything = Context(true, true, true, true, true, true, true, true, true, true, true, true, true, true, true, true)
        val shown = HudMenuModel.sections(everything)
        assertEquals(Destination.entries.toSet(), shown.flatMap { it.destinations }.toSet())
        shown.forEach { s -> assertTrue(s.destinations.all { it.category == s.category }) }
    }
}
