package com.morgana.server.tools

import com.morgana.persistence.GameScaffolder
import com.morgana.persistence.WorldContentRepository
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Files
import java.nio.file.Path

class MapPatchCommandTest {
    @Test
    fun `offline map patch previews, applies, writes an undo patch that reverts, and the lint passes`(@TempDir tmp: Path) {
        GameScaffolder.scaffold(tmp, "Offline Patch")
        val data = tmp.resolve("data")
        val before = WorldContentRepository(data).maps.findById(1)!!
        val patch = tmp.resolve("patch.json")
        Files.writeString(patch, """{"ops":[{"_type":"put_region","mapId":1,"region":{"id":"square","x":1,"y":1,"width":3,"height":3}}]}""")

        assertEquals(0, mapPatchCommand(tmp, patch, apply = false, undoOut = null))
        assertEquals(before, WorldContentRepository(data).maps.findById(1))
        assertEquals(0, mapPatchCommand(tmp, patch, apply = true, undoOut = null))
        assertEquals("square", WorldContentRepository(data).maps.findById(1)!!.regions.single().id)
        val undo = tmp.resolve("patch.undo.json")
        assertTrue(Files.exists(undo))
        assertEquals(0, mapPatchCommand(tmp, undo, apply = true, undoOut = tmp.resolve("redo.json").toString()))
        assertEquals(before.regions, WorldContentRepository(data).maps.findById(1)!!.regions)
        assertEquals(0, playabilityCommand(listOf(tmp), asJson = false, showInfo = true))
        Files.writeString(patch, """{"ops":[{"_type":"paint","mapId":42,"x":0,"y":0,"tile":{}}]}""")
        assertEquals(1, mapPatchCommand(tmp, patch, apply = true, undoOut = null))
    }
}
