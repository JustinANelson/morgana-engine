#include "editor/ArtStudioUi.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <set>
#include <vector>

namespace morgana::editor {

namespace {

constexpr std::size_t kMaxUploadBytes = 1024u * 1024u;
constexpr const char* kImportKinds[6] = {"ICON", "SPRITE", "TILESET", "PAPERDOLL", "PROJECTILE", "ANIMATION"};

std::string encodeBase64(const std::vector<std::uint8_t>& data) {
    static constexpr char kTab[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((data.size() + 2) / 3) * 4);
    for (std::size_t i = 0; i < data.size(); i += 3) {
        const std::uint32_t b0 = data[i];
        const std::uint32_t b1 = (i + 1 < data.size()) ? data[i + 1] : 0;
        const std::uint32_t b2 = (i + 2 < data.size()) ? data[i + 2] : 0;
        const std::uint32_t n = (b0 << 16) | (b1 << 8) | b2;
        out.push_back(kTab[(n >> 18) & 63]);
        out.push_back(kTab[(n >> 12) & 63]);
        out.push_back((i + 1 < data.size()) ? kTab[(n >> 6) & 63] : '=');
        out.push_back((i + 2 < data.size()) ? kTab[n & 63] : '=');
    }
    return out;
}

bool readAndValidatePng(const std::string& path, std::vector<std::uint8_t>& outBytes, std::string& outError) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) { outError = "Could not open file."; return false; }
    const std::streamsize sz = in.tellg();
    if (sz <= 8) { outError = "File is too small to be a PNG."; return false; }
    if (static_cast<std::size_t>(sz) > kMaxUploadBytes) {
        outError = "PNG exceeds 1 MB live upload limit.";
        return false;
    }
    in.seekg(0, std::ios::beg);
    outBytes.resize(static_cast<std::size_t>(sz));
    if (!in.read(reinterpret_cast<char*>(outBytes.data()), sz)) {
        outError = "Failed to read file bytes.";
        return false;
    }
    static constexpr std::uint8_t kSig[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    if (std::memcmp(outBytes.data(), kSig, 8) != 0) {
        outError = "File is not a valid PNG (bad signature).";
        return false;
    }
    return true;
}

#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__) && !defined(__APPLE__)
struct DialogResultState {
    bool pending = false;
    std::string chosenPath;
};
DialogResultState gDialogState;

void SDLCALL onPngFileSelected(void*, const char* const* filelist, int) {
    gDialogState.pending = false;
    if (filelist && filelist[0] && *filelist[0]) {
        gDialogState.chosenPath = filelist[0];
    }
}
#endif

} // namespace

void ArtStudioUi::clearPreviewCache() {
    for (auto& [_, tex] : spritePreviewCache_) {
        if (tex) SDL_DestroyTexture(tex);
    }
    spritePreviewCache_.clear();
}

SDL_Texture* ArtStudioUi::spriteIdleTexture(int spriteId, assets::AssetStore& assets) {
    if (spriteId <= 0) return nullptr;
    auto it = spritePreviewCache_.find(spriteId);
    if (it != spritePreviewCache_.end()) return it->second;
    if (spritePreviewCache_.size() >= 96) clearPreviewCache();
    const auto* sheet = assets.getSpriteSheet(spriteId);
    if (!sheet || sheet->width <= 0 || sheet->height <= 0) {
        spritePreviewCache_[spriteId] = nullptr;
        return nullptr;
    }
    const int cw = std::min(64, sheet->width);
    const int ch = std::min(64, sheet->height);
    render::RgbaBuffer cell(cw, ch);
    for (int y = 0; y < ch; ++y) {
        std::memcpy(
            cell.pixels.data() + static_cast<std::size_t>(y * cw),
            sheet->pixels.data() + static_cast<std::size_t>(y * sheet->width),
            static_cast<std::size_t>(cw) * sizeof(std::uint32_t)
        );
    }
    SDL_Texture* tex = assets.createNearestTexture(cell);
    spritePreviewCache_[spriteId] = tex;
    return tex;
}

std::optional<ArtImportRequest> ArtStudioUi::render(
    bool* pOpen,
    const world::ContentCatalog& catalog,
    assets::AssetStore& assets,
    bool online
) {
    std::optional<ArtImportRequest> req;
    if (pOpen && !*pOpen) return req;

    ImGui::SetNextWindowSize(ImVec2(540.0f, 460.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Art & Asset Studio###ArtStudioWindow", pOpen)) {
        ImGui::End();
        return req;
    }

#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__) && !defined(__APPLE__)
    if (!gDialogState.chosenPath.empty()) {
        importFilePath_ = std::move(gDialogState.chosenPath);
        gDialogState.chosenPath.clear();
    }
#endif

    // Import PNG panel
    if (ImGui::CollapsingHeader("Import PNG to Server", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SetNextItemWidth(130.0f);
        ImGui::Combo("Kind", &importKindIdx_, kImportKinds, 6);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90.0f);
        ImGui::InputInt("Target ID", &importAssetId_);
        importAssetId_ = std::max(1, importAssetId_);

        char pathBuf[512]{};
        std::memcpy(pathBuf, importFilePath_.data(), std::min(importFilePath_.size(), sizeof(pathBuf) - 1));
        if (ImGui::InputText("PNG Path", pathBuf, sizeof(pathBuf))) {
            importFilePath_ = pathBuf;
        }
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__) && !defined(__APPLE__)
        ImGui::SameLine();
        if (ImGui::Button("Browse...") && !gDialogState.pending) {
            static constexpr SDL_DialogFileFilter kFilters[1] = {{"PNG Images", "png"}};
            gDialogState.pending = true;
            SDL_ShowOpenFileDialog(onPngFileSelected, nullptr, nullptr, kFilters, 1, nullptr, false);
        }
#endif
        ImGui::BeginDisabled(!online || importFilePath_.empty());
        if (ImGui::Button("Import PNG")) {
            std::vector<std::uint8_t> bytes;
            std::string err;
            if (!readAndValidatePng(importFilePath_, bytes, err)) {
                importStatus_ = err;
                importIsError_ = true;
            } else {
                req = ArtImportRequest{kImportKinds[importKindIdx_], importAssetId_, encodeBase64(bytes)};
                clearPreviewCache();
                importStatus_ = "Queued upload for " + std::string(kImportKinds[importKindIdx_]) + " #" + std::to_string(importAssetId_) + ".";
                importIsError_ = false;
            }
        }
        ImGui::EndDisabled();
        if (!importStatus_.empty()) {
            ImGui::TextColored(importIsError_ ? ImVec4(1.0f, 0.4f, 0.4f, 1.0f) : ImVec4(0.45f, 0.9f, 0.55f, 1.0f), "%s", importStatus_.c_str());
        }
    }

    ImGui::Separator();
    if (ImGui::BeginTabBar("ArtStudioTabs")) {
        if (ImGui::BeginTabItem("Icons")) {
            std::set<int> ids;
            for (int i = 1; i <= 64; ++i) ids.insert(i);
            for (const auto& [_, it] : catalog.items) if (it.iconId > 0) ids.insert(it.iconId);
            int col = 0;
            for (int id : ids) {
                SDL_Texture* t = assets.getIcon(id);
                if (!t) continue;
                if (col > 0 && col % 8 != 0) ImGui::SameLine();
                ImGui::Image(reinterpret_cast<ImTextureID>(t), ImVec2(32.0f, 32.0f));
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Icon #%d", id);
                ++col;
            }
            if (col == 0) ImGui::TextDisabled("No icons loaded.");
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Sprites")) {
            std::set<int> ids;
            for (int i = 1; i <= 32; ++i) ids.insert(i);
            for (const auto& [_, npc] : catalog.npcs) if (npc.spriteId > 0) ids.insert(npc.spriteId);
            int col = 0;
            for (int id : ids) {
                SDL_Texture* t = spriteIdleTexture(id, assets);
                if (!t) continue;
                if (col > 0 && col % 6 != 0) ImGui::SameLine();
                ImGui::Image(reinterpret_cast<ImTextureID>(t), ImVec2(48.0f, 48.0f));
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Sprite #%d", id);
                ++col;
            }
            if (col == 0) ImGui::TextDisabled("No sprites loaded.");
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Tilesets")) {
            for (int id = 1; id <= 16; ++id) {
                SDL_Texture* t = assets.getTileset(id);
                if (!t) continue;
                float w = 0, h = 0;
                SDL_GetTextureSize(t, &w, &h);
                ImGui::Text("Tileset #%d (%.0fx%.0f)", id, w, h);
                ImGui::Image(reinterpret_cast<ImTextureID>(t), ImVec2(std::min(256.0f, w), std::min(128.0f, h)));
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Missing Art")) {
            int missing = 0;
            for (const auto& [id, it] : catalog.items) {
                if (it.iconId > 0 && !assets.getIcon(it.iconId)) {
                    ImGui::BulletText("Item #%d (%s): missing icon #%d", id, it.name.c_str(), it.iconId);
                    ++missing;
                }
            }
            for (const auto& [id, npc] : catalog.npcs) {
                if (npc.spriteId > 0 && !assets.getSpriteSheet(npc.spriteId)) {
                    ImGui::BulletText("NPC #%d (%s): missing sprite #%d", id, npc.name.c_str(), npc.spriteId);
                    ++missing;
                }
            }
            if (missing == 0) ImGui::TextColored(ImVec4(0.45f, 0.9f, 0.55f, 1.0f), "All referenced item icons and NPC sprites are loaded.");
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    ImGui::End();
    return req;
}

} // namespace morgana::editor
