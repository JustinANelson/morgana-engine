package com.morgana.server.admin

import com.morgana.persistence.GameScaffolder
import com.morgana.persistence.MorganaDataStore
import com.morgana.server.MorganaWorldCoordinator
import com.morgana.server.OwnerPolicy
import com.morgana.server.adminInspectMap
import com.morgana.server.adminMapPatch
import com.morgana.server.adminMapPatchUndo
import com.morgana.server.adminPlayability
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNotNull
import org.junit.jupiter.api.Assertions.assertNull
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Path

/** Live `inspect_map` summary (roadmap M6) and playability lint (M5) on a scaffolded game. */
class AdminMapSummaryTest {
    @Test
    fun `inspect map carries a summary with ascii only when asked, and the live lint runs`(@TempDir tmp: Path) {
        GameScaffolder.scaffold(tmp, "Summary Test")
        val coordinator = MorganaWorldCoordinator(MorganaDataStore(tmp), ownerPolicy = OwnerPolicy(tmp) { null })
        val mapId = 1
        assertNull(coordinator.adminInspectMap(mapId)!!.summary)
        val plain = coordinator.adminInspectMap(mapId, summary = true)!!.summary
        assertNotNull(plain)
        assertTrue(plain!!.ascii.isEmpty())
        assertTrue(plain.landmarks.any { it.kind == "class_start" }, plain.landmarks.toString())
        val pictured = coordinator.adminInspectMap(mapId, summary = true, ascii = true)!!.summary!!
        assertEquals(pictured.height, pictured.ascii.size)
        assertTrue(coordinator.adminPlayability().ok)
    }

    @Test
    fun `map patches preview, apply, refuse a new playability error, and undo newest first`(@TempDir tmp: Path) {
        GameScaffolder.scaffold(tmp, "Patch Test")
        val store = MorganaDataStore(tmp)
        val coordinator = MorganaWorldCoordinator(store, ownerPolicy = OwnerPolicy(tmp) { null })
        val original = store.world.maps.findById(1)!!
        val paint = """{"description":"stone","ops":[{"_type":"paint","mapId":1,"x":2,"y":2,"w":2,"h":1,"layer":"MASK_1","tile":{"tilesetId":1,"srcTileX":4,"srcTileY":0}}]}"""

        val preview = coordinator.adminMapPatch(paint, dryRun = true, actor = "test")
        assertTrue(preview.ok && !preview.applied, preview.message)
        assertEquals(2, preview.changed.single().changedTiles)
        assertTrue(preview.preview.isNotEmpty())
        assertEquals(original, store.world.maps.findById(1))

        val applied = coordinator.adminMapPatch(paint, dryRun = false, actor = "test")
        assertTrue(applied.applied, applied.message)
        assertTrue(applied.undoId.isNotBlank())
        assertEquals(4, store.world.maps.findById(1)!!.getCell(2, 2)!!.layers[com.morgana.domain.map.MapLayer.MASK_1]!!.srcTileX)

        val wall = """{"ops":[{"_type":"set_attribute","mapId":1,"x":0,"y":0,"w":256,"h":256,"attribute":{"_type":"blocked"}}]}"""
        val refused = coordinator.adminMapPatch(wall, dryRun = false, actor = "test")
        assertTrue(!refused.ok && !refused.applied)
        assertTrue(refused.newIssues.any { it.code == "start_blocked" }, refused.newIssues.toString())

        assertTrue(!coordinator.adminMapPatchUndo("patch-999", dryRun = false, actor = "test").applied)
        val undone = coordinator.adminMapPatchUndo(applied.undoId, dryRun = false, actor = "test")
        assertTrue(undone.applied, undone.message)
        assertEquals(original.cells, store.world.maps.findById(1)!!.cells)
        assertTrue(!coordinator.adminMapPatchUndo(applied.undoId, dryRun = false, actor = "test").applied)
        assertTrue(!coordinator.adminMapPatch("{not json", dryRun = true, actor = "test").ok)
    }
}
