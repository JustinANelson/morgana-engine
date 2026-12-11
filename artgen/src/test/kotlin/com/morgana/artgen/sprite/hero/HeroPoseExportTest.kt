package com.morgana.artgen.sprite.hero

import com.morgana.artgen.spec.JsonParser
import com.morgana.artgen.spec.JsonValue
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test

class HeroPoseExportTest {
    private val look = HeroLook(name = "test", build = HeroBuild.SLIM, attack = AttackStyle.TWIN)

    @Test
    fun `joints land on the drawn figure`() {
        val cell = HeroRenderer.frame(look, HeroFacing.S, HeroState.IDLE, 0, 2, cellW = 64, cellH = 64)
        val j = HeroPoseExport.joints(look, HeroFacing.S, HeroState.IDLE, 0, 2, 64, 64)
        assertEquals(HeroPoseExport.JOINTS.toSet(), j.keys)
        for (name in listOf("hip", "chest", "knee0", "knee1", "ankle0", "ankle1", "hand0", "hand1")) {
            val (x, y) = j.getValue(name).let { it[0].toInt() to it[1].toInt() }
            var near = false
            for (dy in -2..2) for (dx in -2..2) {
                val px = x + dx; val py = y + dy
                if (px in 0 until 64 && py in 0 until 64 && (cell.pixels[py * 64 + px] and 0xFF) != 0) near = true
            }
            assertTrue(near, "$name at ($x, $y) is not on the figure")
        }
        // feet near the ground line, head above the hips
        assertTrue(j.getValue("ankle0")[1] > 54f && j.getValue("head")[1] < j.getValue("hip")[1])
    }

    @Test
    fun `the walk moves the feet and the json lists every frame`() {
        val a = HeroPoseExport.joints(look, HeroFacing.W, HeroState.WALK, 0, 4, 64, 64).getValue("ankle0")
        val b = HeroPoseExport.joints(look, HeroFacing.W, HeroState.WALK, 2, 4, 64, 64).getValue("ankle0")
        assertTrue(kotlin.math.abs(a[0] - b[0]) > 2f, "a stride moves the foot across the screen")

        val root = JsonParser(HeroPoseExport.json(look, HeroSheetSpec.DEFAULT_FRAMES, 64, 64)).parse() as JsonValue.Obj
        val rows = root.entries.getValue("rows") as JsonValue.Obj
        assertEquals(setOf("down", "left", "right", "up"), rows.entries.keys)
        val down = rows.entries.getValue("down") as JsonValue.Obj
        val total = HeroState.entries.sumOf { (down.entries.getValue(it.key) as JsonValue.Arr).items.size }
        assertEquals(23, total)
    }
}
