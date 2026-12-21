#pragma once

#include "assets/AssetStore.hpp"
#include "editor/ContentEditorUi.hpp"
#include "editor/ContentFormSession.hpp"
#include "editor/EventEditSession.hpp"
#include "editor/EventEditorUi.hpp"
#include "editor/MapEditSession.hpp"
#include "world/MapData.hpp"

#include <SDL3/SDL.h>

#include <string>
#include <vector>

namespace morgana::editor {

struct EditorActions {
    bool saveServer = false;
    bool saveLocal = false;
    bool revert = false;
    bool closeEditor = false;
    bool draftModified = false;
    EventEditorActions eventActions;
    ContentEditorActions contentActions;
};

/**
 * Dear ImGui-powered in-game Map & Event Editor UI (Toolbar, Tileset Picker,
 * Map Properties & Lights, and Event & Common Event Editor).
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
        EventEditSession& eventSession,
        bool& showEventEditor,
        ContentFormSession& contentSession,
        bool& showContentEditor,
        const world::ContentCatalog& catalog,
        assets::AssetStore& assets,
        bool online
    );

    /**
     * The fonts for the current language (the same chain the game UI uses, then system fonts for its script).
     * Applied before the next frame; safe to call before init.
     */
    void setFonts(std::vector<std::string> chain, std::vector<std::string> fallbacks, std::string language);

    EventEditorUi& eventEditorUi() { return eventUi_; }
    ContentEditorUi& contentEditorUi() { return contentUi_; }

private:
    void rebuildFonts();

    bool initialized_ = false;
    bool fontsDirty_ = false;
    std::vector<std::string> fontChain_;
    std::vector<std::string> fontFallbacks_;
    std::string fontLanguage_;
    bool resetLayoutPending_ = false;
    float tilesetZoom_ = 1.0f;
    bool tsDragging_ = false;
    int tsDragStartX_ = 0;
    int tsDragStartY_ = 0;
    EventEditorUi eventUi_;
    ContentEditorUi contentUi_;
};

} // namespace morgana::editor
