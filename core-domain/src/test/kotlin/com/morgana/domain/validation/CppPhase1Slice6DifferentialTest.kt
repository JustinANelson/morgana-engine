package com.morgana.domain.validation

import com.morgana.domain.combat.ActionCombatRules
import com.morgana.domain.content.ActionSkillDefinition
import com.morgana.domain.content.ClassDefinition
import com.morgana.domain.content.ComboEdge
import com.morgana.domain.content.ComboEntry
import com.morgana.domain.content.HitboxShape
import com.morgana.domain.content.SkillHitbox
import com.morgana.domain.content.WeaponSetDefinition
import com.morgana.domain.game.BlankGame
import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test
import java.nio.charset.StandardCharsets
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.Paths

/**
 * Live differential parity test comparing Phase 1 Slice 6 C++20 `ActionCombatRules`, `ContentValidator`,
 * `ContentSalvage`, and `PlayabilityLint` against Kotlin.
 */
class CppPhase1Slice6DifferentialTest {

    private fun findOracleBinary(): Path? {
        val repoRoot = Paths.get("..").toAbsolutePath().normalize()
        return listOf(
            repoRoot.resolve("build/cpp/tests/cpp/morgana_diff_oracle.exe"),
            repoRoot.resolve("build/cpp/tests/cpp/morgana_diff_oracle"),
            repoRoot.resolve("build/cpp/tests/cpp/Release/morgana_diff_oracle.exe"),
        ).firstOrNull { Files.isRegularFile(it) }
    }

    private fun runOracle(binary: Path, payload: String): String {
        val proc = ProcessBuilder(binary.toString()).redirectErrorStream(false).start()
        proc.outputStream.use { it.write(payload.toByteArray(StandardCharsets.UTF_8)) }
        val stdout = proc.inputStream.readBytes().toString(StandardCharsets.UTF_8).trim()
        val stderr = proc.errorStream.readBytes().toString(StandardCharsets.UTF_8).trim()
        assertEquals(0, proc.waitFor(), "morgana_diff_oracle exited non-zero: $stderr")
        return stdout
    }

    private fun openMap(id: Int, w: Int, h: Int): MapDefinition =
        MapDefinition(id = id, name = "Map $id", width = w, height = h, tileSize = 32, cells = List(w * h) { MapCell() })

    private fun mapJson(m: MapDefinition): String {
        val cells = m.cells.joinToString(",", "[", "]") { cell ->
            val attr = when (val a = cell.attribute) {
                is TileAttribute.Blocked -> """{"_type":"blocked"}"""
                is TileAttribute.Warp -> """{"_type":"warp","targetMapId":${a.targetMapId},"targetX":${a.targetX},"targetY":${a.targetY}}"""
                else -> """{"_type":"none"}"""
            }
            val extras = cell.extraAttributes.joinToString(",", "[", "]") { a ->
                when (a) {
                    is TileAttribute.Blocked -> """{"_type":"blocked"}"""
                    else -> """{"_type":"none"}"""
                }
            }
            """{"attribute":$attr,"extraAttributes":$extras}"""
        }
        return """{"id":${m.id},"name":"${m.name}","width":${m.width},"height":${m.height},"tileSize":${m.tileSize},"ambientLightHex":"${m.ambientLightHex}","cells":$cells}"""
    }

    @Test
    fun `ActionCombatRules, ContentValidator, ContentSalvage, and PlayabilityLint match Kotlin`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        // 1. ActionCombatRules
        val arcHb = SkillHitbox(fromTick = 0, toTick = 5, shape = HitboxShape.ARC, radiusPixels = 40, arcDegrees = 90)
        val rectHb = SkillHitbox(fromTick = 0, toTick = 5, shape = HitboxShape.RECT, lengthPixels = 50, widthPixels = 20)
        val tokens = listOf("BACK+SHIFT+LMB", "LMB", "FORWARD+RMB")
        val dirs = listOf(1.0 to 0.0, 0.0 to -1.0, -1.0 to 1.0)
        val expectedShapes = listOf(
            listOf(arcHb, 30.0, 0.0),
            listOf(arcHb, -30.0, 0.0),
            listOf(rectHb, 40.0, 10.0),
            listOf(rectHb, 40.0, 30.0)
        ).joinToString(",", "[", "]") { arr ->
            val hb = arr[0] as SkillHitbox
            val tx = arr[1] as Double
            val ty = arr[2] as Double
            "{\"inShape\":${ActionCombatRules.inShape(hb, 0.0, 0.0, 1.0, 0.0, tx, ty)},\"reachTiles\":${ActionCombatRules.reachTiles(hb, 32)}}"
        }
        val expectedFallbacks = tokens.joinToString(",", "[", "]") { tok ->
            ActionCombatRules.tokenFallbacks(tok).joinToString(",", "[", "]") { "\"$it\"" }
        }
        val expectedDirs = dirs.joinToString(",", "[", "]") { (fx, fy) ->
            "\"${ActionCombatRules.nearestDirection(fx, fy).name}\""
        }

        // 2. ContentValidator
        val m1 = openMap(1, 5, 5).copy(
            ambientLightHex = "BAD",
            cells = openMap(1, 5, 5).cells.mapIndexed { idx, c ->
                if (idx == 0) c.copy(attribute = TileAttribute.Blocked, extraAttributes = listOf(TileAttribute.Blocked)) else c
            }
        )
        val s1 = ActionSkillDefinition(id = 1, name = "A", startupTicks = 1, activeTicks = 2, recoveryTicks = 1)
        val s2 = ActionSkillDefinition(id = 2, name = "B", startupTicks = 1, activeTicks = 2, recoveryTicks = 1)
        val s3 = ActionSkillDefinition(id = 3, name = "C", startupTicks = 1, activeTicks = 2, recoveryTicks = 1)
        val ws = WeaponSetDefinition(
            id = 1, name = "Loop", skillIds = listOf(1, 2, 3),
            entries = listOf(ComboEntry("LMB", 1)),
            edges = listOf(ComboEdge(1, "LMB", 2, 5, false), ComboEdge(2, "LMB", 1, 5, false))
        )
        val valCat = ContentCatalog(
            maps = mapOf(1 to m1),
            actionSkills = mapOf(1 to s1, 2 to s2, 3 to s3),
            weaponSets = mapOf(1 to ws)
        )
        val expectedValidate = ContentValidator.validate(valCat, BlankGame.definition).issues
            .map { "${it.severity.name}|${it.collection.name}|${it.id}|${it.pointer}|${it.code}" }
            .sorted()
            .joinToString(",", "[", "]") { "\"$it\"" }

        // 3. ContentSalvage
        val live = ContentCatalog(maps = mapOf(1 to openMap(1, 5, 5)))
        val incoming = ContentCatalog(
            maps = mapOf(
                1 to openMap(1, 5, 5).copy(ambientLightHex = "BAD"),
                2 to openMap(2, 5, 5).copy(name = ""),
                3 to openMap(3, 5, 5)
            )
        )
        val salv = ContentSalvage.salvage(incoming, emptyList(), live, BlankGame.definition)
        val expectedSalvRej = salv.rejected.joinToString(",", "[", "]") {
            "\"${it.collection.name}|${it.id}|${if (it.keptPrevious) "kept" else "dropped"}\""
        }

        // 4. PlayabilityLint
        val pm1Cells = MutableList(25) { MapCell() }
        for (x in 0 until 5) {
            pm1Cells[0 * 5 + x] = MapCell(attribute = TileAttribute.Blocked)
            for (y in 2 until 5) pm1Cells[y * 5 + x] = MapCell(attribute = TileAttribute.Blocked)
        }
        pm1Cells[1 * 5 + 4] = MapCell(attribute = TileAttribute.Warp(2, 0, 0))
        val pm1 = openMap(1, 5, 5).copy(cells = pm1Cells)
        val pm2Cells = MutableList(25) { MapCell() }
        pm2Cells[1] = MapCell(attribute = TileAttribute.Blocked)
        pm2Cells[5] = MapCell(attribute = TileAttribute.Blocked)
        val pm2 = openMap(2, 5, 5).copy(cells = pm2Cells)
        val pm3 = openMap(3, 5, 5)
        val cls = ClassDefinition(id = 1, name = "Hero", startMapId = 1, startX = 0, startY = 1)
        val playCat = ContentCatalog(maps = mapOf(1 to pm1, 2 to pm2, 3 to pm3), classes = mapOf(1 to cls))
        val play = PlayabilityLint.lint(playCat)
        val expectedPlayIssues = play.issues.joinToString(",", "[", "]") {
            "\"${it.severity.name}|${it.code}|${it.collection.name}|${it.id}|${it.mapId}|${it.x}|${it.y}\""
        }
        val expectedPlayStats = "{\"chokePoints\":${play.stats.chokePoints},\"maps\":${play.stats.maps}," +
            "\"obtainableItems\":${play.stats.obtainableItems},\"reachableMaps\":${play.stats.reachableMaps}," +
            "\"reachableTiles\":${play.stats.reachableTiles},\"walkableTiles\":${play.stats.walkableTiles}}"

        val req = """{"slice6":{
            "combatRules":{
              "shapes":[
                {"hb":{"shape":"ARC","radiusPixels":40,"arcDegrees":90},"cx":0,"cy":0,"fx":1,"fy":0,"tx":30,"ty":0},
                {"hb":{"shape":"ARC","radiusPixels":40,"arcDegrees":90},"cx":0,"cy":0,"fx":1,"fy":0,"tx":-30,"ty":0},
                {"hb":{"shape":"RECT","lengthPixels":50,"widthPixels":20},"cx":0,"cy":0,"fx":1,"fy":0,"tx":40,"ty":10},
                {"hb":{"shape":"RECT","lengthPixels":50,"widthPixels":20},"cx":0,"cy":0,"fx":1,"fy":0,"tx":40,"ty":30}
              ],
              "tokens":["BACK+SHIFT+LMB","LMB","FORWARD+RMB"],
              "dirs":[[1,0],[0,-1],[-1,1]]
            },
            "validate":{
              "catalog":{
                "maps":[${mapJson(m1)}],
                "actionSkills":[
                  {"id":1,"name":"A","startupTicks":1,"activeTicks":2,"recoveryTicks":1},
                  {"id":2,"name":"B","startupTicks":1,"activeTicks":2,"recoveryTicks":1},
                  {"id":3,"name":"C","startupTicks":1,"activeTicks":2,"recoveryTicks":1}
                ],
                "weaponSets":[{"id":1,"name":"Loop","skillIds":[1,2,3],"entries":[{"input":"LMB","skillId":1}],"edges":[{"fromSkillId":1,"input":"LMB","toSkillId":2,"windowTicks":5,"requiresHit":false},{"fromSkillId":2,"input":"LMB","toSkillId":1,"windowTicks":5,"requiresHit":false}]}]
              }
            },
            "salvage":{
              "live":{"maps":[${mapJson(openMap(1, 5, 5))}]},
              "incoming":{"maps":[${mapJson(openMap(1, 5, 5).copy(ambientLightHex = "BAD"))},${mapJson(openMap(2, 5, 5).copy(name = ""))},${mapJson(openMap(3, 5, 5))}]}
            },
            "playability":{
              "catalog":{
                "maps":[${mapJson(pm1)},${mapJson(pm2)},${mapJson(pm3)}],
                "classes":[{"id":1,"name":"Hero","startMapId":1,"startX":0,"startY":1}]
              }
            }
        }}""".replace("\n", "")

        val actual = runOracle(oracle!!, req)
        val expected = "{\"slice6\":{" +
            "\"combatRules\":{\"dirs\":$expectedDirs,\"fallbacks\":$expectedFallbacks,\"shapes\":$expectedShapes}," +
            "\"playability\":{\"issues\":$expectedPlayIssues,\"ok\":${play.ok},\"stats\":$expectedPlayStats}," +
            "\"salvage\":{\"applicable\":${salv.applicable},\"rejected\":$expectedSalvRej}," +
            "\"validate\":$expectedValidate}}"
        assertEquals(expected, actual)
    }
}
