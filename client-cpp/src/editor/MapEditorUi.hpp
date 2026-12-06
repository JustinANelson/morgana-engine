#pragma once

#include "assets/AssetStore.hpp"
#include "editor/MapEditSession.hpp"

#include <SDL3/SDL.h>

namespace morgana::editor {

struct EditorActions {
    bool saveServer = false;
    bool saveLocal = false;
    bool revert = false;
    bool closeEditor = false;
    bool draftModified = false;
};

/**
 * Dear ImGui-powered in-game Map Editor UI (Toolbar, Tileset Picker, Map Properties & Lights).
 */
class MapEditorUi {
public:
    bool init(SDL_Window* window, SDL_Renderer* renderer);
    void shutdown();

    void processEvent(const SDL_Event& ev);
    bool wantCaptureMouse() const;
    bool wantCaptureKeyboard() const;

    EditorActions renderPanels(
        SDL_Renderer* renderer,
        MapEditSession& session,
        assets::AssetStore& assets,
        bool online
    );

private:
    bool initialized_ = false;
    float tilesetZoom_ = 1.0f;
    bool tsDragging_ = false;
    int tsDragStartX_ = 0;
    int tsDragStartY_ = 0;
};

} // namespace morgana::editor
