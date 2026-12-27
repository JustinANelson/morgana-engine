#pragma once

#include "editor/ContentFormSession.hpp"
#include "world/MapData.hpp"

#include <string>
#include <vector>

namespace morgana::editor {

/**
 * Pure metadata for one built-in OptionalModule (mirrors core-domain OptionalModules.kt).
 * Zero SDL/ImGui dependencies so headless tests can assert 100% parity with builtinModuleKeys().
 */
struct ModuleInfo {
    const char* key;
    const char* displayName;
    const char* group;
    const char* description;
    const char* tagsCsv;
    const char* requiresCsv;
};

const std::vector<ModuleInfo>& allModuleInfos();
void applyModuleGenrePreset(ContentFormSession& session, const std::string& genreTag);

/**
 * ImGui sub-editors extracted from ContentEditorUi.cpp:
 * catalog-backed array repeaters (Shop, Recipe, Quest + rewards/prerequisites,
 * Class starting gear/spells/sprites, Weapon Set, NPC Loot Drops) and the
 * genre-grouped Optional Modules editor with dependency warnings.
 */
void renderContentArraySubEditors(ContentFormSession& session, const world::ContentCatalog& catalog);
void renderGroupedModulesEditor(ContentFormSession& session, std::string& customModuleKey);

} // namespace morgana::editor
