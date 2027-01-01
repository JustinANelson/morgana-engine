#include "morgana/domain/replay/ReplayModels.hpp"
#include "morgana/domain/script/ScriptCapability.hpp"
#include "morgana/domain/script/ScriptEffect.hpp"
#include "morgana/domain/script/ScriptTiles.hpp"
#include "morgana/domain/script/ScriptWindow.hpp"

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

using nlohmann::json;
using namespace morgana::domain;
using namespace morgana::domain::script;
using namespace morgana::domain::replay;

json runSlice7Oracle(const json& req) {
    json out = json::object();

    if (req.contains("window")) {
        const auto& w = req["window"];
        json names = json::array();
        for (const auto& s : w.at("names")) names.push_back(ScriptWindow::safeName(s.get<std::string>()));
        json colors = json::array();
        for (const auto& s : w.at("colors")) colors.push_back(ScriptWindow::safeColor(s.get<std::string>()));
        json pics = json::array();
        for (const auto& s : w.at("pictures")) pics.push_back(ScriptWindow::safePicturePath(s.get<std::string>()));
        out["window"] = json{{"names", names}, {"colors", colors}, {"pictures", pics}};
    }

    if (req.contains("tiles")) {
        const auto& t = req["tiles"];
        json attrs = json::array();
        for (const auto& item : t.at("attrs")) {
            const auto parsed = ScriptTileAttributes::fromTree(item);
            attrs.push_back(ScriptTileAttributes::toTree(parsed));
        }

        map::MapDefinition m;
        m.id = 1;
        m.width = t.at("width").get<int>();
        m.height = t.at("height").get<int>();
        m.cells.resize(static_cast<size_t>(m.width * m.height));
        for (const auto& b : t.at("blocked")) {
            const int x = b[0].get<int>();
            const int y = b[1].get<int>();
            m.cells[static_cast<size_t>(y * m.width + x)].attribute = map::tile_attr::Blocked{};
        }
        auto canStep = [&](const spatial::TileCoord&, const spatial::TileCoord& to, spatial::Direction) {
            const auto* c = m.getCell(to);
            return c && !c->attribute.is<map::tile_attr::Blocked>();
        };
        auto opaque = [&](int x, int y) {
            const auto* c = m.getCell(x, y);
            return c && c->attribute.is<map::tile_attr::Blocked>();
        };
        json paths = json::array();
        for (const auto& pq : t.at("paths")) {
            const auto res = ScriptTileQueries::findPath(
                m, pq[0].get<int>(), pq[1].get<int>(), pq[2].get<int>(), pq[3].get<int>(), pq[4].get<int>(), canStep
            );
            if (!res.has_value()) {
                paths.push_back(nullptr);
            } else {
                json arr = json::array();
                for (const auto& c : *res) arr.push_back(json::array({c.x, c.y}));
                paths.push_back(std::move(arr));
            }
        }
        json los = json::array();
        for (const auto& lq : t.at("los")) {
            los.push_back(ScriptTileQueries::lineOfSight(m, lq[0].get<int>(), lq[1].get<int>(), lq[2].get<int>(), lq[3].get<int>(), opaque));
        }
        out["tiles"] = json{{"attrs", attrs}, {"paths", paths}, {"los", los}};
    }

    if (req.contains("capabilities")) {
        json caps = json::array();
        for (const auto& ej : req["capabilities"]) {
            const auto eff = schema::fromJson<ScriptEffect>(ej);
            caps.push_back(std::string(ScriptCapability::requiredCapability(eff)));
        }
        out["capabilities"] = std::move(caps);
    }

    if (req.contains("simInputs")) {
        json rt = json::array();
        for (const auto& ij : req["simInputs"]) {
            const auto inp = schema::fromJson<SimInput>(ij);
            rt.push_back(std::string(inp.typeName()));
        }
        out["simInputs"] = std::move(rt);
    }

    return out;
}
