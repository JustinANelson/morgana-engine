#include "morgana/domain/validation/ContentCatalogs.hpp"

namespace morgana::domain::validation {

ContentCatalog toContentCatalog(const sim::WorldSimulation& sim) {
    ContentCatalog cat;
    cat.maps = sim.contentMaps();
    cat.classes = sim.classes;
    cat.items = sim.items;
    cat.npcs = sim.npcs;
    cat.spells = sim.spells;
    cat.shops = sim.shops;
    cat.resources = sim.resources;
    cat.recipes = sim.recipes;
    cat.quests = sim.quests;
    cat.events = sim.events;
    cat.commonEvents = sim.commonEvents;
    cat.animations = sim.animations;
    cat.actionSkills = sim.actionSkills;
    cat.weaponSets = sim.weaponSets;
    cat.tilesets = sim.tilesets;
    return cat;
}

} // namespace morgana::domain::validation
