#pragma once

#include "assets/AssetStore.hpp"
#include "world/MapData.hpp"

#include <optional>
#include <string>
#include <unordered_map>

struct SDL_Texture;

namespace morgana::editor {

struct ArtImportRequest {
    std::string kind;
    int assetId = 0;
    std::string pngBase64;
};

/**
 * Dear ImGui Art & Asset Studio window:
 * - Browses loaded icons, tilesets, sprites, animations, and projectiles.
 * - Flags asset IDs referenced by catalog items/NPCs/spells/animations that failed to load.
 * - Imports validated PNG files (<= 1 MB, PNG signature check) via c_admin_import_art.
 */
class ArtStudioUi {
public:
    std::optional<ArtImportRequest> render(
        bool* pOpen,
        const world::ContentCatalog& catalog,
        assets::AssetStore& assets,
        bool online
    );

    void clearPreviewCache();

private:
    SDL_Texture* spriteIdleTexture(int spriteId, assets::AssetStore& assets);

    int importKindIdx_ = 0;
    int importAssetId_ = 1;
    std::string importFilePath_;
    std::string importStatus_;
    bool importIsError_ = false;
    std::unordered_map<int, SDL_Texture*> spritePreviewCache_;
};

} // namespace morgana::editor
