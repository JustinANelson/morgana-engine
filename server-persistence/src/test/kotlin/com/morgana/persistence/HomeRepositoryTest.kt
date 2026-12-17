package com.morgana.persistence

import com.morgana.domain.entity.HomeAccessPolicy
import com.morgana.domain.entity.HomeObjectRecord
import com.morgana.domain.entity.OwnedHome
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Path

class HomeRepositoryTest {
    @Test
    fun `saves and loads owned homes atomically`(@TempDir dir: Path) {
        val repo = HomeRepository(dir.resolve("homes"))
        val alice = OwnedHome(
            ownerId = "char-1",
            tier = 2,
            access = HomeAccessPolicy.FRIENDS,
            invitedIds = setOf("char-2"),
            objects = listOf(HomeObjectRecord(kind = "furn_bed", tileX = 2, tileY = 3, data = mapOf("look" to "oak")))
        )
        val bob = OwnedHome(ownerId = "char-2", tier = 1, access = HomeAccessPolicy.PUBLIC)

        repo.save(alice)
        repo.save(bob)

        val problems = mutableListOf<String>()
        val loaded = repo.loadAll { problems += it }.associateBy { it.ownerId }
        assertEquals(emptyList<String>(), problems)
        assertEquals(alice, loaded["char-1"])
        assertEquals(bob, loaded["char-2"])
    }
}
