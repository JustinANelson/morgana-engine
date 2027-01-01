#include "morgana/domain/Fnv1a.hpp"
#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/map/FloorGeneration.hpp"
#include "morgana/domain/map/MapDefinition.hpp"
#include "morgana/domain/map/MapPatch.hpp"
#include "morgana/domain/map/MapSummary.hpp"
#include "morgana/domain/map/QuestGuides.hpp"
#include "morgana/domain/map/TileModels.hpp"
#include "morgana/domain/map/TilesetAndAutotile.hpp"
#include "morgana/domain/map/WorldLayoutAndTownGates.hpp"

#include <nlohmann/json.hpp>
#include <sstream>
#include <string>

using nlohmann::json;
using namespace morgana::domain;
using namespace morgana::domain::map;

namespace {

std::string fingerprintFloor(const GeneratedFloor& f) {
    std::ostringstream oss;
    oss << f.entryX << "," << f.entryY << "|" << f.stairsX << "," << f.stairsY << "|";
    for (const auto& r : f.rooms) {
        oss << r.x << "," << r.y << "," << r.width << "," << r.height << ";";
    }
    oss << "|";
    for (const auto& s : f.map.npcSpawns) {
        oss << s.slotIndex << ":" << s.npcId << "@" << s.spawnX << "," << s.spawnY << ";";
    }
    oss << "|";
    for (const auto& l : f.loot) {
        oss << l.itemId << "x" << l.amount << "@" << l.x << "," << l.y << ";";
    }
    oss << "|";
    for (const auto& c : f.map.cells) {
        oss << (c.isBlocked() ? '1' : '0') << c.attribute.typeName() << ":";
        for (const auto& [layer, p] : c.layers) {
            oss << static_cast<int>(layer) << "=" << p.tilesetId << "," << p.srcTileX << "," << p.srcTileY << ";";
        }
        oss << "|";
    }
    return fnv1a64Hex(oss.str());
}

} // namespace

json runMapSlice4Oracle(const json& req) {
    json out = json::object();

    if (req.contains("tileTransform")) {
        json arr = json::array();
        for (const auto& c : req["tileTransform"]) {
            TilePlacement p;
            p.flipX = c.at("flipX").get<bool>();
            p.flipY = c.at("flipY").get<bool>();
            p.rotation = c.at("rotation").get<int>();
            const auto norm = TileTransform::normalized(p);
            const auto flags = TileTransform::tiledFlags(p);
            const auto back = TileTransform::fromTiledFlags(flags);
            arr.push_back(json{
                {"backFlipX", back.flipX},
                {"backRot", back.rotation},
                {"flags", std::to_string(flags)},
                {"flipX", norm.flipX},
                {"rot", norm.rotation},
            });
        }
        out["tileTransform"] = std::move(arr);
    }

    if (req.contains("tileAnimation")) {
        json arr = json::array();
        for (const auto& c : req["tileAnimation"]) {
            TilePlacement p;
            p.srcTileX = c.at("srcX").get<int>();
            p.srcTileY = c.at("srcY").get<int>();
            p.animationFrames = c.at("frames").get<int>();
            p.animationSpeedMs = c.at("speedMs").get<int>();
            p.animationFrameStep = c.at("step").get<int>();
            const int64_t ms = c.at("ms").get<int64_t>();
            const auto [sx, sy] = TileAnimation::sourceAt(p, ms);
            arr.push_back(json::array({TileAnimation::frameAt(p, ms), sx, sy}));
        }
        out["tileAnimation"] = std::move(arr);
    }

    if (req.contains("instanceScaling")) {
        const auto& c = req["instanceScaling"];
        const auto sc = schema::fromJson<InstanceScaling>(c.at("scaling"));
        const int tier = sc.tierFor(c.at("reqTier").get<int>(), c.at("avgLv").get<int>());
        const auto ns = sc.scaleFor(c.at("members").get<int>(), c.at("avgLv").get<int>(), c.at("npcLv").get<int>(), tier, c.at("depth").get<int>());
        out["instanceScaling"] = json{
            {"attack", ns.attackPercent},
            {"drop", ns.dropRatePercent},
            {"hp", ns.hpPercent},
            {"levelBonus", ns.levelBonus},
            {"tier", tier},
            {"xp", ns.xpPercent},
        };
    }

    if (req.contains("autotile")) {
        const auto& c = req["autotile"];
        const auto ts = schema::fromJson<TilesetDefinition>(c.at("tileset"));
        const auto m = schema::fromJson<MapDefinition>(c.at("map"));
        TilesetCatalog cat({ts});
        const auto retiled = Autotiler::retileAll(m, cat);
        json coords = json::array();
        for (const auto& cell : retiled.cells) {
            auto it = cell.layers.find(MapLayer::GROUND);
            if (it == cell.layers.end()) coords.push_back(nullptr);
            else coords.push_back(json::array({it->second.srcTileX, it->second.srcTileY}));
        }
        out["autotile"] = std::move(coords);
    }

    if (req.contains("worldLayout")) {
        std::vector<MapDefinition> maps;
        for (const auto& mj : req["worldLayout"]["maps"]) maps.push_back(schema::fromJson<MapDefinition>(mj));
        WorldLayout wl(maps);
        const auto cx = wl.crossing(maps[0], req["worldLayout"].at("tx").get<int>(), req["worldLayout"].at("ty").get<int>());
        const auto links = wl.linksOf(maps[0]);
        const auto mm = wl.mismatchedBorderTiles(maps[0], maps[1]);
        out["worldLayout"] = json{
            {"crossMap", cx.has_value() ? json(cx->map->id) : json(nullptr)},
            {"crossX", cx.has_value() ? json(cx->tileX) : json(nullptr)},
            {"crossY", cx.has_value() ? json(cx->tileY) : json(nullptr)},
            {"east", links.eastMapId},
            {"mismatches", mm.size()},
            {"overlaps", wl.overlaps().size()},
        };
    }

    if (req.contains("townGates")) {
        std::map<int, MapDefinition> maps;
        for (const auto& mj : req["townGates"]["maps"]) {
            auto m = schema::fromJson<MapDefinition>(mj);
            maps[m.id] = std::move(m);
        }
        std::vector<TownGateTown> towns;
        for (const auto& tj : req["townGates"]["towns"]) towns.push_back(schema::fromJson<TownGateTown>(tj));
        const auto n = TownGates::nearest(maps, req["townGates"].at("from").get<int>(), towns);
        out["townGates"] = n.has_value() ? json(n->name) : json(nullptr);
    }

    if (req.contains("mapPatch")) {
        std::map<int, MapDefinition> maps;
        for (const auto& mj : req["mapPatch"]["maps"]) {
            auto m = schema::fromJson<MapDefinition>(mj);
            maps[m.id] = std::move(m);
        }
        const auto patch = schema::fromJson<MapPatch>(req["mapPatch"]["patch"]);
        const auto res = MapPatcher::apply(maps, patch);
        json bounds = json::array();
        for (const auto& b : res.bounds) bounds.push_back(schema::toJson(b));
        bool undoExact = false;
        if (res.ok()) {
            const auto undone = MapPatcher::apply(res.changed, res.undo);
            undoExact = undone.ok() && undone.changed.size() == res.changed.size();
            for (const auto& [id, um] : undone.changed) {
                if (maps.at(id) != um) undoExact = false;
            }
        }
        out["mapPatch"] = json{
            {"bounds", std::move(bounds)},
            {"ok", res.ok()},
            {"undoExact", undoExact},
        };
    }

    if (req.contains("mapSummary")) {
        const auto& c = req["mapSummary"];
        const auto m = schema::fromJson<MapDefinition>(c.at("map"));
        MapSummaryCatalog cat;
        cat.maps[m.id] = m;
        const auto sum = MapSummarizer::summarize(m, cat, MapSummaryOptions{true});
        out["mapSummary"] = json{
            {"areas", sum.areas.size()},
            {"ascii", sum.ascii},
            {"blocked", sum.blockedTiles},
            {"landmarks", sum.landmarks.size()},
            {"open", sum.openTiles},
            {"sites", sum.openSites.size()},
        };
    }

    if (req.contains("floorGen")) {
        json arr = json::array();
        for (const auto& c : req["floorGen"]) {
            const auto tmpl = schema::fromJson<MapDefinition>(c.at("template"));
            const int mapId = c.at("mapId").get<int>();
            const int64_t seed = c.at("seed").get<int64_t>();
            const auto gen = FloorGeneration::generate(tmpl, mapId, seed);
            arr.push_back(json{
                {"entryX", gen.entryX},
                {"entryY", gen.entryY},
                {"exitRoom", gen.exitRoom},
                {"fp", fingerprintFloor(gen)},
                {"lootCount", gen.loot.size()},
                {"roomCount", gen.rooms.size()},
                {"spawnCount", gen.map.npcSpawns.size()},
                {"stairsX", gen.stairsX},
                {"stairsY", gen.stairsY},
            });
        }
        out["floorGen"] = std::move(arr);
    }

    return out;
}
