package com.morgana.server.admin

import com.morgana.persistence.GameScaffolder
import com.morgana.persistence.MorganaDataStore
import com.morgana.server.MorganaWorldCoordinator
import com.morgana.server.OwnerPolicy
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
}
