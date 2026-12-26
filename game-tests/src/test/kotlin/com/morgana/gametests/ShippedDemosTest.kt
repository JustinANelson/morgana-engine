package com.morgana.gametests

import com.morgana.domain.entity.CharacterState
import com.morgana.domain.spatial.Direction
import com.morgana.domain.spatial.WorldPosition
import com.morgana.domain.validation.ContentValidator
import com.morgana.persistence.ContentLoader
import com.morgana.persistence.GameDefinitionLoader
import com.morgana.persistence.MorganaDataStore
import com.morgana.script.luak.LuakScriptValidator
import com.morgana.script.luak.ScriptValidationResult
import com.morgana.server.MorganaWorldCoordinator
import com.morgana.server.OwnerPolicy
import com.morgana.server.PacketLimitSettings
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.io.TempDir
import java.nio.file.Files
import java.nio.file.Path
import kotlin.io.path.exists

/**
 * Smoke and invariant tests for the shipped `games/blank` starter template, plus the external showcase games
 * from `JustinANelson/morgana-games` when checked out as a sibling folder (`../morgana-games/<id>`).
 * Always operates on a temporary copy so source game folders are never modified.
 */
class ShippedDemosTest {

    private fun gamePath(id: String): Path? =
        listOf(
            Path.of("games/$id"),
            Path.of("../games/$id"),
            Path.of("../morgana-games/$id"),
            Path.of("../../morgana-games/$id")
        ).firstOrNull { it.exists() }

    private fun copyGame(srcRoot: Path, to: Path): Path {
        Files.walk(srcRoot).use { paths ->
            paths.forEach { src ->
                val rel = srcRoot.relativize(src).toString()
                val dst = if (rel.isEmpty()) to else to.resolve(rel)
                if (Files.isDirectory(src)) Files.createDirectories(dst) else Files.copy(src, dst)
            }
        }
        return to
    }

    private fun verifyBootAndScripts(id: String, srcRoot: Path, tmp: Path): MorganaWorldCoordinator {
        val dir = copyGame(srcRoot, tmp.resolve(id))
        val game = GameDefinitionLoader.load(dir)
        val loaded = ContentLoader.load(dir.resolve("data"))
        val report = ContentValidator.validate(loaded.catalog, game.game.definition)
        assertEquals(
            emptyList<String>(),
            report.errors.map { "${it.collection}/${it.id}: ${it.message}" },
            "$id content validation errors"
        )

        val scriptsDir = dir.resolve("scripts")
        if (Files.isDirectory(scriptsDir)) {
            val luaFiles = Files.walk(scriptsDir).use { s ->
                s.filter { Files.isRegularFile(it) && it.toString().endsWith(".lua") }.toList()
            }
            val scriptErrors = luaFiles.mapNotNull { f ->
                when (val res = LuakScriptValidator.validate(f.fileName.toString(), Files.readString(f))) {
                    is ScriptValidationResult.Valid -> null
                    is ScriptValidationResult.Invalid -> "${f.fileName}:${res.line ?: "?"}: ${res.message}"
                }
            }
            assertEquals(emptyList<String>(), scriptErrors, "$id Lua script errors")
        }

        val store = MorganaDataStore(dir)
        val coordinator = MorganaWorldCoordinator(
            store,
            ownerPolicy = OwnerPolicy(dir) { null },
            packetLimits = PacketLimitSettings(enabled = false)
        )
        val sim = coordinator.simulation
        val firstClass = sim.classes.values.minByOrNull { it.id }
            ?: error("$id must define at least one class")
        val startMapId = firstClass.startMapId
        assertTrue(startMapId in sim.maps, "$id class ${firstClass.id} start map $startMapId must exist")
        sim.spawnOrUpdatePlayer(
            CharacterState(
                id = "smoke-hero",
                accountId = "smoke-acc",
                name = "SmokeHero",
                classId = firstClass.id,
                level = 1,
                position = WorldPosition.fromTile(startMapId, firstClass.startX, firstClass.startY, Direction.DOWN)
            )
        )
        repeat(20) { sim.stepTick() }
        return coordinator
    }

    @Test
    fun `blank starter template validates and ticks cleanly`(@TempDir tmp: Path) {
        val dir = requireNotNull(gamePath("blank")) { "games/blank must exist in morgana-engine" }
        val coord = verifyBootAndScripts("blank", dir, tmp)
        assertTrue(coord.simulation.maps.isNotEmpty())
    }

    @Test
    fun `morgana-farms validates, ticks, and has farming, clock, and villagers`(@TempDir tmp: Path) {
        val dir = gamePath("morgana-farms")
        assumeTrue(dir != null, "Skipping: sibling morgana-games checkout not present")
        val coord = verifyBootAndScripts("morgana-farms", dir!!, tmp)
        val sim = coord.simulation
        val def = sim.game.definition
        assertTrue(def.farming != null, "morgana-farms should configure farming rules")
        assertTrue(def.clock != null, "morgana-farms should configure a world clock")
        assertTrue(sim.maps.size >= 4, "morgana-farms should have multiple maps, got ${sim.maps.size}")
        assertTrue(sim.npcs.isNotEmpty(), "morgana-farms should define villagers/NPCs")
    }

    @Test
    fun `morgana-scrimmage validates, ticks at 30 TPS, and uses twin-stick action combat`(@TempDir tmp: Path) {
        val dir = gamePath("morgana-scrimmage")
        assumeTrue(dir != null, "Skipping: sibling morgana-games checkout not present")
        val coord = verifyBootAndScripts("morgana-scrimmage", dir!!, tmp)
        val sim = coord.simulation
        val def = sim.game.definition
        assertEquals(30, def.simulation?.tickRateHz, "morgana-scrimmage should run at 30 TPS")
        assertTrue(def.ui?.twinStickAim == true, "morgana-scrimmage should enable twin-stick aiming")
        assertEquals("action", def.combat.module, "morgana-scrimmage should use action combat")
        assertTrue(sim.weaponSets.isNotEmpty(), "morgana-scrimmage should define weapon sets")
    }

    @Test
    fun `project-fragment validates, ticks, and has action combat and instanced dungeon maps`(@TempDir tmp: Path) {
        val dir = gamePath("project-fragment")
        assumeTrue(dir != null, "Skipping: sibling morgana-games checkout not present")
        val coord = verifyBootAndScripts("project-fragment", dir!!, tmp)
        val sim = coord.simulation
        val def = sim.game.definition
        assertEquals("action", def.combat.module, "project-fragment should use action combat")
        assertTrue(sim.maps.values.any { it.generator != null }, "project-fragment should have generated floor maps")
        assertTrue(sim.actionSkills.isNotEmpty(), "project-fragment should define action skills")
        assertTrue(sim.weaponSets.isNotEmpty(), "project-fragment should define weapon sets")
    }
}
