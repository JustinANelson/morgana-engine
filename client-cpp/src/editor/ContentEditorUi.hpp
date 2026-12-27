#pragma once

#include "assets/AssetStore.hpp"
#include "editor/ContentFormSession.hpp"
#include "world/MapData.hpp"

#include <optional>
#include <string>

namespace morgana::editor {

struct ContentEditorActions {
    bool saveServer = false;
    bool saveLocal = false;
    bool revert = false;
    std::optional<ContentKind> selectKind;
    int selectId = 0;
    bool createNew = false;
    bool duplicateCurrent = false;
};

/**
 * Dear ImGui Content & Rules Editor window for all 14 Morgana Engine
 * document kinds (Items, NPCs, Spells, Quests, Shops, Recipes, Resources,
 * Classes, Animations, Action Skills, Weapon Sets, Tilesets, Game Rules, Modules).
 */
class ContentEditorUi {
public:
    ContentEditorActions render(
        bool* pOpen,
        ContentFormSession& session,
        const world::ContentCatalog& catalog,
        const world::GameMetadata& gameMeta,
        assets::AssetStore& assets,
        bool online
    );

    void clearRawCache();

private:
    void renderDynamicGameMaps(ContentFormSession& session, const world::GameMetadata& gameMeta);
    void renderArraySubEditors(ContentFormSession& session, const world::ContentCatalog& catalog);
    void renderModulesEditor(ContentFormSession& session);

    ContentKind activeKind_ = ContentKind::ITEM;
    std::string filterText_;
    std::string customModuleKey_;

    std::string rawJsonBuf_;
    std::string rawJsonError_;
    ContentKind rawCachedKind_ = ContentKind::ITEM;
    int rawCachedId_ = -1;
};

} // namespace morgana::editor
