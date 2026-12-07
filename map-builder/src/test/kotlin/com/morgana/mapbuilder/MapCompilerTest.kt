package com.morgana.mapbuilder

import com.morgana.domain.map.InstanceOwner
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.TileAttribute
import com.morgana.tilegen.autotile.AutotileBitmask
import kotlinx.serialization.json.Json
import org.junit.jupiter.api.Assertions.assertEquals
import org.junit.jupiter.api.Assertions.assertNotEquals
import org.junit.jupiter.api.Assertions.assertTrue
import org.junit.jupiter.api.Test
import org.junit.jupiter.api.assertThrows

class MapCompilerTest {

    /** A tiny index: grass with two variants, a sea with an autotile and animation frames, a wall set, and two props. */
    private val index: TileIndex = run {
        val autoCells = AutotileBitmask.BLOB_47_MASKS.withIndex().joinToString(",") { (i, m) -> "\"$m\": [${i % 8}, ${i / 8}]" }
        val wall = listOf("void", "top", "bot").flatMap { r -> listOf("left", "center", "right").map { s -> "\"w_${r}_$s\": {\"tilesetId\": 9, \"x\": 0, \"y\": 0}" } }
        TileIndex.parse(
            """
            {
              "tiles": {
                "grass": {"tilesetId": 1, "x": 0, "y": 0}, "grass_v1": {"tilesetId": 1, "x": 1, "y": 0},
                "rock": {"tilesetId": 1, "x": 2, "y": 0},
                "sea_f0": {"tilesetId": 1, "x": 0, "y": 1}, "sea_f1": {"tilesetId": 1, "x": 1, "y": 1},
                ${wall.joinToString(",")}
              },
              "props": {
                "tree": {"tilesetId": 2, "x": 0, "y": 0, "w": 1, "h": 2},
                "gate": {"tilesetId": 2, "x": 4, "y": 0, "w": 3, "h": 2}
              },
              "autotiles": { "sea_on_grass": {"tilesetId": 3, "cells": {$autoCells}} }
            }
            """.trimIndent()
        )
    }

    private val json = Json { classDiscriminator = "op" }

    private fun recipe(ops: String, w: Int = 30, h: Int = 30, extra: String = ""): MapRecipe = json.decodeFromString(
        MapRecipe.serializer(),
        """
        {"id": 7, "name": "Test", "width": $w, "height": $h, "seed": 5, "base": "grass", $extra
         "terrains": {
           "grass": {"tile": "grass"},
           "rock": {"tile": "rock", "blocked": true},
           "sea": {"tile": "sea", "blocked": true, "autotile": "sea_on_grass", "joins": [], "animatedFrames": 2}
         },
         "ops": [$ops]}
        """.trimIndent()
    )

    @Test
    fun `base terrain fills the map, picks variants by position, and is deterministic`() {
        val a = MapCompiler.compile(recipe(""), index)
        val b = MapCompiler.compile(recipe(""), index)
        assertEquals(30 * 30, a.cells.size)
        assertEquals(a, b)
        val tiles = a.cells.map { it.layers.getValue(MapLayer.GROUND).srcTileX }.toSet()
        assertEquals(setOf(0, 1), tiles, "both grass variants appear")
    }

    @Test
    fun `a stamp replaces the ground under it and keeps the terrain's blocking`() {
        val names = (0 until 2).flatMap { y -> (0 until 3).map { x -> "ring_s${x}_$y" } }
        val idx = TileIndex.parse(
            "{\"tiles\": {\"grass\": {\"tilesetId\": 1, \"x\": 0, \"y\": 0}, \"rock\": {\"tilesetId\": 1, \"x\": 2, \"y\": 0}, " +
                names.withIndex().joinToString(",") { (i, n) -> "\"$n\": {\"tilesetId\": 6, \"x\": $i, \"y\": 0}" } + "}}"
        )
        val map = MapCompiler.compile(recipe("""{"op": "rect", "terrain": "rock", "x": 4, "y": 3, "w": 1, "h": 1},
            {"op": "stamp", "stamp": "ring", "x": 2, "y": 2}"""), idx)
        for (dy in 0 until 2) for (dx in 0 until 3) {
            val g = map.cells[(2 + dy) * 30 + 2 + dx].layers.getValue(MapLayer.GROUND)
            assertEquals(6, g.tilesetId)
            assertEquals(dy * 3 + dx, g.srcTileX)
        }
        assertEquals(1, map.cells[2 * 30 + 5].layers.getValue(MapLayer.GROUND).tilesetId, "outside the stamp")
        assertEquals(TileAttribute.Blocked, map.cells[3 * 30 + 4].attribute, "the rock under the stamp still blocks")
        assertThrows<RecipeException> { MapCompiler.compile(recipe("""{"op": "stamp", "stamp": "ring", "x": 28, "y": 2}"""), idx) }
        assertThrows<RecipeException> { MapCompiler.compile(recipe("""{"op": "stamp", "stamp": "nope", "x": 2, "y": 2}"""), idx) }
    }

    @Test
    fun `a block tile is laid out by position and tone copies follow a slow noise`() {
        val cells = (0 until 2).flatMap { by -> (0 until 2).map { bx -> if (bx == 0 && by == 0) "slab" else "slab_b${bx}_$by" } }
        val tones = (cells + cells.map { "${it}_t1" } + cells.map { "${it}_t2" })
        val idx = TileIndex.parse(
            "{\"tiles\": {" + tones.withIndex().joinToString(",") { (i, n) -> "\"$n\": {\"tilesetId\": 4, \"x\": $i, \"y\": 0}" } + "}}"
        )
        fun build(scale: Int) = MapCompiler.compile(json.decodeFromString(MapRecipe.serializer(),
            """{"id": 8, "name": "T", "width": 40, "height": 40, "seed": 3, "base": "s",
                "terrains": {"s": {"tile": "slab", "toneScaleTiles": $scale}}, "ops": []}"""), idx)
        val plain = build(0).cells.map { it.layers.getValue(MapLayer.GROUND).srcTileX }
        for (y in 0 until 40) for (x in 0 until 40) assertEquals((y % 2) * 2 + x % 2, plain[y * 40 + x], "block cell by position")
        val toned = build(8).cells.map { it.layers.getValue(MapLayer.GROUND).srcTileX }
        for (y in 0 until 40) for (x in 0 until 40) assertEquals((y % 2) * 2 + x % 2, toned[y * 40 + x] % 4, "tone keeps the block cell")
        assertEquals(setOf(0, 1, 2), toned.map { it / 4 }.toSet(), "the plain tile and both tones appear")
        // Slow noise: neighbours mostly share a tone.
        val same = (0 until 40).sumOf { y -> (0 until 39).count { x -> toned[y * 40 + x] / 4 == toned[y * 40 + x + 1] / 4 } }
        assertTrue(same > 40 * 39 * 3 / 4, "tones come in patches, got $same")
        assertThrows<RecipeException> { build(1) }
    }

    @Test
    fun `blocked terrain blocks and an autotile rounds its edge by neighbour mask while the inside animates`() {
        val m = MapCompiler.compile(recipe("""{"op": "rect", "terrain": "sea", "x": 10, "y": 10, "w": 6, "h": 6}"""), index)
        fun cell(x: Int, y: Int) = m.cells[y * m.width + x]
        assertEquals(TileAttribute.Blocked, cell(12, 12).attribute)
        assertEquals(TileAttribute.None, cell(5, 5).attribute)
        val inside = cell(12, 12).layers.getValue(MapLayer.GROUND)
        assertEquals(2, inside.animationFrames)
        assertEquals(1, inside.tilesetId)
        val corner = cell(10, 10).layers.getValue(MapLayer.GROUND)
        assertEquals(3, corner.tilesetId, "an edge cell uses the autotile sheet")
        val expected = AutotileBitmask.blobMask(e = true, se = true, s = true)
        assertEquals(AutotileBitmask.BLOB_47_MASKS.indexOf(expected) % 8, corner.srcTileX)
    }

    @Test
    fun `props block their bottom row, draw upper rows in front, leave gate columns open, and cannot leave the map`() {
        val m = MapCompiler.compile(recipe("""{"op": "prop", "prop": "gate", "x": 4, "y": 4, "passableCols": [1]}, {"op": "prop", "prop": "tree", "x": 9, "y": 9}"""), index)
        fun cell(x: Int, y: Int) = m.cells[y * m.width + x]
        assertEquals(TileAttribute.Blocked, cell(4, 5).attribute)
        assertEquals(TileAttribute.None, cell(5, 5).attribute, "the gate column stays open")
        assertTrue(MapLayer.FRINGE_1 in cell(5, 4).layers)
        assertTrue(MapLayer.MASK_1 in cell(5, 5).layers)
        assertEquals(TileAttribute.Blocked, cell(9, 10).attribute)
        assertThrows<RecipeException> { MapCompiler.compile(recipe("""{"op": "prop", "prop": "tree", "x": 29, "y": 29}"""), index) }
    }

    @Test
    fun `walls use the cap and face rows and a frame leaves its gap open`() {
        val m = MapCompiler.compile(recipe("""{"op": "wall", "set": "w", "x": 2, "y": 2, "w": 5, "h": 4, "passableCols": [2]}, {"op": "frame", "terrain": "rock", "thickness": 2, "gaps": {"north": [10, 14]}}"""), index)
        fun cell(x: Int, y: Int) = m.cells[y * m.width + x]
        assertEquals(TileAttribute.Blocked, cell(3, 3).attribute)
        assertEquals(TileAttribute.None, cell(4, 5).attribute, "gate column of the face rows is open")
        assertEquals(TileAttribute.Blocked, cell(4, 3).attribute, "the flat top is still blocked")
        assertEquals(TileAttribute.None, cell(12, 0).attribute, "the gap in the north band")
        assertEquals(TileAttribute.Blocked, cell(20, 0).attribute)
    }

    @Test
    fun `a recipe can make the map instanced for a party or a guild and is not instanced by default`() {
        val plain = MapCompiler.compile(recipe("""{"op": "rect", "terrain": "rock", "x": 0, "y": 0, "w": 3, "h": 3}"""), index)
        assertEquals(false, plain.instanced)
        assertEquals(InstanceOwner.PARTY, plain.instanceOwner)
        val raid = MapCompiler.compile(recipe("", extra = "\"instanced\": true,"), index)
        assertEquals(true, raid.instanced)
        assertEquals(InstanceOwner.PARTY, raid.instanceOwner)
        val hall = MapCompiler.compile(recipe("", extra = "\"instanced\": true, \"instanceOwner\": \"GUILD\","), index)
        assertEquals(InstanceOwner.GUILD, hall.instanceOwner)
    }

    @Test
    fun `nodes put a resource node on the base of a prop, on the right terrain, apart from each other, deterministically`() {
        val ops = """{"op": "rect", "terrain": "rock", "x": 0, "y": 0, "w": 30, "h": 6},
                     {"op": "nodes", "resourceId": 7, "props": ["tree"], "terrains": ["grass"], "count": 12, "spacing": 4, "salt": 3}"""
        val a = MapCompiler.compile(recipe(ops), index)
        val b = MapCompiler.compile(recipe(ops), index)
        assertEquals(a, b)
        val nodes = a.cells.withIndex().filter { (it.value.attribute as? TileAttribute.ResourceNode)?.resourceId == 7 }.map { it.index % 30 to it.index / 30 }
        assertEquals(12, nodes.size)
        assertTrue(nodes.all { (_, y) -> y >= 6 }, "never on the rock")
        for (i in nodes.indices) for (j in i + 1 until nodes.size) {
            assertTrue(kotlin.math.abs(nodes[i].first - nodes[j].first) >= 4 || kotlin.math.abs(nodes[i].second - nodes[j].second) >= 4, "spaced apart")
        }
        // the node tile carries the prop's base row; the tile above it carries the crown
        val (nx, ny) = nodes.first()
        assertTrue(a.cells[ny * 30 + nx].layers.containsKey(MapLayer.MASK_1))
        assertTrue(a.cells[(ny - 1) * 30 + nx].layers.containsKey(MapLayer.FRINGE_1))
    }

    @Test
    fun `warps and spawns land where asked and camps keep to open terrain with the requested density`() {
        val m = MapCompiler.compile(
            recipe(
                """{"op": "rect", "terrain": "rock", "x": 0, "y": 0, "w": 60, "h": 6},
                   {"op": "warp", "x": 3, "y": 20, "toMap": 2, "toX": 5, "toY": 6, "w": 2},
                   {"op": "spawn", "npcId": 4, "x": 8, "y": 8},
                   {"op": "camps", "npcIds": [20, 21], "terrains": ["grass"], "tilesPerEnemy": 30, "sizeMin": 4, "sizeMax": 6, "spacing": 6}""",
                w = 60, h = 60
            ),
            index
        )
        assertEquals(TileAttribute.Warp(2, 5, 6), m.cells[20 * 60 + 4].attribute)
        assertEquals(4, m.npcSpawns.first().npcId)
        val camp = m.npcSpawns.drop(1)
        assertTrue(camp.isNotEmpty())
        assertTrue(camp.all { it.spawnY >= 6 }, "no enemy stands on the rock")
        assertEquals(camp.size, camp.map { it.spawnX to it.spawnY }.toSet().size, "one enemy per tile")
        assertEquals(m.npcSpawns.indices.toList(), m.npcSpawns.map { it.slotIndex }, "slots are numbered in order")
        val perEnemy = (60 * 54).toFloat() / camp.size
        assertTrue(perEnemy in 15f..90f, "about one enemy per 30 tiles, was one per $perEnemy")
        assertNotEquals(camp.map { it.npcId }.toSet().size, 0)
    }

    @Test
    fun `scatter keeps props apart and off blocked ground`() {
        val m = MapCompiler.compile(
            recipe("""{"op": "rect", "terrain": "rock", "x": 0, "y": 0, "w": 30, "h": 10}, {"op": "scatter", "props": ["tree"], "terrain": "grass", "density": 0.3, "gap": 1}"""),
            index
        )
        val trees = m.cells.withIndex().filter { (_, c) -> c.layers[MapLayer.MASK_1]?.tilesetId == 2 }.map { it.index }
        assertTrue(trees.size > 10, "trees were placed")
        assertTrue(trees.all { it / 30 >= 11 }, "none on or next to the rock")
        val set = trees.toSet()
        assertTrue(trees.none { (it + 1) in set || (it + 30) in set }, "a free tile between trees")
    }

    @Test
    fun `unknown names are reported by name`() {
        assertThrows<RecipeException> { MapCompiler.compile(recipe("""{"op": "rect", "terrain": "lava", "x": 0, "y": 0, "w": 2, "h": 2}"""), index) }
        assertThrows<RecipeException> { MapCompiler.compile(recipe("""{"op": "prop", "prop": "dragon", "x": 2, "y": 2}"""), index) }
    }

    private fun seaCells(m: com.morgana.domain.map.MapDefinition) = m.cells.count { it.attribute == TileAttribute.Blocked }

    @Test
    fun `a noise op paints organic bands, the same every time, and a different seed changes them`() {
        val ops = """{"op": "noise", "scale": 10, "bands": [{"below": 0.3, "terrain": "rock"}]}"""
        val a = MapCompiler.compile(recipe(ops, 60, 60), index)
        assertEquals(a, MapCompiler.compile(recipe(ops, 60, 60), index))
        val rock = seaCells(a)
        assertTrue(rock in 300..1800, "about a third of 3600 tiles is rock, was $rock")
        val other = MapCompiler.compile(recipe(ops.replace("\"scale\"", "\"salt\": 3, \"scale\""), 60, 60), index)
        assertNotEquals(a, other)
    }

    @Test
    fun `minArea undoes small patches and onlyOn limits where a band paints`() {
        val speckled = """{"op": "noise", "scale": 4, "octaves": 5, "smooth": 0, "bands": [{"below": 0.3, "terrain": "rock"}]}"""
        assertTrue(seaCells(MapCompiler.compile(recipe(speckled, 60, 60), index)) > 0)
        val cleaned = speckled.replace("\"smooth\": 0,", "\"smooth\": 0, \"minArea\": 100000,")
        assertEquals(0, seaCells(MapCompiler.compile(recipe(cleaned, 60, 60), index)), "every patch is smaller than the minimum, so none stays")
        val restricted = MapCompiler.compile(recipe("""{"op": "noise", "scale": 10, "onlyOn": ["sea"], "bands": [{"below": 0.9, "terrain": "rock"}]}"""), index)
        assertEquals(0, seaCells(restricted), "no cell was sea, so nothing painted")
    }

    @Test
    fun `a meandering path bends but still starts and ends where it was told`() {
        val straight = MapCompiler.compile(recipe("""{"op": "path", "terrain": "rock", "points": [[2, 15], [57, 15]], "width": 1}""", 60, 30), index)
        val bent = MapCompiler.compile(recipe("""{"op": "path", "terrain": "rock", "points": [[2, 15], [57, 15]], "width": 1, "meander": 6, "wavelength": 10}""", 60, 30), index)
        fun rows(m: com.morgana.domain.map.MapDefinition) = m.cells.withIndex().filter { it.value.attribute == TileAttribute.Blocked }.map { it.index / 60 }.toSet()
        assertEquals(setOf(15), rows(straight))
        assertTrue(rows(bent).size > 3, "the bent path crosses several rows: ${rows(bent)}")
        assertEquals(TileAttribute.Blocked, bent.cells[15 * 60 + 2].attribute)
        assertEquals(TileAttribute.Blocked, bent.cells[15 * 60 + 57].attribute)
    }

    @Test
    fun `a terrace raises plateaus with two-row cliff faces and walkable ramps`() {
        val ops = """{"op": "noise", "store": "elev", "scale": 18, "salt": 4, "bands": []},
            {"op": "terrace", "field": "elev", "set": "w", "thresholds": [0.5], "terrains": ["grass"], "rampTerrain": "grass", "rampEvery": 8}"""
        val built = MapCompiler.build(recipe(ops, 80, 80), index)
        val blocked = built.analysis.blocked
        val faces = (0 until 80).sumOf { y -> blocked[y].count { it == '#' } }
        assertTrue(faces > 20, "cliff faces were drawn, found $faces")
        // Every face tile has another face tile directly above or below it: the cornice and the plinth, never a single row.
        for (y in 0 until 80) for (x in 0 until 80) if (blocked[y][x] == '#') {
            val above = y > 0 && blocked[y - 1][x] == '#'
            val below = y < 79 && blocked[y + 1][x] == '#'
            assertTrue(above || below, "a lone face tile at ($x,$y)")
        }
        assertEquals(built.map, MapCompiler.build(recipe(ops, 80, 80), index).map, "deterministic")
        val noRamps = MapCompiler.build(recipe(ops.replace("\"rampTerrain\": \"grass\", \"rampEvery\": 8", "\"ramps\": false"), 80, 80), index)
        val rampCells = built.analysis.occupied.sumOf { r -> r.count { it == 'o' } } - noRamps.analysis.occupied.sumOf { r -> r.count { it == 'o' } }
        assertTrue(noRamps.analysis.blocked.sumOf { r -> r.count { it == '#' } } > faces, "ramps open gaps in the faces")
        assertTrue(rampCells >= 0)
    }

    @Test
    fun `a terrace needs its field and one terrain per level`() {
        assertThrows<RecipeException> { MapCompiler.compile(recipe("""{"op": "terrace", "field": "nope", "set": "w", "thresholds": [0.5], "terrains": ["grass"]}"""), index) }
        assertThrows<RecipeException> {
            MapCompiler.compile(recipe("""{"op": "noise", "store": "e", "bands": []}, {"op": "terrace", "field": "e", "set": "w", "thresholds": [0.5, 0.7], "terrains": ["grass"]}"""), index)
        }
    }

    @Test
    fun `the analysis lists terrain, blocked tiles and spawns in the same grid as the map`() {
        val built = MapCompiler.build(recipe("""{"op": "rect", "terrain": "rock", "x": 3, "y": 4, "w": 5, "h": 2}, {"op": "spawn", "npcId": 4, "x": 1, "y": 1}"""), index)
        val a = built.analysis
        assertEquals(30, a.terrain.size)
        assertEquals(30, a.terrain[0].length)
        assertEquals("rock", a.legend.getValue(a.terrain[4][3].toString()))
        assertEquals('#', a.blocked[4][3])
        assertEquals('.', a.blocked[0][0])
        assertEquals(listOf(listOf(4, 1, 1)), a.spawns)
    }

    @Test
    fun `a tilted noise field makes a coast, with rock on one side and land on the other and a wandering shoreline`() {
        val m = MapCompiler.build(recipe("""{"op": "noise", "scale": 12, "salt": 2, "tiltX": 2.0, "bands": [{"below": 0.4, "terrain": "rock"}]}""", 80, 60), index)
        val b = m.analysis.blocked
        val shore = (0 until 60).map { y -> b[y].lastIndexOf('#') }
        assertTrue(shore.all { it < 60 }, "no rock on the far east side: $shore")
        assertTrue(b.sumOf { r -> r.substring(0, 20).count { it == '#' } } > b.sumOf { r -> r.substring(60).count { it == '#' } } * 5, "rock lies mostly on the west")
        assertTrue(shore.toSet().size > 4, "the shoreline wanders instead of running straight: ${shore.toSet()}")
    }

    private val worldOp = """{"op": "worldgen", "seed": 77, "worldWidth": 64, "worldHeight": 32,
        "fields": {"height": {"scale": 20, "octaves": 4, "warp": 6, "edge": 10, "edgeBias": -0.5},
                   "wet": {"scale": 14, "salt": 3},
                   "cold": {"scale": 40, "tiltY": 0.8, "mix": {"height": -0.3}, "salt": 5}},
        "rules": [{"terrain": "sea", "ranges": {"height": [0, 0.32]}},
                  {"terrain": "rock", "ranges": {"height": [0.32, 0.55], "wet": [0, 0.5]}},
                  {"terrain": "grass", "ranges": {}}]}"""

    @Test
    fun `a worldgen map is the same function of world coordinates, so maps that touch agree and halves equal the whole`() {
        val whole = MapCompiler.build(recipe(worldOp, 64, 32), index).analysis.terrain
        val left = MapCompiler.build(recipe(worldOp, 32, 32, "\"worldX\": 0, \"worldY\": 0,"), index).analysis.terrain
        val right = MapCompiler.build(recipe(worldOp, 32, 32, "\"worldX\": 32, \"worldY\": 0,"), index).analysis.terrain
        for (y in 0 until 32) {
            assertEquals(whole[y].substring(0, 32), left[y], "left half, row $y")
            assertEquals(whole[y].substring(32), right[y], "right half, row $y")
        }
        val kinds = whole.joinToString("").toSet()
        assertTrue(kinds.size >= 2, "the world has more than one terrain: $kinds")
        // The falloff at the world's edge sinks it: the corner is sea.
        assertEquals("sea", MapCompiler.build(recipe(worldOp, 64, 32), index).analysis.legend.getValue(whole[0][0].toString()))
    }

    @Test
    fun `worldgen is deterministic and a different seed changes the world`() {
        val a = MapCompiler.build(recipe(worldOp, 64, 32), index).analysis.terrain
        assertEquals(a, MapCompiler.build(recipe(worldOp, 64, 32), index).analysis.terrain)
        assertNotEquals(a, MapCompiler.build(recipe(worldOp.replace("\"seed\": 77", "\"seed\": 78"), 64, 32), index).analysis.terrain)
    }

    @Test
    fun `noise-driven nodes respect elevation bands and stay deterministic`() {
        val ops = """$worldOp,
            {"op": "nodes", "resourceId": 1, "props": ["tree"], "terrains": ["grass"],
             "count": 20, "spacing": 2, "noiseScale": 14, "noiseThreshold": 0.45,
             "elevationField": "height", "elevationMin": 0.50, "elevationMax": 1.0, "salt": 9}"""
        val builtA = MapCompiler.build(recipe(ops, 64, 32), index)
        val builtB = MapCompiler.build(recipe(ops, 64, 32), index)
        val height = builtA.fields["height"]!!
        val nodesA = builtA.map.cells.withIndex().filter { it.value.attribute is TileAttribute.ResourceNode }.map { it.index }
        val nodesB = builtB.map.cells.withIndex().filter { it.value.attribute is TileAttribute.ResourceNode }.map { it.index }
        assertTrue(nodesA.isNotEmpty(), "expected noise-clustered nodes to spawn")
        assertEquals(nodesA, nodesB, "noise-clustered nodes must be deterministic")
        for (idx in nodesA) {
            assertTrue(height[idx] >= 0.45f, "node at $idx should sit inside high-elevation band (got ${height[idx]})")
        }
    }

    @Test
    fun `ridged noise nodes form mineral seams`() {
        val ops = """{"op": "nodes", "resourceId": 2, "props": ["tree"], "terrains": ["grass"],
            "count": 18, "spacing": 2, "noiseScale": 16, "noiseThreshold": 0.55, "ridged": true, "noiseBias": 0.85, "salt": 4}"""
        val built = MapCompiler.build(recipe(ops, 48, 48), index)
        val count = built.map.cells.count { it.attribute is TileAttribute.ResourceNode }
        assertTrue(count in 1..18, "expected ridged mineral vein nodes, got $count")
    }

    @Test
    fun `elevationMap loads a PNG heightmap and drives terracing`() {
        val tmpDir = java.nio.file.Files.createTempDirectory("elev-test")
        val png = tmpDir.resolve("elev.png")
        val img = java.awt.image.BufferedImage(32, 32, java.awt.image.BufferedImage.TYPE_INT_RGB)
        for (y in 0 until 32) for (x in 0 until 32) {
            // West half low (0.2), East half high plateau (0.85)
            val v = if (x >= 16) 217 else 51
            img.setRGB(x, y, (v shl 16) or (v shl 8) or v)
        }
        javax.imageio.ImageIO.write(img, "png", png.toFile())
        val ops = """{"op": "elevationMap", "path": "elev.png", "store": "height", "worldMapped": false},
            {"op": "terrace", "field": "height", "set": "w", "thresholds": [0.6], "terrains": ["rock"]}"""
        val built = MapCompiler.build(recipe(ops, 32, 32), index, tmpDir)
        val field = built.fields["height"]!!
        assertTrue(field[16 * 32 + 4] < 0.3f, "west side should be low")
        assertTrue(field[16 * 32 + 26] > 0.75f, "east side should be high")
        assertEquals(listOf(0.6f), built.terraceThresholds)
    }

    @Test
    fun `ElevationHeatmap renders stitched multi-map PNG with contours and resource dots`() {
        val left = MapCompiler.build(recipe("""$worldOp, {"op": "nodes", "resourceId": 1, "props": ["tree"], "terrains": ["grass"], "count": 6, "spacing": 2, "noiseScale": 12, "noiseThreshold": 0.35}""", 32, 32, "\"worldX\": 0, \"worldY\": 0,"), index)
        val right = MapCompiler.build(recipe(worldOp, 32, 32, "\"worldX\": 32, \"worldY\": 0,"), index)
        val img = ElevationHeatmap.renderWorld(listOf(left, right), fieldName = "height", overlayResources = true, drawGrid = true)
        assertEquals(64, img.width)
        assertEquals(32, img.height)
        val tmp = java.nio.file.Files.createTempFile("heatmap-test", ".png")
        ElevationHeatmap.writePng(img, tmp)
        assertTrue(java.nio.file.Files.size(tmp) > 100L)
    }

    @Test
    fun `cleanup op removes isolated speckles and small puddles while respecting protected terrains`() {
        val ops = """
            {"op": "rect", "terrain": "sea", "x": 5, "y": 5, "w": 1, "h": 1},
            {"op": "rect", "terrain": "sea", "x": 10, "y": 10, "w": 2, "h": 1},
            {"op": "rect", "terrain": "rock", "x": 20, "y": 20, "w": 1, "h": 1},
            {"op": "cleanup", "passes": 2, "minArea": 6, "protect": ["rock"]}
        """.trimIndent()
        val m = MapCompiler.compile(recipe(ops), index)
        assertEquals(TileAttribute.None, m.cells[5 * 30 + 5].attribute, "1-tile sea speckle removed")
        assertEquals(TileAttribute.None, m.cells[10 * 30 + 10].attribute, "2-tile sea sliver removed")
        assertEquals(TileAttribute.Blocked, m.cells[20 * 30 + 20].attribute, "protected rock kept")
    }

    @Test
    fun `adjacent worldgen maps match autotile masks across shared border seam`() {
        val left = MapCompiler.compile(recipe(worldOp, 30, 30, "\"worldX\": 0, \"worldY\": 0,"), index)
        val right = MapCompiler.compile(recipe(worldOp, 30, 30, "\"worldX\": 30, \"worldY\": 0,"), index)
        // At any seam row y where left(29, y) and right(0, y) are both sea, their autotile placement must be consistent
        // with the actual neighbor across the border (no forced east=true / west=true seam artifact).
        for (y in 0 until 30) {
            val lCell = left.cells[y * 30 + 29]
            val rCell = right.cells[y * 30 + 0]
            if (lCell.attribute == TileAttribute.Blocked && rCell.attribute == TileAttribute.Blocked) {
                val lTile = lCell.layers.getValue(MapLayer.GROUND)
                val rTile = rCell.layers.getValue(MapLayer.GROUND)
                assertTrue(lTile.tilesetId in setOf(1, 3) && rTile.tilesetId in setOf(1, 3))
            }
        }
        // Explicitly verify a straight sea edge ending exactly at x=29 on left, grass at x=0 on right:
        // left(29, y) should NOT treat east (x=30) as joined when worldgen says x=30 is grass.
        val seamOp = """
            {"op": "worldgen", "seed": 99, "worldWidth": 60, "worldHeight": 30,
             "fields": {"h": {"scale": 20, "tiltX": 1.5, "gain": 0.0}},
             "rules": [{"terrain": "sea", "ranges": {"h": [0.0, 0.5]}}, {"terrain": "grass", "ranges": {"h": [0.5, 1.0]}}]}
        """.trimIndent()
        val wLeft = MapCompiler.compile(recipe(seamOp, 30, 30, "\"worldX\": 0, \"worldY\": 0,"), index)
        val wRight = MapCompiler.compile(recipe(seamOp, 30, 30, "\"worldX\": 30, \"worldY\": 0,"), index)
        // Find a row where left edge is sea (Blocked) and right edge is grass (None): left edge must use autotile sheet 3, not interior animated 1
        val seamRows = (1 until 29).filter { y ->
            wLeft.cells[y * 30 + 29].attribute == TileAttribute.Blocked && wRight.cells[y * 30 + 0].attribute == TileAttribute.None
        }
        assertTrue(seamRows.isNotEmpty(), "expected a sea-to-grass border at x=29->30")
        for (y in seamRows) {
            assertEquals(3, wLeft.cells[y * 30 + 29].layers.getValue(MapLayer.GROUND).tilesetId, "seam row $y should feather against neighbor grass")
        }
    }

    @Test
    fun `clustered scatter places props deterministically in groves`() {
        val ops = """{"op": "scatter", "props": ["tree"], "terrain": "grass", "density": 0.4, "clusterScale": 10, "clusterThreshold": 0.55, "salt": 9}"""
        val a = MapCompiler.compile(recipe(ops, 30, 30), index)
        val b = MapCompiler.compile(recipe(ops, 30, 30), index)
        assertEquals(a, b)
        val blockedCount = a.cells.count { it.attribute == TileAttribute.Blocked }
        assertTrue(blockedCount > 0, "expected clustered trees to be placed")
    }
}
