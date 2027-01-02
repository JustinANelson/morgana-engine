#include "morgana/persistence/ContentSchemaExporter.hpp"
#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/persistence/MapFileFormat.hpp"

namespace morgana::persistence {

using namespace morgana::domain;
using nlohmann::json;

json ContentSchemaExporter::schemaFor(validation::ContentCollection col) {
    using C = validation::ContentCollection;
    const std::string title = std::string("Morgana ") + validation::contentCollectionDirectory(col) + " document";
    switch (col) {
        case C::MAPS: {
            json doc = schema::emitJsonSchema<map::MapDefinition>(title);
            const std::string mapKey = map::MapDefinition::schemaDefName();
            if (doc.contains("$defs") && doc["$defs"].contains(mapKey)) {
                json& props = doc["$defs"][mapKey]["properties"];
                json tilesDef = schema::emitJsonSchema<MapFileTiles>("tiles");
                if (tilesDef.contains("$defs")) {
                    for (auto it = tilesDef["$defs"].begin(); it != tilesDef["$defs"].end(); ++it) {
                        if (!doc["$defs"].contains(it.key())) doc["$defs"][it.key()] = it.value();
                    }
                }
                props["tiles"] = tilesDef["$ref"].is_string()
                    ? json{{"$ref", tilesDef["$ref"]}}
                    : json{{"type", "object"}};
                if (props.contains("cells")) {
                    props["cells"]["description"] =
                        "Old form of the map's tiles, one object per cell; still read, written as 'tiles'.";
                }
            }
            return doc;
        }
        case C::CLASSES: return schema::emitJsonSchema<content::ClassDefinition>(title);
        case C::ITEMS: return schema::emitJsonSchema<item::ItemDefinition>(title);
        case C::NPCS: return schema::emitJsonSchema<content::NpcDefinition>(title);
        case C::SPELLS: return schema::emitJsonSchema<content::SpellDefinition>(title);
        case C::SHOPS: return schema::emitJsonSchema<content::ShopDefinition>(title);
        case C::RESOURCES: return schema::emitJsonSchema<content::ResourceDefinition>(title);
        case C::RECIPES: return schema::emitJsonSchema<content::RecipeDefinition>(title);
        case C::QUESTS: return schema::emitJsonSchema<event::QuestDefinition>(title);
        case C::EVENTS: return schema::emitJsonSchema<event::EventDefinition>(title);
        case C::COMMON_EVENTS: return schema::emitJsonSchema<event::CommonEventDefinition>(title);
        case C::ANIMATIONS: return schema::emitJsonSchema<content::AnimationDefinition>(title);
        case C::ACTION_SKILLS: return schema::emitJsonSchema<content::ActionSkillDefinition>(title);
        case C::WEAPON_SETS: return schema::emitJsonSchema<content::WeaponSetDefinition>(title);
        case C::TILESETS: return schema::emitJsonSchema<map::TilesetDefinition>(title);
    }
    return json::object();
}

json ContentSchemaExporter::gameDefinitionSchema() {
    return schema::emitJsonSchema<game::GameDefinition>("Morgana game definition (game.json)");
}

std::map<validation::ContentCollection, json> ContentSchemaExporter::allSchemas() {
    using C = validation::ContentCollection;
    std::map<C, json> out;
    for (C col : {
             C::MAPS, C::CLASSES, C::ITEMS, C::NPCS, C::SPELLS,
             C::SHOPS, C::RESOURCES, C::RECIPES, C::QUESTS, C::EVENTS,
             C::COMMON_EVENTS, C::ANIMATIONS, C::ACTION_SKILLS, C::WEAPON_SETS, C::TILESETS
         }) {
        out.emplace(col, schemaFor(col));
    }
    return out;
}

} // namespace morgana::persistence
