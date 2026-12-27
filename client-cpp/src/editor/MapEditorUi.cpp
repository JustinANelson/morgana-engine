#include "editor/MapEditorUi.hpp"

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>

namespace morgana::editor {

namespace {

void applyMorganaEditorTheme() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 4.0f;
    style.FrameRounding = 3.0f;
    style.ScrollbarRounding = 3.0f;
    style.WindowBorderSize = 1.0f;
    style.FrameBorderSize = 1.0f;

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg] = ImVec4(0.06f, 0.08f, 0.13f, 0.94f);
    colors[ImGuiCol_ChildBg] = ImVec4(0.05f, 0.07f, 0.11f, 0.90f);
    colors[ImGuiCol_Border] = ImVec4(0.68f, 0.55f, 0.34f, 0.72f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.10f, 0.13f, 0.21f, 1.0f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.16f, 0.21f, 0.34f, 1.0f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.11f, 0.14f, 0.22f, 1.0f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.18f, 0.24f, 0.36f, 1.0f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.24f, 0.32f, 0.48f, 1.0f);
    colors[ImGuiCol_Button] = ImVec4(0.16f, 0.22f, 0.34f, 1.0f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.26f, 0.35f, 0.54f, 1.0f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.75f, 0.58f, 0.26f, 1.0f);
    colors[ImGuiCol_Header] = ImVec4(0.20f, 0.28f, 0.44f, 1.0f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.28f, 0.38f, 0.58f, 1.0f);
    colors[ImGuiCol_CheckMark] = ImVec4(0.95f, 0.80f, 0.38f, 1.0f);
}

} // namespace

bool MapEditorUi::init(SDL_Window* window, SDL_Renderer* renderer) {
    if (initialized_ || !window || !renderer) return initialized_;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
#ifdef __EMSCRIPTEN__
    io.IniFilename = nullptr;
#else
    if (char* pref = SDL_GetPrefPath("MorganaEngine", "Client")) {
        iniPath_ = std::string(pref) + "morgana_editor_imgui.ini";
        io.IniFilename = iniPath_.c_str();
        SDL_free(pref);
    } else {
        io.IniFilename = nullptr;
    }
#endif
    applyMorganaEditorTheme();

    if (!ImGui_ImplSDL3_InitForSDLRenderer(window, renderer)) {
        ImGui::DestroyContext();
        return false;
    }
    if (!ImGui_ImplSDLRenderer3_Init(renderer)) {
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        return false;
    }
    initialized_ = true;
    if (!fontChain_.empty()) fontsDirty_ = true;
    return true;
}

void MapEditorUi::setFonts(std::vector<std::string> chain, std::vector<std::string> fallbacks, std::string language) {
    fontChain_ = std::move(chain);
    fontFallbacks_ = std::move(fallbacks);
    fontLanguage_ = std::move(language);
    fontsDirty_ = true;
}

namespace {

/** "file.ttc#2" -> ("file.ttc", 2). */
std::pair<std::string, int> splitFace(const std::string& spec) {
    const auto hash = spec.rfind('#');
    if (hash != std::string::npos && hash + 1 < spec.size() &&
        std::all_of(spec.begin() + static_cast<long>(hash) + 1, spec.end(), [](char c) { return c >= '0' && c <= '9'; })) {
        return {spec.substr(0, hash), std::stoi(spec.substr(hash + 1))};
    }
    return {spec, 0};
}

bool fileExists(const std::string& path) {
    std::error_code ec;
    return !path.empty() && std::filesystem::is_regular_file(path, ec);
}

/** The glyph ranges ImGui needs for a language (it bakes them all up front). */
const ImWchar* rangesFor(const std::string& lang, ImFontAtlas* atlas) {
    const std::string p = lang.substr(0, lang.find('-'));
    if (p == "ja") return atlas->GetGlyphRangesJapanese();
    if (p == "ko") return atlas->GetGlyphRangesKorean();
    if (p == "zh") return atlas->GetGlyphRangesChineseSimplifiedCommon();
    if (p == "ru" || p == "uk" || p == "be" || p == "bg" || p == "sr" || p == "mk" || p == "kk") return atlas->GetGlyphRangesCyrillic();
    if (p == "el") return atlas->GetGlyphRangesGreek();
    if (p == "th") return atlas->GetGlyphRangesThai();
    if (p == "vi") return atlas->GetGlyphRangesVietnamese();
    return atlas->GetGlyphRangesDefault();
}

} // namespace

void MapEditorUi::rebuildFonts() {
    fontsDirty_ = false;
    ImGuiIO& io = ImGui::GetIO();
    ImGui_ImplSDLRenderer3_DestroyFontsTexture();
    io.Fonts->Clear();
    const ImWchar* ranges = rangesFor(fontLanguage_, io.Fonts);
    const bool extraScript = ranges != io.Fonts->GetGlyphRangesDefault();
    ImFont* base = nullptr;
    std::vector<std::string> sources = fontChain_;
    for (const auto& f : fontFallbacks_) sources.push_back(f);
    int merged = 0;
    for (const auto& spec : sources) {
        const auto [path, faceNo] = splitFace(spec);
        if (!fileExists(path)) continue;
        ImFontConfig cfg;
        cfg.FontNo = faceNo;
        cfg.OversampleH = 2;
        if (!base) {
            base = io.Fonts->AddFontFromFileTTF(path.c_str(), 15.0f, &cfg, ranges);
            if (!extraScript) break;
            continue;
        }
        // Glyphs the first font lacks come from the next fonts that exist (a CJK font for Japanese, say).
        cfg.MergeMode = true;
        io.Fonts->AddFontFromFileTTF(path.c_str(), 15.0f, &cfg, ranges);
        if (++merged >= 2) break;
    }
    if (!base) io.Fonts->AddFontDefault();
    io.Fonts->Build();
    ImGui_ImplSDLRenderer3_CreateFontsTexture();
}

void MapEditorUi::shutdown() {
    if (!initialized_) return;
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    initialized_ = false;
}

void MapEditorUi::processEvent(const SDL_Event& ev) {
    if (!initialized_) return;
    ImGui_ImplSDL3_ProcessEvent(&ev);
}

bool MapEditorUi::wantCaptureMouse() const {
    return initialized_ && ImGui::GetIO().WantCaptureMouse;
}

bool MapEditorUi::wantCaptureKeyboard() const {
    return initialized_ && ImGui::GetIO().WantCaptureKeyboard;
}

EditorActions MapEditorUi::renderPanels(
    SDL_Renderer* renderer,
    MapEditSession& session,
    EventEditSession& eventSession,
    bool& showEventEditor,
    ContentFormSession& contentSession,
    bool& showContentEditor,
    const world::ContentCatalog& catalog,
    const world::GameMetadata& gameMeta,
    assets::AssetStore& assets,
    bool online
) {
    EditorActions actions;
    if (!initialized_ || !renderer || !session.hasDraft()) return actions;

    if (fontsDirty_) rebuildFonts();
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

    auto& map = session.draftMut();
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float dispW = std::max(960.0f, disp.x);
    const float dispH = std::max(600.0f, disp.y);
    const ImGuiCond layoutCond = resetLayoutPending_ ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
    const float toolbarH = std::clamp(dispH * 0.54f, 360.0f, 470.0f);

    // 1. Map Editor Toolbar
    ImGui::SetNextWindowPos(ImVec2(12.0f, 48.0f), layoutCond);
    ImGui::SetNextWindowSize(ImVec2(296.0f, toolbarH), layoutCond);
    std::string tbTitle = "Map Editor - " + (map.name.empty() ? ("Map " + std::to_string(map.id)) : map.name);
    if (session.isDirty()) tbTitle += " *";
    tbTitle += "###MapEditorToolbar";

    if (ImGui::Begin(tbTitle.c_str())) {
        ImGui::Text("Tool:");
        struct ToolDef { MapEditorTool t; const char* lbl; const char* tip; };
        constexpr ToolDef kTools[13] = {
            {MapEditorTool::BRUSH, "Brush", "Brush (B)"},
            {MapEditorTool::ERASER, "Eraser", "Eraser (E)"},
            {MapEditorTool::FLOOD_FILL, "Fill", "Flood Fill (G)"},
            {MapEditorTool::EYEDROPPER, "Pick", "Eyedropper (I)"},
            {MapEditorTool::RECTANGLE, "Rect", "Rectangle (R)"},
            {MapEditorTool::BLOCK_ATTR, "Block", "Block Tile (K)"},
            {MapEditorTool::LIGHT, "Light", "Light (L)"},
            {MapEditorTool::EVENT, "Event", "Event"},
            {MapEditorTool::WARP, "Warp", "Warp (W)"},
            {MapEditorTool::NPC_SPAWN, "NPC", "NPC Spawn (N)"},
            {MapEditorTool::TALL_GRASS, "Grass", "Tall Grass (Right-click removes)"},
            {MapEditorTool::SHALLOW_WATER, "Water", "Shallow Water (Right-click removes)"},
            {MapEditorTool::ATTRIBUTE, "Attr", "Tile Attribute Brush (A)"}
        };
        for (int i = 0; i < 13; ++i) {
            if (i % 4 != 0) ImGui::SameLine();
            const bool active = (session.tool == kTools[i].t);
            if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.68f, 0.52f, 0.22f, 1.0f));
            if (ImGui::Button(kTools[i].lbl, ImVec2(58.0f, 0.0f))) {
                session.tool = kTools[i].t;
                if (session.tool == MapEditorTool::EVENT) {
                    showEventEditor = true;
                }
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", kTools[i].tip);
            if (active) ImGui::PopStyleColor();
        }

        ImGui::Separator();
        ImGui::Text("Layer:");
        constexpr const char* kLayers[5] = {"Ground", "Mask 1", "Mask 2", "Fringe 1", "Fringe 2"};
        int curLayer = static_cast<int>(session.layer);
        for (int i = 0; i < 5; ++i) {
            if (i % 3 != 0) ImGui::SameLine();
            if (ImGui::RadioButton(kLayers[i], curLayer == i)) {
                session.layer = static_cast<world::MapLayer>(i);
            }
        }

        ImGui::Separator();
        ImGui::Checkbox("Grid", &session.showGrid);
        ImGui::SameLine();
        ImGui::Checkbox("Blocks", &session.showBlocks);
        ImGui::SameLine();
        ImGui::Checkbox("Warps", &session.showWarps);
        ImGui::SameLine();
        ImGui::Checkbox("NPCs", &session.showSpawns);
        ImGui::SameLine();
        ImGui::Checkbox("Solo", &session.soloActiveLayer);

        constexpr const char* kVis[5] = {"G", "M1", "M2", "F1", "F2"};
        for (int i = 0; i < 5; ++i) {
            if (i > 0) ImGui::SameLine();
            ImGui::Checkbox(kVis[i], &session.layerVisible[static_cast<std::size_t>(i)]);
        }

        if (session.tool == MapEditorTool::WARP) {
            ImGui::Separator();
            ImGui::Text("Warp Brush (Right-click removes):");
            ImGui::InputInt("Target Map", &session.warpTargetMapId);
            ImGui::InputInt("Target X", &session.warpTargetX);
            ImGui::InputInt("Target Y", &session.warpTargetY);
        } else if (session.tool == MapEditorTool::NPC_SPAWN) {
            ImGui::Separator();
            ImGui::Text("NPC Spawn (Right-click removes):");
            ImGui::InputInt("NPC ID", &session.npcSpawnId);
            if (!catalog.npcs.empty()) {
                std::string preview = "#" + std::to_string(session.npcSpawnId);
                if (auto it = catalog.npcs.find(session.npcSpawnId); it != catalog.npcs.end()) {
                    preview = "#" + std::to_string(it->first) + " " + it->second.name;
                }
                if (ImGui::BeginCombo("Pick NPC", preview.c_str())) {
                    for (const auto& [nid, npc] : catalog.npcs) {
                        const bool sel = (nid == session.npcSpawnId);
                        const std::string lbl = "#" + std::to_string(nid) + " " + npc.name;
                        if (ImGui::Selectable(lbl.c_str(), sel)) {
                            session.npcSpawnId = nid;
                        }
                        if (sel) ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();
                }
            }
        }

        if (session.tool == MapEditorTool::LIGHT) {
            ImGui::Separator();
            ImGui::Text("Light Brush:");
            ImGui::SliderFloat("Radius", &session.lightRadius, 1.0f, 12.0f, "%.1f");
            ImGui::SliderFloat("Intensity", &session.lightIntensity, 0.1f, 1.5f, "%.2f");
            char colBuf[16]{};
            std::snprintf(colBuf, sizeof(colBuf), "%s", session.lightColorHex.c_str());
            if (ImGui::InputText("Color", colBuf, sizeof(colBuf))) {
                session.lightColorHex = colBuf;
            }
            ImGui::Checkbox("Flicker", &session.lightFlicker);
        }

        if (session.tool == MapEditorTool::TALL_GRASS) {
            ImGui::Separator();
            ImGui::Text("Tall Grass Brush (Right-click removes):");
            char gColBuf[16]{};
            std::snprintf(gColBuf, sizeof(gColBuf), "%s", session.tallGrassColorHex.c_str());
            if (ImGui::InputText("Base Color", gColBuf, sizeof(gColBuf))) {
                session.tallGrassColorHex = gColBuf;
            }
            char tColBuf[16]{};
            std::snprintf(tColBuf, sizeof(tColBuf), "%s", session.tallGrassTipColorHex.c_str());
            if (ImGui::InputText("Tip Color", tColBuf, sizeof(tColBuf))) {
                session.tallGrassTipColorHex = tColBuf;
            }
            ImGui::SliderFloat("Sway", &session.tallGrassSway, 0.0f, 2.0f, "%.2f");
            char sndBuf[64]{};
            std::snprintf(sndBuf, sizeof(sndBuf), "%s", session.tallGrassSoundId.c_str());
            if (ImGui::InputText("Sound ID", sndBuf, sizeof(sndBuf))) {
                session.tallGrassSoundId = sndBuf;
            }
        }

        if (session.tool == MapEditorTool::SHALLOW_WATER) {
            ImGui::Separator();
            ImGui::Text("Shallow Water Brush (Right-click removes):");
            char wColBuf[16]{};
            std::snprintf(wColBuf, sizeof(wColBuf), "%s", session.shallowWaterColorHex.c_str());
            if (ImGui::InputText("Water Color", wColBuf, sizeof(wColBuf))) {
                session.shallowWaterColorHex = wColBuf;
            }
            char fColBuf[16]{};
            std::snprintf(fColBuf, sizeof(fColBuf), "%s", session.shallowWaterFoamColorHex.c_str());
            if (ImGui::InputText("Foam Color", fColBuf, sizeof(fColBuf))) {
                session.shallowWaterFoamColorHex = fColBuf;
            }
            ImGui::SliderFloat("Ripple", &session.shallowWaterRipple, 0.0f, 2.0f, "%.2f");
            char wSndBuf[64]{};
            std::snprintf(wSndBuf, sizeof(wSndBuf), "%s", session.shallowWaterSoundId.c_str());
            if (ImGui::InputText("Splash Sound", wSndBuf, sizeof(wSndBuf))) {
                session.shallowWaterSoundId = wSndBuf;
            }
        }

        ImGui::Separator();
        ImGui::BeginDisabled(!session.canUndo());
        if (ImGui::Button("Undo (Ctrl+Z)")) {
            if (session.undo()) actions.draftModified = true;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!session.canRedo());
        if (ImGui::Button("Redo (Ctrl+Y)")) {
            if (session.redo()) actions.draftModified = true;
        }
        ImGui::EndDisabled();

        if (ImGui::Button("Clear Layer")) {
            if (session.clearActiveLayer()) actions.draftModified = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Block Border")) {
            if (session.fillBorderBlocked()) actions.draftModified = true;
        }
        if (session.tool == MapEditorTool::ATTRIBUTE) {
            ImGui::Separator();
            ImGui::Text("Attribute Brush (Right-click removes):");
            static constexpr const char* kAttrKinds[10] = {
                "one_way_block", "item_spawn", "npc_avoid", "key_door",
                "resource_node", "shop", "bank", "heal_trap", "slide", "sound_emitter"
            };
            int akIdx = 0;
            for (int i = 0; i < 10; ++i) {
                if (session.attrKind == kAttrKinds[i]) { akIdx = i; break; }
            }
            if (ImGui::Combo("Kind", &akIdx, kAttrKinds, 10)) {
                session.attrKind = kAttrKinds[akIdx];
            }
            ImGui::Checkbox("Stack Attribute", &session.stackAttribute);
            if (session.attrKind == "one_way_block" || session.attrKind == "slide") {
                static constexpr const char* kDirs[4] = {"UP", "DOWN", "LEFT", "RIGHT"};
                int dIdx = 1;
                for (int i = 0; i < 4; ++i) if (session.attrDirection == kDirs[i]) { dIdx = i; break; }
                if (ImGui::Combo("Direction", &dIdx, kDirs, 4)) session.attrDirection = kDirs[dIdx];
            } else if (session.attrKind == "item_spawn" || session.attrKind == "key_door" ||
                       session.attrKind == "resource_node" || session.attrKind == "shop") {
                ImGui::InputInt("Target ID", &session.attrTargetId);
                if (session.attrKind == "item_spawn") ImGui::InputInt("Amount", &session.attrAmount);
            } else if (session.attrKind == "heal_trap") {
                char vtBuf[32]{};
                std::snprintf(vtBuf, sizeof(vtBuf), "%s", session.attrVitalType.c_str());
                if (ImGui::InputText("Vital", vtBuf, sizeof(vtBuf))) session.attrVitalType = vtBuf;
                ImGui::InputInt("Amount (+/-)", &session.attrAmount);
            } else if (session.attrKind == "sound_emitter") {
                char sBuf[64]{};
                std::snprintf(sBuf, sizeof(sBuf), "%s", session.attrSoundId.c_str());
                if (ImGui::InputText("Sound ID", sBuf, sizeof(sBuf))) session.attrSoundId = sBuf;
            }
        }

        if (session.clipboard.has_value()) {
            ImGui::SameLine();
            if (ImGui::Button("Paste Stamp (Ctrl+V)")) {
                actions.pasteAtHover = true;
            }
        }

        ImGui::Separator();
        ImGui::BeginDisabled(!online || session.savePending);
        if (ImGui::Button(session.savePending ? "Saving..." : "Save Server (Ctrl+S)")) actions.saveServer = true;
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Save Local")) actions.saveLocal = true;
        if (!session.lastSaveError.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.38f, 0.38f, 1.0f), "%s", session.lastSaveError.c_str());
        }

        if (ImGui::Button("Revert")) actions.revert = true;
        ImGui::SameLine();
        if (ImGui::Button(showEventEditor ? "Events: On" : "Events: Off")) {
            showEventEditor = !showEventEditor;
        }
        ImGui::SameLine();
        if (ImGui::Button(showContentEditor ? "Content: On" : "Content: Off")) {
            showContentEditor = !showContentEditor;
        }
        ImGui::SameLine();
        if (ImGui::Button(showArtStudio_ ? "Art: On" : "Art: Off")) {
            showArtStudio_ = !showArtStudio_;
        }
        ImGui::SameLine();
        if (ImGui::Button("Close (F1)")) {
            if (session.isDirty() || eventSession.isDirty() || contentSession.isDirty()) {
                confirmClosePending_ = true;
            } else {
                actions.closeEditor = true;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset Layout")) resetLayoutPending_ = true;
    }
    ImGui::End();

    // 2. Tileset Picker
    const float tsTop = 48.0f + toolbarH + 8.0f;
    ImGui::SetNextWindowPos(ImVec2(12.0f, tsTop), layoutCond);
    ImGui::SetNextWindowSize(ImVec2(296.0f, std::max(180.0f, dispH - tsTop - 14.0f)), layoutCond);
    if (ImGui::Begin("Tileset Picker")) {
        int tsId = session.tilesetId;
        if (ImGui::InputInt("Tileset ID", &tsId)) {
            session.tilesetId = std::clamp(tsId, 1, 9999);
        }
        ImGui::SliderFloat("Zoom", &tilesetZoom_, 0.5f, 2.0f, "%.2fx");
        ImGui::SetNextItemWidth(75.0f);
        if (ImGui::InputInt("Anim Frames", &session.brushAnimFrames)) {
            session.brushAnimFrames = std::clamp(session.brushAnimFrames, 1, 16);
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(75.0f);
        if (ImGui::InputInt("ms", &session.brushAnimSpeedMs)) {
            session.brushAnimSpeedMs = std::clamp(session.brushAnimSpeedMs, 50, 2000);
        }
        ImGui::Text("Stamp: (%d, %d) %dx%d", session.brushX, session.brushY, session.brushWidth, session.brushHeight);

        if (SDL_Texture* tex = assets.getTileset(session.tilesetId)) {
            float tw = 0.0f, th = 0.0f;
            SDL_GetTextureSize(tex, &tw, &th);
            const float ts = static_cast<float>(std::max(1, map.tileSize));
            const float dispW = tw * tilesetZoom_;
            const float dispH = th * tilesetZoom_;
            const int cols = std::max(1, static_cast<int>(tw / ts));
            const int rows = std::max(1, static_cast<int>(th / ts));

            ImGui::BeginChild("TilesetScroll", ImVec2(0, 0), true, ImGuiWindowFlags_HorizontalScrollbar);
            ImGui::Image(reinterpret_cast<ImTextureID>(tex), ImVec2(dispW, dispH));
            const ImVec2 imgMin = ImGui::GetItemRectMin();

            if (ImGui::IsItemHovered()) {
                const ImVec2 mp = ImGui::GetMousePos();
                const int hx = std::clamp(static_cast<int>((mp.x - imgMin.x) / (ts * tilesetZoom_)), 0, cols - 1);
                const int hy = std::clamp(static_cast<int>((mp.y - imgMin.y) / (ts * tilesetZoom_)), 0, rows - 1);
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    tsDragging_ = true;
                    tsDragStartX_ = hx;
                    tsDragStartY_ = hy;
                    session.selectTile(session.tilesetId, hx, hy);
                } else if (tsDragging_ && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                    const int x0 = std::min(tsDragStartX_, hx);
                    const int y0 = std::min(tsDragStartY_, hy);
                    const int w = std::min(MapEditSession::MAX_STAMP, std::abs(hx - tsDragStartX_) + 1);
                    const int h = std::min(MapEditSession::MAX_STAMP, std::abs(hy - tsDragStartY_) + 1);
                    session.selectStamp(session.tilesetId, x0, y0, w, h);
                }
            }
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                tsDragging_ = false;
            }

            // Highlight selected stamp rectangle
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float sx0 = imgMin.x + static_cast<float>(session.brushX) * ts * tilesetZoom_;
            const float sy0 = imgMin.y + static_cast<float>(session.brushY) * ts * tilesetZoom_;
            const float sx1 = sx0 + static_cast<float>(session.brushWidth) * ts * tilesetZoom_;
            const float sy1 = sy0 + static_cast<float>(session.brushHeight) * ts * tilesetZoom_;
            dl->AddRect(ImVec2(sx0, sy0), ImVec2(sx1, sy1), IM_COL32(255, 215, 90, 255), 0.0f, 0, 2.0f);
            ImGui::EndChild();
        } else {
            ImGui::TextDisabled("Tileset %d not loaded.", session.tilesetId);
        }
    }
    ImGui::End();

    // 3. Map Properties, Resize, Neighbors, Point Lights & Map Switcher
    const auto propRes = propsUi_.render(session, catalog, dispW, dispH, resetLayoutPending_);
    if (propRes.draftModified) actions.draftModified = true;
    if (propRes.switchMapId > 0) actions.switchMapId = propRes.switchMapId;
    if (propRes.createNewMap) actions.createNewMap = true;

    if (showEventEditor) {
        actions.eventActions = eventUi_.render(&showEventEditor, eventSession, catalog, map.id, online);
    }
    if (showContentEditor) {
        actions.contentActions = contentUi_.render(&showContentEditor, contentSession, catalog, gameMeta, assets, online);
    }
    if (showArtStudio_) {
        actions.artImport = artUi_.render(&showArtStudio_, catalog, assets, online);
    }

    if (confirmClosePending_) {
        ImGui::OpenPopup("Unsaved Editor Changes");
        confirmClosePending_ = false;
    }
    if (ImGui::BeginPopupModal("Unsaved Editor Changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("You have unsaved changes in:");
        if (session.isDirty()) ImGui::BulletText("Map Editor (%s)", map.name.c_str());
        if (eventSession.isDirty()) ImGui::BulletText("Event Editor (#%d)", eventSession.draftId());
        if (contentSession.isDirty()) ImGui::BulletText("Content Editor (%s #%d)", contentKindMeta(contentSession.kind()).displayName, contentSession.draftId());
        ImGui::Separator();
        ImGui::BeginDisabled(!online);
        if (ImGui::Button("Save All & Close")) {
            actions.saveAllAndClose = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Discard & Close")) {
            actions.discardAndClose = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Keep Editing")) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    resetLayoutPending_ = false;
    ImGui::Render();
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
    return actions;
}

} // namespace morgana::editor
