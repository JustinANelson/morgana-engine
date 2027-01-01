#include "morgana/domain/validation/ValidationInternal.hpp"

#include "morgana/domain/map/FloorGeneration.hpp"

#include <array>
#include <set>
#include <string>
#include <type_traits>
#include <variant>

namespace morgana::domain::validation::detail {

namespace {

std::string mapLayerName(map::MapLayer l) {
    for (const auto& e : schema::EnumTraits<map::MapLayer>::entries()) {
        if (e.value == l) return e.name;
    }
    return "GROUND";
}

void checkTileAttr(Collector& c, int mapId, const std::string& p, const map::TileAttribute& attr) {
    const auto col = ContentCollection::MAPS;
    std::visit([&](const auto& a) {
        using T = std::decay_t<decltype(a)>;
        if constexpr (std::is_same_v<T, map::tile_attr::Warp>) {
            auto mit = c.cat.maps.find(a.targetMapId);
            if (mit == c.cat.maps.end()) c.mapLink(col, mapId, p, a.targetMapId, "Warp");
            else if (!mit->second.isInBounds(a.targetX, a.targetY)) {
                c.error(col, mapId, p, "out_of_bounds",
                        "Warp target (" + std::to_string(a.targetX) + "," + std::to_string(a.targetY) + ") is outside map " + std::to_string(mit->second.id));
            }
        } else if constexpr (std::is_same_v<T, map::tile_attr::ItemSpawn>) {
            c.itemRef(col, mapId, p + "/itemId", a.itemId, false);
        } else if constexpr (std::is_same_v<T, map::tile_attr::KeyDoor>) {
            c.itemRef(col, mapId, p + "/keyItemId", a.keyItemId, false);
        } else if constexpr (std::is_same_v<T, map::tile_attr::ResourceNode>) {
            c.ref(col, mapId, p + "/resourceId", ContentCollection::RESOURCES, a.resourceId, c.cat.resources.contains(a.resourceId), false);
        } else if constexpr (std::is_same_v<T, map::tile_attr::ShopTile>) {
            c.ref(col, mapId, p + "/shopId", ContentCollection::SHOPS, a.shopId, c.cat.shops.contains(a.shopId), false);
        } else if constexpr (std::is_same_v<T, map::tile_attr::LightSource>) {
            if (!matchesHexColor6Or8(a.colorHex)) c.error(col, mapId, p + "/colorHex", "invalid_color", "Expected #RRGGBB, got '" + a.colorHex + "'");
        } else if constexpr (std::is_same_v<T, map::tile_attr::TallGrass>) {
            if (!matchesHexColor6Or8(a.colorHex)) c.error(col, mapId, p + "/colorHex", "invalid_color", "Expected #RRGGBB, got '" + a.colorHex + "'");
            if (!matchesHexColor6Or8(a.tipColorHex)) c.error(col, mapId, p + "/tipColorHex", "invalid_color", "Expected #RRGGBB, got '" + a.tipColorHex + "'");
            if (a.swayStrength < 0.0f || a.swayStrength > 2.0f) c.error(col, mapId, p + "/swayStrength", "out_of_range", "Expected swayStrength in 0..2");
        } else if constexpr (std::is_same_v<T, map::tile_attr::ShallowWater>) {
            if (!matchesHexColor6Or8(a.colorHex)) c.error(col, mapId, p + "/colorHex", "invalid_color", "Expected #RRGGBB, got '" + a.colorHex + "'");
            if (!matchesHexColor6Or8(a.foamColorHex)) c.error(col, mapId, p + "/foamColorHex", "invalid_color", "Expected #RRGGBB, got '" + a.foamColorHex + "'");
            if (a.rippleStrength < 0.0f || a.rippleStrength > 2.0f) c.error(col, mapId, p + "/rippleStrength", "out_of_range", "Expected rippleStrength in 0..2");
        }
    }, attr.data);
}

void checkPlacementAnim(Collector& c, int mapId, const std::string& ptrPrefix, const map::TilePlacement& pl) {
    for (const auto& [f, msg] : map::TileAnimation::problems(pl)) {
        c.error(ContentCollection::MAPS, mapId, ptrPrefix + "/" + f, "invalid_tile_animation", msg);
    }
}

void checkWallSetAnims(Collector& c, int mapId, const std::string& base, const std::optional<map::FloorWallSet>& ws) {
    if (!ws.has_value()) return;
    checkPlacementAnim(c, mapId, base + "/wallSet/top", ws->top);
    checkPlacementAnim(c, mapId, base + "/wallSet/face", ws->face);
    if (ws->shadow.has_value()) checkPlacementAnim(c, mapId, base + "/wallSet/shadow", *ws->shadow);
}

} // namespace

void validateMap(Collector& c, const map::MapDefinition& m) {
    const auto col = ContentCollection::MAPS;
    if (m.id >= kInstanceFirstId) {
        c.error(col, m.id, "/id", "reserved_id",
                "Map ids from " + std::to_string(kInstanceFirstId) + " up are reserved for instances; pick a smaller id");
    }
    c.common(col, m.id, m.name, m.schemaVersion);
    if (m.tileSize != 32) c.error(col, m.id, "/tileSize", "invalid_tile_size", "tileSize must be 32 (got " + std::to_string(m.tileSize) + ")");
    if (!matchesHexColor6Or8(m.ambientLightHex)) {
        c.error(col, m.id, "/ambientLightHex", "invalid_color", "Expected #RRGGBB or #RRGGBBAA, got '" + m.ambientLightHex + "'");
    }

    struct Link { const char* field; int target; spatial::Direction dir; };
    const std::array<Link, 4> links = {{
        {"northMapId", m.neighbors.northMapId, spatial::Direction::UP},
        {"southMapId", m.neighbors.southMapId, spatial::Direction::DOWN},
        {"eastMapId", m.neighbors.eastMapId, spatial::Direction::RIGHT},
        {"westMapId", m.neighbors.westMapId, spatial::Direction::LEFT},
    }};
    if (m.worldX.has_value() != m.worldY.has_value()) {
        c.error(col, m.id, "/worldX", "world_position_incomplete", "worldX and worldY go together: set both or neither");
    }
    const bool seamless = c.game.worldLayout.has_value() && c.game.worldLayout->enabled &&
                          m.worldX.has_value() && m.worldY.has_value() && !m.instanced;
    if (seamless) {
        const auto& layout = c.worldLayout();
        for (const auto& [a, b] : layout.overlaps()) {
            if (a == m.id) c.error(col, m.id, "/worldX", "world_overlap", "Map " + std::to_string(a) + " overlaps map " + std::to_string(b) + " in the world grid");
        }
        if (c.game.worldLayout->borderWarnings) {
            for (const auto& [other, offset] : layout.around(m.id, 0)) {
                (void)offset;
                if (other->id < m.id) continue;
                const auto bad = layout.mismatchedBorderTiles(m, *other);
                if (!bad.empty()) {
                    c.warn(col, m.id, "/worldX", "world_border_mismatch",
                           "The border with map " + std::to_string(other->id) + " is open on one side and blocked on the other at " +
                           std::to_string(bad.size()) + " tile(s)");
                }
            }
        }
    }
    bool anyNeighbor = false;
    for (const auto& l : links) {
        if (l.target != 0) anyNeighbor = true;
        if (l.target == 0 || seamless) continue;
        auto oit = c.cat.maps.find(l.target);
        if (oit == c.cat.maps.end()) {
            c.mapLink(col, m.id, std::string("/neighbors/") + l.field, l.target, "Neighbor link");
        } else if (oit->second.neighbors.neighborFor(spatial::directionOpposite(l.dir)) != m.id) {
            c.warn(col, m.id, std::string("/neighbors/") + l.field, "non_reciprocal_neighbor",
                   "Map " + std::to_string(l.target) + " does not link back to map " + std::to_string(m.id));
        }
    }
    if (m.zoneId < 0) {
        c.error(col, m.id, "/zoneId", "invalid_weather_zone", "zoneId must be 0 or more");
    } else if (c.game.weather.has_value() && m.zoneId != 0) {
        bool found = false;
        for (const auto& z : c.game.weather->zones) if (z.id == m.zoneId) found = true;
        if (!found) c.error(col, m.id, "/zoneId", "unknown_weather_zone", "Weather zone " + std::to_string(m.zoneId) + " is not defined in the game's weather zones");
    }
    if (m.instanceOwner == map::InstanceOwner::GUILD && !m.instanced) {
        c.error(col, m.id, "/instanceOwner", "guild_owner_not_instanced", "instanceOwner GUILD only means something on an instanced map");
    }
    std::set<std::string> seenRegions;
    for (size_t ri = 0; ri < m.regions.size(); ++ri) {
        const auto& reg = m.regions[ri];
        const std::string ptr = "/regions/" + std::to_string(ri);
        if (isBlank(reg.id)) c.error(col, m.id, ptr + "/id", "blank_region_id", "Region id must not be blank");
        else if (!seenRegions.insert(reg.id).second) c.error(col, m.id, ptr + "/id", "duplicate_region_id", "Duplicate region id '" + reg.id + "'");
        if (reg.width <= 0 || reg.height <= 0) c.error(col, m.id, ptr, "invalid_region_size", "Region '" + reg.id + "' width and height must be positive");
        else if (reg.x < 0 || reg.y < 0 || reg.x + reg.width > m.width || reg.y + reg.height > m.height) {
            c.error(col, m.id, ptr, "region_out_of_bounds", "Region '" + reg.id + "' exceeds map bounds");
        }
    }
    if (c.game.exploration.has_value()) {
        for (size_t i = 0; i < c.game.exploration->revealAreas.size(); ++i) {
            const auto& a = c.game.exploration->revealAreas[i];
            if (a.mapId == m.id && (a.x >= m.width || a.y >= m.height)) {
                c.error(col, m.id, "/exploration/revealAreas/" + std::to_string(i), "reveal_area_outside_map",
                        "Reveal area '" + a.name + "' starts outside this map");
            }
        }
    }
    if (c.game.arena.has_value() && c.game.arena->mapId == m.id && !m.instanced) {
        c.error(col, m.id, "/instanced", "arena_not_instanced", "The arena map must be instanced so every match gets its own copy");
    }
    if (m.island.has_value()) for (const auto& [f, msg] : map::MapIsland::problems(*m.island)) c.error(col, m.id, "/island/" + f, "invalid_island", msg);
    if (m.grade.has_value()) for (const auto& [f, msg] : map::MapGrade::problems(*m.grade)) c.error(col, m.id, "/grade/" + f, "invalid_grade", msg);
    if (m.motes.has_value()) for (const auto& [f, msg] : map::MapMotes::problems(*m.motes)) c.error(col, m.id, "/motes/" + f, "invalid_motes", msg);
    if (static_cast<int>(m.parallax.size()) > map::MapParallaxLayer::kMaxLayers) {
        c.error(col, m.id, "/parallax", "out_of_range", "A map may define at most " + std::to_string(map::MapParallaxLayer::kMaxLayers) + " parallax layers");
    }
    for (size_t pi = 0; pi < m.parallax.size(); ++pi) {
        for (const auto& [f, msg] : map::MapParallaxLayer::problems(m.parallax[pi])) {
            c.error(col, m.id, "/parallax/" + std::to_string(pi) + "/" + f, "invalid_parallax", msg);
        }
    }
    if (m.walls.has_value() && (m.walls->faceRows < 1 || m.walls->faceRows > map::MapWalls::kMaxFaceRows)) {
        c.error(col, m.id, "/walls/faceRows", "out_of_range", "faceRows must be 1 to 3");
    }
    if (m.scaling.has_value()) {
        const auto& s = *m.scaling;
        if (!m.instanced) c.error(col, m.id, "/scaling", "scaling_not_instanced", "scaling only means something on an instanced map");
        if (s.maxMembers < 1 || s.maxMembers > 50) c.error(col, m.id, "/scaling/maxMembers", "out_of_range", "maxMembers must be 1 to 50");
        if (s.hpPercentPerMember < 0 || s.hpPercentPerMember > 1000) c.error(col, m.id, "/scaling/hpPercentPerMember", "out_of_range", "hpPercentPerMember must be 0 to 1000");
        if (s.attackPercentPerMember < 0 || s.attackPercentPerMember > 1000) c.error(col, m.id, "/scaling/attackPercentPerMember", "out_of_range", "attackPercentPerMember must be 0 to 1000");
        if (s.xpPercentPerMember < 0 || s.xpPercentPerMember > 1000) c.error(col, m.id, "/scaling/xpPercentPerMember", "out_of_range", "xpPercentPerMember must be 0 to 1000");
        if (s.percentPerLevel < 0 || s.percentPerLevel > 50) c.error(col, m.id, "/scaling/percentPerLevel", "out_of_range", "percentPerLevel must be 0 to 50");
        if (s.maxLevelShift < 0 || s.maxLevelShift > 100) c.error(col, m.id, "/scaling/maxLevelShift", "out_of_range", "maxLevelShift must be 0 to 100");
        if (s.percentPerDepth < 0 || s.percentPerDepth > 200) c.error(col, m.id, "/scaling/percentPerDepth", "out_of_range", "percentPerDepth must be 0 to 200");
        if (s.tiers.size() > 8) c.error(col, m.id, "/scaling/tiers", "out_of_range", "A dungeon offers at most 8 difficulty tiers");
        if (!s.tiers.empty() && isBlank(s.tierVariable)) c.error(col, m.id, "/scaling/tierVariable", "missing_required", "Difficulty tiers need a tierVariable");
        for (size_t ti = 0; ti < s.tiers.size(); ++ti) {
            const auto& t = s.tiers[ti];
            const std::string tp = "/scaling/tiers/" + std::to_string(ti);
            if (isBlank(t.name)) c.error(col, m.id, tp + "/name", "missing_required", "A difficulty tier needs a name");
            if (t.hpPercent < 10 || t.hpPercent > 1000) c.error(col, m.id, tp + "/hpPercent", "out_of_range", "hpPercent must be 10 to 1000");
            if (t.attackPercent < 10 || t.attackPercent > 1000) c.error(col, m.id, tp + "/attackPercent", "out_of_range", "attackPercent must be 10 to 1000");
            if (t.xpPercent < 10 || t.xpPercent > 1000) c.error(col, m.id, tp + "/xpPercent", "out_of_range", "xpPercent must be 10 to 1000");
            if (t.dropRatePercent < 10 || t.dropRatePercent > 1000) c.error(col, m.id, tp + "/dropRatePercent", "out_of_range", "dropRatePercent must be 10 to 1000");
            if (t.minLevel < 1) c.error(col, m.id, tp + "/minLevel", "out_of_range", "minLevel must be at least 1");
        }
    }
    if (m.instanced && anyNeighbor) {
        c.error(col, m.id, "/instanced", "instanced_with_neighbors", "An instanced map cannot have neighbouring maps (instances are always entered through a warp)");
    }
    std::set<int> slots;
    for (size_t i = 0; i < m.npcSpawns.size(); ++i) {
        const auto& s = m.npcSpawns[i];
        const std::string p = "/npcSpawns/" + std::to_string(i);
        c.ref(col, m.id, p + "/npcId", ContentCollection::NPCS, s.npcId, c.cat.npcs.contains(s.npcId), false);
        if (!slots.insert(s.slotIndex).second) c.error(col, m.id, p + "/slotIndex", "duplicate_slot", "Duplicate spawn slotIndex " + std::to_string(s.slotIndex));
        if (!m.isInBounds(s.spawnX, s.spawnY)) c.error(col, m.id, p, "out_of_bounds", "Spawn is outside the map");
    }
    for (size_t i = 0; i < m.eventIds.size(); ++i) {
        c.ref(col, m.id, "/eventIds/" + std::to_string(i), ContentCollection::EVENTS, m.eventIds[i], c.cat.events.contains(m.eventIds[i]), false);
    }
    if (m.generator.has_value()) {
        const auto& g = *m.generator;
        for (const auto& [ptr, msg] : map::FloorGeneration::problems(g)) c.error(col, m.id, ptr, "invalid_floor_generator", msg);
        if (!m.instanced) c.error(col, m.id, "/generator", "generator_not_instanced", "A map with a floor generator must be instanced (each party gets its own generated floor)");
        for (size_t i = 0; i < g.monsters.size(); ++i) c.ref(col, m.id, "/generator/monsters/" + std::to_string(i) + "/npcId", ContentCollection::NPCS, g.monsters[i].npcId, c.cat.npcs.contains(g.monsters[i].npcId), false);
        for (size_t i = 0; i < g.features.size(); ++i) c.ref(col, m.id, "/generator/features/" + std::to_string(i) + "/npcId", ContentCollection::NPCS, g.features[i].npcId, c.cat.npcs.contains(g.features[i].npcId), false);
        if (g.bossNpcId != 0) c.ref(col, m.id, "/generator/bossNpcId", ContentCollection::NPCS, g.bossNpcId, c.cat.npcs.contains(g.bossNpcId), false);
        for (size_t i = 0; i < g.loot.size(); ++i) c.itemRef(col, m.id, "/generator/loot/" + std::to_string(i) + "/itemId", g.loot[i].itemId, false);
        checkPlacementAnim(c, m.id, "/generator/floorTile", g.floorTile);
        checkPlacementAnim(c, m.id, "/generator/wallTile", g.wallTile);
        checkPlacementAnim(c, m.id, "/generator/stairsTile", g.stairsTile);
        for (size_t i = 0; i < g.decorations.size(); ++i) checkPlacementAnim(c, m.id, "/generator/decorations/" + std::to_string(i) + "/tile", g.decorations[i].tile);
        for (size_t i = 0; i < g.floorVariants.size(); ++i) checkPlacementAnim(c, m.id, "/generator/floorVariants/" + std::to_string(i) + "/tile", g.floorVariants[i].tile);
        checkWallSetAnims(c, m.id, "/generator", g.wallSet);
        for (size_t t = 0; t < g.themes.size(); ++t) {
            const auto& th = g.themes[t];
            const std::string p = "/generator/themes/" + std::to_string(t);
            if (th.monsters.has_value()) for (size_t i = 0; i < th.monsters->size(); ++i) c.ref(col, m.id, p + "/monsters/" + std::to_string(i) + "/npcId", ContentCollection::NPCS, (*th.monsters)[i].npcId, c.cat.npcs.contains((*th.monsters)[i].npcId), false);
            if (th.features.has_value()) for (size_t i = 0; i < th.features->size(); ++i) c.ref(col, m.id, p + "/features/" + std::to_string(i) + "/npcId", ContentCollection::NPCS, (*th.features)[i].npcId, c.cat.npcs.contains((*th.features)[i].npcId), false);
            if (th.bossNpcId.has_value() && *th.bossNpcId != 0) c.ref(col, m.id, p + "/bossNpcId", ContentCollection::NPCS, *th.bossNpcId, c.cat.npcs.contains(*th.bossNpcId), false);
            if (th.loot.has_value()) for (size_t i = 0; i < th.loot->size(); ++i) c.itemRef(col, m.id, p + "/loot/" + std::to_string(i) + "/itemId", (*th.loot)[i].itemId, false);
            if (th.floorTile.has_value()) checkPlacementAnim(c, m.id, p + "/floorTile", *th.floorTile);
            if (th.wallTile.has_value()) checkPlacementAnim(c, m.id, p + "/wallTile", *th.wallTile);
            if (th.wallFaceTile.has_value()) checkPlacementAnim(c, m.id, p + "/wallFaceTile", *th.wallFaceTile);
            if (th.stairsTile.has_value()) checkPlacementAnim(c, m.id, p + "/stairsTile", *th.stairsTile);
            if (th.decorations.has_value()) for (size_t i = 0; i < th.decorations->size(); ++i) checkPlacementAnim(c, m.id, p + "/decorations/" + std::to_string(i) + "/tile", (*th.decorations)[i].tile);
            if (th.floorVariants.has_value()) for (size_t i = 0; i < th.floorVariants->size(); ++i) checkPlacementAnim(c, m.id, p + "/floorVariants/" + std::to_string(i) + "/tile", (*th.floorVariants)[i].tile);
            checkWallSetAnims(c, m.id, p, th.wallSet);
        }
        if (g.nextMapId != 0) {
            auto nit = c.cat.maps.find(g.nextMapId);
            if (nit == c.cat.maps.end()) c.mapLink(col, m.id, "/generator/nextMapId", g.nextMapId, "Next floor");
            else if (!nit->second.generator.has_value() || !nit->second.instanced) c.error(col, m.id, "/generator/nextMapId", "next_floor_not_generated", "Map " + std::to_string(nit->second.id) + " is not an instanced map with a floor generator");
            else if (nit->second.id == m.id) c.error(col, m.id, "/generator/nextMapId", "floor_loops_to_itself", "A floor cannot lead to itself");
        } else {
            auto eit = c.cat.maps.find(g.exitMapId);
            if (eit == c.cat.maps.end()) c.mapLink(col, m.id, "/generator/exitMapId", g.exitMapId, "Exit");
            else if (!eit->second.isInBounds(g.exitX, g.exitY)) c.error(col, m.id, "/generator/exitX", "out_of_bounds", "Exit is outside map " + std::to_string(eit->second.id));
        }
    }
    for (size_t idx = 0; idx < m.cells.size(); ++idx) {
        const auto& cell = m.cells[idx];
        const std::string cptr = "/cells/" + std::to_string(idx);
        if (cell.elevation < 0 || cell.elevation > 8) {
            c.error(col, m.id, cptr + "/elevation", "invalid_elevation", "Cell elevation must be 0 to 8 (got " + std::to_string(cell.elevation) + ")");
        }
        for (const auto& [layer, placement] : cell.layers) {
            const std::string lptr = cptr + "/layers/" + mapLayerName(layer);
            for (const auto& [field, msg] : map::TileAnimation::problems(placement)) c.error(col, m.id, lptr + "/" + field, "invalid_tile_animation", msg);
            for (const auto& [field, msg] : map::TileTransform::problems(placement)) c.error(col, m.id, lptr + "/" + field, "invalid_tile_transform", msg);
        }
        std::set<size_t> seenTypes;
        if (!cell.attribute.is<map::tile_attr::None>()) seenTypes.insert(cell.attribute.data.index());
        for (size_t k = 0; k < cell.extraAttributes.size(); ++k) {
            const auto& extra = cell.extraAttributes[k];
            const std::string ep = cptr + "/extraAttributes/" + std::to_string(k);
            if (extra.is<map::tile_attr::None>()) c.error(col, m.id, ep, "invalid_extra_attribute", "An extra attribute cannot be 'none'");
            else if (!seenTypes.insert(extra.data.index()).second) {
                c.error(col, m.id, ep, "duplicate_tile_attribute", std::string("The tile already has a '") + extra.typeName() + "' attribute");
            }
        }
        checkTileAttr(c, m.id, cptr + "/attribute", cell.attribute);
        for (size_t k = 0; k < cell.extraAttributes.size(); ++k) {
            checkTileAttr(c, m.id, cptr + "/extraAttributes/" + std::to_string(k), cell.extraAttributes[k]);
        }
    }
}

} // namespace morgana::domain::validation::detail
