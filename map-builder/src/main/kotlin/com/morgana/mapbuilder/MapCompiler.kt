package com.morgana.mapbuilder

import com.morgana.domain.map.MapCell
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.MapLayer
import com.morgana.domain.map.MapNpcSpawnSlot
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.map.TilePlacement
import com.morgana.artgen.autotile.AutotileBitmask
import kotlin.math.abs
import kotlin.math.hypot
import kotlin.random.Random

/** Thrown when a recipe cannot be compiled (an unknown terrain or tile name, a prop that does not fit, a bad coordinate). */
class RecipeException(message: String) : IllegalArgumentException(message)

/**
 * Compiles a [MapRecipe] into a [MapDefinition]. Pure and deterministic: no files, no clock, seeded random only. Operations run in
 * order, so a later one paints over an earlier one; props and camps see the terrain as painted so far.
 */
object MapCompiler {

    internal class Cell(var terrain: Int) {
        val layers = LinkedHashMap<MapLayer, TilePlacement>()
        var groundOverride: TilePlacement? = null
        /** A stamp's tile: drawn as the ground, but unlike [groundOverride] it leaves the terrain's blocking alone. */
        var stamp: TilePlacement? = null
        var blocked = false
        var open = false
        var occupied = false
        var attribute: TileAttribute? = null
    }

    fun compile(recipe: MapRecipe, index: TileIndex, baseDir: java.nio.file.Path? = null): MapDefinition = build(recipe, index, baseDir).map

    /** The compiled map together with what the compiler knew while making it, for tools that read a map (see [MapAnalysis]). */
    fun build(recipe: MapRecipe, index: TileIndex, baseDir: java.nio.file.Path? = null): Built = buildInternal(recipe, index, baseDir)

    class Built(
        val map: MapDefinition,
        val analysis: MapAnalysis,
        val fields: Map<String, FloatArray> = emptyMap(),
        val terraceThresholds: List<Float> = emptyList()
    )

    private fun buildInternal(recipe: MapRecipe, index: TileIndex, baseDir: java.nio.file.Path?): Built {
        val w = recipe.width
        val h = recipe.height
        if (w !in 5..256 || h !in 5..256) throw RecipeException("Map ${recipe.id}: size ${w}x$h is outside 5..256")
        for ((name, def) in recipe.terrains) if (def.toneScaleTiles != 0 && def.toneScaleTiles !in 2..256) {
            throw RecipeException("Map ${recipe.id}: terrain '$name' toneScaleTiles must be 0 or 2..256, got ${def.toneScaleTiles}")
        }
        val names = recipe.terrains.keys.toList()
        val ids = names.withIndex().associate { (i, n) -> n to i }
        fun terrain(name: String): Int = ids[name] ?: throw RecipeException("Map ${recipe.id}: unknown terrain '$name'")
        val grid = Array(w * h) { Cell(terrain(recipe.base)) }
        fun at(x: Int, y: Int) = grid[y * w + x]
        fun inb(x: Int, y: Int) = x in 0 until w && y in 0 until h
        val spawns = ArrayList<MapNpcSpawnSlot>()
        val campSlots = HashSet<Int>()
        val fields = HashMap<String, FloatArray>()
        val terraceThresholds = ArrayList<Float>()
        var lastWorldGen: WorldGenOp? = null

        fun paint(t: Int, x: Int, y: Int) {
            if (inb(x, y)) at(x, y).terrain = t
        }

        fun placeProp(name: String, px: Int, py: Int, passable: List<Int>, walkable: Boolean) {
            val p = index.props[name] ?: throw RecipeException("Map ${recipe.id}: unknown prop '$name'")
            val isWalkable = walkable || p.walkable
            val openCols = if (p.passableCols.isEmpty()) passable else passable + p.passableCols
            for (r in 0 until p.h) for (c in 0 until p.w) {
                val x = px + c
                val y = py + r
                if (!inb(x, y)) throw RecipeException("Map ${recipe.id}: prop '$name' at ($px,$py) leaves the map")
                val cell = at(x, y)
                val bottom = r == p.h - 1
                cell.layers[if (bottom) MapLayer.MASK_1 else MapLayer.FRINGE_1] = TilePlacement(p.tilesetId, p.x + c, p.y + r)
                cell.occupied = true
                if (bottom && !isWalkable) {
                    if (c in openCols) cell.open = true else cell.blocked = true
                }
            }
        }

        for (op in recipe.ops) when (op) {
            is RectOp -> {
                val t = terrain(op.terrain)
                for (y in op.y until op.y + op.h) for (x in op.x until op.x + op.w) paint(t, x, y)
            }
            is EllipseOp -> {
                val t = terrain(op.terrain)
                for (y in op.cy - op.ry..op.cy + op.ry) for (x in op.cx - op.rx..op.cx + op.rx) {
                    val nx = (x - op.cx).toFloat() / op.rx.coerceAtLeast(1)
                    val ny = (y - op.cy).toFloat() / op.ry.coerceAtLeast(1)
                    if (nx * nx + ny * ny <= 1f) paint(t, x, y)
                }
            }
            is PathOp -> if (op.meander <= 0f) {
                // The straight path: integer steps along the longer axis, exactly as before (existing maps compile to the same tiles).
                val t = terrain(op.terrain)
                val r = op.width / 2f
                for (i in 0 until op.points.size - 1) {
                    val x0 = op.points[i][0]
                    val y0 = op.points[i][1]
                    val x1 = op.points[i + 1][0]
                    val y1 = op.points[i + 1][1]
                    val steps = maxOf(abs(x1 - x0), abs(y1 - y0)).coerceAtLeast(1)
                    for (s in 0..steps) {
                        val cx = x0 + (x1 - x0) * s / steps
                        val cy = y0 + (y1 - y0) * s / steps
                        val ri = r.toInt() + 1
                        for (dy in -ri..ri) for (dx in -ri..ri) {
                            if (hypot(dx.toFloat(), dy.toFloat()) <= r + 0.25f) paint(t, cx + dx, cy + dy)
                        }
                    }
                }
            } else {
                val t = terrain(op.terrain)
                val r = op.width / 2f
                // Walk the polyline a tile at a time; a meandering path pushes each sample sideways by smooth noise, fading to nothing
                // at both ends so the road still starts and ends where it was told to.
                val samples = ArrayList<Pair<Float, Float>>()
                var travelled = 0f
                var total = 0f
                for (i in 0 until op.points.size - 1) total += hypot((op.points[i + 1][0] - op.points[i][0]).toFloat(), (op.points[i + 1][1] - op.points[i][1]).toFloat())
                val wave = op.wavelength.coerceAtLeast(1f)
                for (i in 0 until op.points.size - 1) {
                    val x0 = op.points[i][0].toFloat()
                    val y0 = op.points[i][1].toFloat()
                    val x1 = op.points[i + 1][0].toFloat()
                    val y1 = op.points[i + 1][1].toFloat()
                    val len = hypot(x1 - x0, y1 - y0).coerceAtLeast(1f)
                    val nx = -(y1 - y0) / len
                    val ny = (x1 - x0) / len
                    val steps = len.toInt().coerceAtLeast(1)
                    for (st in 0..steps) {
                        val f = st.toFloat() / steps
                        var cx = x0 + (x1 - x0) * f
                        var cy = y0 + (y1 - y0) * f
                        if (op.meander > 0f) {
                            val along = travelled + len * f
                            val taper = minOf(1f, minOf(along, total - along) / wave).coerceAtLeast(0f)
                            val off = (NoiseField.gradient(along / wave, 0.5f, recipe.seed + op.salt) * 1.6f).coerceIn(-1f, 1f) * op.meander * taper
                            cx += nx * off
                            cy += ny * off
                        }
                        samples += cx to cy
                    }
                    travelled += len
                }
                val ri = r.toInt() + 1
                for ((cx, cy) in samples) {
                    val icx = Math.round(cx)
                    val icy = Math.round(cy)
                    for (dy in -ri..ri) for (dx in -ri..ri) {
                        if (hypot(dx.toFloat(), dy.toFloat()) <= r + 0.25f) paint(t, icx + dx, icy + dy)
                    }
                }
            }
            is NoiseOp -> {
                val region = op.region ?: listOf(0, 0, w, h)
                val f = NoiseField.smooth(NoiseField.field(w, h, recipe.seed + op.salt * 131L, op.scale, op.octaves, op.persistence, op.warp), w, h, op.smooth)
                if (op.tiltX != 0f || op.tiltY != 0f) for (y in maxOf(0, region[1]) until minOf(region[1] + region[3], h)) for (x in maxOf(0, region[0]) until minOf(region[0] + region[2], w)) {
                    f[y * w + x] += op.tiltX * ((x - region[0]).toFloat() / region[2].coerceAtLeast(1) - 0.5f) + op.tiltY * ((y - region[1]).toFloat() / region[3].coerceAtLeast(1) - 0.5f)
                }
                if (op.edge > 0f) NoiseField.applyEdge(f, w, h, op.edge, op.edgeBias)
                op.store?.let { fields[it] = f }
                val before = IntArray(w * h) { grid[it].terrain }
                val bands = op.bands.map { terrain(it.terrain) to it.below }
                val only = op.onlyOn.map { terrain(it) }.toSet()
                if (bands.isNotEmpty()) for (y in maxOf(0, region[1]) until minOf(region[1] + region[3], h)) for (x in maxOf(0, region[0]) until minOf(region[0] + region[2], w)) {
                    val cell = at(x, y)
                    if (only.isNotEmpty() && cell.terrain !in only) continue
                    val v = f[y * w + x]
                    bands.firstOrNull { v < it.second }?.let { cell.terrain = it.first }
                }
                if (op.minArea > 0) {
                    // Undo painted patches of one terrain smaller than minArea (4-connected), restoring what was there before.
                    val seen = BooleanArray(w * h)
                    for (start in 0 until w * h) {
                        val tt = grid[start].terrain
                        if (seen[start] || tt == before[start]) continue
                        val comp = ArrayList<Int>()
                        val stack = ArrayDeque<Int>()
                        stack.add(start); seen[start] = true
                        while (stack.isNotEmpty()) {
                            val i = stack.removeLast(); comp += i
                            val x = i % w; val y = i / w
                            for ((dx, dy) in listOf(1 to 0, -1 to 0, 0 to 1, 0 to -1)) {
                                val nx = x + dx; val ny = y + dy
                                if (nx !in 0 until w || ny !in 0 until h) continue
                                val j = ny * w + nx
                                if (!seen[j] && grid[j].terrain == tt && tt != before[j]) { seen[j] = true; stack.add(j) }
                            }
                        }
                        if (comp.size < op.minArea) for (i in comp) grid[i].terrain = before[i]
                    }
                }
            }
            is TerraceOp -> {
                terraceThresholds += op.thresholds
                terrace(recipe, op, index, w, h, fields, ::terrain, ::at)
            }
            is WorldTerraceOp -> {
                terraceThresholds += op.thresholds
                worldTerrace(recipe, op, lastWorldGen, index, w, h, names, ::at)
            }
            is ElevationMapOp -> {
                val raw = ElevationHeatmap.sampleImageField(
                    path = op.path,
                    w = w,
                    h = h,
                    worldX = recipe.worldX,
                    worldY = recipe.worldY,
                    worldMapped = op.worldMapped,
                    worldWidth = op.worldWidth,
                    worldHeight = op.worldHeight,
                    baseDir = baseDir
                )
                val blended = if (op.noiseWeight > 0f) {
                    val nw = op.noiseWeight.coerceIn(0f, 1f)
                    val ox = recipe.worldX ?: 0
                    val oy = recipe.worldY ?: 0
                    val scale = op.noiseScale.coerceAtLeast(1f)
                    val seed = recipe.seed + op.salt * 7919L
                    FloatArray(w * h) { idx ->
                        val x = idx % w
                        val y = idx / w
                        val n = (0.5f + NoiseField.fbm((ox + x) / scale, (oy + y) / scale, seed, op.noiseOctaves, op.noisePersistence)).coerceIn(0f, 1f)
                        (raw[idx] * (1f - nw) + n * nw).coerceIn(0f, 1f)
                    }
                } else raw
                fields[op.store] = if (op.smooth > 0) NoiseField.smooth(blended, w, h, op.smooth) else blended
            }
            is WorldGenOp -> {
                lastWorldGen = op
                val region = op.region ?: listOf(0, 0, w, h)
                val rules = op.rules.map { r -> terrain(r.terrain) to r.ranges }
                val ox = recipe.worldX ?: 0
                val oy = recipe.worldY ?: 0
                val stored = op.fields.keys.associateWith { FloatArray(w * h) }
                for (y in maxOf(0, region[1]) until minOf(region[1] + region[3], h)) for (x in maxOf(0, region[0]) until minOf(region[0] + region[2], w)) {
                    val values = WorldNoise.sample(op, ox + x, oy + y)
                    val idx = y * w + x
                    for ((k, v) in values) stored[k]?.set(idx, v)
                    val hit = rules.firstOrNull { (_, ranges) ->
                        ranges.all { (field, r) -> (values[field] ?: return@all false).let { v -> v >= r[0] && (v < r[1] || r[1] >= 1f) } }
                    }
                    if (hit != null) at(x, y).terrain = hit.first
                }
                fields.putAll(stored)
            }
            is BlobOp -> {
                val t = terrain(op.terrain)
                val reach = (op.radius * (1f + op.roughness)).toInt() + 1
                for (y in op.cy - reach..op.cy + reach) for (x in op.cx - reach..op.cx + reach) {
                    val d = hypot((x - op.cx).toFloat(), (y - op.cy).toFloat())
                    val n = valueNoise(x / 4f, y / 4f, recipe.seed + op.salt)
                    if (d <= op.radius * (1f + (n - 0.5f) * 2f * op.roughness)) paint(t, x, y)
                }
            }
            is FrameOp -> {
                val t = terrain(op.terrain)
                fun gapped(edge: String, along: Int) = op.gaps[edge]?.let { along in it[0]..it[1] } ?: false
                for (y in 0 until h) for (x in 0 until w) {
                    val north = y < op.thickness
                    val south = y >= h - op.thickness
                    val west = x < op.thickness
                    val east = x >= w - op.thickness
                    val inBand = (north && !gapped("north", x)) || (south && !gapped("south", x)) ||
                        (west && !gapped("west", y)) || (east && !gapped("east", y))
                    if (inBand) paint(t, x, y)
                }
            }
            is WallOp -> {
                fun tile(part: String) = index.tiles["${op.set}_$part"] ?: throw RecipeException("Map ${recipe.id}: unknown wall tile '${op.set}_$part'")
                if (op.h < 3 || op.w < 1) throw RecipeException("Map ${recipe.id}: a wall needs h >= 3 (top, cornice, plinth)")
                for (r in 0 until op.h) for (c in 0 until op.w) {
                    val x = op.x + c
                    val y = op.y + r
                    if (!inb(x, y)) throw RecipeException("Map ${recipe.id}: wall at (${op.x},${op.y}) leaves the map")
                    val side = if (op.w == 1) "center" else when (c) {
                        0 -> "left"
                        op.w - 1 -> "right"
                        else -> "center"
                    }
                    val row = when (r) {
                        op.h - 1 -> "bot"
                        op.h - 2 -> "top"
                        else -> "void"
                    }
                    val t = tile("${row}_$side")
                    val cell = at(x, y)
                    cell.groundOverride = TilePlacement(t.tilesetId, t.x, t.y)
                    cell.occupied = true
                    if (c in op.passableCols && r >= op.h - 2) cell.open = true else cell.blocked = true
                }
            }
            is ReserveOp -> for (y in op.y until op.y + op.h) for (x in op.x until op.x + op.w) if (inb(x, y)) at(x, y).occupied = true
            is PropOp -> placeProp(op.prop, op.x, op.y, op.passableCols, op.walkable)
            is ScatterOp -> {
                val t = terrain(op.terrain)
                val rnd = Random(recipe.seed * 31 + op.salt)
                val ox = recipe.worldX ?: 0
                val oy = recipe.worldY ?: 0
                val region = op.region ?: listOf(0, 0, w, h)
                val cells = ArrayList<Pair<Int, Int>>()
                for (y in region[1] until minOf(region[1] + region[3], h)) for (x in region[0] until minOf(region[0] + region[2], w)) cells += x to y
                cells.shuffle(rnd)
                for ((x, y) in cells) {
                    if (rnd.nextFloat() >= op.density) continue
                    if (op.clusterScale > 0f) {
                        val raw = NoiseField.fbm((ox + x) / op.clusterScale, (oy + y) / op.clusterScale, recipe.seed + op.salt * 7919L, 3, 0.5f)
                        val nv = (0.5f + raw * 1.3f).coerceIn(0f, 1f)
                        if (nv < op.clusterThreshold) continue
                    }
                    val name = op.props[rnd.nextInt(op.props.size)]
                    val p = index.props[name] ?: throw RecipeException("Map ${recipe.id}: unknown prop '$name'")
                    val px = x - p.w / 2
                    val py = y - p.h + 1
                    var ok = true
                    scan@ for (yy in py - op.gap..py + p.h - 1 + op.gap) for (xx in px - op.gap..px + p.w - 1 + op.gap) {
                        val inside = xx in px until px + p.w && yy in py until py + p.h
                        if (!inb(xx, yy)) {
                            if (inside) { ok = false; break@scan }
                            continue
                        }
                        val c = at(xx, yy)
                        if (c.occupied || (inside && (c.terrain != t || c.blocked))) { ok = false; break@scan }
                    }
                    if (ok) placeProp(name, px, py, op.passableCols, op.walkable)
                }
            }
            is CrossingsOp -> {
                val wt = terrain(op.waterTerrain)
                val ford = op.fordTerrain?.let(::terrain)
                val bridgePlace = op.bridgeTile?.let { bt ->
                    val t = index.tiles[bt] ?: throw RecipeException("Map ${recipe.id}: unknown bridge tile '$bt'")
                    TilePlacement(t.tilesetId, t.x, t.y)
                }
                val region = op.region ?: listOf(2, 2, w - 4, h - 4)
                val rx0 = maxOf(2, region[0])
                val ry0 = maxOf(2, region[1])
                val rx1 = minOf(w - 2, region[0] + region[2])
                val ry1 = minOf(h - 2, region[1] + region[3])
                fun isWalkableBank(x: Int, y: Int): Boolean {
                    if (!inb(x, y)) return false
                    val c = at(x, y)
                    val def = recipe.terrains.getValue(names[c.terrain])
                    return !def.blocked && !c.blocked && !c.occupied
                }
                val placedCenters = ArrayList<Pair<Int, Int>>()
                val bw = op.bridgeWidth.coerceAtLeast(1)
                fun tryPlaceBridge(cells: List<Pair<Int, Int>>, cx: Int, cy: Int): Boolean {
                    if (placedCenters.any { hypot((it.first - cx).toDouble(), (it.second - cy).toDouble()) < op.spacing }) return false
                    for ((bx, by) in cells) {
                        val c = at(bx, by)
                        if (ford != null) c.terrain = ford
                        if (bridgePlace != null) c.layers[MapLayer.MASK_1] = bridgePlace
                        c.open = true
                        c.blocked = false
                        c.occupied = true
                    }
                    placedCenters += cx to cy
                    return true
                }
                // Scan horizontal crossings across N-S rivers
                for (y in ry0 until ry1 - bw) {
                    var x = rx0
                    while (x < rx1) {
                        if (at(x, y).terrain != wt) { x++; continue }
                        var end = x
                        while (end + 1 < rx1 && at(end + 1, y).terrain == wt) end++
                        val span = end - x + 1
                        if (span in 1..op.maxWidth) {
                            var ok = true
                            val bridgeCells = ArrayList<Pair<Int, Int>>()
                            for (dy in 0 until bw) {
                                if (!isWalkableBank(x - 1, y + dy) || !isWalkableBank(end + 1, y + dy)) { ok = false; break }
                                for (cx in x..end) {
                                    val c = at(cx, y + dy)
                                    if (c.terrain != wt || c.occupied) { ok = false; break }
                                    bridgeCells += cx to (y + dy)
                                }
                                if (!ok) break
                            }
                            if (ok) tryPlaceBridge(bridgeCells, (x + end) / 2, y + bw / 2)
                        }
                        x = end + 1
                    }
                }
                // Scan vertical crossings across E-W rivers
                for (x in rx0 until rx1 - bw) {
                    var y = ry0
                    while (y < ry1) {
                        if (at(x, y).terrain != wt) { y++; continue }
                        var end = y
                        while (end + 1 < ry1 && at(x, end + 1).terrain == wt) end++
                        val span = end - y + 1
                        if (span in 1..op.maxWidth) {
                            var ok = true
                            val bridgeCells = ArrayList<Pair<Int, Int>>()
                            for (dx in 0 until bw) {
                                if (!isWalkableBank(x + dx, y - 1) || !isWalkableBank(x + dx, end + 1)) { ok = false; break }
                                for (cy in y..end) {
                                    val c = at(x + dx, cy)
                                    if (c.terrain != wt || c.occupied) { ok = false; break }
                                    bridgeCells += (x + dx) to cy
                                }
                                if (!ok) break
                            }
                            if (ok) tryPlaceBridge(bridgeCells, x + bw / 2, (y + end) / 2)
                        }
                        y = end + 1
                    }
                }
            }
            is NodesOp -> {
                require(op.props.isNotEmpty()) { "nodes needs at least one prop" }
                val allowed = op.terrains.map { terrain(it) }.toSet()
                val rnd = Random(recipe.seed * 41 + op.salt)
                val region = op.region ?: listOf(0, 0, w, h)
                val elevField = op.elevationField?.let { name ->
                    fields[name] ?: throw RecipeException("Map ${recipe.id}: nodes references unknown elevationField '$name'")
                }
                val pool = ArrayList<Pair<Int, Int>>()
                for (y in region[1] until minOf(region[1] + region[3], h)) for (x in region[0] until minOf(region[0] + region[2], w)) {
                    val c = at(x, y)
                    if (c.terrain !in allowed || c.occupied || c.blocked || c.attribute != null) continue
                    if (elevField != null) {
                        val ev = elevField[y * w + x]
                        if (ev < op.elevationMin || ev > op.elevationMax) continue
                    }
                    pool += x to y
                }
                val wanted = op.count ?: (pool.size / op.perTiles.coerceAtLeast(1))
                val ordered: List<Pair<Int, Int>> = if (op.noiseScale > 0f) {
                    val ox = recipe.worldX ?: 0
                    val oy = recipe.worldY ?: 0
                    val baseSeed = (lastWorldGen?.seed ?: recipe.seed) + op.salt * 7919L + op.resourceId * 131L
                    val scale = op.noiseScale.coerceAtLeast(1f)
                    val bias = op.noiseBias.coerceIn(0f, 1f)
                    val scored = ArrayList<Pair<Pair<Int, Int>, Float>>(pool.size)
                    for (pt in pool) {
                        val wx = (ox + pt.first).toFloat()
                        val wy = (oy + pt.second).toFloat()
                        var sx = wx / scale
                        var sy = wy / scale
                        if (op.noiseWarp > 0f) {
                            val k = scale * 1.7f
                            sx += NoiseField.gradient(wx / k + 31.7f, wy / k + 11.3f, baseSeed + 101L) * op.noiseWarp / scale
                            sy += NoiseField.gradient(wx / k - 17.9f, wy / k + 47.1f, baseSeed + 202L) * op.noiseWarp / scale
                        }
                        val raw = NoiseField.fbm(sx, sy, baseSeed, op.noiseOctaves, op.noisePersistence)
                        val nv = (if (op.ridged) 1f - abs(raw * 2.4f) else 0.5f + raw * 1.3f).coerceIn(0f, 1f)
                        if (nv >= op.noiseThreshold) {
                            val score = nv * bias + rnd.nextFloat() * (1f - bias)
                            scored += pt to score
                        }
                    }
                    scored.sortByDescending { it.second }
                    scored.map { it.first }
                } else {
                    pool.shuffle(rnd)
                    pool
                }
                val placed = ArrayList<Pair<Int, Int>>()
                for ((x, y) in ordered) {
                    if (placed.size >= wanted) break
                    if (placed.any { abs(it.first - x) < op.spacing && abs(it.second - y) < op.spacing }) continue
                    val name = op.props[rnd.nextInt(op.props.size)]
                    val p = index.props[name] ?: throw RecipeException("Map ${recipe.id}: unknown prop '$name'")
                    val px = x - p.w / 2
                    val py = y - p.h + 1
                    var ok = true
                    scan@ for (yy in py until py + p.h) for (xx in px until px + p.w) {
                        if (!inb(xx, yy)) { ok = false; break@scan }
                        val c = at(xx, yy)
                        if (c.occupied || c.blocked || c.terrain !in allowed || c.attribute != null) { ok = false; break@scan }
                    }
                    if (!ok) continue
                    val anchorCol = if (p.w == 3 && p.passableCols == listOf(0, 2)) 1 else p.w - 1
                    val extraOpen = if (p.w == 2) listOf(0) else emptyList()
                    placeProp(name, px, py, extraOpen, false)
                    at(px + anchorCol, py + p.h - 1).attribute = TileAttribute.ResourceNode(op.resourceId)
                    placed += x to y
                }
            }
            is StampOp -> {
                var sw = 0
                while (index.tiles.containsKey("${op.stamp}_s${sw}_0")) sw++
                var sh = 0
                while (index.tiles.containsKey("${op.stamp}_s0_$sh")) sh++
                if (sw == 0) throw RecipeException("Map ${recipe.id}: unknown stamp '${op.stamp}'")
                for (dy in 0 until sh) for (dx in 0 until sw) {
                    val t = index.tiles["${op.stamp}_s${dx}_$dy"] ?: throw RecipeException("Map ${recipe.id}: stamp '${op.stamp}' has no tile ($dx,$dy)")
                    if (!inb(op.x + dx, op.y + dy)) throw RecipeException("Map ${recipe.id}: stamp '${op.stamp}' at (${op.x},${op.y}) leaves the map")
                    at(op.x + dx, op.y + dy).stamp = TilePlacement(t.tilesetId, t.x, t.y)
                }
            }
            is TileOp -> {
                val t = index.tiles[op.tile] ?: throw RecipeException("Map ${recipe.id}: unknown tile '${op.tile}'")
                if (!inb(op.x, op.y)) throw RecipeException("Map ${recipe.id}: tile at (${op.x},${op.y}) leaves the map")
                val c = at(op.x, op.y)
                c.layers[op.layer] = TilePlacement(t.tilesetId, t.x, t.y)
                if (op.blocked) c.blocked = true
            }
            is WarpOp -> for (y in op.y until op.y + op.h) for (x in op.x until op.x + op.w) {
                if (!inb(x, y)) throw RecipeException("Map ${recipe.id}: warp at ($x,$y) leaves the map")
                at(x, y).attribute = TileAttribute.Warp(op.toMap, op.toX, op.toY)
            }
            is SpawnOp -> {
                if (!inb(op.x, op.y)) throw RecipeException("Map ${recipe.id}: spawn at (${op.x},${op.y}) leaves the map")
                spawns += MapNpcSpawnSlot(spawns.size, op.npcId, op.x, op.y, op.respawnTicks)
                at(op.x, op.y).occupied = true
            }
            is CampsOp -> {
                val before = spawns.size
                compileCamps(recipe, op, w, h, ::at, ::inb, ids, recipe.terrains, names, spawns)
                for (i in before until spawns.size) campSlots += i
            }
            is CleanupOp -> {
                val protectIds = op.protect.map(::terrain).toSet()
                val dirs = listOf(1 to 0, -1 to 0, 0 to 1, 0 to -1)
                for (pass in 0 until op.passes.coerceAtLeast(0)) {
                    val snapshot = IntArray(w * h) { grid[it].terrain }
                    for (y in 0 until h) for (x in 0 until w) {
                        val cur = snapshot[y * w + x]
                        if (cur in protectIds) continue
                        var same = 0
                        val counts = HashMap<Int, Int>(4)
                        for ((dx, dy) in dirs) {
                            val nx = x + dx; val ny = y + dy
                            if (!inb(nx, ny)) continue
                            val nt = snapshot[ny * w + nx]
                            if (nt == cur) same++ else counts[nt] = (counts[nt] ?: 0) + 1
                        }
                        if (same <= 1 && counts.isNotEmpty()) {
                            val best = counts.entries
                                .sortedWith(compareByDescending<Map.Entry<Int, Int>> { it.value }.thenBy { it.key in protectIds })
                                .first().key
                            at(x, y).terrain = best
                        }
                    }
                }
                if (op.minArea > 1) {
                    val seen = BooleanArray(w * h)
                    for (start in 0 until w * h) {
                        if (seen[start]) continue
                        val tt = grid[start].terrain
                        if (tt in protectIds) { seen[start] = true; continue }
                        val comp = ArrayList<Int>()
                        val borderCounts = HashMap<Int, Int>(4)
                        val stack = ArrayDeque<Int>()
                        stack.add(start); seen[start] = true
                        while (stack.isNotEmpty()) {
                            val i = stack.removeLast(); comp += i
                            val x = i % w; val y = i / w
                            for ((dx, dy) in dirs) {
                                val nx = x + dx; val ny = y + dy
                                if (!inb(nx, ny)) continue
                                val j = ny * w + nx
                                val nt = grid[j].terrain
                                if (nt == tt) {
                                    if (!seen[j]) { seen[j] = true; stack.add(j) }
                                } else {
                                    borderCounts[nt] = (borderCounts[nt] ?: 0) + 1
                                }
                            }
                        }
                        if (comp.size < op.minArea && borderCounts.isNotEmpty()) {
                            val replacement = borderCounts.entries
                                .sortedWith(compareByDescending<Map.Entry<Int, Int>> { it.value }.thenBy { it.key in protectIds })
                                .first().key
                            for (i in comp) grid[i].terrain = replacement
                        }
                    }
                }
            }
        }

        val terrainIds = grid.map { it.terrain }
        val baseId = terrain(recipe.base)
        val worldGenRules = lastWorldGen?.rules?.map { r -> terrain(r.terrain) to r.ranges }
        val worldOx = recipe.worldX
        val worldOy = recipe.worldY
        val outsideTerrain: ((Int, Int) -> Int?)? = if (lastWorldGen != null && worldGenRules != null && worldOx != null && worldOy != null) {
            val wg = lastWorldGen
            { nx, ny ->
                val values = WorldNoise.sample(wg, worldOx + nx, worldOy + ny)
                worldGenRules.firstOrNull { (_, ranges) ->
                    ranges.all { (field, r) -> (values[field] ?: return@all false).let { v -> v >= r[0] && (v < r[1] || r[1] >= 1f) } }
                }?.first ?: baseId
            }
        } else null
        val cells = ArrayList<MapCell>(w * h)
        for (y in 0 until h) for (x in 0 until w) {
            val c = at(x, y)
            val def = recipe.terrains.getValue(names[c.terrain])
            val layers = LinkedHashMap<MapLayer, TilePlacement>()
            var alphaOverlay: TilePlacement? = null
            if (c.stamp != null || c.groundOverride != null) {
                layers[MapLayer.GROUND] = c.stamp ?: c.groundOverride!!
            } else if (def.alphaAutotile && def.autotile != null) {
                val (gTile, oTile) = groundWithAlpha(recipe, index, def, names, terrainIds, baseId, w, h, x, y, outsideTerrain)
                layers[MapLayer.GROUND] = gTile
                alphaOverlay = oTile
            } else {
                layers[MapLayer.GROUND] = ground(recipe, index, def, names, terrainIds, w, h, x, y, outsideTerrain)
            }
            if (alphaOverlay != null) {
                layers[MapLayer.MASK_1] = alphaOverlay
                for ((layer, placement) in c.layers) {
                    if (layer == MapLayer.MASK_1) layers[MapLayer.MASK_2] = placement
                    else layers[layer] = placement
                }
            } else {
                layers.putAll(c.layers)
            }
            val blocked = (def.blocked && !c.open && c.groundOverride == null) || c.blocked
            val attr = c.attribute ?: if (blocked) TileAttribute.Blocked else TileAttribute.None
            cells += MapCell(layers, attr)
        }
        for (sp in spawns) {
            val a = cells[sp.spawnY * w + sp.spawnX].attribute
            if (a == TileAttribute.Blocked) throw RecipeException("Map ${recipe.id}: npc ${sp.npcId} spawns on a blocked tile (${sp.spawnX},${sp.spawnY})")
        }
        var finalSpawns: List<MapNpcSpawnSlot> = spawns
        recipe.anchor?.let { a ->
            val seen = BooleanArray(w * h)
            val queue = ArrayDeque<Int>()
            if (!inb(a[0], a[1]) || cells[a[1] * w + a[0]].attribute == TileAttribute.Blocked) throw RecipeException("Map ${recipe.id}: anchor (${a[0]},${a[1]}) is not walkable")
            seen[a[1] * w + a[0]] = true
            queue.add(a[1] * w + a[0])
            while (queue.isNotEmpty()) {
                val i = queue.removeFirst()
                for ((dx, dy) in listOf(1 to 0, -1 to 0, 0 to 1, 0 to -1)) {
                    val nx = i % w + dx
                    val ny = i / w + dy
                    if (!inb(nx, ny) || seen[ny * w + nx] || cells[ny * w + nx].attribute == TileAttribute.Blocked) continue
                    seen[ny * w + nx] = true
                    queue.add(ny * w + nx)
                }
            }
            for ((i, sp) in spawns.withIndex()) if (i !in campSlots && !seen[sp.spawnY * w + sp.spawnX]) {
                throw RecipeException("Map ${recipe.id}: npc ${sp.npcId} at (${sp.spawnX},${sp.spawnY}) cannot be reached from the anchor")
            }
            finalSpawns = spawns.filterIndexed { i, sp -> i !in campSlots || seen[sp.spawnY * w + sp.spawnX] }
                .mapIndexed { n, sp -> sp.copy(slotIndex = n) }
        }
        val map = MapDefinition(
            id = recipe.id, name = recipe.name, width = w, height = h, moral = recipe.moral, bgmTrackId = recipe.bgm,
            isIndoors = recipe.indoors, zoneId = recipe.zoneId, instanced = recipe.instanced, instanceOwner = recipe.instanceOwner,
            neighbors = recipe.neighbors, cells = cells, npcSpawns = finalSpawns, worldX = recipe.worldX, worldY = recipe.worldY
        )
        val symbols = "abcdefghijklmnopqrstuvwxyz"
        val legend = names.withIndex().associate { (i, n) -> symbols[i % symbols.length].toString() to n }
        val terrainRows = (0 until h).map { y -> (0 until w).joinToString("") { x -> symbols[at(x, y).terrain % symbols.length].toString() } }
        val blockedRows = (0 until h).map { y -> (0 until w).joinToString("") { x -> if (cells[y * w + x].attribute == TileAttribute.Blocked) "#" else "." } }
        // 'o' marks a cell something sits on (a prop, a cliff face, a ramp, a reserved landing): no camp or prop was allowed there.
        val occupiedRows = (0 until h).map { y -> (0 until w).joinToString("") { x -> if (at(x, y).occupied) "o" else "." } }
        return Built(
            map = map,
            analysis = MapAnalysis(recipe.id, recipe.name, w, h, legend, terrainRows, blockedRows, occupiedRows, finalSpawns.map { listOf(it.npcId, it.spawnX, it.spawnY) }),
            fields = fields,
            terraceThresholds = terraceThresholds.distinct().sorted()
        )
    }


    /** The [TerraceOp] work: levels from a stored field, plateau ground, south-facing cliff faces, and ramps through them. */
    private fun terrace(
        recipe: MapRecipe, op: TerraceOp, index: TileIndex, w: Int, h: Int, fields: Map<String, FloatArray>,
        terrain: (String) -> Int, at: (Int, Int) -> Cell
    ) {
        val f = fields[op.field] ?: throw RecipeException("Map ${recipe.id}: terrace needs a noise op with store \"${op.field}\" before it")
        if (op.terrains.size != op.thresholds.size) throw RecipeException("Map ${recipe.id}: terrace needs one terrain per threshold")
        fun tile(part: String) = index.tiles["${op.set}_$part"] ?: throw RecipeException("Map ${recipe.id}: unknown wall tile '${op.set}_$part'")
        val names = recipe.terrains.keys.toList()
        fun blockedTerrain(c: Cell) = recipe.terrains.getValue(names[c.terrain]).blocked
        val region = op.region ?: listOf(0, 0, w, h)
        fun inRegion(x: Int, y: Int) = x in region[0] until region[0] + region[2] && y in region[1] until region[1] + region[3]
        val level = IntArray(w * h)
        // Sampling the field in bands of rowStep rows puts every plateau's south edge on one of a few rows, so cliff faces run
        // horizontally in long stretches (like stepped terraces) instead of breaking into one-tile stairs along a diagonal.
        val step = op.rowStep.coerceAtLeast(1)
        for (y in 0 until h) for (x in 0 until w) if (inRegion(x, y)) {
            val v = f[minOf(h - 1, (y / step) * step + step / 2) * w + x]
            level[y * w + x] = op.thresholds.count { v >= it }
        }
        fun lv(x: Int, y: Int) = if (x in 0 until w && y in 0 until h) level[y * w + x] else 0
        // Level off slivers: a run of plateau narrower than minWidth or shallower than minDepth drops a level, so every cliff
        // face has two rows of plateau to be drawn on and a plateau is wide enough to walk.
        for (pass in 0 until 4) {
            var changed = false
            for (y in 0 until h) for (x in 0 until w) {
                val l = lv(x, y)
                if (l == 0) continue
                var left = x
                while (lv(left - 1, y) >= l) left--
                var right = x
                while (lv(right + 1, y) >= l) right++
                var up = y
                while (lv(x, up - 1) >= l) up--
                var down = y
                while (lv(x, down + 1) >= l) down++
                if (right - left + 1 < op.minWidth || down - up + 1 < op.minDepth) { level[y * w + x] = l - 1; changed = true }
            }
            if (!changed) break
        }
        for (y in 0 until h) for (x in 0 until w) if (lv(x, y) > 0) at(x, y).terrain = terrain(op.terrains[lv(x, y) - 1])
        // Cliff faces: the plateau cell whose southern neighbour is lower is the plinth (bot), the one above it the cornice (top).
        val face = HashMap<Int, String>()
        for (y in 0 until h - 1) for (x in 0 until w) {
            val l = lv(x, y)
            if (l > 0 && lv(x, y + 1) < l) {
                face[y * w + x] = "bot"
                if (lv(x, y - 1) >= l) face[(y - 1) * w + x] = "top"
            }
        }
        // Ramps: along each run of faces, open a gap every rampEvery tiles (position fixed by a hash, so it is stable).
        val ramp = HashSet<Int>()
        if (op.ramps) {
            for (y in 0 until h - 1) {
                var x = 0
                while (x < w) {
                    if (face[y * w + x] != "bot") { x++; continue }
                    var end = x
                    while (end + 1 < w && face[y * w + end + 1] == "bot" && lv(end + 1, y) == lv(x, y)) end++
                    val run = end - x + 1
                    if (run >= op.rampWidth + 2) {
                        val slots = maxOf(1, run / op.rampEvery)
                        for (k in 0 until slots) {
                            val span = run - op.rampWidth - 1
                            val start = x + 1 + (if (span <= 0) 0 else (hash(x + k * 31, y, recipe.seed + op.salt) % (span + 1)))
                            // Only where the ground below can be walked on.
                            if ((start until start + op.rampWidth).all { cx -> !blockedTerrain(at(cx, y + 1)) }) {
                                for (cx in start until start + op.rampWidth) { ramp += y * w + cx; ramp += (y - 1) * w + cx }
                            }
                        }
                    }
                    x = end + 1
                }
            }
        }
        val rampTerrain = op.rampTerrain?.let(terrain)
        for ((i, kind) in face) {
            val x = i % w
            val y = i / w
            val cell = at(x, y)
            cell.occupied = true
            if (i in ramp) {
                cell.terrain = rampTerrain ?: at(x, y + 1).terrain
                continue
            }
            val l = lv(x, y)
            fun same(nx: Int) = nx in 0 until w && face[y * w + nx] == kind && (y * w + nx) !in ramp && lv(nx, y) == l
            val side = when {
                !same(x - 1) && !same(x + 1) -> "center"
                !same(x - 1) -> "left"
                !same(x + 1) -> "right"
                else -> "center"
            }
            val t = tile("${kind}_$side")
            cell.groundOverride = TilePlacement(t.tilesetId, t.x, t.y)
            cell.blocked = true
        }
        for (i in ramp) at(i % w, i / w).occupied = true
    }

    /** Seamless world-space terracing driven by a prior [WorldGenOp]'s noise field. */
    private fun worldTerrace(
        recipe: MapRecipe,
        op: WorldTerraceOp,
        wg: WorldGenOp?,
        index: TileIndex,
        w: Int,
        h: Int,
        names: List<String>,
        at: (Int, Int) -> Cell
    ) {
        if (wg == null) throw RecipeException("Map ${recipe.id}: worldTerrace requires a worldgen op before it")
        val ox = recipe.worldX ?: 0
        val oy = recipe.worldY ?: 0
        val pad = 8
        val pw = w + pad * 2
        val ph = h + pad * 2
        val step = op.rowStep.coerceAtLeast(1)
        val level = IntArray(pw * ph)
        for (gy in 0 until ph) {
            val wy = oy + gy - pad
            val snappedWy = Math.floorDiv(wy, step) * step + step / 2
            for (gx in 0 until pw) {
                val wx = ox + gx - pad
                val v = WorldNoise.sample(wg, wx, snappedWy)[op.field] ?: 0f
                level[gy * pw + gx] = op.thresholds.count { v >= it }
            }
        }
        fun lv(gx: Int, gy: Int) = if (gx in 0 until pw && gy in 0 until ph) level[gy * pw + gx] else 0
        // Strip narrow/shallow slivers on the padded world grid so every border matches identically
        for (pass in 0 until 4) {
            var changed = false
            for (gy in 1 until ph - 1) for (gx in 1 until pw - 1) {
                val l = lv(gx, gy)
                if (l == 0) continue
                var left = gx; while (left > 0 && lv(left - 1, gy) >= l) left--
                var right = gx; while (right < pw - 1 && lv(right + 1, gy) >= l) right++
                var up = gy; while (up > 0 && lv(gx, up - 1) >= l) up--
                var down = gy; while (down < ph - 1 && lv(gx, down + 1) >= l) down++
                if (right - left + 1 < op.minWidth || down - up + 1 < op.minDepth) {
                    level[gy * pw + gx] = l - 1
                    changed = true
                }
            }
            if (!changed) break
        }
        // Detect south-facing 1-row cliff ledges (crisp single-step elevation rather than tall freestanding walls)
        val face = HashMap<Int, String>()
        for (gy in 1 until ph - 1) for (gx in 0 until pw) {
            val l = lv(gx, gy)
            if (l > 0 && lv(gx, gy + 1) < l) {
                face[gy * pw + gx] = "top"
            }
        }
        // Remove short isolated cliff runs (< 14 tiles) so slopes never leave awkward narrow freestanding walls
        val minRun = maxOf(14, op.rampWidth + 4)
        for (gy in 1 until ph - 1) {
            var gx = 0
            while (gx < pw) {
                if (face[gy * pw + gx] != "top") { gx++; continue }
                var end = gx
                while (end + 1 < pw && face[gy * pw + end + 1] == "top" && lv(end + 1, gy) == lv(gx, gy)) end++
                if (end - gx + 1 < minRun) {
                    for (cx in gx..end) {
                        face.remove(gy * pw + cx)
                    }
                }
                gx = end + 1
            }
        }
        // World-aligned staircase placement along each cliff run
        val ramp = HashMap<Int, String>() // cell index -> "left" | "center" | "right"
        if (op.ramps) {
            val rw = op.rampWidth.coerceAtLeast(1)
            for (gy in 1 until ph - 1) {
                var gx = 0
                while (gx < pw) {
                    if (face[gy * pw + gx] != "top") { gx++; continue }
                    var end = gx
                    while (end + 1 < pw && face[gy * pw + end + 1] == "top" && lv(end + 1, gy) == lv(gx, gy)) end++
                    val run = end - gx + 1
                    if (run >= rw + 2) {
                        val slots = maxOf(1, run / op.rampEvery.coerceAtLeast(rw + 2))
                        for (k in 0 until slots) {
                            val span = run - rw - 1
                            val wy = oy + gy - pad
                            val wxStart = ox + gx - pad
                            val start = gx + 1 + (if (span <= 0) 0 else (hash(wxStart + k * 37, wy, wg.seed + op.salt) % (span + 1)))
                            for (rc in 0 until rw) {
                                val cx = start + rc
                                val side = when {
                                    rw == 1 -> "center"
                                    rc == 0 -> "left"
                                    rc == rw - 1 -> "right"
                                    else -> "center"
                                }
                                ramp[gy * pw + cx] = side
                            }
                        }
                    }
                    gx = end + 1
                }
            }
        }
        val skipSet = op.skipTerrains.toSet()
        fun tileOrNull(setName: String, part: String) = index.tiles["${setName}_$part"]
        fun tile(setName: String, part: String) = tileOrNull(setName, part)
            ?: tileOrNull(op.defaultSet, part)
            ?: throw RecipeException("Map ${recipe.id}: unknown cliff tile '${setName}_$part'")

        // Pick one consistent biome cliff set per contiguous horizontal cliff run so stairs/walls never split color mid-run
        val runSet = HashMap<Int, String>()
        for (gy in 1 until ph - 1) {
            var gx = 0
            while (gx < pw) {
                if (face[gy * pw + gx] != "top") { gx++; continue }
                var end = gx
                while (end + 1 < pw && face[gy * pw + end + 1] == "top" && lv(end + 1, gy) == lv(gx, gy)) end++
                val midX = ((gx + end) / 2 - pad).coerceIn(0, w - 1)
                val midY = (gy - pad).coerceIn(0, h - 1)
                val chosen = op.sets[names[at(midX, midY).terrain]] ?: op.defaultSet
                for (cx in gx..end) {
                    runSet[gy * pw + cx] = chosen
                }
                gx = end + 1
            }
        }

        for (y in 0 until h) for (x in 0 until w) {
            val gx = x + pad
            val gy = y + pad
            val kind = face[gy * pw + gx] ?: continue
            val cell = at(x, y)
            val tName = names[cell.terrain]
            if (tName in skipSet || cell.occupied || cell.groundOverride != null) continue
            val setName = runSet[gy * pw + gx] ?: op.sets[tName] ?: op.defaultSet
            val stairSide = ramp[gy * pw + gx]
            if (stairSide != null) {
                val belowWalkable = y + 1 >= h || names[at(x, y + 1).terrain] !in skipSet
                if (belowWalkable) {
                    val st = tile(setName, "stair_${kind}_$stairSide")
                    cell.layers[MapLayer.MASK_1] = TilePlacement(st.tilesetId, st.x, st.y)
                    cell.open = true
                    cell.blocked = false
                    cell.occupied = true
                    continue
                }
            }
            val l = lv(gx, gy)
            fun same(ngx: Int) = ngx in 0 until pw && face[gy * pw + ngx] == kind && (gy * pw + ngx) !in ramp && lv(ngx, gy) == l
            val side = when {
                !same(gx - 1) && !same(gx + 1) -> "center"
                !same(gx - 1) -> "left"
                !same(gx + 1) -> "right"
                else -> "center"
            }
            val t = tile(setName, "${kind}_$side")
            cell.layers[MapLayer.MASK_1] = TilePlacement(t.tilesetId, t.x, t.y)
            cell.blocked = true
            cell.occupied = true
            // Place soft drop shadow on the walkable row directly south of the 1-tile cliff base
            if (y + 1 < h) {
                val below = at(x, y + 1)
                val belowName = names[below.terrain]
                if (belowName !in skipSet && face[(gy + 1) * pw + gx] == null && below.groundOverride == null) {
                    tileOrNull(setName, "shadow_$side")?.let { sh ->
                        val placement = TilePlacement(sh.tilesetId, sh.x, sh.y)
                        if (MapLayer.MASK_1 !in below.layers) below.layers[MapLayer.MASK_1] = placement
                        else if (MapLayer.MASK_2 !in below.layers) below.layers[MapLayer.MASK_2] = placement
                    }
                }
            }
        }
    }

    private fun baseTile(recipe: MapRecipe, index: TileIndex, def: TerrainDef, x: Int, y: Int): TilePlacement {
        if (def.animatedFrames > 1) animated(index, def)?.let { return it }
        return plainTile(recipe, index, def, x, y)
    }

    /**
     * The tile for one cell of [def] without autotiling: a block cell by world position when the tile was drawn across a
     * block, else a variant by position hash; then a tone copy by a slow world noise when [TerrainDef.toneScaleTiles] is set.
     */
    private fun plainTile(recipe: MapRecipe, index: TileIndex, def: TerrainDef, x: Int, y: Int): TilePlacement {
        val hx = (recipe.worldX ?: 0) + x
        val hy = (recipe.worldY ?: 0) + y
        val name: String
        var bw = 1
        while (bw < 8 && index.tiles.containsKey("${def.tile}_b${bw}_0")) bw++
        var bh = 1
        while (bh < 8 && index.tiles.containsKey("${def.tile}_b0_$bh")) bh++
        if (bw > 1 || bh > 1) {
            if (!index.tiles.containsKey(def.tile)) throw RecipeException("Map ${recipe.id}: unknown tile '${def.tile}'")
            val bx = Math.floorMod(hx, bw)
            val by = Math.floorMod(hy, bh)
            name = if (bx == 0 && by == 0) def.tile else "${def.tile}_b${bx}_$by"
        } else {
            val variants = ArrayList<String>()
            if (index.tiles.containsKey(def.tile)) variants += def.tile
            var v = 1
            while (index.tiles.containsKey("${def.tile}_v$v")) { variants += "${def.tile}_v$v"; v++ }
            if (variants.isEmpty()) throw RecipeException("Map ${recipe.id}: unknown tile '${def.tile}'")
            name = variants[hash(hx, hy, recipe.seed) % variants.size]
        }
        var toned = name
        if (def.toneScaleTiles > 0) {
            var tones = 0
            while (index.tiles.containsKey("${name}_t${tones + 1}")) tones++
            val k = toneAt(hx, hy, def.toneScaleTiles, tones, recipe.seed)
            if (k > 0) toned = "${name}_t$k"
        }
        val p = index.tiles[toned] ?: throw RecipeException("Map ${recipe.id}: unknown tile '$toned'")
        return TilePlacement(p.tilesetId, p.x, p.y)
    }

    private fun groundWithAlpha(
        recipe: MapRecipe,
        index: TileIndex,
        def: TerrainDef,
        names: List<String>,
        terrains: List<Int>,
        baseId: Int,
        w: Int,
        h: Int,
        x: Int,
        y: Int,
        outsideTerrain: ((Int, Int) -> Int?)? = null
    ): Pair<TilePlacement, TilePlacement?> {
        val self = terrains[y * w + x]
        fun neighborTerrain(nx: Int, ny: Int): Int? =
            if (nx in 0 until w && ny in 0 until h) terrains[ny * w + nx] else outsideTerrain?.invoke(nx, ny)
        fun joined(nx: Int, ny: Int): Boolean {
            val t = neighborTerrain(nx, ny) ?: return true
            if (t == self || names[t] in def.joins) return true
            val other = recipe.terrains.getValue(names[t])
            // Walkable land never feathers into blocked water (water's own alpha autotile feathers over the land bank).
            if (!def.blocked && other.blocked) return true
            // Between two alpha-autotiled terrains of the same walkability, only the higher-index terrain feathers over the lower one
            // so adjacent alpha terrains never double-feather into a recessed double-border seam.
            if (def.alphaAutotile && other.alphaAutotile && def.blocked == other.blocked && self < t) return true
            return false
        }
        val auto = index.autotiles[def.autotile!!] ?: throw RecipeException("Map ${recipe.id}: unknown autotile '${def.autotile}'")
        val mask = AutotileBitmask.blobMask(
            n = joined(x, y - 1), ne = joined(x + 1, y - 1), e = joined(x + 1, y), se = joined(x + 1, y + 1),
            s = joined(x, y + 1), sw = joined(x - 1, y + 1), w = joined(x - 1, y), nw = joined(x - 1, y - 1)
        )
        if (mask == 255) {
            if (def.animatedFrames > 1) {
                animated(index, def)?.let { return it to null }
            }
            return baseTile(recipe, index, def, x, y) to null
        }
        // Pick the most common non-joined neighbor terrain to show through the transparent edge
        var bestId = baseId
        val counts = HashMap<Int, Int>(4)
        var bestCount = 0
        for ((dx, dy) in listOf(0 to -1, 1 to 0, 0 to 1, -1 to 0, 1 to -1, 1 to 1, -1 to 1, -1 to -1)) {
            val nx = x + dx; val ny = y + dy
            val nt = neighborTerrain(nx, ny) ?: continue
            if (joined(nx, ny)) continue
            val ntDef = recipe.terrains.getValue(names[nt])
            if (!def.blocked && ntDef.blocked) continue
            val weight = if (dx == 0 || dy == 0) 2 else 1
            val c = (counts[nt] ?: 0) + weight
            counts[nt] = c
            if (c > bestCount) { bestCount = c; bestId = nt }
        }
        val underTile = baseTile(recipe, index, recipe.terrains.getValue(names[bestId]), x, y)
        val cell = auto.cells[mask] ?: throw RecipeException("Map ${recipe.id}: autotile '${def.autotile}' has no cell for mask $mask")
        return underTile to TilePlacement(auto.tilesetId, cell.first, cell.second)
    }

    private fun ground(
        recipe: MapRecipe, index: TileIndex, def: TerrainDef, names: List<String>, terrains: List<Int>, w: Int, h: Int, x: Int, y: Int,
        outsideTerrain: ((Int, Int) -> Int?)? = null
    ): TilePlacement {
        val self = terrains[y * w + x]
        fun joined(nx: Int, ny: Int): Boolean {
            val t = if (nx in 0 until w && ny in 0 until h) terrains[ny * w + nx] else (outsideTerrain?.invoke(nx, ny) ?: return true)
            return t == self || names[t] in def.joins
        }
        if (def.autotile != null) {
            val auto = index.autotiles[def.autotile] ?: throw RecipeException("Map ${recipe.id}: unknown autotile '${def.autotile}'")
            val mask = AutotileBitmask.blobMask(
                n = joined(x, y - 1), ne = joined(x + 1, y - 1), e = joined(x + 1, y), se = joined(x + 1, y + 1),
                s = joined(x, y + 1), sw = joined(x - 1, y + 1), w = joined(x - 1, y), nw = joined(x - 1, y - 1)
            )
            if (mask == 255 && def.animatedFrames > 1) animated(index, def)?.let { return it }
            val cell = auto.cells[mask] ?: throw RecipeException("Map ${recipe.id}: autotile '${def.autotile}' has no cell for mask $mask")
            return TilePlacement(auto.tilesetId, cell.first, cell.second)
        }
        if (def.animatedFrames > 1) animated(index, def)?.let { return it }
        return plainTile(recipe, index, def, x, y)
    }

    private fun animated(index: TileIndex, def: TerrainDef): TilePlacement? {
        val p = index.tiles["${def.tile}_f0"] ?: return null
        return TilePlacement(p.tilesetId, p.x, p.y, animationFrames = def.animatedFrames, animationSpeedMs = def.animationSpeedMs)
    }

    private fun compileCamps(
        recipe: MapRecipe, op: CampsOp, w: Int, h: Int, at: (Int, Int) -> Cell, inb: (Int, Int) -> Boolean,
        ids: Map<String, Int>, defs: Map<String, TerrainDef>, names: List<String>, spawns: MutableList<MapNpcSpawnSlot>
    ) {
        require(op.npcIds.isNotEmpty()) { "camps needs at least one npc id" }
        val allowed = op.terrains.map { ids[it] ?: throw RecipeException("Map ${recipe.id}: unknown terrain '$it'") }.toSet()
        val region = op.region ?: listOf(0, 0, w, h)
        fun eligible(x: Int, y: Int): Boolean {
            if (!inb(x, y) || x !in region[0] until region[0] + region[2] || y !in region[1] until region[1] + region[3]) return false
            val c = at(x, y)
            return c.terrain in allowed && !c.occupied && !c.blocked && !defs.getValue(names[c.terrain]).blocked && c.attribute == null
        }
        val pool = ArrayList<Pair<Int, Int>>()
        for (y in region[1] until minOf(region[1] + region[3], h)) for (x in region[0] until minOf(region[0] + region[2], w)) if (eligible(x, y)) pool += x to y
        if (pool.isEmpty()) return
        val rnd = Random(recipe.seed * 17 + op.salt)
        val avg = (op.sizeMin + op.sizeMax) / 2f
        val campCount = op.camps ?: (pool.size / (op.tilesPerEnemy * avg)).toInt().coerceAtLeast(1)
        val centres = ArrayList<Pair<Int, Int>>()
        val used = HashSet<Pair<Int, Int>>()
        var attempts = 0
        while (centres.size < campCount && attempts < campCount * 80) {
            attempts++
            val c = pool[rnd.nextInt(pool.size)]
            if (centres.any { abs(it.first - c.first) < op.spacing && abs(it.second - c.second) < op.spacing }) continue
            centres += c
            val npc = op.npcIds[(centres.size - 1) % op.npcIds.size]
            val size = rnd.nextInt(op.sizeMin, op.sizeMax + 1)
            var placed = 0
            var tries = 0
            while (placed < size && tries < size * 20) {
                tries++
                val x = c.first + rnd.nextInt(-op.radius, op.radius + 1)
                val y = c.second + rnd.nextInt(-op.radius, op.radius + 1)
                if (!eligible(x, y) || (x to y) in used) continue
                used += x to y
                spawns += MapNpcSpawnSlot(spawns.size, npc, x, y, op.respawnTicks)
                placed++
            }
        }
    }

    /**
     * Which of [tones] tone copies (0 = the plain tile) a cell at world ([wx], [wy]) takes: a two-octave noise with features
     * about [scale] tiles across, binned so the plain tile sits in the middle and the tones lie on either side of it (darker
     * and cooler one way, warmer and worn the other), so neighbouring patches differ by one step.
     */
    internal fun toneAt(wx: Int, wy: Int, scale: Int, tones: Int, seed: Long): Int {
        if (tones <= 0 || scale <= 0) return 0
        val order = listOf(5, 3, 2, 0, 1, 4, 6).filter { it <= tones }
        val n = NoiseField.fbm(wx / scale.toFloat(), wy / scale.toFloat(), seed + 4242L, 2, 0.5f)
        val v = ((n * 1.6f + 0.5f) * order.size).toInt().coerceIn(0, order.size - 1)
        return order[v]
    }

    internal fun hash(x: Int, y: Int, seed: Long): Int {
        var v = seed * -7046029254386353131L + x * 1664525L + y * 22695477L
        v = v xor (v ushr 29)
        v *= -4658895280553007687L
        v = v xor (v ushr 32)
        return (v and 0x7fffffffL).toInt()
    }

    private fun valueNoise(x: Float, y: Float, seed: Long): Float {
        val x0 = Math.floor(x.toDouble()).toInt()
        val y0 = Math.floor(y.toDouble()).toInt()
        val fx = x - x0
        val fy = y - y0
        fun v(ix: Int, iy: Int) = (hash(ix, iy, seed) % 10000) / 10000f
        val sx = fx * fx * (3 - 2 * fx)
        val sy = fy * fy * (3 - 2 * fy)
        val a = v(x0, y0) + (v(x0 + 1, y0) - v(x0, y0)) * sx
        val b = v(x0, y0 + 1) + (v(x0 + 1, y0 + 1) - v(x0, y0 + 1)) * sx
        return a + (b - a) * sy
    }
}
