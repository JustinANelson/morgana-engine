package com.morgana.domain.validation

import com.morgana.domain.content.ActionSkillDefinition
import com.morgana.domain.content.AnimationDefinition
import com.morgana.domain.content.WeaponSetDefinition
import com.morgana.domain.content.ClassDefinition
import com.morgana.domain.content.ContentSchema
import com.morgana.domain.content.NpcBehavior
import com.morgana.domain.content.NpcDefinition
import com.morgana.domain.content.RecipeDefinition
import com.morgana.domain.content.ResourceDefinition
import com.morgana.domain.content.ShopDefinition
import com.morgana.domain.content.SpellDefinition
import com.morgana.domain.content.SpellTargetType
import com.morgana.domain.event.CommonEventDefinition
import com.morgana.domain.event.CommonEventTrigger
import com.morgana.domain.event.EventCommand
import com.morgana.domain.event.GearUpgradeKind
import com.morgana.domain.event.EventCondition
import com.morgana.domain.event.EventConditionType
import com.morgana.domain.event.EventDefinition
import com.morgana.domain.event.QuestDefinition
import com.morgana.domain.event.QuestObjectiveType
import com.morgana.domain.game.GameDefinition
import com.morgana.domain.game.VitalRole
import com.morgana.domain.item.ItemDefinition
import com.morgana.domain.item.ItemStack
import com.morgana.domain.map.TileAnimation
import com.morgana.domain.map.FloorGeneration
import com.morgana.domain.map.MapDefinition
import com.morgana.domain.map.TileAttribute
import com.morgana.domain.spatial.Direction
import kotlinx.serialization.Serializable


// ---- Maps ----------------------------------------------------------------------------
internal fun ContentValidator.Collector.map(m: MapDefinition) {
    if (com.morgana.domain.sim.MapInstances.isInstanceId(m.id)) {
        error(ContentCollection.MAPS, m.id, "/id", "reserved_id", "Map ids from ${com.morgana.domain.sim.MapInstances.FIRST_ID} up are reserved for instances; pick a smaller id")
    }
    val col = ContentCollection.MAPS
    common(col, m.id, m.name, m.schemaVersion)
    if (m.tileSize != 32) error(col, m.id, "/tileSize", "invalid_tile_size", "tileSize must be 32 (got ${m.tileSize})")
    if (!ContentValidator.HEX_COLOR.matches(m.ambientLightHex)) error(col, m.id, "/ambientLightHex", "invalid_color", "Expected #RRGGBB or #RRGGBBAA, got '${m.ambientLightHex}'")
    val links = listOf(
        Triple("northMapId", m.neighbors.northMapId, Direction.UP),
        Triple("southMapId", m.neighbors.southMapId, Direction.DOWN),
        Triple("eastMapId", m.neighbors.eastMapId, Direction.RIGHT),
        Triple("westMapId", m.neighbors.westMapId, Direction.LEFT)
    )
    if ((m.worldX == null) != (m.worldY == null)) {
        error(col, m.id, "/worldX", "world_position_incomplete", "worldX and worldY go together: set both or neither")
    }
    val seamless = game.worldLayout?.enabled == true && m.worldX != null && m.worldY != null && !m.instanced
    if (seamless) {
        // In a seamless world the links are worked out from where maps sit, so the hand-written ones are not checked; instead the
        // placement is: no two maps may overlap, and where two maps meet the border should be open on both sides or neither.
        val layout = worldLayout
        for ((a, b) in layout.overlaps()) if (a == m.id) error(col, m.id, "/worldX", "world_overlap", "Map $a overlaps map $b in the world grid")
        if (game.worldLayout?.borderWarnings != false) for ((other, offset) in layout.around(m.id, 0)) {
            if (other.id < m.id) continue
            val bad = layout.mismatchedBorderTiles(m, other)
            if (bad.isNotEmpty()) {
                warn(col, m.id, "/worldX", "world_border_mismatch", "The border with map ${other.id} is open on one side and blocked on the other at ${bad.size} tile(s), first at world (${bad.first().x}, ${bad.first().y})")
            }
        }
    }
    for ((field, target, dir) in links) {
        if (target == 0 || seamless) continue
        val other = cat.maps[target]
        if (other == null) {
            mapLink(col, m.id, "/neighbors/$field", target, "Neighbor link")
        } else if (other.neighbors.neighborFor(dir.opposite()) != m.id) {
            warn(col, m.id, "/neighbors/$field", "non_reciprocal_neighbor", "Map $target does not link back to map ${m.id}")
        }
    }
    val zones = game.weather?.zones
    if (m.zoneId < 0) {
        error(col, m.id, "/zoneId", "invalid_weather_zone", "zoneId must be 0 or more")
    } else if (zones != null && m.zoneId != 0 && zones.none { it.id == m.zoneId }) {
        error(col, m.id, "/zoneId", "unknown_weather_zone", "Weather zone ${m.zoneId} is not defined in the game's weather zones")
    }
    if (m.instanceOwner == com.morgana.domain.map.InstanceOwner.GUILD && !m.instanced) {
        error(col, m.id, "/instanceOwner", "guild_owner_not_instanced", "instanceOwner GUILD only means something on an instanced map")
    }
    val seenRegions = mutableSetOf<String>()
    m.regions.forEachIndexed { ri, reg ->
        val ptr = "/regions/$ri"
        if (reg.id.isBlank()) {
            error(col, m.id, "$ptr/id", "blank_region_id", "Region id must not be blank")
        } else if (!seenRegions.add(reg.id)) {
            error(col, m.id, "$ptr/id", "duplicate_region_id", "Duplicate region id '${reg.id}'")
        }
        if (reg.width <= 0 || reg.height <= 0) {
            error(col, m.id, ptr, "invalid_region_size", "Region '${reg.id}' width and height must be positive")
        } else if (reg.x < 0 || reg.y < 0 || reg.x + reg.width > m.width || reg.y + reg.height > m.height) {
            error(col, m.id, ptr, "region_out_of_bounds", "Region '${reg.id}' (${reg.x},${reg.y} ${reg.width}x${reg.height}) exceeds map bounds ${m.width}x${m.height}")
        }
    }
    game.exploration?.revealAreas?.forEachIndexed { i, a ->
        if (a.mapId == m.id && (a.x >= m.width || a.y >= m.height)) {
            error(col, m.id, "/exploration/revealAreas/$i", "reveal_area_outside_map", "Reveal area '${a.name}' starts at (${a.x}, ${a.y}), outside this ${m.width} x ${m.height} map")
        }
    }
    if (game.arena?.mapId == m.id && !m.instanced) {
        error(col, m.id, "/instanced", "arena_not_instanced", "The arena map must be instanced so every match gets its own copy")
    }
    m.island?.let { isl ->
        com.morgana.domain.map.MapIsland.problems(isl).forEach { (f, msg) -> error(col, m.id, "/island/$f", "invalid_island", msg) }
    }
    m.grade?.let { gr ->
        com.morgana.domain.map.MapGrade.problems(gr).forEach { (f, msg) -> error(col, m.id, "/grade/$f", "invalid_grade", msg) }
    }
    m.motes?.let { mo ->
        com.morgana.domain.map.MapMotes.problems(mo).forEach { (f, msg) -> error(col, m.id, "/motes/$f", "invalid_motes", msg) }
    }
    if (m.parallax.size > com.morgana.domain.map.MapParallaxLayer.MAX_LAYERS) {
        error(col, m.id, "/parallax", "out_of_range", "A map may define at most ${com.morgana.domain.map.MapParallaxLayer.MAX_LAYERS} parallax layers")
    }
    m.parallax.forEachIndexed { pi, layer ->
        com.morgana.domain.map.MapParallaxLayer.problems(layer).forEach { (f, msg) ->
            error(col, m.id, "/parallax/$pi/$f", "invalid_parallax", msg)
        }
    }
    m.walls?.let { w ->
        if (w.faceRows !in com.morgana.domain.map.MapWalls.FACE_ROWS) {
            error(col, m.id, "/walls/faceRows", "out_of_range", "faceRows must be 1 to 3")
        }
    }
    m.scaling?.let { s ->
        if (!m.instanced) error(col, m.id, "/scaling", "scaling_not_instanced", "scaling only means something on an instanced map")
        if (s.maxMembers !in 1..50) error(col, m.id, "/scaling/maxMembers", "out_of_range", "maxMembers must be 1 to 50")
        if (s.hpPercentPerMember !in 0..1000) error(col, m.id, "/scaling/hpPercentPerMember", "out_of_range", "hpPercentPerMember must be 0 to 1000")
        if (s.attackPercentPerMember !in 0..1000) error(col, m.id, "/scaling/attackPercentPerMember", "out_of_range", "attackPercentPerMember must be 0 to 1000")
        if (s.xpPercentPerMember !in 0..1000) error(col, m.id, "/scaling/xpPercentPerMember", "out_of_range", "xpPercentPerMember must be 0 to 1000")
        if (s.percentPerLevel !in 0..50) error(col, m.id, "/scaling/percentPerLevel", "out_of_range", "percentPerLevel must be 0 to 50")
        if (s.maxLevelShift !in 0..100) error(col, m.id, "/scaling/maxLevelShift", "out_of_range", "maxLevelShift must be 0 to 100")
        if (s.percentPerDepth !in 0..200) error(col, m.id, "/scaling/percentPerDepth", "out_of_range", "percentPerDepth must be 0 to 200")
        if (s.tiers.size > 8) error(col, m.id, "/scaling/tiers", "out_of_range", "A dungeon offers at most 8 difficulty tiers")
        if (s.tiers.isNotEmpty() && s.tierVariable.isBlank()) error(col, m.id, "/scaling/tierVariable", "missing_required", "Difficulty tiers need a tierVariable")
        s.tiers.forEachIndexed { ti, t ->
            val tp = "/scaling/tiers/$ti"
            if (t.name.isBlank()) error(col, m.id, "$tp/name", "missing_required", "A difficulty tier needs a name")
            for ((field, v) in listOf("hpPercent" to t.hpPercent, "attackPercent" to t.attackPercent, "xpPercent" to t.xpPercent, "dropRatePercent" to t.dropRatePercent)) {
                if (v !in 10..1000) error(col, m.id, "$tp/$field", "out_of_range", "$field must be 10 to 1000")
            }
            if (t.minLevel < 1) error(col, m.id, "$tp/minLevel", "out_of_range", "minLevel must be at least 1")
        }
    }
    if (m.instanced && links.any { it.second != 0 }) {
        error(col, m.id, "/instanced", "instanced_with_neighbors", "An instanced map cannot have neighbouring maps (instances are always entered through a warp)")
    }
    m.cells.forEachIndexed { idx, cell ->
        if (cell.elevation !in 0..8) {
            error(col, m.id, "/cells/$idx/elevation", "invalid_elevation", "Cell elevation must be 0 to 8 (got ${cell.elevation})")
        }
    }
    val slots = mutableSetOf<Int>()
    m.npcSpawns.forEachIndexed { i, s ->
        val p = "/npcSpawns/$i"
        ref(col, m.id, "$p/npcId", ContentCollection.NPCS, s.npcId, s.npcId in cat.npcs, optional = false)
        if (!slots.add(s.slotIndex)) error(col, m.id, "$p/slotIndex", "duplicate_slot", "Duplicate spawn slotIndex ${s.slotIndex}")
        if (!m.isInBounds(s.spawnX, s.spawnY)) error(col, m.id, p, "out_of_bounds", "Spawn (${s.spawnX},${s.spawnY}) is outside the ${m.width}x${m.height} map")
    }
    m.eventIds.forEachIndexed { i, e ->
        ref(col, m.id, "/eventIds/$i", ContentCollection.EVENTS, e, e in cat.events, optional = false)
    }
    m.generator?.let { g ->
        for ((pointer, message) in FloorGeneration.problems(g)) error(col, m.id, pointer, "invalid_floor_generator", message)
        if (!m.instanced) error(col, m.id, "/generator", "generator_not_instanced", "A map with a floor generator must be instanced (each party gets its own generated floor)")
        g.monsters.forEachIndexed { i, s -> ref(col, m.id, "/generator/monsters/$i/npcId", ContentCollection.NPCS, s.npcId, s.npcId in cat.npcs, optional = false) }
        g.features.forEachIndexed { i, s -> ref(col, m.id, "/generator/features/$i/npcId", ContentCollection.NPCS, s.npcId, s.npcId in cat.npcs, optional = false) }
        if (g.bossNpcId != 0) ref(col, m.id, "/generator/bossNpcId", ContentCollection.NPCS, g.bossNpcId, g.bossNpcId in cat.npcs, optional = false)
        g.loot.forEachIndexed { i, l -> itemRef(col, m.id, "/generator/loot/$i/itemId", l.itemId, optional = false) }
        fun wallSetTiles(s: com.morgana.domain.map.FloorWallSet?) = listOfNotNull(s?.top?.to("wallSet/top"), s?.face?.to("wallSet/face"), s?.shadow?.to("wallSet/shadow"))
        for ((placement, field) in listOf(g.floorTile to "floorTile", g.wallTile to "wallTile", g.stairsTile to "stairsTile") + g.decorations.mapIndexed { i, d -> d.tile to "decorations/$i/tile" } +
            g.floorVariants.mapIndexed { i, d -> d.tile to "floorVariants/$i/tile" } + wallSetTiles(g.wallSet)) {
            for ((f, message) in TileAnimation.problems(placement)) error(col, m.id, "/generator/$field/$f", "invalid_tile_animation", message)
        }
        g.themes.forEachIndexed { t, theme ->
            val p = "/generator/themes/$t"
            theme.monsters?.forEachIndexed { i, s -> ref(col, m.id, "$p/monsters/$i/npcId", ContentCollection.NPCS, s.npcId, s.npcId in cat.npcs, optional = false) }
            theme.features?.forEachIndexed { i, s -> ref(col, m.id, "$p/features/$i/npcId", ContentCollection.NPCS, s.npcId, s.npcId in cat.npcs, optional = false) }
            theme.bossNpcId?.takeIf { it != 0 }?.let { ref(col, m.id, "$p/bossNpcId", ContentCollection.NPCS, it, it in cat.npcs, optional = false) }
            theme.loot?.forEachIndexed { i, l -> itemRef(col, m.id, "$p/loot/$i/itemId", l.itemId, optional = false) }
            val placements = listOfNotNull(theme.floorTile?.to("floorTile"), theme.wallTile?.to("wallTile"), theme.wallFaceTile?.to("wallFaceTile"), theme.stairsTile?.to("stairsTile")) +
                theme.decorations.orEmpty().mapIndexed { i, d -> d.tile to "decorations/$i/tile" } +
                theme.floorVariants.orEmpty().mapIndexed { i, d -> d.tile to "floorVariants/$i/tile" } + wallSetTiles(theme.wallSet)
            for ((placement, field) in placements) {
                for ((f, message) in TileAnimation.problems(placement)) error(col, m.id, "$p/$field/$f", "invalid_tile_animation", message)
            }
        }
        if (g.nextMapId != 0) {
            val next = cat.maps[g.nextMapId]
            when {
                next == null -> mapLink(col, m.id, "/generator/nextMapId", g.nextMapId, "Next floor")
                next.generator == null || !next.instanced -> error(col, m.id, "/generator/nextMapId", "next_floor_not_generated", "Map ${next.id} is not an instanced map with a floor generator")
                next.id == m.id -> error(col, m.id, "/generator/nextMapId", "floor_loops_to_itself", "A floor cannot lead to itself")
            }
        } else {
            val exit = cat.maps[g.exitMapId]
            if (exit == null) mapLink(col, m.id, "/generator/exitMapId", g.exitMapId, "Exit")
            else if (!exit.isInBounds(g.exitX, g.exitY)) error(col, m.id, "/generator/exitX", "out_of_bounds", "Exit (${g.exitX},${g.exitY}) is outside map ${exit.id}")
        }
    }
    m.cells.forEachIndexed { index, cell ->
        for ((layer, placement) in cell.layers) {
            for ((field, message) in TileAnimation.problems(placement)) {
                error(col, m.id, "/cells/$index/layers/${layer.name}/$field", "invalid_tile_animation", message)
            }
            for ((field, message) in com.morgana.domain.map.TileTransform.problems(placement)) {
                error(col, m.id, "/cells/$index/layers/${layer.name}/$field", "invalid_tile_transform", message)
            }
        }
        // The main attribute and any extras, each checked the same way; extras are never `none` and never repeat a type.
        val seenTypes = HashSet<kotlin.reflect.KClass<out TileAttribute>>()
        if (cell.attribute != TileAttribute.None) seenTypes += cell.attribute::class
        cell.extraAttributes.forEachIndexed { k, extra ->
            val ep = "/cells/$index/extraAttributes/$k"
            if (extra == TileAttribute.None) error(col, m.id, ep, "invalid_extra_attribute", "An extra attribute cannot be 'none'")
            else if (!seenTypes.add(extra::class)) error(col, m.id, ep, "duplicate_tile_attribute", "The tile already has a '${com.morgana.domain.script.ScriptTileAttributes.typeOf(extra)}' attribute")
        }
        val checked = listOf("/cells/$index/attribute" to cell.attribute) +
            cell.extraAttributes.mapIndexed { k, extra -> "/cells/$index/extraAttributes/$k" to extra }
        for ((p, attr) in checked) when (val a = attr) {
            is TileAttribute.Warp -> {
                val dest = cat.maps[a.targetMapId]
                if (dest == null) mapLink(col, m.id, p, a.targetMapId, "Warp")
                else if (!dest.isInBounds(a.targetX, a.targetY)) error(col, m.id, p, "out_of_bounds", "Warp target (${a.targetX},${a.targetY}) is outside map ${dest.id}")
            }
            is TileAttribute.ItemSpawn -> itemRef(col, m.id, "$p/itemId", a.itemId, optional = false)
            is TileAttribute.KeyDoor -> itemRef(col, m.id, "$p/keyItemId", a.keyItemId, optional = false)
            is TileAttribute.ResourceNode ->
                ref(col, m.id, "$p/resourceId", ContentCollection.RESOURCES, a.resourceId, a.resourceId in cat.resources, optional = false)
            is TileAttribute.ShopTile ->
                ref(col, m.id, "$p/shopId", ContentCollection.SHOPS, a.shopId, a.shopId in cat.shops, optional = false)
            is TileAttribute.LightSource ->
                if (!ContentValidator.HEX_COLOR.matches(a.colorHex)) error(col, m.id, "$p/colorHex", "invalid_color", "Expected #RRGGBB, got '${a.colorHex}'")
            is TileAttribute.TallGrass -> {
                if (!ContentValidator.HEX_COLOR.matches(a.colorHex)) error(col, m.id, "$p/colorHex", "invalid_color", "Expected #RRGGBB, got '${a.colorHex}'")
                if (!ContentValidator.HEX_COLOR.matches(a.tipColorHex)) error(col, m.id, "$p/tipColorHex", "invalid_color", "Expected #RRGGBB, got '${a.tipColorHex}'")
                if (a.swayStrength !in 0f..2f) error(col, m.id, "$p/swayStrength", "out_of_range", "Expected swayStrength in 0..2, got ${a.swayStrength}")
            }
            is TileAttribute.ShallowWater -> {
                if (!ContentValidator.HEX_COLOR.matches(a.colorHex)) error(col, m.id, "$p/colorHex", "invalid_color", "Expected #RRGGBB, got '${a.colorHex}'")
                if (!ContentValidator.HEX_COLOR.matches(a.foamColorHex)) error(col, m.id, "$p/foamColorHex", "invalid_color", "Expected #RRGGBB, got '${a.foamColorHex}'")
                if (a.rippleStrength !in 0f..2f) error(col, m.id, "$p/rippleStrength", "out_of_range", "Expected rippleStrength in 0..2, got ${a.rippleStrength}")
            }
            else -> {}
        }
    }
}
