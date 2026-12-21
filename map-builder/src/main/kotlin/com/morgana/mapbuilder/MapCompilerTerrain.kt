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

internal fun MapCompiler.terrace(
    recipe: MapRecipe, op: TerraceOp, index: TileIndex, w: Int, h: Int, fields: Map<String, FloatArray>,
    terrain: (String) -> Int, at: (Int, Int) -> MapCompiler.Cell
) {
    val f = fields[op.field] ?: throw RecipeException("Map ${recipe.id}: terrace needs a noise op with store \"${op.field}\" before it")
    if (op.terrains.size != op.thresholds.size) throw RecipeException("Map ${recipe.id}: terrace needs one terrain per threshold")
    fun tile(part: String) = index.tiles["${op.set}_$part"] ?: throw RecipeException("Map ${recipe.id}: unknown wall tile '${op.set}_$part'")
    val names = recipe.terrains.keys.toList()
    fun blockedTerrain(c: MapCompiler.Cell) = recipe.terrains.getValue(names[c.terrain]).blocked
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
internal fun MapCompiler.worldTerrace(
    recipe: MapRecipe,
    op: WorldTerraceOp,
    wg: WorldGenOp?,
    index: TileIndex,
    w: Int,
    h: Int,
    names: List<String>,
    at: (Int, Int) -> MapCompiler.Cell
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

internal fun MapCompiler.baseTile(recipe: MapRecipe, index: TileIndex, def: TerrainDef, x: Int, y: Int): TilePlacement {
    if (def.animatedFrames > 1) animated(index, def)?.let { return it }
    return plainTile(recipe, index, def, x, y)
}

/**
 * The tile for one cell of [def] without autotiling: a block cell by world position when the tile was drawn across a
 * block, else a variant by position hash; then a tone copy by a slow world noise when [TerrainDef.toneScaleTiles] is set.
 */
internal fun MapCompiler.plainTile(recipe: MapRecipe, index: TileIndex, def: TerrainDef, x: Int, y: Int): TilePlacement {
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

internal fun MapCompiler.groundWithAlpha(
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

internal fun MapCompiler.ground(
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

internal fun MapCompiler.animated(index: TileIndex, def: TerrainDef): TilePlacement? {
    val p = index.tiles["${def.tile}_f0"] ?: return null
    return TilePlacement(p.tilesetId, p.x, p.y, animationFrames = def.animatedFrames, animationSpeedMs = def.animationSpeedMs)
}

internal fun MapCompiler.compileCamps(
    recipe: MapRecipe, op: CampsOp, w: Int, h: Int, at: (Int, Int) -> MapCompiler.Cell, inb: (Int, Int) -> Boolean,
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
internal fun MapCompiler.toneAt(wx: Int, wy: Int, scale: Int, tones: Int, seed: Long): Int {
    if (tones <= 0 || scale <= 0) return 0
    val order = listOf(5, 3, 2, 0, 1, 4, 6).filter { it <= tones }
    val n = NoiseField.fbm(wx / scale.toFloat(), wy / scale.toFloat(), seed + 4242L, 2, 0.5f)
    val v = ((n * 1.6f + 0.5f) * order.size).toInt().coerceIn(0, order.size - 1)
    return order[v]
}

internal fun MapCompiler.hash(x: Int, y: Int, seed: Long): Int {
    var v = seed * -7046029254386353131L + x * 1664525L + y * 22695477L
    v = v xor (v ushr 29)
    v *= -4658895280553007687L
    v = v xor (v ushr 32)
    return (v and 0x7fffffffL).toInt()
}

internal fun MapCompiler.valueNoise(x: Float, y: Float, seed: Long): Float {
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
