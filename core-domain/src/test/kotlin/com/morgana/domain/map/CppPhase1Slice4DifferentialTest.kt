package com.morgana.domain.map

import com.morgana.domain.game.TownGateTown
import com.morgana.domain.validation.ContentCatalog
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Assumptions.assumeTrue
import org.junit.jupiter.api.Test
import java.nio.charset.StandardCharsets
import java.nio.file.Files
import java.nio.file.Path
import java.nio.file.Paths

/**
 * Live differential parity test comparing Phase 1 Slice 4 C++20 `engine-domain` `map/` against Kotlin:
 * `TileTransform`, `TileAnimation`, `InstanceScaling`, `Autotiler`, `WorldLayout`, `TownGates`,
 * `MapPatcher`, `MapSummarizer`, and `FloorGeneration` across all 4 algorithms with exact FNV-1a cell fingerprints.
 */
class CppPhase1Slice4DifferentialTest {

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

    private fun fnv1a64Hex(text: String): String {
        var hash = -0x340d631b7bdddcdbL
        for (b in text.toByteArray(StandardCharsets.UTF_8)) {
            hash = (hash xor (b.toLong() and 0xFFL)) * 0x100000001b3L
        }
        return java.lang.Long.toUnsignedString(hash, 16).padStart(16, '0')
    }

    private fun attrTypeName(a: TileAttribute): String = when (a) {
        TileAttribute.None -> "none"
        TileAttribute.Blocked -> "blocked"
        is TileAttribute.DirectionalBlock -> "dir_block"
        is TileAttribute.Warp -> "warp"
        is TileAttribute.ItemSpawn -> "item_spawn"
        TileAttribute.NpcAvoid -> "npc_avoid"
        is TileAttribute.KeyDoor -> "key_door"
        is TileAttribute.ResourceNode -> "resource_node"
        is TileAttribute.ShopTile -> "shop"
        TileAttribute.BankTile -> "bank"
        is TileAttribute.HealTrap -> "heal_trap"
        is TileAttribute.Slide -> "slide"
        is TileAttribute.LightSource -> "light_source"
        is TileAttribute.SoundEmitter -> "sound_emitter"
        is TileAttribute.ZGateway -> "z_gateway"
        is TileAttribute.ZBlock -> "z_block"
        TileAttribute.GrappleAnchor -> "grapple_anchor"
        is TileAttribute.TallGrass -> "tall_grass"
        is TileAttribute.ShallowWater -> "shallow_water"
        TileAttribute.OneWayPlatform -> "one_way_platform"
        TileAttribute.Ladder -> "ladder"
    }

    private fun fingerprintFloor(f: GeneratedFloor): String {
        val sb = StringBuilder()
        sb.append(f.entryX).append(',').append(f.entryY).append('|')
            .append(f.stairsX).append(',').append(f.stairsY).append('|')
        for (r in f.rooms) sb.append(r.x).append(',').append(r.y).append(',').append(r.width).append(',').append(r.height).append(';')
        sb.append('|')
        for (s in f.map.npcSpawns) sb.append(s.slotIndex).append(':').append(s.npcId).append('@').append(s.spawnX).append(',').append(s.spawnY).append(';')
        sb.append('|')
        for (l in f.loot) sb.append(l.itemId).append('x').append(l.amount).append('@').append(l.x).append(',').append(l.y).append(';')
        sb.append('|')
        for (c in f.map.cells) {
            sb.append(if (c.isBlocked) '1' else '0').append(attrTypeName(c.attribute)).append(':')
            for ((layer, p) in c.layers.toSortedMap()) {
                sb.append(layer.ordinal).append('=').append(p.tilesetId).append(',').append(p.srcTileX).append(',').append(p.srcTileY).append(';')
            }
            sb.append('|')
        }
        return fnv1a64Hex(sb.toString())
    }

    private fun floorTemplateJson(algo: FloorAlgorithm): String = """{
        "id":100,"name":"D","width":32,"height":24,
        "generator":{
          "width":32,"height":24,"algorithm":"${algo.name}","corridorWidth":2,
          "roomsMin":4,"roomsMax":6,"roomSizeMin":4,"roomSizeMax":7,
          "exitMapId":1,"exitX":5,"exitY":5,
          "monsters":[{"npcId":10,"weight":3},{"npcId":11,"weight":1}],
          "monstersPerRoomMin":1,"monstersPerRoomMax":2,
          "loot":[{"itemId":1,"minAmount":1,"maxAmount":3,"weight":2}],"lootMin":2,"lootMax":4,
          "features":[{"npcId":20,"weight":1}],"featuresMin":1,"featuresMax":1,"bossNpcId":99,
          "floorVariants":[{"tile":{"tilesetId":1,"srcTileX":0,"srcTileY":0},"weight":5},{"tile":{"tilesetId":1,"srcTileX":3,"srcTileY":0},"weight":2}],
          "wallSet":{"top":{"tilesetId":1,"srcTileX":0,"srcTileY":1},"topColumns":8,"face":{"tilesetId":1,"srcTileX":0,"srcTileY":7},"faceRows":2,"shadow":{"tilesetId":1,"srcTileX":5,"srcTileY":7}},
          "shrine":{"featureNpcId":20,"tile":{"tilesetId":1,"srcTileX":6,"srcTileY":7},"above":[{"tilesetId":1,"srcTileX":6,"srcTileY":6}]},
          "decorations":[{"tile":{"tilesetId":1,"srcTileX":4,"srcTileY":0},"weight":1,"standing":true}],"decorationChanceBp":1200
        }
    }""".trimIndent().replace("\n", "")

    @Test
    fun `map transform, animation, scaling, autotile, layout, town gates, patch, summary, and all 4 floor generators match Kotlin`() {
        val oracle = findOracleBinary()
        assumeTrue(oracle != null, "morgana_diff_oracle not built; skipping differential check")

        // 1. TileTransform
        val tfCases = listOf(Triple(false, false, 0), Triple(true, true, 0), Triple(true, false, 90), Triple(false, true, 270))
        val ktTf = tfCases.joinToString(",", "[", "]") { (fx, fy, r) ->
            val p = TilePlacement(flipX = fx, flipY = fy, rotation = r)
            val norm = TileTransform.normalized(p)
            val flags = TileTransform.tiledFlags(p)
            val back = TileTransform.fromTiledFlags(flags)
            "{\"backFlipX\":${back.flipX},\"backRot\":${back.rotation},\"flags\":\"$flags\",\"flipX\":${norm.flipX},\"rot\":${norm.rotation}}"
        }

        // 2. TileAnimation
        val animTimes = listOf(0L, 250L, -50L, 999L)
        val animP = TilePlacement(srcTileX = 2, srcTileY = 3, animationFrames = 4, animationSpeedMs = 100, animationFrameStep = 2)
        val ktAnim = animTimes.joinToString(",", "[", "]") { ms ->
            val (sx, sy) = TileAnimation.sourceAt(animP, ms)
            "[${TileAnimation.frameAt(animP, ms)},$sx,$sy]"
        }

        // 3. InstanceScaling
        val sc = InstanceScaling(
            levelFollowsMembers = true, percentPerDepth = 10,
            tiers = listOf(DifficultyTier("Normal", 100, 100, 100, 100, 1), DifficultyTier("Heroic", 150, 130, 125, 140, 10))
        )
        val tier = sc.tierFor(1, 12)
        val ns = sc.scaleFor(3, 12, 10, tier, 2)
        val ktSc = "{\"attack\":${ns.attackPercent},\"drop\":${ns.dropRatePercent},\"hp\":${ns.hpPercent},\"levelBonus\":${ns.levelBonus},\"tier\":$tier,\"xp\":${ns.xpPercent}}"

        // 4. Autotile (CARDINAL_16)
        val tsDef = TilesetDefinition(
            id = 1, name = "Basic",
            autotiles = listOf(AutotileDefinition(name = "path", layout = AutotileLayout.CARDINAL_16, x = 0, y = 0, columns = 4, edgesJoin = false))
        )
        val autoCells = MutableList(25) { MapCell() }
        autoCells[1 * 5 + 1] = MapCell(mapOf(MapLayer.GROUND to TilePlacement(1, 0, 0)))
        autoCells[1 * 5 + 2] = MapCell(mapOf(MapLayer.GROUND to TilePlacement(1, 0, 0)))
        autoCells[2 * 5 + 1] = MapCell(mapOf(MapLayer.GROUND to TilePlacement(1, 0, 0)))
        val autoMap = MapDefinition(id = 1, name = "Auto", width = 5, height = 5, cells = autoCells)
        val ktRetiled = Autotiler.retileAll(autoMap, TilesetCatalog(listOf(tsDef))).cells.joinToString(",", "[", "]") { c ->
            val p = c.layers[MapLayer.GROUND]
            if (p == null) "null" else "[${p.srcTileX},${p.srcTileY}]"
        }

        // 5. WorldLayout
        val wm1 = MapDefinition(id = 1, name = "West", width = 6, height = 6, worldX = 0, worldY = 0)
        val wm2Cells = MutableList(36) { MapCell() }
        wm2Cells[2 * 6 + 0] = MapCell(attribute = TileAttribute.Blocked)
        val wm2 = MapDefinition(id = 2, name = "East", width = 6, height = 6, worldX = 6, worldY = 0, cells = wm2Cells)
        val wl = WorldLayout(listOf(wm1, wm2))
        val cx = wl.crossing(wm1, 6, 3)!!
        val links = wl.linksOf(wm1)
        val ktWl = "{\"crossMap\":${cx.map.id},\"crossX\":${cx.tileX},\"crossY\":${cx.tileY},\"east\":${links.eastMapId},\"mismatches\":${wl.mismatchedBorderTiles(wm1, wm2).size},\"overlaps\":${wl.overlaps().size}}"

        // 6. TownGates
        val tm1 = MapDefinition(id = 1, name = "A", width = 5, height = 5, neighbors = MapNeighborLinks(eastMapId = 2))
        val tm2 = MapDefinition(id = 2, name = "B", width = 5, height = 5, neighbors = MapNeighborLinks(eastMapId = 3))
        val tm3 = MapDefinition(id = 3, name = "Town", width = 5, height = 5)
        val ktTown = TownGates.nearest(mapOf(1 to tm1, 2 to tm2, 3 to tm3), 1, listOf(TownGateTown("Home", 3, 2, 2)))!!.name

        // 7. MapPatch
        val pMap = MapDefinition(id = 1, name = "P", width = 6, height = 6, cells = List(36) { i ->
            if (i == 2 * 6 + 2) MapCell(attribute = TileAttribute.Blocked) else MapCell()
        })
        val patch = MapPatch(listOf(
            MapPatchOp.CarvePath(1, listOf(listOf(1, 2), listOf(4, 2)), 1, MapLayer.GROUND, TilePlacement(1, 1, 0), true),
            MapPatchOp.PlaceNpc(1, 7, 1, 1, 100)
        ), "test")
        val pRes = MapPatcher.apply(mapOf(1 to pMap), patch)
        val ktBounds = pRes.bounds.joinToString(",", "[", "]") {
            "{\"changedTiles\":${it.changedTiles},\"mapId\":${it.mapId},\"maxX\":${it.maxX},\"maxY\":${it.maxY},\"minX\":${it.minX},\"minY\":${it.minY}}"
        }

        // 8. MapSummary
        val sum = MapSummarizer.summarize(pMap, ContentCatalog(maps = mapOf(1 to pMap)), MapSummaryOptions(includeAscii = true))
        val ktAscii = sum.ascii.joinToString(",", "[", "]") { "\"$it\"" }
        val ktSum = "{\"areas\":${sum.areas.size},\"ascii\":$ktAscii,\"blocked\":${sum.blockedTiles},\"landmarks\":${sum.landmarks.size},\"open\":${sum.openTiles},\"sites\":${sum.openSites.size}}"

        // 9. All 4 FloorGeneration algorithms
        val algos = listOf(FloorAlgorithm.ROOMS_AND_CORRIDORS, FloorAlgorithm.CELLULAR_CAVES, FloorAlgorithm.BSP_DUNGEON, FloorAlgorithm.OPEN_ARENA)
        val ktFloors = algos.joinToString(",", "[", "]") { algo ->
            val g = FloorGenerator(
                width = 32, height = 24, algorithm = algo, corridorWidth = 2,
                roomsMin = 4, roomsMax = 6, roomSizeMin = 4, roomSizeMax = 7,
                exitMapId = 1, exitX = 5, exitY = 5,
                monsters = listOf(WeightedSpawn(10, 3), WeightedSpawn(11, 1)),
                monstersPerRoomMin = 1, monstersPerRoomMax = 2,
                loot = listOf(WeightedLoot(1, 1, 3, 2)), lootMin = 2, lootMax = 4,
                features = listOf(WeightedSpawn(20, 1)), featuresMin = 1, featuresMax = 1, bossNpcId = 99,
                floorVariants = listOf(WeightedTile(TilePlacement(1, 0, 0), 5), WeightedTile(TilePlacement(1, 3, 0), 2)),
                wallSet = FloorWallSet(TilePlacement(1, 0, 1), 8, TilePlacement(1, 0, 7), 2, TilePlacement(1, 5, 7)),
                shrine = FloorShrine(20, TilePlacement(1, 6, 7), listOf(TilePlacement(1, 6, 6))),
                decorations = listOf(WeightedTile(TilePlacement(1, 4, 0), 1, standing = true)), decorationChanceBp = 1200
            )
            val tmpl = MapDefinition(id = 100, name = "D", width = 32, height = 24, cells = List(32 * 24) { MapCell() }, generator = g)
            val gen = FloorGeneration.generate(tmpl, 500, 987654321L)
            "{\"entryX\":${gen.entryX},\"entryY\":${gen.entryY},\"exitRoom\":${gen.exitRoom},\"fp\":\"${fingerprintFloor(gen)}\",\"lootCount\":${gen.loot.size},\"roomCount\":${gen.rooms.size},\"spawnCount\":${gen.map.npcSpawns.size},\"stairsX\":${gen.stairsX},\"stairsY\":${gen.stairsY}}"
        }

        val payload = """
            {
              "mapSlice4":{
                "tileTransform":[${tfCases.joinToString(",") { "{\"flipX\":${it.first},\"flipY\":${it.second},\"rotation\":${it.third}}" }}],
                "tileAnimation":[${animTimes.joinToString(",") { "{\"srcX\":2,\"srcY\":3,\"frames\":4,\"speedMs\":100,\"step\":2,\"ms\":$it}" }}],
                "instanceScaling":{"scaling":{"levelFollowsMembers":true,"percentPerDepth":10,"tiers":[{"name":"Normal","hpPercent":100,"attackPercent":100,"xpPercent":100,"dropRatePercent":100,"minLevel":1},{"name":"Heroic","hpPercent":150,"attackPercent":130,"xpPercent":125,"dropRatePercent":140,"minLevel":10}]},"reqTier":1,"avgLv":12,"members":3,"npcLv":10,"depth":2},
                "autotile":{"tileset":{"id":1,"name":"Basic","autotiles":[{"name":"path","layout":"CARDINAL_16","x":0,"y":0,"columns":4,"edgesJoin":false}]},"map":{"id":1,"name":"Auto","width":5,"height":5,"cells":[${autoCells.joinToString(",") { if (it.layers.isEmpty()) "{}" else "{\"layers\":{\"GROUND\":{\"tilesetId\":1,\"srcTileX\":0,\"srcTileY\":0}}}" }}]}},
                "worldLayout":{"maps":[{"id":1,"name":"West","width":6,"height":6,"worldX":0,"worldY":0},{"id":2,"name":"East","width":6,"height":6,"worldX":6,"worldY":0,"cells":[${wm2Cells.joinToString(",") { if (it.isBlocked) "{\"attribute\":{\"_type\":\"blocked\"}}" else "{}" }}]}],"tx":6,"ty":3},
                "townGates":{"maps":[{"id":1,"name":"A","width":5,"height":5,"neighbors":{"eastMapId":2}},{"id":2,"name":"B","width":5,"height":5,"neighbors":{"eastMapId":3}},{"id":3,"name":"Town","width":5,"height":5}],"towns":[{"name":"Home","mapId":3,"x":2,"y":2}],"from":1},
                "mapPatch":{"maps":[{"id":1,"name":"P","width":6,"height":6,"cells":[${pMap.cells.joinToString(",") { if (it.isBlocked) "{\"attribute\":{\"_type\":\"blocked\"}}" else "{}" }}]}],"patch":{"description":"test","ops":[{"_type":"carve_path","mapId":1,"points":[[1,2],[4,2]],"width":1,"layer":"GROUND","tile":{"tilesetId":1,"srcTileX":1,"srcTileY":0},"clearBlocked":true},{"_type":"place_npc","mapId":1,"npcId":7,"x":1,"y":1,"respawnTicks":100}]}},
                "mapSummary":{"map":{"id":1,"name":"P","width":6,"height":6,"cells":[${pMap.cells.joinToString(",") { if (it.isBlocked) "{\"attribute\":{\"_type\":\"blocked\"}}" else "{}" }}]}},
                "floorGen":[${algos.joinToString(",") { "{\"template\":${floorTemplateJson(it)},\"mapId\":500,\"seed\":987654321}" }}]
              }
            }
        """.trimIndent().replace("\n", "")

        val response = runOracle(oracle!!, payload)

        assertTrue(response.contains("\"tileTransform\":$ktTf"), "tileTransform mismatch:\nexpected $ktTf\ngot $response")
        assertTrue(response.contains("\"tileAnimation\":$ktAnim"), "tileAnimation mismatch:\nexpected $ktAnim\ngot $response")
        assertTrue(response.contains("\"instanceScaling\":$ktSc"), "instanceScaling mismatch:\nexpected $ktSc\ngot $response")
        assertTrue(response.contains("\"autotile\":$ktRetiled"), "autotile mismatch:\nexpected $ktRetiled\ngot $response")
        assertTrue(response.contains("\"worldLayout\":$ktWl"), "worldLayout mismatch:\nexpected $ktWl\ngot $response")
        assertTrue(response.contains("\"townGates\":\"$ktTown\""), "townGates mismatch: expected $ktTown in $response")
        assertTrue(response.contains("\"mapPatch\":{\"bounds\":$ktBounds,\"ok\":true,\"undoExact\":true}"), "mapPatch mismatch:\nexpected $ktBounds\ngot $response")
        assertTrue(response.contains("\"mapSummary\":$ktSum"), "mapSummary mismatch:\nexpected $ktSum\ngot $response")
        assertTrue(response.contains("\"floorGen\":$ktFloors"), "floorGen mismatch!\nexpected: $ktFloors\ngot: $response")
    }
}
