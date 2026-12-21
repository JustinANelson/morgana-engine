#include "assets/AssetStore.hpp"
#include "assets/AssetSync.hpp"
#include "net/HttpFetcher.hpp"
#include "audio/AudioEngine.hpp"
#include "core/ClientLog.hpp"
#include "core/ClientSettings.hpp"
#include "core/GamepadMapping.hpp"
#include "core/GamepadProfile.hpp"
#include "core/WorldZoom.hpp"
#include "editor/MapEditSession.hpp"
#include "editor/MapEditorUi.hpp"
#include "i18n/Localization.hpp"
#include "i18n/TextLocalization.hpp"
#include "i18n/Utf8.hpp"

#ifndef MORGANA_CLIENT_VERSION
#define MORGANA_CLIENT_VERSION "0.25.0"
#endif
#ifndef MORGANA_BUILD_SHA
#define MORGANA_BUILD_SHA "dev"
#endif
#include "net/WebSocketClient.hpp"
#include "protocol/Packets.hpp"
#include "render/FontRenderer.hpp"
#include "render/MapRenderer.hpp"
#include "render/PaperdollComposer.hpp"
#include "render/UiSkin.hpp"
#include "state/ClientWatchdog.hpp"
#include "state/WorldState.hpp"
#include "ui/CustomHud.hpp"
#include "ui/GateWindowText.hpp"
#include "ui/PluginWindowLayout.hpp"
#include "ui/TipText.hpp"
#include "ui/TouchControlsLayout.hpp"
#include "ui/UiTelemetry.hpp"
#include "world/MapData.hpp"
#include "world/WorldObjectSprites.hpp"

#include <SDL3/SDL.h>
#include "render/WorldFxDraw.hpp"
#include <SDL3/SDL_main.h>
#include <nlohmann/json.hpp>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5.h>
#endif
#include <algorithm>
#include <array>
#include <cstring>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace morgana;
using morgana::i18n::tr;
using morgana::i18n::trc;
using morgana::i18n::trf;
using morgana::i18n::trn;
using morgana::i18n::N_;

/** The first [n] characters of [s] (code points, so a word in any language is never cut mid-letter). */
static std::string clipChars(const std::string& s, std::size_t n) { return std::string(i18n::utf8::prefixCodePoints(s, n)); }

/** Appends what the player typed (any language) to [dst], skipping control characters, up to [maxChars] characters. */
static void appendTyped(std::string& dst, const std::string& typed, std::size_t maxChars) {
    std::size_t have = i18n::utf8::length(dst);
    for (std::size_t pos = 0; pos < typed.size() && have < maxChars;) {
        const char32_t cp = i18n::utf8::next(typed, pos);
        if (cp < 32 || cp == 0x7F || (cp >= 0x80 && cp < 0xA0) || cp == i18n::utf8::kReplacement) continue;
        i18n::utf8::append(dst, cp);
        ++have;
    }
}

enum class ClientScreen {
    LOGIN,
    CONNECTING,
    CHARACTER_SELECT,
    IN_WORLD,
    AUTH_FAILED
};

static const char* screenName(ClientScreen s) {
    switch (s) {
        case ClientScreen::LOGIN: return "LOGIN";
        case ClientScreen::CONNECTING: return "CONNECTING";
        case ClientScreen::CHARACTER_SELECT: return "CHARACTER_SELECT";
        case ClientScreen::IN_WORLD: return "IN_WORLD";
        case ClientScreen::AUTH_FAILED: return "AUTH_FAILED";
    }
    return "UNKNOWN";
}

static std::uint32_t pngCrc32(const std::uint8_t* data, std::size_t len) {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return ~crc;
}

static void appendBe32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<std::uint8_t>(v & 0xFF));
}

static void appendPngChunk(std::vector<std::uint8_t>& out, const char* type, const std::vector<std::uint8_t>& data) {
    appendBe32(out, static_cast<std::uint32_t>(data.size()));
    const std::size_t typePos = out.size();
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(type[i]));
    out.insert(out.end(), data.begin(), data.end());
    appendBe32(out, pngCrc32(out.data() + typePos, 4 + data.size()));
}

static bool writeUncompressedRgbaPng(const std::string& path, int w, int h, const std::uint8_t* rgba, int pitch) {
    if (w <= 0 || h <= 0 || !rgba) return false;
    std::vector<std::uint8_t> raw;
    const std::size_t rowBytes = 1 + static_cast<std::size_t>(w) * 4;
    raw.reserve(rowBytes * static_cast<std::size_t>(h));
    for (int y = 0; y < h; ++y) {
        raw.push_back(0); // filter: None
        const std::uint8_t* row = rgba + static_cast<std::size_t>(y) * static_cast<std::size_t>(pitch);
        raw.insert(raw.end(), row, row + static_cast<std::size_t>(w) * 4);
    }
    // zlib wrapper with uncompressed DEFLATE blocks (max 65535 bytes per block)
    std::vector<std::uint8_t> z;
    z.push_back(0x78);
    z.push_back(0x01);
    std::size_t off = 0;
    while (off < raw.size()) {
        const std::size_t chunk = std::min<std::size_t>(65535, raw.size() - off);
        const bool last = (off + chunk == raw.size());
        z.push_back(last ? 0x01 : 0x00);
        z.push_back(static_cast<std::uint8_t>(chunk & 0xFF));
        z.push_back(static_cast<std::uint8_t>((chunk >> 8) & 0xFF));
        const std::uint16_t nlen = static_cast<std::uint16_t>(~chunk);
        z.push_back(static_cast<std::uint8_t>(nlen & 0xFF));
        z.push_back(static_cast<std::uint8_t>((nlen >> 8) & 0xFF));
        z.insert(z.end(), raw.begin() + static_cast<std::ptrdiff_t>(off), raw.begin() + static_cast<std::ptrdiff_t>(off + chunk));
        off += chunk;
    }
    std::uint32_t s1 = 1, s2 = 0;
    for (std::uint8_t b : raw) {
        s1 = (s1 + b) % 65521u;
        s2 = (s2 + s1) % 65521u;
    }
    appendBe32(z, (s2 << 16) | s1);

    std::vector<std::uint8_t> png = {137, 80, 78, 71, 13, 10, 26, 10};
    std::vector<std::uint8_t> ihdr;
    appendBe32(ihdr, static_cast<std::uint32_t>(w));
    appendBe32(ihdr, static_cast<std::uint32_t>(h));
    ihdr.push_back(8); // bit depth
    ihdr.push_back(6); // RGBA
    ihdr.push_back(0);
    ihdr.push_back(0);
    ihdr.push_back(0);
    appendPngChunk(png, "IHDR", ihdr);
    appendPngChunk(png, "IDAT", z);
    appendPngChunk(png, "IEND", {});

    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) return false;
    out.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    return out.good();
}

static std::string formatMapPath(const std::string& gameDir, int mapId) {
    std::ostringstream ss;
    ss << gameDir << "/data/maps/map_" << std::setw(3) << std::setfill('0') << mapId << ".json";
    return ss.str();
}

static std::string formatEventPath(const std::string& gameDir, int eventId) {
    std::ostringstream ss;
    ss << gameDir << "/data/events/event_" << std::setw(3) << std::setfill('0') << eventId << ".json";
    return ss.str();
}

static std::string formatCommonEventPath(const std::string& gameDir, int commonEventId) {
    std::ostringstream ss;
    ss << gameDir << "/data/common_events/common_event_" << std::setw(3) << std::setfill('0') << commonEventId << ".json";
    return ss.str();
}

static bool parseHostPort(const std::string& spec, std::string& host, int& port) {
    const auto colon = spec.rfind(':');
    if (colon == std::string::npos) {
        host = spec;
        port = 7002;
        return !host.empty();
    }
    host = spec.substr(0, colon);
    port = std::atoi(spec.substr(colon + 1).c_str());
    return !host.empty() && port > 0;
}

static const render::FontRenderer* gUiFont = nullptr;

/** Width of [text] as drawScaledDebugText draws it at scale 1 (the UI font, else SDL's 8 px debug font). */
/** The phone status strip (top left, in place of the portrait frame on touch screens). */
static constexpr float kHudMargin = 10.0f;
static constexpr float kPhoneStripW = 212.0f;
static constexpr float kPhoneStripH = 68.0f;

static float measureUiText(const std::string& text) {
    if (gUiFont && gUiFont->isLoaded()) return gUiFont->measureWidth(text);
    return 8.0f * static_cast<float>(i18n::utf8::length(text));
}

static void drawScaledDebugText(SDL_Renderer* renderer, float x, float y, float scale, const std::string& text) {
    if (text.empty()) return;
    if (gUiFont && gUiFont->isLoaded()) {
        Uint8 r = 255, g = 255, b = 255, a = 255;
        SDL_GetRenderDrawColor(renderer, &r, &g, &b, &a);
        gUiFont->drawText(renderer, x, y, text, r, g, b, a, scale, true);
        return;
    }
    float prevScaleX = 1.0f, prevScaleY = 1.0f;
    SDL_GetRenderScale(renderer, &prevScaleX, &prevScaleY);
    SDL_SetRenderScale(renderer, prevScaleX * scale, prevScaleY * scale);
    SDL_RenderDebugText(renderer, x / scale, y / scale, text.c_str());
    SDL_SetRenderScale(renderer, prevScaleX, prevScaleY);
}

static void drawPanel(SDL_Renderer* renderer, const SDL_FRect& r, Uint8 bgR, Uint8 bgG, Uint8 bgB, Uint8 bgA) {
    render::ui::drawFantasyPanel(renderer, r, bgR, bgG, bgB, bgA, r.w >= 48.0f && r.h >= 36.0f);
}

static void drawWindowPanel(SDL_Renderer* renderer, const SDL_FRect& r, Uint8 bgA = 248) {
    drawPanel(renderer, r, 12, 16, 26, bgA);
    if (r.w >= 24.0f && render::ui::skinMode() != render::ui::SkinMode::Terminal) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 92, 214, 236, 220);
        SDL_RenderLine(renderer, r.x + 6.0f, r.y + 1.0f, r.x + r.w - 6.0f, r.y + 1.0f);
    }
}

static void drawModalHeader(SDL_Renderer* renderer, const SDL_FRect& winR, const std::string& title, const SDL_FRect& closeR) {
    const bool isTerm = (render::ui::skinMode() == render::ui::SkinMode::Terminal);
    if (isTerm) {
        const SDL_FRect hdr{winR.x + 2.0f, winR.y + 2.0f, std::max(0.0f, winR.w - 4.0f), 34.0f};
        drawPanel(renderer, hdr, 12, 34, 56, 240);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 56, 232, 255, 165);
        SDL_RenderLine(renderer, hdr.x, hdr.y + hdr.h, hdr.x + hdr.w, hdr.y + hdr.h);
        SDL_SetRenderDrawColor(renderer, 250, 224, 148, 255);
        drawScaledDebugText(renderer, winR.x + 14.0f, winR.y + 13.0f, 1.0f, title);
        render::ui::drawFantasyPanel(renderer, closeR, 68, 26, 36, 238, false);
        SDL_SetRenderDrawColor(renderer, 255, 224, 224, 255);
        const float cw = measureUiText(tr("Close"));
        drawScaledDebugText(renderer, closeR.x + (closeR.w - cw) * 0.5f, closeR.y + (closeR.h - 10.0f) * 0.5f, 1.0f, tr("Close"));
    } else {
        SDL_SetRenderDrawColor(renderer, 238, 244, 255, 255);
        drawScaledDebugText(renderer, winR.x + 14.0f, winR.y + 14.0f, 1.0f, title);
        drawPanel(renderer, closeR, 50, 34, 42, 235);
        SDL_SetRenderDrawColor(renderer, 255, 215, 215, 255);
        drawScaledDebugText(renderer, closeR.x + 10.0f, closeR.y + 8.0f, 1.0f, tr("Close"));
    }
}

static bool pointInRect(float px, float py, const SDL_FRect& r) {
    return px >= r.x && px <= r.x + r.w && py >= r.y && py <= r.y + r.h;
}

static void predictSubTileStep(
    float& px,
    float& py,
    int& zLevel,
    const protocol::MoveInputPacket& step,
    const world::MapDefinition& map,
    const std::unordered_map<int, protocol::TileOffset>* neighborOffsets = nullptr,
    const world::MapCache* mapCache = nullptr
) {
    constexpr float kBoxL = 0.32f;
    constexpr float kBoxR = 0.68f;
    constexpr float kBoxT = 0.42f;
    constexpr float kBoxB = 0.78f;
    const float ts = static_cast<float>(std::max(1, map.tileSize));
    auto cellBlockedAtZ = [](const world::MapDefinition& m, int x, int y, int z) {
        const auto* c = m.cellAt(x, y);
        return !c || c->isBlockedAtZ(z);
    };
    const int curTx = static_cast<int>(std::floor((px + ts * 0.5f) / ts));
    const int curTy = static_cast<int>(std::floor((py + ts * 0.5f) / ts));
    auto cornerBlocked = [&](int cx, int cy) {
        if (cx == curTx && cy == curTy) return false;
        return cellBlockedAtZ(map, cx, cy, zLevel);
    };
    const float curPx = px;
    const float curPy = py;
    const int curBoxL = static_cast<int>(std::floor((curPx + ts * kBoxL) / ts));
    const int curBoxR = static_cast<int>(std::floor((curPx + ts * kBoxR) / ts));
    const int curBoxT = static_cast<int>(std::floor((curPy + ts * kBoxT) / ts));
    const int curBoxB = static_cast<int>(std::floor((curPy + ts * kBoxB) / ts));
    const float curCenterX = curPx + ts * 0.5f;
    const float curCenterY = curPy + ts * 0.5f;
    auto boxBlockedAt = [&](float candPx, float candPy) {
        const int lx = static_cast<int>(std::floor((candPx + ts * kBoxL) / ts));
        const int rx = static_cast<int>(std::floor((candPx + ts * kBoxR) / ts));
        const int ty = static_cast<int>(std::floor((candPy + ts * kBoxT) / ts));
        const int by = static_cast<int>(std::floor((candPy + ts * kBoxB) / ts));
        const float candCenterX = candPx + ts * 0.5f;
        const float candCenterY = candPy + ts * 0.5f;
        auto cornerBlockedForStep = [&](int cx, int cy) {
            if (!cornerBlocked(cx, cy)) return false;
            const bool alreadyOverlapping = (cx >= curBoxL && cx <= curBoxR && cy >= curBoxT && cy <= curBoxB);
            if (alreadyOverlapping) {
                const float cellCenterX = (static_cast<float>(cx) + 0.5f) * ts;
                const float cellCenterY = (static_cast<float>(cy) + 0.5f) * ts;
                const float curDist = std::hypot(curCenterX - cellCenterX, curCenterY - cellCenterY);
                const float candDist = std::hypot(candCenterX - cellCenterX, candCenterY - cellCenterY);
                if (candDist > curDist + 0.01f) return false;
            }
            return true;
        };
        return cornerBlockedForStep(lx, ty) || cornerBlockedForStep(rx, ty) ||
               cornerBlockedForStep(lx, by) || cornerBlockedForStep(rx, by);
    };
    auto attempt = [&](float ox, float oy) -> bool {
        const float candPx = px + ox;
        const float candPy = py + oy;
        const int candTx = static_cast<int>(std::floor((candPx + ts * 0.5f) / ts));
        const int candTy = static_cast<int>(std::floor((candPy + ts * 0.5f) / ts));
        if (candTx >= 0 && candTx < map.width && candTy >= 0 && candTy < map.height) {
            if (boxBlockedAt(candPx, candPy)) return false;
            if (candTx != curTx && candTy != curTy &&
                (cellBlockedAtZ(map, candTx, curTy, zLevel) || cellBlockedAtZ(map, curTx, candTy, zLevel))) {
                return false;
            }
            px = candPx;
            py = candPy;
            if (const auto* dest = map.cellAt(candTx, candTy); dest && dest->isZGateway) {
                zLevel = dest->zGatewayTarget;
            }
            return true;
        }
        if (neighborOffsets && mapCache) {
            for (const auto& [nbId, off] : *neighborOffsets) {
                if (nbId <= 0 || nbId == map.id) continue;
                const auto* nb = mapCache->find(nbId);
                if (!nb) continue;
                const int lx = candTx - off.dx;
                const int ly = candTy - off.dy;
                if (lx >= 0 && lx < nb->width && ly >= 0 && ly < nb->height) {
                    if (!cellBlockedAtZ(*nb, lx, ly, zLevel)) {
                        px = candPx;
                        py = candPy;
                        if (const auto* dest = nb->cellAt(lx, ly); dest && dest->isZGateway) {
                            zLevel = dest->zGatewayTarget;
                        }
                        return true;
                    }
                    return false;
                }
            }
        }
        return false;
    };
    auto tryCornerNudge = [&](float dx, float dy) -> bool {
        const float candPx = px + dx;
        const float candPy = py + dy;
        const int lx = static_cast<int>(std::floor((candPx + ts * kBoxL) / ts));
        const int rx = static_cast<int>(std::floor((candPx + ts * kBoxR) / ts));
        const int ty = static_cast<int>(std::floor((candPy + ts * kBoxT) / ts));
        const int by = static_cast<int>(std::floor((candPy + ts * kBoxB) / ts));
        if (dx == 0.0f && dy != 0.0f) {
            const int leadY = (dy < 0.0f) ? ty : by;
            const bool leftBlocked = cornerBlocked(lx, leadY);
            const bool rightBlocked = cornerBlocked(rx, leadY);
            if (lx != rx && leftBlocked != rightBlocked) {
                const float stepMag = std::abs(dy);
                const float nudgeX = leftBlocked
                    ? std::min(stepMag, std::max(0.5f, rx * ts - (candPx + ts * kBoxL) + 0.25f))
                    : -std::min(stepMag, std::max(0.5f, (candPx + ts * kBoxR) - rx * ts + 0.25f));
                return attempt(nudgeX, 0.0f);
            }
        } else if (dy == 0.0f && dx != 0.0f) {
            const int leadX = (dx < 0.0f) ? lx : rx;
            const bool topBlocked = cornerBlocked(leadX, ty);
            const bool botBlocked = cornerBlocked(leadX, by);
            if (ty != by && topBlocked != botBlocked) {
                const float stepMag = std::abs(dx);
                const float nudgeY = topBlocked
                    ? std::min(stepMag, std::max(0.5f, by * ts - (candPy + ts * kBoxT) + 0.25f))
                    : -std::min(stepMag, std::max(0.5f, (candPy + ts * kBoxB) - by * ts + 0.25f));
                return attempt(0.0f, nudgeY);
            }
        }
        return false;
    };

    if (!attempt(step.deltaPixelsX, step.deltaPixelsY)) {
        if (step.deltaPixelsX != 0.0f && step.deltaPixelsY != 0.0f) {
            if (!attempt(step.deltaPixelsX, 0.0f) && !attempt(0.0f, step.deltaPixelsY)) {
                if (!tryCornerNudge(step.deltaPixelsX, 0.0f)) {
                    tryCornerNudge(0.0f, step.deltaPixelsY);
                }
            }
        } else {
            tryCornerNudge(step.deltaPixelsX, step.deltaPixelsY);
        }
    }
}

static int runSmokeCheck(const std::string& gameDir, int mapId) {
    const auto game = world::loadGameMetadata(gameDir + "/game.json");
    const auto map = world::loadMapDefinition(formatMapPath(gameDir, mapId));

    assets::AssetStore assets(nullptr, [&gameDir](const std::string& path) { return gameDir + "/assets/" + path; });
    std::vector<protocol::PaperdollLayer> baseLayers;
    if (game.appearance.has_value()) {
        baseLayers = game.appearance->resolveBaseLayers(game.appearance->defaultChoice());
    }
    const auto composed = render::PaperdollComposer::resolveCharacterLayers(
        baseLayers, {}, protocol::Direction::DOWN
    );
    std::vector<render::RgbaBuffer> cells;
    std::vector<render::ComposedPixelLayer> pixelLayers;
    for (const auto& layer : composed) {
        if (const auto* sheet = assets.getPaperdollSheet(layer.spriteId)) {
            cells.push_back(sheet->crop(0, 0, game.sprites.cellWidth, game.sprites.cellHeight));
            pixelLayers.push_back(render::ComposedPixelLayer{layer.slot, &cells.back(), layer.tintHex, false});
        }
    }
    const auto frame = render::PaperdollComposer::composite(
        game.sprites.cellWidth, game.sprites.cellHeight, pixelLayers
    );
    int nonTransparent = 0;
    for (std::uint32_t px : frame.pixels) if ((px & 0xFFu) != 0u) ++nonTransparent;

    std::cout << "[smoke] game=" << game.name
              << " map=" << map.id << " (" << map.name << " " << map.width << "x" << map.height << ")"
              << " paperdoll_layers=" << pixelLayers.size()
              << " composed_pixels=" << nonTransparent << "\n";
    return (map.width > 0 && nonTransparent > 0) ? 0 : 1;
}

static void parseHexColor(const std::string& hex, Uint8& r, Uint8& g, Uint8& b) {
    if (hex.size() == 7 && hex[0] == '#') {
        unsigned int v = 0;
        std::istringstream iss(hex.substr(1));
        if (iss >> std::hex >> v) {
            r = static_cast<Uint8>((v >> 16) & 0xFF);
            g = static_cast<Uint8>((v >> 8) & 0xFF);
            b = static_cast<Uint8>(v & 0xFF);
        }
    }
}

/// Most dialogue choices the client lays out (keys 1-8, two columns past four).
constexpr int kMaxDialogueChoices = 8;

struct AppContext {
    std::string gameDir;
    std::string username;
    std::string preferredChar;
    bool preferredCharCreateSent = false; // --char made its character once already

    world::GameMetadata game;
    nlohmann::json rawGameDefinition = nlohmann::json::object();
    /** How world objects look (kind sprites, crop stages), read from [rawGameDefinition]. */
    world::WorldObjectSprites objectSprites;
    /** The server's world tick between the packets that carry it (crop stages). */
    world::ServerTickEstimate serverTickEstimate;
    world::MapDefinition map;
    std::unordered_map<int, world::ItemSummary> itemCatalog;
    std::unordered_map<int, world::ShopSummary> shopCatalog;
    std::unordered_map<int, world::SpellSummary> spellCatalog;
    std::unordered_map<int, world::QuestSummary> questCatalog;
    std::unordered_map<int, world::RecipeSummary> recipeCatalog;
    std::unordered_map<int, world::ResourceSummary> resourceCatalog;
    std::unordered_map<int, world::AnimationSummary> animationCatalog;
    std::unordered_map<int, world::ActionSkillSummary> actionSkillCatalog;
    std::unordered_map<int, world::WeaponSetSummary> weaponSetCatalog;
    std::unordered_map<int, world::NpcSummary> npcCatalog;
    world::ContentCatalog contentCatalog;
    world::MapCache mapCache;
    assets::AssetLibrary library;
    assets::AssetSync assetSync;
    net::HttpFetcher fetcher;
    std::vector<assets::ManifestEntry> activeManifest;
    int currencyItemId = 0;
    std::string currencyName = tr("Currency");

    net::WebSocketClient ws;
    state::WorldState worldState;
    bool online = false;
    std::string connectHost;
    int connectPort = 7002;
    bool connectTls = false;
    std::string resumeToken;
    bool sessionResumable = true;
    int reconnectAttempts = 0;
    std::uint64_t nextReconnectMs = 0;
    ClientScreen screen = ClientScreen::IN_WORLD;
    std::string statusBanner;
    /** The "Authenticating as ..." line last shown in [statusBanner] (replaced by the error if the connection drops). */
    std::string authenticatingBanner;

    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    std::unique_ptr<assets::AssetStore> assets;
    std::unique_ptr<audio::AudioEngine> audioEngine;
    std::unique_ptr<render::FontRenderer> uiFont;
    std::unique_ptr<render::MapRenderer> mapRenderer;

    float localTileX = 48.0f;
    float localTileY = 83.0f;
    float camTileX = 48.0f;
    float camTileY = 83.0f;
    float predPx = 48.0f * 32.0f;
    float predPy = 83.0f * 32.0f;
    int predZ = 0;
    float touchDx = 0.0f;
    float touchDy = 0.0f;
    bool touchCamActive = false;
    std::deque<protocol::MoveInputPacket> unackedMoves;
    protocol::Direction localDir = protocol::Direction::DOWN;
    bool localMoving = false;
    std::uint64_t attackStartMs = 0;
    std::uint64_t attackUntilMs = 0;
    bool lmbAttackHeld = false;
    bool hasMousePos = false;
    float lastMouseX = 0.0f;
    float lastMouseY = 0.0f;
    std::uint64_t pickupStartMs = 0;
    std::uint64_t pickupUntilMs = 0;
    bool autoLootEnabled = true;
    bool autoGatherEnabled = true;
    bool autoGathering = false;
    int autoGatherNodeX = -1;
    int autoGatherNodeY = -1;
    std::uint64_t lastAutoGatherMs = 0;
    int autoPotionThresholdPercent = 0; // 0 = Off, 35, or 50
    std::uint64_t lastAutoPotMs = 0;
    bool ephemeralChat = true;
    bool chatExpanded = false;
    int chatScrollOffset = 0;
    SDL_FRect lastChatBoxRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect chatSayBtnRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect chatUpBtnRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect chatDownBtnRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect chatCloseBtnRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect chatExpandBtnRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect questCardInfoBtnRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect questCardRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect targetFrameRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect phoneStripHitRect{0.0f, 0.0f, 0.0f, 0.0f};
    SDL_FRect ghostReturnBtnRect{0.0f, 0.0f, 0.0f, 0.0f};
    bool touchHoldActive = false;
    std::uint64_t touchHoldStartMs = 0;
    float touchHoldX = 0.0f;
    float touchHoldY = 0.0f;
    struct PartyCardHit { SDL_FRect rect; std::string entityId; };
    std::vector<PartyCardHit> partyCardHits;
    std::string lastAutoLootSig;
    std::uint64_t lastAutoLootMs = 0;
    std::array<int, 5> assignedSkillSlots = {1, 2, 3, 4, 5};
    bool skillsOpen = false;
    int selectedAssignSlot = 0;
    bool chatOpen = false;
    std::string chatDraft;
    int chatChannelIdx = 0;
    int shopTab = 0;                        // 0=Buy, 1=Sell, 2=Buyback
    int lastActiveShopId = 0;
    bool inventoryOpen = false;
    int selectedInvSlot = -1;
    int hoveredInvSlot = -1;
    int invPage = 0;
    int composeTargetSlot = -1;
    int selectedBankSlot = -1;
    float localHpTrail = 1.0f;
    float targetHpTrail = 1.0f;
    std::string lastTargetIdForTrail;
    int lastBannerMapId = -1;
    std::string zoneBannerName;
    std::uint64_t zoneBannerStartMs = 0;
    std::uint64_t zoneBannerUntilMs = 0;
    bool characterOpen = false;
    std::string selectedEquipSlot;
    int shopScrollOffset = 0;
    bool questsOpen = false;
    bool settingsOpen = false;
    bool controlsOpen = false;
    int focusedControlRow = 0;
    std::optional<core::GamepadAction> listeningAction;
    bool ltWasDownForRebind = false;
    bool rtWasDownForRebind = false;
    core::GamepadMapping gamepadMapping = core::GamepadMapping::defaults();
    bool appearanceOpen = false;
    bool worldMapOpen = false;
    bool socialOpen = false;
    int socialTab = 0;
    int selectedMailIdx = 0;
    bool marketOpen = false;
    int marketScrollOffset = 0;
    int selectedGuildBankSlot = -1;
    int activePluginInputIdx = 0;
    float pluginScroll = 0.0f;              // how far the plugin window's text area is scrolled
    std::uint64_t pluginWindowSeen = 0;     // the WorldState::pluginWindowSerial the scroll belongs to
    std::string pluginViewKey;              // id + title of that window: a refresh of the same view keeps the scroll
    int gateActivePart = 0;                 // 3-part Gate Terminal active keyword slot (0=Theme, 1=Shape, 2=Danger)
    float gateWordScroll = 0.0f;            // scroll offset for the active part's word list
    float forgeGearScroll = 0.0f;           // scroll offset for the Forge Held Equipment list
    int forgeStep = 0;                      // 0=Equipment, 1=Upgrade Type, 2=Footer buttons (Enhance)
    int forgeGearIdx = 0;
    int forgeTypeIdx = 0;
    int forgeBtnIdx = 0;
    bool prevForgeUiOpen = false;
    bool minimapVisible = true;
    bool touchControlsVisible = false;
    ui::TouchControlState touchState;
    std::uint64_t lastCombatInputMs = 0;
    float lastSafeLeft = 0.0f;
    float lastSafeTop = 0.0f;
    float lastSafeRight = 0.0f;
    float lastSafeBottom = 0.0f;
    ClientScreen lastNotifiedScreen = ClientScreen::AUTH_FAILED;
    int lastUiModalSync = -1;
    std::uint64_t lastSkillSyncMs = 0;
    std::string lastSkillSyncJson;
    std::string selectedTargetId;
    int craftScrollOffset = 0;
    std::unordered_map<int, SDL_Texture*> minimapTextures;
    std::unordered_map<int, std::unordered_set<int>> discoveredWarps;
    std::unordered_map<int, SDL_Texture*> partyPortraitTextures;

    std::optional<protocol::CharacterAppearanceCatalog> appearanceCatalog;
    protocol::CharacterAppearanceChoice choice;
    std::vector<protocol::PaperdollLayer> localBaseLayers;
    std::unordered_map<std::string, std::vector<protocol::PaperdollLayer>> cachedCharLayers;
    std::unordered_map<std::string, std::string> cachedCharLayerJson;

    protocol::CharacterListPacket charList;
    int selectedCharIdx = 0;
    bool creatingChar = false;
    std::string newCharName;
    // The creation form's name box has the keyboard: typed text goes into the name and letter
    // shortcuts are off. On the web the page shows a real text box over it instead (see __morganaEditName).
    bool nameFocused = false;
    bool nameBoxPublished = false;  // web: the page has been told where the name box is
    int selectedClassIdx = 0;
    std::uint64_t lastPingSentMs = 0;
    state::ClientWatchdog watchdog;
    bool charSyncedOnce = false;
    bool textInputActive = false;
    std::string lastWindowTitle;

    SDL_Texture* previewTex = nullptr;
    std::string previewKey;

    int zoomSetting = 0;
    int hairIdx = 0;
    float daylight = 1.0f;
    bool nightMode = false;
    bool screenShakeEnabled = true;
    int cameraTilt = 0; // 0 flat, 1 tilted, 2 steep (render::RenderWorldExtras::tilt)
    bool cameraTiltChosen = false; // the player picked cameraTilt; until then the game's `ui.camera` decides
    float cameraTiltCurrent = 0.0f;
    float cameraTiltDragTarget = 0.6f;
    bool cameraTiltDragging = false;
    float cameraYawRad = 0.0f;
    float cameraYawTargetRad = 0.0f;
    bool cameraYawCustomized = false;
    bool autoWalkActive = false;
    bool autoWalkInteract = false;
    int autoWalkMapId = -1;
    float autoWalkTileX = 0.0f;
    float autoWalkTileY = 0.0f;
    float autoWalkLastDist = 0.0f;
    std::uint64_t autoWalkProgressMs = 0;
    void cancelAutoWalk() {
        autoWalkActive = false;
        autoWalkInteract = false;
        autoWalkMapId = -1;
    }
    void faceToward(float targetTileX, float targetTileY) {
        const float vx = targetTileX - localTileX;
        const float vy = targetTileY - localTileY;
        if (std::hypot(vx, vy) < 0.05f) return;
        const int ix = (vx < -0.35f) ? -1 : (vx > 0.35f ? 1 : 0);
        const int iy = (vy < -0.35f) ? -1 : (vy > 0.35f ? 1 : 0);
        if (ix < 0 && iy < 0) localDir = protocol::Direction::UP_LEFT;
        else if (ix > 0 && iy < 0) localDir = protocol::Direction::UP_RIGHT;
        else if (ix < 0 && iy > 0) localDir = protocol::Direction::DOWN_LEFT;
        else if (ix > 0 && iy > 0) localDir = protocol::Direction::DOWN_RIGHT;
        else if (ix < 0) localDir = protocol::Direction::LEFT;
        else if (ix > 0) localDir = protocol::Direction::RIGHT;
        else if (iy < 0) localDir = protocol::Direction::UP;
        else localDir = protocol::Direction::DOWN;
    }
    bool actionCamEnabled = false;
    bool lockOnCamEnabled = false;
    bool rmbCamDown = false;
    bool rmbCamDragging = false;
    float rmbCamDownX = 0.0f, rmbCamDownY = 0.0f, rmbCamLastX = 0.0f, rmbCamLastY = 0.0f;
    bool mmbCamDown = false;
    bool mmbCamDragging = false;
    float mmbCamDownX = 0.0f, mmbCamDownY = 0.0f, mmbCamLastX = 0.0f, mmbCamLastY = 0.0f;
    void beginCameraTiltDrag() {
        if (cameraTilt == 0 || game.cameraLock) return;
        if (!cameraTiltDragging) {
            cameraTiltDragging = true;
            cameraTiltDragTarget = (cameraTiltCurrent > 0.01f) ? cameraTiltCurrent : (cameraTilt == 2 ? 1.0f : 0.6f);
        }
    }
    void endCameraTiltDrag() {
        cameraTiltDragging = false;
    }
    std::uint64_t mapTransitionStartMs = 0; // when the player last arrived on a new map (not a seamless step)
    bool mapTransitionPending = false;      // a warp was seen; start the transition when the new map is shown
    bool touchSeen = false; // a finger touched the screen: a phone or tablet, so the tilted view draws less far ground
    std::map<SDL_FingerID, SDL_FPoint> fingers; // fingers on the world view, in screen pixels
    std::map<SDL_FingerID, std::uint64_t> fingerLastMs; // last seen timestamp per finger for stale-touch pruning
    float pinchStartDist = 0.0f; // > 0 while two fingers pinch: their distance when the current zoom step began
    float shakeIntensity = 0.0f;
    float hitStopRemainingSec = 0.0f;
    std::mt19937 rng{20261205u};
    SDL_Gamepad* gamepad = nullptr;
    core::GlyphFamily gamepadFamily = core::GlyphFamily::XBOX;
    bool gamepadActive = false;
    bool rumbleEnabled = true;
    bool tvSafeArea = false;
    bool colorblindPalette = false;
    bool crtOverlay = false;
    bool reducedMotion = false;
    bool highContrast = false;
    bool soundCaptions = false;
    struct SoundCaptionEntry {
        std::string text;
        std::uint64_t createdMs = 0;
    };
    std::deque<SoundCaptionEntry> activeCaptions;

    static std::string captionForSoundId(const std::string& snd) {
        if (snd == "crit") return tr("[Critical Hit!]");
        if (snd == "hit" || snd == "combat_hit" || snd == "sword_hit") return tr("[Hit]");
        if (snd == "level_up") return tr("[Level Up!]");
        if (snd == "quest_complete") return tr("[Quest Complete!]");
        if (snd == "quest_accept") return tr("[Quest Accepted]");
        if (snd == "chest_open") return tr("[Chest Opened]");
        if (snd == "door_open" || snd == "door") return tr("[Door Opened]");
        if (snd == "door_close") return tr("[Door Closed]");
        if (snd == "pickup") return tr("[Item Pickup]");
        if (snd == "coin" || snd == "gold_coins" || snd == "retro_coin") return tr("[Coins]");
        if (snd == "heal" || snd == "spell_heal") return tr("[Healing Pulse]");
        if (snd == "fireball" || snd == "spell_fire") return tr("[Fire Spell]");
        if (snd == "ice_cast" || snd == "spell_ice") return tr("[Frost Spell]");
        if (snd == "spell_lightning") return tr("[Lightning Spell]");
        if (snd == "spell_dark") return tr("[Shadow Spell]");
        if (snd == "water_cast" || snd == "spell_water") return tr("[Water Spell]");
        if (snd == "rock_cast" || snd == "spell_earth") return tr("[Earth Spell]");
        if (snd == "sword_blocked" || snd == "bow_blocked" || snd == "shield_block") return tr("[Attack Blocked]");
        if (snd == "parry_ring" || snd == "sword_clash") return tr("[Parry!]");
        if (snd == "boss_roar") return tr("[Boss Roar!]");
        if (snd == "laser_shot" || snd == "retro_laser") return tr("[Laser Shot]");
        if (snd == "explosion_heavy" || snd == "retro_explosion") return tr("[Explosion!]");
        if (snd == "jump_stinger") return tr("[Stinger!]");
        if (snd == "heartbeat_thump") return tr("[Heartbeat]");
        if (snd == "fish_bite") return tr("[Fish Bite!]");
        if (snd == "fish_catch") return tr("[Fish Caught!]");
        if (snd == "anvil_clang") return tr("[Anvil Clang]");
        if (snd == "death") return tr("[Defeated]");
        return "";
    }
    std::string confirmDeleteCharId;
    std::uint64_t glitchBurstStartMs = 0;
    float screenFlashAlpha = 0.0f;
    std::uint8_t screenFlashR = 255;
    std::uint8_t screenFlashG = 255;
    std::uint8_t screenFlashB = 255;
    std::unordered_set<std::string> liveCorruptedIds;
    float uiScale = 1.0f;
    bool quickChatOpen = false;
    int quickChatIdx = 0;
    int quickChatTab = 0; // 0 = Party Commands, 1 = Quick Chat presets
    bool controllerMenuOpen = false;
    int focusedMenuRow = 0;
    int focusedShopRow = 0;
    int focusedCraftRow = 0;
    int focusedQuestIdx = 0;
    int focusedSkillIdx = 0;
    int focusedCharIdx = 0;
    int focusedAppearanceRow = 0;
    int focusedSocialItem = 0;
    int focusedMarketRow = -1;
    int focusedTradeBtn = 0;
    int focusedStallItem = 0;
    int focusedCreateRow = 0;
    std::uint64_t deleteCharConfirmUntilMs = 0;
    int menuNavDirX = 0;
    int menuNavDirY = 0;
    std::uint64_t menuNavNextRepeatMs = 0;
    bool prevGamepadActiveForWeb = false;
    std::uint64_t gamepadDisconnectUntilMs = 0;
    int focusedDialogueChoice = 0;
    int focusedPluginButton = 0;
    bool gamepadCheatSheetOpen = false;
    int focusedSettingIdx = 0;
    bool prevModalOpen = false;
    std::uint64_t modalOpenMs = 0;
    float footstepTimerSec = 0.0f;
    int lastLocalGrassTileX = -999999;
    int lastLocalGrassTileY = -999999;
    int lastLocalWaterTileX = -999999;
    int lastLocalWaterTileY = -999999;
    std::unordered_map<int, std::uint64_t> skillCooldownTotalMs;
    std::string loginServer = "127.0.0.1:7002";
    bool loginTls = false;
    std::string loginUser = tr("Admin");
    std::string loginPass;
    int loginFocus = 0; // -1 none, 0 server, 1 username, 2 password
    core::ClientLog clientLog;
    bool editorMode = false;
    bool editorStrokeActive = false;
    bool editorStrokeSecondary = false;
    int editorHoverTileX = -1;
    int editorHoverTileY = -1;
    editor::MapEditSession mapEditor;
    editor::EventEditSession eventEditor;
    bool showEventEditor = false;
    editor::ContentFormSession contentEditor;
    bool showContentEditor = false;
    editor::MapEditorUi editorUi;

    std::uint64_t lastMs = 0;
    float moveAccumSec = 0.0f;
    int moveSeq = 0;
    std::vector<std::string> inbox;
    bool running = true;

    // CLI automation & developer debug overlay (F3 / F4)
    int exitAfterFrames = 0;
    int frameCount = 0;
    std::string screenshotPath;
    std::string dumpStatePath;
    std::string dumpUiTelemetryPath;
    std::string weatherOverride;
    int timePermilleOverride = -1;
    int cameraXOverride = -1;
    int cameraYOverride = -1;
    float tiltOverride = -1.0f;
    bool headless = false;
    mutable morgana::ui::UiTelemetryRecorder uiTelemetry;
    bool captureWritten = false;
    bool debugOverlay = false;
    bool debugBounds = false;
    float fpsSmoothed = 60.0f;
    float lastFrameMs = 16.6f;
    std::deque<std::string> recentPackets;

    void recordPacket(const char* dir, const std::string& rawJson) {
        std::string pktType = "unknown";
        try {
            const auto j = protocol::parseServerPayload(rawJson);
            if (j.is_object() && j.contains("pkt") && j["pkt"].is_string()) {
                pktType = j["pkt"].get<std::string>();
            }
        } catch (...) {
        }
        recentPackets.push_back(std::string(dir) + " " + pktType + " (" + std::to_string(rawJson.size()) + "B)");
        while (recentPackets.size() > 12) recentPackets.pop_front();
    }

    void writeStateDump() const {
        if (dumpStatePath.empty()) return;
        int sw = 0, sh = 0;
        if (window) SDL_GetWindowSize(window, &sw, &sh);
        nlohmann::json j = {
            {"screen", screenName(screen)},
            {"windowWidth", sw},
            {"windowHeight", sh},
            {"online", online},
            {"connected", ws.isConnected()},
            {"host", connectHost},
            {"port", connectPort},
            {"gameId", game.id},
            {"gameName", game.name},
            {"mapId", map.id},
            {"mapName", map.name},
            {"localTileX", localTileX},
            {"localTileY", localTileY},
            {"playerCount", worldState.players.size()},
            {"npcCount", worldState.npcs.size()},
            {"worldObjectCount", worldState.worldObjects.size()},
            {"groundItemCount", worldState.groundItems.size()},
            {"fps", fpsSmoothed},
            {"frameMs", lastFrameMs},
            {"frameCount", frameCount},
            {"statusBanner", statusBanner},
            {"uiTelemetry", nlohmann::json::parse(uiTelemetry.toJson(), nullptr, false)}
        };
        std::ofstream out(dumpStatePath);
        if (out.is_open()) out << j.dump(2) << "\n";
        if (!dumpUiTelemetryPath.empty()) {
            std::ofstream tout(dumpUiTelemetryPath);
            if (tout.is_open()) tout << uiTelemetry.toJson() << "\n";
        }
    }

    void writeScreenshot() const {
        if (screenshotPath.empty() || !renderer) return;
        SDL_Surface* raw = SDL_RenderReadPixels(renderer, nullptr);
        if (!raw) {
            std::cerr << "[screenshot] SDL_RenderReadPixels failed: " << SDL_GetError() << "\n";
            return;
        }
        bool ok = false;
        const bool isPng = screenshotPath.size() >= 4 &&
            (screenshotPath.substr(screenshotPath.size() - 4) == ".png" ||
             screenshotPath.substr(screenshotPath.size() - 4) == ".PNG");
        if (isPng) {
            SDL_Surface* rgba = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_RGBA32);
            if (rgba) {
                ok = writeUncompressedRgbaPng(
                    screenshotPath, rgba->w, rgba->h,
                    static_cast<const std::uint8_t*>(rgba->pixels), rgba->pitch
                );
                SDL_DestroySurface(rgba);
            }
        } else {
            ok = SDL_SaveBMP(raw, screenshotPath.c_str());
        }
        SDL_DestroySurface(raw);
        if (!ok) {
            std::cerr << "[screenshot] failed to write " << screenshotPath << "\n";
        }
    }

    void drawDebugBoundsOverlay(int sw, int sh) const {
        if (!debugBounds || screen != ClientScreen::IN_WORLD || map.width <= 0 || map.height <= 0 || !window) return;
        const float density = SDL_GetWindowDisplayScale(window);
        const float scale = core::WorldZoom::resolveScale(zoomSetting, sw, sh, density, map.width, map.height, map.tileSize);
        const float ts = static_cast<float>(std::max(1, map.tileSize));
        const float vw = static_cast<float>(sw) / scale;
        const float vh = static_cast<float>(sh) / scale;
        const float mapW = map.width * ts;
        const float mapH = map.height * ts;
        const float padX = vw * 0.30f;
        const float padY = vh * 0.30f;
        const float minCx = -padX, maxCx = mapW - vw + padX;
        const float minCy = -padY, maxCy = mapH - vh + padY;
        const float cx = (minCx >= maxCx) ? (mapW - vw) * 0.5f : std::clamp((camTileX + 0.5f) * ts - vw * 0.5f, minCx, maxCx);
        const float cy = (minCy >= maxCy) ? (mapH - vh) * 0.5f : std::clamp((camTileY + 0.5f) * ts - vh * 0.5f, minCy, maxCy);

        const int x0 = std::max(0, static_cast<int>(std::floor(cx / ts)));
        const int y0 = std::max(0, static_cast<int>(std::floor(cy / ts)));
        const int x1 = std::min(map.width - 1, static_cast<int>(std::ceil((cx + vw) / ts)));
        const int y1 = std::min(map.height - 1, static_cast<int>(std::ceil((cy + vh) / ts)));

        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        for (int ty = y0; ty <= y1; ++ty) {
            for (int tx = x0; tx <= x1; ++tx) {
                const auto* t = map.cellAt(tx, ty);
                if (!t) continue;
                if (t->blocked) {
                    SDL_SetRenderDrawColor(renderer, 240, 65, 65, 130);
                    SDL_FRect r{(tx * ts - cx) * scale, (ty * ts - cy) * scale, ts * scale, ts * scale};
                    SDL_RenderRect(renderer, &r);
                } else if (t->isWarp || !t->attributes.empty()) {
                    SDL_SetRenderDrawColor(renderer, 56, 210, 245, 140);
                    SDL_FRect r{(tx * ts - cx) * scale, (ty * ts - cy) * scale, ts * scale, ts * scale};
                    SDL_RenderRect(renderer, &r);
                }
            }
        }
        SDL_SetRenderDrawColor(renderer, 250, 215, 60, 190);
        for (const auto& [_, npc] : worldState.npcs) {
            SDL_FRect r{(npc.targetX * ts - cx) * scale, (npc.targetY * ts - cy) * scale, ts * scale, ts * scale};
            SDL_RenderRect(renderer, &r);
        }
        SDL_SetRenderDrawColor(renderer, 80, 255, 140, 210);
        SDL_FRect pr{(localTileX * ts - cx) * scale, (localTileY * ts - cy) * scale, ts * scale, ts * scale};
        SDL_RenderRect(renderer, &pr);
    }

    void drawDebugOverlayPanel(int sw, int sh) const {
        if (!debugOverlay) return;
        std::vector<std::string> lines;
        {
            std::ostringstream ss;
            ss << std::fixed << std::setprecision(1) << tr("FPS: ") << fpsSmoothed << " (" << lastFrameMs << tr(" ms)  Win: ") << sw << "x" << sh;
            lines.push_back(ss.str());
        }
        lines.push_back(trf("Screen: {screen}  Online: {ws}", {{"screen", screenName(screen)}, {"ws", (ws.isConnected() ? "yes" : "no")}}));
        {
            std::ostringstream ss;
            ss << tr("Map ") << map.id << " (" << map.name << tr(")  Pos: (") << std::fixed << std::setprecision(1) << localTileX << ", " << localTileY << ")";
            lines.push_back(ss.str());
        }
        if (hasMousePos && screen == ClientScreen::IN_WORLD) {
            float wx = 0.0f, wy = 0.0f;
            if (screenToWorldPx(lastMouseX, lastMouseY, sw, sh, wx, wy)) {
                const float ts = static_cast<float>(std::max(1, map.tileSize));
                const int tx = static_cast<int>(std::floor(wx / ts));
                const int ty = static_cast<int>(std::floor(wy / ts));
                std::string attr = "OOB";
                if (const auto* cell = map.cellAt(tx, ty)) {
                    attr = cell->blocked ? "BLOCKED"
                         : cell->isWarp ? "WARP"
                         : !cell->attributes.empty() ? cell->attributes.front().value("_type", "ATTR")
                         : "OPEN";
                }
                lines.push_back(trf("Cursor Tile: ({tx}, {ty}) [{attr}]", {{"tx", std::to_string(tx)}, {"ty", std::to_string(ty)}, {"attr", attr}}));
            }
        }
        lines.push_back(
            trf("Entities: P={players} N={npcs} O={worldObjects} G={groundItems}", {{"players", std::to_string(worldState.players.size())}, {"npcs", std::to_string(worldState.npcs.size())}, {"worldObjects", std::to_string(worldState.worldObjects.size())}, {"groundItems", std::to_string(worldState.groundItems.size())}})
        );
        lines.push_back(tr("Recent Packets:"));
        const std::size_t startIdx = recentPackets.size() > 6 ? recentPackets.size() - 6 : 0;
        for (std::size_t i = startIdx; i < recentPackets.size(); ++i) {
            lines.push_back("  " + recentPackets[i]);
        }
        lines.push_back(trf("[F3] Debug  [F4] Bounds ({debugBounds})", {{"debugBounds", std::string(debugBounds ? "ON" : "OFF")}}));

        float maxW = 240.0f;
        for (const auto& l : lines) maxW = std::max(maxW, measureUiText(l) + 20.0f);
        const float boxH = 12.0f + static_cast<float>(lines.size()) * 15.0f;
        SDL_FRect bg{10.0f, 10.0f, maxW, boxH};
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 10, 14, 24, 215);
        SDL_RenderFillRect(renderer, &bg);
        SDL_SetRenderDrawColor(renderer, 70, 160, 235, 220);
        SDL_RenderRect(renderer, &bg);
        float y = 16.0f;
        for (const auto& l : lines) {
            SDL_SetRenderDrawColor(renderer, 225, 238, 255, 255);
            drawScaledDebugText(renderer, 18.0f, y, 1.0f, l);
            y += 15.0f;
        }
    }

    void clearPreview() {
        if (previewTex) {
            SDL_DestroyTexture(previewTex);
            previewTex = nullptr;
        }
        previewKey.clear();
    }

    void clearMinimap() {
        for (auto& [_, tex] : minimapTextures) {
            if (tex) SDL_DestroyTexture(tex);
        }
        minimapTextures.clear();
        discoveredWarps.clear();
        for (auto& [_, tex] : partyPortraitTextures) {
            if (tex) SDL_DestroyTexture(tex);
        }
        partyPortraitTextures.clear();
    }

    void invalidateMinimapFor(int mapId) {
        if (auto it = minimapTextures.find(mapId); it != minimapTextures.end()) {
            if (it->second) SDL_DestroyTexture(it->second);
            minimapTextures.erase(it);
        }
    }

    /// Touch controls on an upright phone; must match the web shell's portrait media query (index.html).
    bool portraitTouchLayout(int sw, int sh) const {
        return touchControlsVisible && sh > sw && sw < 600;
    }

    SDL_FRect minimapBoxRect(int sw, int sh) const {
        const float safePadX = tvSafeArea ? static_cast<float>(sw) * 0.045f : 0.0f;
        const float safePadY = tvSafeArea ? static_cast<float>(sh) * 0.045f : 0.0f;
        // A phone held sideways keeps the minimap small so the touch action cluster fits beneath it; held upright
        // the minimap sits beside the unit frame and the web shell's button row goes under both (portraitTouchLayout).
        const bool portrait = portraitTouchLayout(sw, sh);
        const float mmSize = portrait ? 96.0f : (touchControlsVisible && sh < 440) ? 72.0f : (sh < 520) ? 88.0f : 120.0f;
        const float padR = std::max(kHudMargin, lastSafeRight + 4.0f) + safePadX;
        const float padT = std::max(kHudMargin, lastSafeTop + 4.0f) + safePadY;
        const float topY = portrait ? padT : touchControlsVisible ? (padT + 28.0f) : (36.0f + safePadY);
        return SDL_FRect{static_cast<float>(sw) - (mmSize + 8.0f) - padR, topY, mmSize + 8.0f, mmSize + 8.0f};
    }

    SDL_Texture* ensureMinimapFor(const world::MapDefinition& m) {
        if (m.width <= 0 || m.height <= 0 || !assets) return nullptr;
        if (auto it = minimapTextures.find(m.id); it != minimapTextures.end() && it->second != nullptr) {
            return it->second;
        }
        const bool terminalMm = render::ui::skinMode() == render::ui::SkinMode::Terminal;
        render::RgbaBuffer buf(m.width, m.height);
        auto isWalkableAt = [&](int x, int y) {
            const auto* c = m.cellAt(x, y);
            return c && !c->blocked && c->layers[static_cast<int>(world::MapLayer::GROUND)].has_value();
        };
        auto isBlockedStructureAt = [&](int x, int y) {
            const auto* c = m.cellAt(x, y);
            if (!c || !c->blocked) return false;
            const auto& gt = c->layers[static_cast<int>(world::MapLayer::GROUND)];
            if (gt.has_value() && gt->animationFrames > 1) return false;
            return true;
        };
        for (int y = 0; y < m.height; ++y) {
            for (int x = 0; x < m.width; ++x) {
                const auto* cell = m.cellAt(x, y);
                std::uint32_t col = terminalMm ? 0x050C17FFu : 0x101624FFu;
                if (cell) {
                    const auto& gTile = cell->layers[static_cast<int>(world::MapLayer::GROUND)];
                    const bool isWater = gTile.has_value() && gTile->animationFrames > 1;
                    if (isWater) {
                        col = terminalMm ? 0x1D658AFFu : 0x265A7AFFu;
                    } else if (cell->blocked) {
                        if (terminalMm) {
                            const int adjStruct =
                                (isBlockedStructureAt(x - 1, y) ? 1 : 0) +
                                (isBlockedStructureAt(x + 1, y) ? 1 : 0) +
                                (isBlockedStructureAt(x, y - 1) ? 1 : 0) +
                                (isBlockedStructureAt(x, y + 1) ? 1 : 0);
                            const bool border = adjStruct >= 2 && (
                                isWalkableAt(x - 1, y) || isWalkableAt(x + 1, y) ||
                                isWalkableAt(x, y - 1) || isWalkableAt(x, y + 1));
                            col = border ? 0x38BDF8C8u : 0x08111EFFu;
                        } else {
                            col = 0x3A4254FFu;
                        }
                    } else if (gTile.has_value()) {
                        col = terminalMm ? 0x1F4668FFu : 0x3E6B48FFu;
                    }
                }
                buf.pixels[static_cast<std::size_t>(y * m.width + x)] = col;
            }
        }
        SDL_Texture* tex = assets->createNearestTexture(buf);
        if (tex) minimapTextures[m.id] = tex;
        return tex;
    }

    void syncWindowTitle() {
        std::string tag;
        if (screen == ClientScreen::LOGIN) {
            tag = tr("[Connect]");
        } else if (!online) {
            tag = tr("[Offline]");
        } else if (screen == ClientScreen::AUTH_FAILED) {
            tag = tr("[Auth Failed]");
        } else if (!ws.isActive()) {
            tag = tr("[Disconnected]");
        } else if (screen == ClientScreen::CONNECTING) {
            tag = tr("[Connecting]");
        } else if (screen == ClientScreen::CHARACTER_SELECT) {
            tag = tr("[Character Select]");
        } else {
            const auto* lp = worldState.localPlayer();
            const std::string cname = lp && !lp->name.empty() ? lp->name : username;
            const std::string mname = map.name.empty() ? (trf("Map {map}", {{"map", std::to_string(map.id)}})) : map.name;
            tag = trf("[Online - {cname} @ {mname}]", {{"cname", cname}, {"mname", mname}});
        }
        const std::string title = (game.name.empty() ? std::string(tr("Morgana Realms")) : game.name) + " " + tag;
        if (title != lastWindowTitle) {
            SDL_SetWindowTitle(window, title.c_str());
            lastWindowTitle = title;
        }
    }

    // Character names follow the server's rules (CharacterNames): 2-20 letters, digits, spaces, ' - _.
    static constexpr std::size_t kCharNameMax = 20;
    static bool isCharNameChar(char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
            ch == ' ' || ch == '\'' || ch == '-' || ch == '_';
    }

    void setCharName(const std::string& text) {
        newCharName.clear();
        for (char ch : text) {
            if (newCharName.size() >= kCharNameMax) break;
            if (isCharNameChar(ch)) newCharName.push_back(ch);
        }
    }

    void appendCharName(const std::string& text) { setCharName(newCharName + text); }

    // Opens the name box for typing. On the web a real text box is laid over it, which also
    // brings up the on-screen keyboard on phones and tablets.
    void focusNameBox(const SDL_FRect& box) {
        nameFocused = true;
#ifdef __EMSCRIPTEN__
        EM_ASM({ window.__morganaEditName?.(UTF8ToString($0), $1, $2, $3, $4, $5); },
            newCharName.c_str(), static_cast<int>(kCharNameMax), box.x, box.y, box.w, box.h);
#else
        (void)box;
#endif
    }

    void blurNameBox() {
        if (!nameFocused) return;
        nameFocused = false;
#ifdef __EMSCRIPTEN__
        EM_ASM({ window.__morganaEndEditName?.(); });
#endif
    }

    void startCreating() {
        creatingChar = true;
        statusBanner.clear();
        if (appearanceCatalog.has_value()) {
            choice = appearanceCatalog->normalize(choice);
            localBaseLayers = appearanceCatalog->resolveBaseLayers(choice);
            clearPreview();
        }
    }

    void stopCreating() {
        blurNameBox();
        creatingChar = false;
    }

    void cycleChoice(std::string& idField, const auto& options, int delta) {
        if (options.empty()) return;
        int cur = 0;
        for (int i = 0; i < static_cast<int>(options.size()); ++i) {
            if (options[static_cast<std::size_t>(i)].id == idField) { cur = i; break; }
        }
        const int n = static_cast<int>(options.size());
        idField = options[static_cast<std::size_t>(((cur + delta) % n + n) % n)].id;
        applyAppearanceChange();
    }

    // Row 0 is the class; rows 1-7 are skin, hair, hair colour, shirt, shirt colour, pants, pants colour.
    void cycleCreateRow(int row, int delta) {
        if (row == 0) {
            const int n = static_cast<int>(charList.classes.size());
            if (n > 0) selectedClassIdx = ((selectedClassIdx + delta) % n + n) % n;
            return;
        }
        if (!appearanceCatalog.has_value()) return;
        auto& cat = *appearanceCatalog;
        switch (row) {
            case 1: cycleChoice(choice.skinColorId, cat.skinTones, delta); break;
            case 2: cycleChoice(choice.hairStyleId, cat.hairStyles, delta); break;
            case 3: cycleChoice(choice.hairColorId, cat.hairColors, delta); break;
            case 4: cycleChoice(choice.shirtStyleId, cat.shirtStyles, delta); break;
            case 5: cycleChoice(choice.shirtColorId, cat.shirtColors, delta); break;
            case 6: cycleChoice(choice.pantsStyleId, cat.pantsStyles, delta); break;
            case 7: cycleChoice(choice.pantsColorId, cat.pantsColors, delta); break;
            case 8: cycleChoice(choice.eyeColorId, cat.eyeColors, delta); break;
            default: break;
        }
    }

    // The label and current value of a creation row (see cycleCreateRow); empty label = row not shown.
    std::pair<std::string, std::string> createRowText(int row) const {
        auto nameOf = [](const auto& options, const std::string& id) -> std::string {
            for (const auto& o : options) if (o.id == id) return o.name.empty() ? o.id : o.name;
            return options.empty() ? std::string() : (options.front().name.empty() ? options.front().id : options.front().name);
        };
        if (row == 0) {
            if (charList.classes.empty()) return {tr("Class"), tr("Melee")};
            const int ci = std::clamp(selectedClassIdx, 0, static_cast<int>(charList.classes.size()) - 1);
            return {tr("Class"), charList.classes[static_cast<std::size_t>(ci)].name};
        }
        if (!appearanceCatalog.has_value()) return {"", ""};
        const auto& cat = *appearanceCatalog;
        switch (row) {
            case 1: return cat.skinTones.empty() ? std::pair<std::string, std::string>{} : std::pair{std::string(tr("Skin")), nameOf(cat.skinTones, choice.skinColorId)};
            case 2: return cat.hairStyles.empty() ? std::pair<std::string, std::string>{} : std::pair{std::string(tr("Hair")), nameOf(cat.hairStyles, choice.hairStyleId)};
            case 3: return cat.hairColors.empty() ? std::pair<std::string, std::string>{} : std::pair{std::string(tr("Hair Color")), nameOf(cat.hairColors, choice.hairColorId)};
            case 4: return cat.shirtStyles.empty() ? std::pair<std::string, std::string>{} : std::pair{std::string(tr("Shirt")), nameOf(cat.shirtStyles, choice.shirtStyleId)};
            case 5: return cat.shirtColors.empty() ? std::pair<std::string, std::string>{} : std::pair{std::string(tr("Shirt Color")), nameOf(cat.shirtColors, choice.shirtColorId)};
            case 6: return cat.pantsStyles.empty() ? std::pair<std::string, std::string>{} : std::pair{std::string(tr("Pants")), nameOf(cat.pantsStyles, choice.pantsStyleId)};
            case 7: return cat.pantsColors.empty() ? std::pair<std::string, std::string>{} : std::pair{std::string(tr("Pants Color")), nameOf(cat.pantsColors, choice.pantsColorId)};
            case 8: return cat.eyeColors.empty() ? std::pair<std::string, std::string>{} : std::pair{std::string(tr("Eyes")), nameOf(cat.eyeColors, choice.eyeColorId)};
            default: return {"", ""};
        }
    }

    void sendCreateCharacter() {
        // Trim the ends the way the server does, and say what is wrong instead of doing nothing.
        while (!newCharName.empty() && newCharName.back() == ' ') newCharName.pop_back();
        while (!newCharName.empty() && newCharName.front() == ' ') newCharName.erase(newCharName.begin());
        if (newCharName.size() < 2) {
            statusBanner = tr("Type a name for your character (2 to 20 letters).");
            return;
        }
        if (!online || !ws.isConnected()) {
            statusBanner = tr("Not connected to the server.");
            return;
        }
        blurNameBox();
        int classId = 1;
        int spriteId = 0;
        if (!charList.classes.empty()) {
            const auto& cl = charList.classes[static_cast<std::size_t>(
                std::clamp(selectedClassIdx, 0, static_cast<int>(charList.classes.size()) - 1)
            )];
            classId = cl.id;
            spriteId = cl.spriteId;
        }
        ws.sendText(protocol::encodeClientJson(protocol::CreateCharacterPacket{
            newCharName,
            classId,
            spriteId,
            choice
        }));
        statusBanner = trf("Creating character {newCharName}...", {{"newCharName", newCharName}});
        screen = ClientScreen::CONNECTING;
    }

    void sendChooseSelected() {
        if (!online || !ws.isConnected() || charList.characters.empty()) return;
        const int idx = std::clamp(selectedCharIdx, 0, static_cast<int>(charList.characters.size()) - 1);
        const auto& slot = charList.characters[static_cast<std::size_t>(idx)];
        confirmDeleteCharId.clear();
        ws.sendText(protocol::encodeClientJson(protocol::ChooseCharacterPacket{slot.id}));
        statusBanner = trf("Entering world as {slot}...", {{"slot", slot.name}});
        screen = ClientScreen::CONNECTING;
    }

    void sendDeleteSelected() {
        if (!online || !ws.isConnected() || charList.characters.empty()) return;
        const int idx = std::clamp(selectedCharIdx, 0, static_cast<int>(charList.characters.size()) - 1);
        const auto& slot = charList.characters[static_cast<std::size_t>(idx)];
        confirmDeleteCharId.clear();
        nlohmann::json pkt{
            {"pkt", "c_delete_character"},
            {"characterId", slot.id},
            {"confirmName", slot.name}
        };
        ws.sendText(pkt.dump());
        statusBanner = trf("Deleting {slot}...", {{"slot", slot.name}});
    }

    void randomizeAppearance() {
        if (!appearanceCatalog.has_value()) return;
        auto pick = [&](const auto& vec) -> std::string {
            if (vec.empty()) return "";
            std::uniform_int_distribution<std::size_t> d(0, vec.size() - 1);
            return vec[d(rng)].id;
        };
        choice.skinColorId = pick(appearanceCatalog->skinTones);
        choice.hairStyleId = pick(appearanceCatalog->hairStyles);
        choice.hairColorId = pick(appearanceCatalog->hairColors);
        choice.shirtStyleId = pick(appearanceCatalog->shirtStyles);
        choice.shirtColorId = pick(appearanceCatalog->shirtColors);
        choice.pantsStyleId = pick(appearanceCatalog->pantsStyles);
        choice.pantsColorId = pick(appearanceCatalog->pantsColors);
        choice.eyeColorId = pick(appearanceCatalog->eyeColors);
        localBaseLayers = appearanceCatalog->resolveBaseLayers(choice);
        clearPreview();
        mapRenderer->invalidateCharacterCache();
    }

    void applyAppearanceChange() {
        if (!appearanceCatalog.has_value()) return;
        localBaseLayers = appearanceCatalog->resolveBaseLayers(choice);
        clearPreview();
        if (online && ws.isConnected() && screen == ClientScreen::IN_WORLD && !worldState.localCharacterId.empty()) {
            ws.sendText(protocol::encodeClientJson(protocol::UpdateAppearancePacket{choice}));
        }
        mapRenderer->invalidateCharacterCache();
    }

    /** The local character's current amount of vital [id] (falling back to the legacy hp/mp/stamina fields). */
    int localVitalCur(const std::string& id) const {
        if (auto vit = worldState.vitals.find(id); vit != worldState.vitals.end()) return vit->second.cur;
        if (id == "hp") return worldState.localHp;
        if (id == "mp") return worldState.localMp;
        if (id == "stamina") return worldState.localStamina;
        return 0;
    }

    /** How a name over an NPC is shown: yours (a companion or pet) like a party member, monsters apart from townsfolk. */
    render::NameKind npcNameKind(const state::NpcEntity& ne) const {
        if (!ne.ownerId.empty() && ne.ownerId == worldState.localCharacterId) return render::NameKind::PARTY;
        return isHostileKind(ne) ? render::NameKind::HOSTILE : render::NameKind::FRIENDLY;
    }

    /** A monster's level as the player meets it: its definition's, plus what an instanced map's scaling added. */
    int npcLevel(const state::NpcEntity& ne) const {
        int base = 1;
        if (auto it = npcCatalog.find(ne.npcId); it != npcCatalog.end()) base = std::max(1, it->second.level);
        return base + std::max(0, ne.levelBonus);
    }

    bool isHostileNpc(const state::NpcEntity& ne) const {
        return ne.alive && isHostileKind(ne);
    }

    /** True for a monster (whatever its state): an NPC with hit points whose behaviour is not one of the friendly kinds. */
    bool isHostileKind(const state::NpcEntity& ne) const {
        if (ne.maxHp <= 0) return false;
        if (auto it = npcCatalog.find(ne.npcId); it != npcCatalog.end() && !it->second.behavior.empty()) {
            std::string beh = it->second.behavior;
            for (char& ch : beh) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            // Only the fighting behaviours (NpcBehavior PASSIVE, ATTACK_ON_SIGHT) are monsters; shopkeepers, bankers,
            // quest givers, guards and roaming townsfolk are not.
            if (beh != "PASSIVE" && beh != "ATTACK_ON_SIGHT") return false;
        }
        return true;
    }

    /**
     * Whether the map is a place for fighting: any map that is not a safe zone, or a safe zone that has monsters on it
     * (dead ones too, so a cleared field keeps its controls). Towns get none of the combat controls (touch ATK, TGT, skills)
     * and the HUD sources `combat` / `town` follow it.
     */
    bool onCombatMap() const {
        return !map.moral.empty() && map.moral != "SAFE_ZONE";
    }

    bool inSafeZoneSparring() const {
        return (map.moral.empty() || map.moral == "SAFE_ZONE") && onCombatMap();
    }

    /**
     * What the phone's one context button does now: "use" (talk, pick up, gather) or "tgt" (cycle hostile targets).
     * Towns are always "use"; elsewhere "use" wins when something to use is within reach, and "tgt" needs a live monster
     * within 8 tiles (a cleared floor gives the button back to Use for stairs and chests).
     */
    /** The tile step (-1, 0 or 1 on each axis) a character facing [dir] looks along, as the server's facing tile. */
    static std::pair<int, int> facingStep(protocol::Direction dir) {
        switch (dir) {
            case protocol::Direction::UP: return {0, -1};
            case protocol::Direction::DOWN: return {0, 1};
            case protocol::Direction::LEFT: return {-1, 0};
            case protocol::Direction::RIGHT: return {1, 0};
            case protocol::Direction::UP_LEFT: return {-1, -1};
            case protocol::Direction::UP_RIGHT: return {1, -1};
            case protocol::Direction::DOWN_LEFT: return {-1, 1};
            case protocol::Direction::DOWN_RIGHT: return {1, 1};
        }
        return {0, 1};
    }

    std::string touchContextAction() const {
        const int ptx = static_cast<int>(std::round(localTileX));
        const int pty = static_cast<int>(std::round(localTileY));
        for (const auto& gi : worldState.groundItems) {
            if (std::max(std::abs(gi.tileX - ptx), std::abs(gi.tileY - pty)) <= 1) return "loot";
        }
        for (const auto& [_, rn] : worldState.resources) {
            if (!rn.depleted && (rn.mapId == 0 || rn.mapId == worldState.activeMapId) &&
                std::max(std::abs(rn.tileX - ptx), std::abs(rn.tileY - pty)) <= 1) return "use";
        }
        // The tile in front: a world object there (a bin, farm soil) is used; so is bare ground the game lets you till
        // while you carry a till tool. Interact is what both take on the server.
        const auto [fdx, fdy] = facingStep(localDir);
        const int fx = ptx + fdx, fy = pty + fdy;
        for (const auto& [_, wo] : worldState.worldObjects) {
            if (wo.mapId == worldState.activeMapId && wo.tileX == fx && wo.tileY == fy) return "use";
        }
        if (game.hasFarming && !onCombatMap() &&
            (game.tillableMapIds.empty() ||
             std::find(game.tillableMapIds.begin(), game.tillableMapIds.end(), worldState.activeMapId) != game.tillableMapIds.end())) {
            for (const int tool : game.tillToolItemIds) {
                if (worldState.countItem(tool) > 0) return "use";
            }
        }
        bool monsterNear = false;
        const bool combat = onCombatMap();
        for (const auto& [_, ne] : worldState.npcs) {
            if (!ne.alive) continue;
            const float d = std::hypot(ne.visX - localTileX, ne.visY - localTileY);
            if (!isHostileKind(ne)) {
                if (d <= 2.6f) {
                    if (auto nit = npcCatalog.find(ne.npcId); nit != npcCatalog.end()) {
                        if (nit->second.behavior == "SHOP" || nit->second.behavior == "SHOPKEEPER" || nit->second.behavior == "VENDOR") return "shop";
                        std::string lname = nit->second.name;
                        for (char& ch : lname) {
                            if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
                        }
                        auto has = [&](const char* kw) { return lname.find(kw) != std::string::npos; };
                        if (has("chest") || has("cache") || has("monument") || has("crate") || has("barrel") || has("box") || has("vault")) {
                            return "open";
                        }
                        if (has("shrine") || has("altar") || has("portal") || has("terminal") || has("gate") || has("console") || has("pillar") || has("obelisk")) {
                            return "use";
                        }
                    }
                    return "talk";
                }
            } else if (combat && d <= 8.0f) {
                monsterNear = true;
            }
        }
        return monsterNear ? "tgt" : "idle";
    }

    /** Runs the game HUD button [index] (a touch Menu row); ignored when it is hidden or disabled now. */
    void runHudButton(int index) {
        if (index < 0 || index >= static_cast<int>(game.hud.buttons.size())) return;
        const auto& b = game.hud.buttons[static_cast<std::size_t>(index)];
        const auto st = customHudState();
        if (!ui::conditionHolds(b.showWhen, st) || !ui::conditionHolds(b.enableWhen, st)) return;
        runHudAction(b.action, SDL_GetTicks());
    }

    /** Returns indices of up to 4 visible, keybound, non-menu custom HUD buttons for quick controller bindings (LT + D-Pad). */
    std::vector<int> visibleKeyboundHudButtons() const {
        std::vector<int> out;
        if (game.hud.buttons.empty()) return out;
        const auto st = customHudState();
        for (std::size_t i = 0; i < game.hud.buttons.size() && out.size() < 4; ++i) {
            const auto& b = game.hud.buttons[i];
            if (!b.menu && !b.key.empty() && ui::conditionHolds(b.showWhen, st)) {
                out.push_back(static_cast<int>(i));
            }
        }
        return out;
    }

    /** Returns the first visible, enabled HUD button that extracts from combat (e.g. `command:/gateout`), or nullptr. */
    const ui::HudButtonDef* findEscapeHudButton() const {
        if (game.hud.buttons.empty()) return nullptr;
        const auto st = customHudState();
        for (const auto& b : game.hud.buttons) {
            if (b.action == "command:/gateout" &&
                ui::conditionHolds(b.showWhen, st) &&
                ui::conditionHolds(b.enableWhen, st)) {
                return &b;
            }
        }
        return nullptr;
    }

    std::unordered_map<std::string, std::string> computeAimParams(
        const std::string& token,
        int skillId = 0,
        const float* explicitAimX = nullptr,
        const float* explicitAimY = nullptr
    ) {
        const float ts = static_cast<float>(std::max(1, map.tileSize));
        const float px = (localTileX + 0.5f) * ts;
        const float py = (localTileY + 0.5f) * ts;
        float aimX = px;
        float aimY = py;
        bool aimed = false;
        if (explicitAimX != nullptr && explicitAimY != nullptr) {
            aimX = *explicitAimX;
            aimY = *explicitAimY;
            aimed = true;
        }

        struct AimCand {
            std::string id;
            float x;
            float y;
            float hpFrac;
        };
        std::vector<AimCand> cands;
        cands.reserve(worldState.npcs.size());
        for (const auto& [nid, ne] : worldState.npcs) {
            if (!isHostileNpc(ne)) continue;
            cands.push_back({
                nid,
                (ne.visX + 0.5f) * ts,
                (ne.visY + 0.5f) * ts,
                static_cast<float>(ne.hp) / static_cast<float>(std::max(1, ne.maxHp))
            });
        }

        const world::ActionSkillSummary* skillDef = nullptr;
        if (skillId > 0) {
            if (auto sit = actionSkillCatalog.find(skillId); sit != actionSkillCatalog.end()) {
                skillDef = &sit->second;
            }
        }

        if (skillDef && skillDef->groundTarget && !cands.empty()) {
            const float reach = std::max(96.0f, skillDef->maxRangePixels);
            const float rad = std::max(32.0f, skillDef->radiusPixels);
            float bestScore = -1e9f;
            for (const auto& seed : cands) {
                if (std::hypot(seed.x - px, seed.y - py) > reach + rad * 0.5f) continue;
                int count = 0;
                float sumX = 0.0f, sumY = 0.0f;
                for (const auto& m : cands) {
                    if (std::hypot(m.x - seed.x, m.y - seed.y) <= rad) {
                        sumX += m.x;
                        sumY += m.y;
                        ++count;
                    }
                }
                if (count > 0) {
                    const float cx = sumX / static_cast<float>(count);
                    const float cy = sumY / static_cast<float>(count);
                    const float score = static_cast<float>(count) * 100.0f -
                        (std::hypot(cx - px, cy - py) / std::max(1.0f, reach)) * 20.0f;
                    if (score > bestScore) {
                        bestScore = score;
                        aimX = cx;
                        aimY = cy;
                        aimed = true;
                    }
                }
            }
        }

        if (!aimed && !cands.empty()) {
            constexpr float AUTO_RANGE = 224.0f;
            constexpr float LOCK_KEEP = 1.15f;
            float nearestDist = 1e9f;
            for (const auto& c : cands) {
                nearestDist = std::min(nearestDist, std::hypot(c.x - px, c.y - py));
            }
            if (!selectedTargetId.empty()) {
                for (const auto& c : cands) {
                    if (c.id == selectedTargetId) {
                        const float selDist = std::hypot(c.x - px, c.y - py);
                        const bool closeOverride = (nearestDist <= 96.0f && selDist > nearestDist + 48.0f);
                        if (selDist <= AUTO_RANGE * LOCK_KEEP && !closeOverride) {
                            aimX = c.x;
                            aimY = c.y;
                            aimed = true;
                        }
                        break;
                    }
                }
            }
            if (!aimed) {
                float bestVal = -1e9f;
                std::string bestId;
                for (const auto& c : cands) {
                    const float dist = std::hypot(c.x - px, c.y - py);
                    if (dist > AUTO_RANGE) continue;
                    const float nearScore = 100.0f - std::clamp(dist / AUTO_RANGE, 0.0f, 1.0f) * 85.0f;
                    const float val = nearScore + (c.hpFrac < 0.35f ? 6.0f : 0.0f);
                    if (val > bestVal) {
                        bestVal = val;
                        bestId = c.id;
                        aimX = c.x;
                        aimY = c.y;
                        aimed = true;
                    }
                }
                if (aimed) selectedTargetId = bestId;
            }
        }

        if (aimed) {
            const float adx = aimX - px;
            const float ady = aimY - py;
            if (std::abs(adx) > std::abs(ady)) {
                localDir = (adx < 0.0f) ? protocol::Direction::LEFT : protocol::Direction::RIGHT;
            } else if (std::abs(ady) > 1.0f) {
                localDir = (ady < 0.0f) ? protocol::Direction::UP : protocol::Direction::DOWN;
            }
        } else {
            float dx = 0.0f, dy = 0.0f;
            switch (localDir) {
                case protocol::Direction::UP: dy = -1.0f; break;
                case protocol::Direction::DOWN: dy = 1.0f; break;
                case protocol::Direction::LEFT: dx = -1.0f; break;
                case protocol::Direction::RIGHT: dx = 1.0f; break;
                case protocol::Direction::UP_LEFT: dx = -0.7071f; dy = -0.7071f; break;
                case protocol::Direction::UP_RIGHT: dx = 0.7071f; dy = -0.7071f; break;
                case protocol::Direction::DOWN_LEFT: dx = -0.7071f; dy = 0.7071f; break;
                case protocol::Direction::DOWN_RIGHT: dx = 0.7071f; dy = 0.7071f; break;
            }
            aimX += dx * 96.0f;
            aimY += dy * 96.0f;
        }
        return {
            {"token", token},
            {"aimX", std::to_string(static_cast<int>(std::round(aimX)))},
            {"aimY", std::to_string(static_cast<int>(std::round(aimY)))}
        };
    }

    std::string attackSoundForEquippedWeapon() const {
        if (auto eqIt = worldState.equipped.find("WEAPON"); eqIt != worldState.equipped.end()) {
            if (auto itemIt = itemCatalog.find(eqIt->second.itemId); itemIt != itemCatalog.end()) {
                std::string wt = itemIt->second.weaponType;
                for (auto& ch : wt) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                if (wt.find("bow") != std::string::npos) return "bow_attack";
                if (wt.find("gun") != std::string::npos || wt.find("laser") != std::string::npos || wt.find("blaster") != std::string::npos) return "laser_shot";
                if (wt.find("staff") != std::string::npos || wt.find("wand") != std::string::npos) {
                    if (audioEngine && audioEngine->hasAsset("sounds/spell_cast.ogg")) return "spell_cast";
                    return "spell";
                }
                if (wt.find("hoe") != std::string::npos) return "hoe";
                if (wt.find("sword") != std::string::npos && audioEngine && audioEngine->hasAsset("sounds/sword_swing.ogg")) return "sword_swing";
            }
        }
        return "swing";
    }

    std::string equippedWeaponType() const {
        if (auto eqIt = worldState.equipped.find("WEAPON"); eqIt != worldState.equipped.end()) {
            if (auto itemIt = itemCatalog.find(eqIt->second.itemId); itemIt != itemCatalog.end()) {
                return itemIt->second.weaponType;
            }
        }
        return {};
    }

    int weaponProficiencyLevel(const std::string& weaponType) const {
        if (weaponType.empty()) return 1;
        auto it = worldState.weaponProficiencyLevels.find(weaponType);
        if (it != worldState.weaponProficiencyLevels.end()) return std::max(1, it->second);
        for (const auto& [k, v] : worldState.weaponProficiencyLevels) {
            if (k.size() == weaponType.size()) {
                bool eq = true;
                for (std::size_t i = 0; i < k.size(); ++i) {
                    if (std::tolower(static_cast<unsigned char>(k[i])) != std::tolower(static_cast<unsigned char>(weaponType[i]))) {
                        eq = false;
                        break;
                    }
                }
                if (eq) return std::max(1, v);
            }
        }
        return 1;
    }

    int equipmentProficiencyLevel(const std::string& catId) const {
        auto it = worldState.equipmentProficiencyLevels.find(catId);
        return it != worldState.equipmentProficiencyLevels.end() ? std::max(1, it->second) : 1;
    }

    bool isActionSkillUnlocked(int skillId) const {
        if (!online || skillId <= 0) return true;
        if (auto sit = actionSkillCatalog.find(skillId); sit != actionSkillCatalog.end()) {
            if (worldState.localLevel < sit->second.levelReq) return false;
            if (sit->second.weaponProficiencyLevelReq > 0) {
                const std::string wt = equippedWeaponType();
                if (wt.empty() || weaponProficiencyLevel(wt) < sit->second.weaponProficiencyLevelReq) {
                    return false;
                }
            }
        }
        return true;
    }

    std::vector<world::WeaponSetEntry> unlockedActionEntries(const world::WeaponSetSummary* wset) const {
        std::vector<world::WeaponSetEntry> out;
        if (wset) {
            out.reserve(wset->entries.size() + 1);
            for (const auto& e : wset->entries) {
                if (isActionSkillUnlocked(e.skillId)) {
                    out.push_back(e);
                }
            }
        }
        if (worldState.equippedUltimateSkillId > 0) {
            bool hasF = false;
            for (const auto& e : out) {
                if (e.input == "F") { hasF = true; break; }
            }
            if (!hasF) {
                out.push_back(world::WeaponSetEntry{"F", worldState.equippedUltimateSkillId});
            }
        }
        return out;
    }

    bool screenToWorldPx(float mx, float my, int sw, int sh, float& outWorldX, float& outWorldY) const {
        if (map.width <= 0 || map.height <= 0) return false;
        if (mapRenderer && mapRenderer->lastFrameTilted()) return mapRenderer->tiltedScreenToWorld(mx, my, outWorldX, outWorldY);
        const float density = SDL_GetWindowDisplayScale(window);
        const float scale = core::WorldZoom::resolveScale(zoomSetting, sw, sh, density, map.width, map.height, map.tileSize);
        const float ts = static_cast<float>(std::max(1, map.tileSize));
        const float vw = static_cast<float>(sw) / scale;
        const float vh = static_cast<float>(sh) / scale;
        const float mapW = map.width * ts;
        const float mapH = map.height * ts;
        const float padX = vw * 0.30f;
        const float padY = vh * 0.30f;
        const float minCx = -padX, maxCx = mapW - vw + padX;
        const float minCy = -padY, maxCy = mapH - vh + padY;
        const float cx = (minCx >= maxCx) ? (mapW - vw) * 0.5f : std::clamp((camTileX + 0.5f) * ts - vw * 0.5f, minCx, maxCx);
        const float cy = (minCy >= maxCy) ? (mapH - vh) * 0.5f : std::clamp((camTileY + 0.5f) * ts - vh * 0.5f, minCy, maxCy);
        outWorldX = mx / scale + cx;
        outWorldY = my / scale + cy;
        return true;
    }

    void triggerAttack(
        std::uint64_t nowMs,
        const float* explicitAimX = nullptr,
        const float* explicitAimY = nullptr
    ) {
        if (screen != ClientScreen::IN_WORLD) return;
        const bool newSwing = (nowMs >= attackUntilMs || nowMs >= attackStartMs + 260ULL);
        if (newSwing) {
            attackStartMs = nowMs;
            if (audioEngine) audioEngine->playSfx(attackSoundForEquippedWeapon(), 0.08f);
        }
        attackUntilMs = std::max(attackUntilMs, nowMs + 390);
        if (online && ws.isConnected() && !worldState.localCharacterId.empty()) {
            if (game.actionCombat) {
                if (const auto* wset = activeWeaponSet(); wset != nullptr && !wset->entries.empty()) {
                    ws.sendText(protocol::encodeClientJson(protocol::CustomActionPacket{
                        "input", computeAimParams(wset->entries[0].input, wset->entries[0].skillId, explicitAimX, explicitAimY)
                    }));
                    return;
                }
            }
            ws.sendText(protocol::encodeClientJson(protocol::AttackPacket{}));
        }
    }

    const world::WeaponSetSummary* activeWeaponSet() const {
        if (weaponSetCatalog.empty()) return nullptr;
        std::string equippedWt;
        if (auto eqIt = worldState.equipped.find("WEAPON"); eqIt != worldState.equipped.end()) {
            if (auto itemIt = itemCatalog.find(eqIt->second.itemId); itemIt != itemCatalog.end()) {
                equippedWt = itemIt->second.weaponType;
            }
        }
        auto eqIgnoreCase = [](const std::string& a, const std::string& b) {
            if (a.size() != b.size()) return false;
            for (std::size_t i = 0; i < a.size(); ++i) {
                if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
            }
            return true;
        };
        const world::WeaponSetSummary* bestMatch = nullptr;
        const world::WeaponSetSummary* classMatch = nullptr;
        const world::WeaponSetSummary* genericMatch = nullptr;
        const world::WeaponSetSummary* fallback = nullptr;
        for (const auto& [_, wsDef] : weaponSetCatalog) {
            if (!fallback || wsDef.id < fallback->id) fallback = &wsDef;
            const bool classOk = wsDef.classIds.empty() ||
                std::find(wsDef.classIds.begin(), wsDef.classIds.end(), worldState.localClassId) != wsDef.classIds.end();
            if (!classOk) continue;
            if (!equippedWt.empty()) {
                for (const auto& wt : wsDef.weaponTypes) {
                    if (eqIgnoreCase(wt, equippedWt)) {
                        if (!bestMatch || wsDef.id < bestMatch->id) bestMatch = &wsDef;
                        break;
                    }
                }
            }
            if (!wsDef.classIds.empty() && (!classMatch || wsDef.id < classMatch->id)) classMatch = &wsDef;
            if (wsDef.weaponTypes.empty() && (!genericMatch || wsDef.id < genericMatch->id)) genericMatch = &wsDef;
        }
        if (bestMatch) return bestMatch;
        if (classMatch) return classMatch;
        if (genericMatch) return genericMatch;
        return fallback;
    }

    void triggerActionToken(
        const std::string& token,
        std::uint64_t nowMs,
        int skillId = 0,
        const float* explicitAimX = nullptr,
        const float* explicitAimY = nullptr
    ) {
        if (screen != ClientScreen::IN_WORLD || token.empty()) return;
        int resolvedSkillId = skillId;
        if (resolvedSkillId == 0) {
            if (const auto* wset = activeWeaponSet(); wset != nullptr) {
                for (const auto& entry : wset->entries) {
                    if (entry.input == token) {
                        resolvedSkillId = entry.skillId;
                        break;
                    }
                }
            }
            if (resolvedSkillId == 0 && (token == "F" || token == "ULT") && worldState.equippedUltimateSkillId > 0) {
                resolvedSkillId = worldState.equippedUltimateSkillId;
            }
        }
        if (resolvedSkillId > 0 && !isActionSkillUnlocked(resolvedSkillId)) {
            return;
        }
        const bool isDodge = (token == "SPACE");
        if (isDodge && resolvedSkillId == 0) {
            return;
        }
        if (!isDodge) {
            const bool newSwing = (nowMs >= attackUntilMs || nowMs >= attackStartMs + 260ULL);
            if (newSwing) {
                attackStartMs = nowMs;
                if (audioEngine) audioEngine->playSfx(attackSoundForEquippedWeapon(), 0.08f);
            }
            attackUntilMs = std::max(attackUntilMs, nowMs + 390);
        }
        if (online && ws.isConnected() && !worldState.localCharacterId.empty()) {
            ws.sendText(protocol::encodeClientJson(protocol::CustomActionPacket{
                "input", computeAimParams(token, resolvedSkillId, explicitAimX, explicitAimY)
            }));
        }
    }

    std::string displayActionKey(const std::string& token, bool compact) const {
        if (token == "LMB") return compact ? "CTL" : tr("LMB / Ctrl");
        if (token == "RMB") return compact ? "1" : tr("1 / RMB");
        if (token == "Q") return "2";
        if (token == "TAB") return "3";
        if (token == "F") return "4";
        if (token == "SPACE") return compact ? "SPC" : tr("Space");
        return compact ? clipChars(token, 3) : token;
    }

    static std::string displayTouchActionLabel(const std::string& token) {
        if (token == "LMB") return "ATK";
        if (token == "RMB") return tr("Skill 1");
        if (token == "Q") return tr("Skill 2");
        if (token == "TAB") return tr("Skill 3");
        if (token == "F") return tr("Ult");
        if (token == "SPACE") return tr("Dodge");
        return token;
    }

    static bool isEquippableItem(const world::ItemSummary& item) {
        if (!item.equipSlot.empty()) return true;
        return item.type == "WEAPON" || item.type == "SHIELD" || item.type == "HELMET" ||
               item.type == "ARMOR" || item.type == "BOOTS" || item.type == "RING" ||
               item.type == "AMULET" || item.type == "TOOL" || item.type == "AMMO";
    }

    bool classReqSatisfied(const world::ItemSummary& item) const {
        if (item.classReqIds.empty() || worldState.localClassId <= 0) return true;
        return std::find(item.classReqIds.begin(), item.classReqIds.end(), worldState.localClassId) != item.classReqIds.end();
    }

    bool canLocalEquip(const world::ItemSummary& item) const {
        return worldState.localLevel >= item.levelReq && classReqSatisfied(item);
    }

    std::vector<world::EquipmentSlotDef> activeEquipSlots() const {
        std::vector<world::EquipmentSlotDef> out;
        for (const auto& es : game.equipmentSlots) {
            if (worldState.equipped.contains(es.id)) {
                out.push_back(es);
                continue;
            }
            bool used = false;
            for (const auto& [_, item] : itemCatalog) {
                if (item.type == es.id || item.equipSlot == es.id ||
                    (es.id == "WEAPON" && item.equipSlot == "MAIN_HAND")) {
                    used = true;
                    break;
                }
            }
            if (used) out.push_back(es);
        }
        return out;
    }

    /** One of the five skill-bar buttons: three actives, the ultimate and the dash. [gear] = a skill granted by worn gear or learned from it. */
    struct SkillBarSlot {
        int skillId = 0;
        std::string token;
        bool gear = false;
    };

    /** Gear skills: those granted by worn items (slot order), then those learned from gear, minus the weapon set's own. */
    std::vector<int> gearSkillIds(const world::WeaponSetSummary* wset) const {
        std::vector<int> out;
        auto add = [&](int sid) {
            if (sid <= 0 || std::find(out.begin(), out.end(), sid) != out.end()) return;
            if (wset) {
                for (const auto& e : wset->entries) if (e.skillId == sid) return;
            }
            if (sid == worldState.equippedUltimateSkillId) return;
            out.push_back(sid);
        };
        std::vector<std::string> slots;
        for (const auto& [slotId, _] : worldState.equipped) slots.push_back(slotId);
        std::sort(slots.begin(), slots.end());
        for (const auto& slotId : slots) {
            const auto& stack = worldState.equipped.at(slotId);
            if (auto it = itemCatalog.find(stack.itemId); it != itemCatalog.end()) {
                for (int sid : it->second.grantedActionSkillIds) add(sid);
            }
        }
        for (int sid : worldState.learnedItemSkillIds) add(sid);
        return out;
    }

    /** The five skill-bar buttons: the weapon set's actives, then gear skills in the free active slots and an empty ultimate slot. */
    std::array<SkillBarSlot, 5> skillBarSlots() const {
        std::array<SkillBarSlot, 5> bar{};
        const auto* wset = activeWeaponSet();
        int slot = 0;
        if (wset) {
            for (const auto& e : wset->entries) {
                if (e.input == "SPACE") bar[4] = {e.skillId, "SPACE", false};
                else if (e.input != "LMB" && e.input != "F" && slot < 3) bar[static_cast<std::size_t>(slot++)] = {e.skillId, e.input, false};
            }
        }
        if (bar[4].skillId == 0) bar[4].token = "SPACE";
        if (worldState.equippedUltimateSkillId > 0) bar[3] = {worldState.equippedUltimateSkillId, "F", false};
        slot = 0;
        for (int sid : gearSkillIds(wset)) {
            while (slot < 3 && bar[static_cast<std::size_t>(slot)].skillId != 0) ++slot;
            if (slot < 3) bar[static_cast<std::size_t>(slot++)] = {sid, "SKILL", true};
            else if (bar[3].skillId == 0) bar[3] = {sid, "SKILL", true};
            else break;
        }
        return bar;
    }

    /** Uses a gear skill (`c_action` `skill`): the server checks the worn gear or the learned list. */
    void triggerGearSkill(int skillId, std::uint64_t nowMs) {
        if (screen != ClientScreen::IN_WORLD || skillId <= 0 || !isActionSkillUnlocked(skillId)) return;
        if (auto cdIt = worldState.skillCooldownUntilMs.find(skillId); cdIt != worldState.skillCooldownUntilMs.end() && cdIt->second > nowMs) return;
        if (nowMs >= attackUntilMs || nowMs >= attackStartMs + 260ULL) {
            attackStartMs = nowMs;
            if (audioEngine) audioEngine->playSfx(attackSoundForEquippedWeapon(), 0.08f);
        }
        attackUntilMs = std::max(attackUntilMs, nowMs + 390);
        if (online && ws.isConnected() && !worldState.localCharacterId.empty()) {
            auto params = computeAimParams("SKILL", skillId);
            params.erase("token");
            params["skillId"] = std::to_string(skillId);
            ws.sendText(protocol::encodeClientJson(protocol::CustomActionPacket{"skill", params}));
        }
    }

    void triggerActionSkillIndex(int idx, std::uint64_t nowMs) {
        const auto* wset = activeWeaponSet();
        if (idx >= 1 && idx <= 5) {
            const auto bar = skillBarSlots();
            const auto& s = bar[static_cast<std::size_t>(idx - 1)];
            if (s.gear) triggerGearSkill(s.skillId, nowMs);
            else if (idx == 5) triggerActionToken("SPACE", nowMs);
            else if (s.skillId > 0) triggerActionToken(s.token, nowMs, s.skillId);
            return;
        }
        if (!wset || idx < 0 || idx >= static_cast<int>(wset->entries.size())) return;
        const auto& entry = wset->entries[static_cast<std::size_t>(idx)];
        triggerActionToken(entry.input, nowMs, entry.skillId);
    }

    void toggleSkills() {
        if (screen != ClientScreen::IN_WORLD) return;
        skillsOpen = !skillsOpen;
        if (audioEngine) audioEngine->playUiClick();
    }

    void assignSkillSlot(int slotIdx, int entryIdx) {
        if (slotIdx < 0 || slotIdx >= 5) return;
        const auto* wset = activeWeaponSet();
        if (!wset || entryIdx < 0 || entryIdx >= static_cast<int>(wset->entries.size())) return;
        for (int s = 0; s < 5; ++s) {
            if (s != slotIdx && assignedSkillSlots[static_cast<std::size_t>(s)] == entryIdx) {
                assignedSkillSlots[static_cast<std::size_t>(s)] = assignedSkillSlots[static_cast<std::size_t>(slotIdx)];
                break;
            }
        }
        assignedSkillSlots[static_cast<std::size_t>(slotIdx)] = entryIdx;
        lastSkillSyncJson.clear();
    }

    void emitWatchdogAlerts(const std::vector<state::WatchdogAlert>& alerts, std::uint64_t nowMs) {
        for (const auto& a : alerts) {
            worldState.toasts.push_back(state::ToastEntry{a.title, a.text, a.kind, 0.0f, 5.0f});
            while (worldState.toasts.size() > 3) worldState.toasts.pop_front();
            const std::string color = (a.kind == "GOOD") ? "#4ADE80" : "#F87171";
            worldState.addChatLine(tr("Watchdog"), a.text, color, nowMs);
            std::cerr << "[watchdog][" << a.kind << "] " << a.title << ": " << a.text << "\n";
        }
    }

    void sendPluginAction(const std::string& windowId, const std::string& actionId) {
        ws.sendText(protocol::encodeClientJson(protocol::PluginActionPacket{windowId, actionId, worldState.pluginInputValues}));
        watchdog.expectResponse(SDL_GetTicks(), tr("window action"));
    }

    void triggerInteract() {
        if (screen != ClientScreen::IN_WORLD) return;
        if (online && ws.isConnected() && !worldState.localCharacterId.empty()) {
            const std::string ctx = touchContextAction();
            const int ptx = static_cast<int>(std::round(localTileX));
            const int pty = static_cast<int>(std::round(localTileY));
            for (const auto& gi : worldState.groundItems) {
                if (std::max(std::abs(gi.tileX - ptx), std::abs(gi.tileY - pty)) <= 1) {
                    const std::uint64_t tNow = SDL_GetTicks();
                    pickupStartMs = tNow;
                    pickupUntilMs = tNow + 340;
                    break;
                }
            }
            ws.sendText(protocol::encodeClientJson(protocol::PickupPacket{}));
            ws.sendText(protocol::encodeClientJson(protocol::InteractPacket{}));
            if (ctx == "talk" || ctx == "shop" || ctx == "open" || ctx == "use") {
                const std::string label = (ctx == "talk") ? tr("NPC interaction")
                    : (ctx == "shop" ? tr("shop interaction") : tr("object interaction"));
                watchdog.expectResponse(SDL_GetTicks(), label);
            }
            if (autoGatherEnabled) {
                for (const auto& [_, rn] : worldState.resources) {
                    if (!rn.depleted && (rn.mapId == 0 || rn.mapId == worldState.activeMapId) &&
                        std::max(std::abs(rn.tileX - ptx), std::abs(rn.tileY - pty)) <= 1) {
                        autoGathering = true;
                        autoGatherNodeX = rn.tileX;
                        autoGatherNodeY = rn.tileY;
                        lastAutoGatherMs = SDL_GetTicks();
                        break;
                    }
                }
            }
        }
    }

    void selectFirstInventorySlotOnPage() {
        const int base = invPage * 20;
        const int total = static_cast<int>(worldState.inventorySlots.size());
        for (int i = 0; i < 20 && (base + i) < total; ++i) {
            if (worldState.inventorySlots[static_cast<std::size_t>(base + i)].has_value()) {
                selectedInvSlot = base + i;
                return;
            }
        }
        selectedInvSlot = base;
    }

    void toggleInventory() {
        if (screen != ClientScreen::IN_WORLD) return;
        inventoryOpen = !inventoryOpen;
        if (audioEngine) audioEngine->playUiClick();
        if (inventoryOpen) {
            if (selectedInvSlot < 0) selectFirstInventorySlotOnPage();
        } else {
            selectedInvSlot = -1;
            hoveredInvSlot = -1;
            invPage = 0;
            composeTargetSlot = -1;
        }
    }

    void toggleCharacter() {
        if (screen != ClientScreen::IN_WORLD) return;
        characterOpen = !characterOpen;
        if (audioEngine) audioEngine->playUiClick();
        if (characterOpen) worldState.activeShopId = 0;
        else selectedEquipSlot.clear();
    }

    void toggleQuests() {
        if (screen != ClientScreen::IN_WORLD) return;
        questsOpen = !questsOpen;
        if (audioEngine) audioEngine->playUiClick();
    }

    static core::GamepadButton sdlButtonToCore(Uint8 btn) {
        switch (btn) {
            case SDL_GAMEPAD_BUTTON_SOUTH: return core::GamepadButton::SOUTH;
            case SDL_GAMEPAD_BUTTON_EAST: return core::GamepadButton::EAST;
            case SDL_GAMEPAD_BUTTON_WEST: return core::GamepadButton::WEST;
            case SDL_GAMEPAD_BUTTON_NORTH: return core::GamepadButton::NORTH;
            case SDL_GAMEPAD_BUTTON_BACK: return core::GamepadButton::BACK;
            case SDL_GAMEPAD_BUTTON_START: return core::GamepadButton::START;
            case SDL_GAMEPAD_BUTTON_LEFT_STICK: return core::GamepadButton::LEFT_STICK;
            case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return core::GamepadButton::RIGHT_STICK;
            case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return core::GamepadButton::LEFT_SHOULDER;
            case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return core::GamepadButton::RIGHT_SHOULDER;
            case SDL_GAMEPAD_BUTTON_DPAD_UP: return core::GamepadButton::DPAD_UP;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return core::GamepadButton::DPAD_DOWN;
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return core::GamepadButton::DPAD_LEFT;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return core::GamepadButton::DPAD_RIGHT;
            default: return core::GamepadButton::NONE;
        }
    }

    static bool isCoreButtonHeld(SDL_Gamepad* pad, core::GamepadButton btn, float triggerThreshold) {
        if (!pad) return false;
        const Sint16 trigThresh = static_cast<Sint16>(std::clamp(triggerThreshold, 0.10f, 0.90f) * 32767.0f);
        switch (btn) {
            case core::GamepadButton::NONE: return false;
            case core::GamepadButton::SOUTH: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH);
            case core::GamepadButton::EAST: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_EAST);
            case core::GamepadButton::WEST: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_WEST);
            case core::GamepadButton::NORTH: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_NORTH);
            case core::GamepadButton::BACK: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_BACK);
            case core::GamepadButton::START: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_START);
            case core::GamepadButton::LEFT_STICK: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_STICK);
            case core::GamepadButton::RIGHT_STICK: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_STICK);
            case core::GamepadButton::LEFT_SHOULDER: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
            case core::GamepadButton::RIGHT_SHOULDER: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
            case core::GamepadButton::DPAD_UP: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP);
            case core::GamepadButton::DPAD_DOWN: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN);
            case core::GamepadButton::DPAD_LEFT: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT);
            case core::GamepadButton::DPAD_RIGHT: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
            case core::GamepadButton::LEFT_TRIGGER: return SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > trigThresh;
            case core::GamepadButton::RIGHT_TRIGGER: return SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > trigThresh;
        }
        return false;
    }

    core::GlyphFamily effectiveGlyphFamily() const {
        return gamepadMapping.effectiveGlyphFamily(gamepadFamily);
    }

    void toggleSettings() {
        if (screen != ClientScreen::IN_WORLD) return;
        settingsOpen = !settingsOpen;
        if (audioEngine) audioEngine->playUiClick();
        if (settingsOpen) {
            appearanceOpen = false;
            controlsOpen = false;
            listeningAction.reset();
        }
    }

    void toggleAppearance() {
        if (screen != ClientScreen::IN_WORLD || !appearanceCatalog.has_value()) return;
        appearanceOpen = !appearanceOpen;
        if (audioEngine) audioEngine->playUiClick();
        if (appearanceOpen) settingsOpen = false;
    }

    void toggleWorldMap() {
        if (screen != ClientScreen::IN_WORLD) return;
        worldMapOpen = !worldMapOpen;
        if (audioEngine) audioEngine->playUiClick();
        if (worldMapOpen && online && ws.isConnected()) {
            ws.sendText(protocol::encodeClientJson(protocol::RequestWorldMapPacket{}));
        }
    }

    void toggleSocial() {
        if (screen != ClientScreen::IN_WORLD) return;
        socialOpen = !socialOpen;
        if (audioEngine) audioEngine->playUiClick();
        if (socialOpen && online && ws.isConnected()) {
            ws.sendText(protocol::encodeClientJson(protocol::GuildActionPacket{"REFRESH", "", ""}));
            ws.sendText(protocol::encodeClientJson(protocol::FriendActionPacket{"REFRESH", ""}));
            ws.sendText(protocol::encodeClientJson(protocol::IgnoreActionPacket{"REFRESH", ""}));
            ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{"REFRESH", ""}));
        }
    }

    std::string selectedTargetPlayerName() const {
        if (selectedTargetId.empty() || selectedTargetId == worldState.localCharacterId) return "";
        auto it = worldState.players.find(selectedTargetId);
        return it == worldState.players.end() ? "" : it->second.name;
    }

    std::string resolveNpcName(const std::string& rawName, int npcId) const {
        if (!rawName.empty()) return i18n::localizer().localizeContent(rawName);
        if (auto it = npcCatalog.find(npcId); it != npcCatalog.end() && !it->second.name.empty()) {
            return it->second.name;
        }
        return trf("NPC #{npcId}", {{"npcId", std::to_string(npcId)}});
    }

    int resolveNpcSprite(int rawSpriteId, int npcId) const {
        if (rawSpriteId > 0) return rawSpriteId;
        if (auto it = npcCatalog.find(npcId); it != npcCatalog.end() && it->second.spriteId > 0) {
            return it->second.spriteId;
        }
        return 1;
    }

    /** The ground light an NPC's definition asks for (`aura`), or none. */
    render::AuraStyle npcAura(int npcId) const {
        const auto it = npcCatalog.find(npcId);
        if (it == npcCatalog.end() || it->second.aura.style.empty()) return {};
        const auto& a = it->second.aura;
        return render::auraStyleFrom(a.style, a.colorHex, a.radiusPixels, a.rings, a.glyphsPerRing, a.turnMillis);
    }

    void toggleMarket() {
        if (screen != ClientScreen::IN_WORLD) return;
        marketOpen = !marketOpen;
        marketScrollOffset = 0;
        if (marketOpen && online && ws.isConnected()) {
            ws.sendText(protocol::encodeClientJson(protocol::MarketActionPacket{"BROWSE", "", -1, 1, 0}));
        }
    }

    void requestTradeWithTarget() {
        if (screen != ClientScreen::IN_WORLD || !online || !ws.isConnected()) return;
        const std::string targetName = selectedTargetPlayerName();
        if (!targetName.empty()) {
            ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"REQUEST", targetName, 0, 1}));
        }
    }

    void setCatalog(world::ContentCatalog catalog) {
        // The editors read contentCatalog as sent; only the copies the game shows are translated.
        contentCatalog = catalog;
        i18n::localizeCatalog(catalog);
        itemCatalog = std::move(catalog.items);
        shopCatalog = std::move(catalog.shops);
        spellCatalog = std::move(catalog.spells);
        questCatalog = std::move(catalog.quests);
        recipeCatalog = std::move(catalog.recipes);
        resourceCatalog = std::move(catalog.resources);
        animationCatalog = std::move(catalog.animations);
        actionSkillCatalog = std::move(catalog.actionSkills);
        weaponSetCatalog = std::move(catalog.weaponSets);
        npcCatalog = std::move(catalog.npcs);
        std::tie(currencyItemId, currencyName) = world::resolveCurrencyItem(itemCatalog);
    }

    void setGame(world::GameMetadata metadata) {
        const bool gameChanged = (game.id != metadata.id);
        rawGame = metadata;
        i18n::localizeGameMetadata(metadata);
        game = std::move(metadata);
        if (game.cameraLock) {
            cameraTilt = game.defaultCameraTilt;
            cameraYawRad = game.defaultCameraYawRad;
            cameraYawTargetRad = game.defaultCameraYawRad;
            cameraTiltDragging = false;
            cameraYawCustomized = false;
        } else {
            if (!cameraTiltChosen) cameraTilt = game.defaultCameraTilt;
            if (gameChanged || !cameraYawCustomized) {
                cameraYawRad = game.defaultCameraYawRad;
                cameraYawTargetRad = game.defaultCameraYawRad;
                cameraYawCustomized = false;
            }
        }
        if (game.appearance.has_value()) {
            appearanceCatalog = game.appearance;
            choice = appearanceCatalog->normalize(choice);
            localBaseLayers = appearanceCatalog->resolveBaseLayers(choice);
        }
        clearPreview();
        if (window) SDL_SetWindowTitle(window, ("Morgana Realms C++ (SDL3) - " + game.name).c_str());
    }

    /** Forgets the game on screen, so nothing from a local folder or an earlier server is shown for the next one. */
    void clearGameContent() {
        assetSync.cancel();
        fetcher.cancel();
        activeManifest.clear();
        library.useServer();
        reloadArt();
        setGame(world::parseGameMetadata(nlohmann::json::object()));
        rawGameDefinition = nlohmann::json::object();
        objectSprites.load(rawGameDefinition);
        setCatalog({});
        appearanceCatalog.reset();
        localBaseLayers.clear();
        mapCache.clear();
        map = {};
        clearMinimap();
        cameraYawCustomized = false;
    }

    /** Offline viewing only: the game folder on disk, if there is one. Online, everything comes from the server. */
    bool loadLocalContent(int mapId) {
        library.useLocal(gameDir);
        reloadArt();
        try {
            rawGameDefinition = world::loadRawJsonFile(gameDir + "/game.json");
            objectSprites.load(rawGameDefinition);
            setGame(world::parseGameMetadata(rawGameDefinition));
            setCatalog(world::loadContentCatalog(gameDir));
            map = world::loadMapDefinition(formatMapPath(gameDir, mapId > 0 ? mapId : world::findFirstMapId(gameDir)));
        } catch (const std::exception& ex) {
            std::cerr << "[game] no local game to view offline: " << ex.what() << "\n";
            return false;
        }
        localTileX = camTileX = static_cast<float>(std::max(1, map.width)) * 0.5f;
        localTileY = camTileY = static_cast<float>(std::max(1, map.height)) * 0.5f;
        predPx = localTileX * static_cast<float>(std::max(1, map.tileSize));
        predPy = localTileY * static_cast<float>(std::max(1, map.tileSize));
        return true;
    }

    bool musicOverrideActive = false;
    std::string musicOverrideTrack;
    bool ambientOverrideActive = false;
    std::string ambientOverrideTrack;
    int lastAudioRegionTileX = -999;
    int lastAudioRegionTileY = -999;

    /** Picks the active BGM track id: event/script override -> enclosing MapRegion -> map default. */
    std::string resolveActiveMusicTrack() const {
        if (musicOverrideActive) return musicOverrideTrack;
        const int tx = static_cast<int>(std::floor(localTileX));
        const int ty = static_cast<int>(std::floor(localTileY));
        for (auto it = map.regions.rbegin(); it != map.regions.rend(); ++it) {
            if (!it->bgmTrackId.empty() && it->contains(tx, ty)) return it->bgmTrackId;
        }
        return map.bgmTrackId;
    }

    /** Picks the looping ambient track id: event/script override -> enclosing MapRegion -> map default -> weather fallback. */
    std::string resolveAmbientTrack() const {
        if (ambientOverrideActive) return ambientOverrideTrack;
        const int tx = static_cast<int>(std::floor(localTileX));
        const int ty = static_cast<int>(std::floor(localTileY));
        for (auto it = map.regions.rbegin(); it != map.regions.rend(); ++it) {
            if (!it->ambientTrackId.empty() && it->contains(tx, ty)) return it->ambientTrackId;
        }
        if (!map.ambientTrackId.empty()) return map.ambientTrackId;
        if (!map.indoors) {
            if (map.weather == "STORM") {
                if (audioEngine && audioEngine->hasAsset("sounds/storm.ogg")) return "storm";
                return "rain";
            }
            if (map.weather == "RAIN") return "rain";
        }
        return "";
    }

    void syncRegionAudio(float fadeSec = 1.2f) {
        if (!audioEngine) return;
        const std::string wantBgm = resolveActiveMusicTrack();
        if (wantBgm != audioEngine->currentMusicTrackId()) {
            audioEngine->playMusic(wantBgm, fadeSec);
        }
        const std::string wantAmb = resolveAmbientTrack();
        if (wantAmb != audioEngine->currentAmbientTrackId()) {
            audioEngine->playAmbient(wantAmb, fadeSec);
        }
    }

    void spawnGrassRustleFx(float tileX, float tileY, const world::MapCell& cell) {
        if (audioEngine) {
            audioEngine->playGrassRustle(cell.tallGrassSoundId);
        }
        if (reducedMotion || worldState.particles.size() >= 240) return;
        auto parseRgb = [](const std::string& hex, Uint8& r, Uint8& g, Uint8& b) {
            const std::size_t s = (!hex.empty() && hex[0] == '#') ? 1 : 0;
            if (hex.size() - s < 6) return;
            auto nib = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
                if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
                return 0;
            };
            r = static_cast<Uint8>((nib(hex[s]) << 4) | nib(hex[s + 1]));
            g = static_cast<Uint8>((nib(hex[s + 2]) << 4) | nib(hex[s + 3]));
            b = static_cast<Uint8>((nib(hex[s + 4]) << 4) | nib(hex[s + 5]));
        };
        Uint8 br = 62, bg = 142, bb = 65;
        Uint8 tr = 116, tg = 195, tb = 101;
        parseRgb(cell.tallGrassColorHex, br, bg, bb);
        parseRgb(cell.tallGrassTipColorHex, tr, tg, tb);
        for (int i = 0; i < 4 && worldState.particles.size() < 240; ++i) {
            const bool tip = (i & 1) != 0;
            state::ParticleEntry leaf;
            leaf.tileX = tileX + ((rng() % 9) - 4) * 0.06f;
            leaf.tileY = tileY + 0.08f + ((rng() % 5) - 2) * 0.04f;
            leaf.vx = ((rng() % 11) - 5) * 0.14f;
            leaf.vy = -0.35f - (rng() % 5) * 0.09f;
            leaf.size = 2.8f + (rng() % 2) * 0.9f;
            leaf.r = tip ? tr : br;
            leaf.g = tip ? tg : bg;
            leaf.b = tip ? tb : bb;
            leaf.durationSec = 0.42f + (rng() % 3) * 0.06f;
            worldState.particles.push_back(leaf);
        }
    }

    void spawnWaterSplashFx(float tileX, float tileY, const world::MapCell& cell) {
        if (audioEngine) {
            audioEngine->playWaterSplash(cell.shallowWaterSoundId);
        }
        if (reducedMotion || worldState.particles.size() >= 240) return;
        auto parseRgb = [](const std::string& hex, Uint8& r, Uint8& g, Uint8& b) {
            const std::size_t s = (!hex.empty() && hex[0] == '#') ? 1 : 0;
            if (hex.size() - s < 6) return;
            auto nib = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
                if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
                return 0;
            };
            r = static_cast<Uint8>((nib(hex[s]) << 4) | nib(hex[s + 1]));
            g = static_cast<Uint8>((nib(hex[s + 2]) << 4) | nib(hex[s + 3]));
            b = static_cast<Uint8>((nib(hex[s + 4]) << 4) | nib(hex[s + 5]));
        };
        Uint8 wr = 58, wg = 142, wb = 194;
        Uint8 fr = 188, fg = 232, fb = 255;
        parseRgb(cell.shallowWaterColorHex, wr, wg, wb);
        parseRgb(cell.shallowWaterFoamColorHex, fr, fg, fb);
        for (int i = 0; i < 5 && worldState.particles.size() < 240; ++i) {
            const bool foam = (i & 1) == 0;
            state::ParticleEntry drop;
            drop.tileX = tileX + ((rng() % 7) - 3) * 0.05f;
            drop.tileY = tileY + 0.14f + ((rng() % 3) - 1) * 0.03f;
            drop.vx = ((rng() % 11) - 5) * 0.16f;
            drop.vy = -0.45f - (rng() % 5) * 0.10f;
            drop.size = 2.4f + (rng() % 2) * 0.8f;
            drop.r = foam ? fr : wr;
            drop.g = foam ? fg : wg;
            drop.b = foam ? fb : wb;
            drop.durationSec = 0.34f + (rng() % 3) * 0.05f;
            worldState.particles.push_back(drop);
        }
    }

    /** Looks up the first matching surface tag on the GROUND tile under ([tx], [ty]). */
    std::string surfaceTagAt(int tx, int ty) const {
        const auto* cell = map.cellAt(tx, ty);
        if (!cell) return "";
        const auto& ground = cell->layers[static_cast<std::size_t>(world::MapLayer::GROUND)];
        if (!ground.has_value()) return "";
        const auto itFolder = contentCatalog.rawByFolder.find("tilesets");
        if (itFolder == contentCatalog.rawByFolder.end()) return "";
        const auto itTs = itFolder->second.find(ground->tilesetId);
        if (itTs == itFolder->second.end() || !itTs->second.contains("tiles") || !itTs->second["tiles"].is_array()) return "";
        for (const auto& t : itTs->second["tiles"]) {
            if (t.value("tileX", -1) != ground->srcTileX || t.value("tileY", -1) != ground->srcTileY) continue;
            if (!t.contains("tags") || !t["tags"].is_array() || t["tags"].empty()) break;
            for (const char* preferred : {"grass", "wood", "stone", "water", "snow", "soil", "sand", "dirt"}) {
                for (const auto& tag : t["tags"]) {
                    if (tag.is_string() && tag.get<std::string>() == preferred) return preferred;
                }
            }
            if (t["tags"][0].is_string()) return t["tags"][0].get<std::string>();
        }
        return "";
    }

    /** Draws and plays from the files the library now names. */
    void reloadArt() {
        reloadGameLanguages();
        if (assets) assets->clear();
        if (mapRenderer) mapRenderer->clearArtCache();
        clearPreview();
        if (audioEngine) {
            audioEngine->reset();
            syncRegionAudio(0.4f);
        }
    }

    /** Switches to the server's manifest and queues whatever the cache does not hold yet. */
    void useServerArt(const nlohmann::json& manifest, const std::string& baseUrl, bool batching) {
        auto entries = assets::parseManifest(manifest);
        if (entries.empty() || baseUrl.empty() || entries == activeManifest) return;
        activeManifest = std::move(entries);
        library.setManifest(activeManifest);
        fetcher.cancel();
        assetSync.start(library, activeManifest, assets::resolveAssetBaseUrl(baseUrl, connectHost, connectPort, connectTls), batching);
        std::cout << "[assets] " << activeManifest.size() << " files in the manifest, " << assetSync.totalFiles() << " to download\n";
        reloadArt();
    }

    /** Moves the downloads along; called every frame. */
    void pumpAssets() {
        if (!assetSync.busy()) return;
#ifdef __EMSCRIPTEN__
        // The cache is read from IndexedDB at start; wait for it so cached files are not fetched again.
        if (!EM_ASM_INT({ return Module.morganaCacheReady ? 1 : 0; })) return;
#endif
        bool ok = false;
        std::string body;
        if (fetcher.poll(ok, body)) {
            assetSync.deliver(library, ok, body);
            if (!assetSync.busy()) {
                std::cout << "[assets] downloaded " << assetSync.doneFiles() << " files (" << assetSync.doneBytes() / 1024
                          << " KB), " << assetSync.failedFiles() << " failed\n";
                persistCache();
                reloadArt();
            }
        }
        if (!fetcher.busy()) {
            if (const auto url = assetSync.nextUrl()) fetcher.get(*url);
        }
    }

    void persistCache() {
#ifdef __EMSCRIPTEN__
        EM_ASM({ FS.syncfs(false, function(error) { if (error) console.warn('[assets] cache not saved', error); }); });
#endif
    }

    /** An art file changed on the running server (an F1 upload or an edit on its disk). */
    void applyArtUpdate(const protocol::GameArtUpdatedPacket& update) {
        auto entries = assets::parseManifest(update.manifest);
        if (entries.empty()) return;
        const auto bytes = assets::decodeBase64(update.dataBase64);
        for (const auto& entry : entries) {
            if (entry.path == update.path && bytes) library.store(entry, *bytes);
        }
        activeManifest = std::move(entries);
        library.setManifest(activeManifest);
        persistCache();
        reloadArt();
    }

    /** Download progress: the whole window in the world, a line at the bottom on other screens. */
    void drawAssetProgress() {
        if (!online || !assetSync.busy()) return;
        int w = 0, h = 0;
        SDL_GetCurrentRenderOutputSize(renderer, &w, &h);
        SDL_SetRenderScale(renderer, 1.0f, 1.0f);
        const bool cover = screen == ClientScreen::IN_WORLD;
        if (cover) {
            SDL_SetRenderDrawColor(renderer, 16, 20, 30, 255);
            SDL_RenderClear(renderer);
        }
        const float barW = std::min(360.0f, static_cast<float>(w) - 32.0f);
        const float x = (static_cast<float>(w) - barW) * 0.5f;
        const float y = cover ? static_cast<float>(h) * 0.5f : static_cast<float>(h) - 28.0f;
        const float part = assetSync.totalFiles() > 0
            ? static_cast<float>(assetSync.doneFiles() + assetSync.failedFiles()) / static_cast<float>(assetSync.totalFiles())
            : 0.0f;
        const SDL_FRect track{x, y, barW, 8.0f};
        const SDL_FRect fill{x, y, barW * std::clamp(part, 0.0f, 1.0f), 8.0f};
        SDL_SetRenderDrawColor(renderer, 40, 52, 78, 255);
        SDL_RenderFillRect(renderer, &track);
        SDL_SetRenderDrawColor(renderer, 90, 170, 110, 255);
        SDL_RenderFillRect(renderer, &fill);
        SDL_SetRenderDrawColor(renderer, 230, 238, 252, 255);
        drawScaledDebugText(renderer, x, y - 16.0f, 1.0f,
            trf("Downloading game art {doneFiles} / {totalFiles}", {{"doneFiles", std::to_string(assetSync.doneFiles())}, {"totalFiles", std::to_string(assetSync.totalFiles())}}));
    }

    /** Takes the game, its content and its maps from the server's packets. */
    void applyContent(const protocol::ServerPacket& pkt) {
        const auto keepMap = [this](const nlohmann::json& sent) {
            try {
                mapCache.put(world::parseMapDefinition(sent));
            } catch (const std::exception& ex) {
                std::cerr << "[map] " << ex.what() << "\n";
            }
        };
        if (const auto* list = std::get_if<protocol::CharacterListPacket>(&pkt)) {
            if (!list->gameName.empty()) game.name = list->gameName;
            if (list->sprites.is_object()) game.sprites = world::parseSpriteProfile(list->sprites);
            useServerArt(list->assetManifest, list->assetBaseUrl, list->assetBatch);
        } else if (const auto* auth = std::get_if<protocol::AuthResultPacket>(&pkt)) {
            if (!auth->success) return;
            // A new server session sends its maps again.
            mapCache.clear();
            map = {};
            clearMinimap();
            if (auth->gameDefinition.is_object()) {
                rawGameDefinition = auth->gameDefinition;
                objectSprites.load(rawGameDefinition);
                setGame(world::parseGameMetadata(auth->gameDefinition));
            }
            if (auth->catalog.is_object()) setCatalog(world::parseContentCatalog(auth->catalog));
            useServerArt(auth->assetManifest, auth->assetBaseUrl, auth->assetBatch);
            std::cout << "[content] " << game.name << ": " << itemCatalog.size() << " items, "
                      << npcCatalog.size() << " npcs, " << questCatalog.size() << " quests from the server\n";
        } else if (const auto* snapshot = std::get_if<protocol::MapStateSnapshotPacket>(&pkt)) {
            for (const auto& sent : snapshot->maps) keepMap(sent);
            serverTickEstimate.observe(snapshot->serverTick, SDL_GetTicks());
        } else if (const auto* updated = std::get_if<protocol::MapDefinitionUpdatedPacket>(&pkt)) {
            keepMap(updated->map);
        } else if (const auto* content = std::get_if<protocol::ContentCatalogUpdatedPacket>(&pkt)) {
            setCatalog(world::parseContentCatalog(content->catalog));
        } else if (const auto* art = std::get_if<protocol::GameArtUpdatedPacket>(&pkt)) {
            applyArtUpdate(*art);
        } else if (const auto* tiles = std::get_if<protocol::MapTilesChangedPacket>(&pkt)) {
            // The map on screen is patched through worldState.pendingTileChanges; this keeps the cached copy in step.
            mapCache.applyTileChanges(tiles->mapId, tiles->changes);
        }
    }

    /** Shows the cached copy of the map the player is on after a change of map or a newer revision; true on a move. */
    bool showActiveMap() {
        const auto* cached = mapCache.find(worldState.activeMapId);
        if (!cached || (cached->id == map.id && cached->revision == map.revision)) return false;
        const bool moved = cached->id != map.id;
        map = *cached;
        if (!moved) invalidateMinimapFor(map.id);
        if (moved && mapTransitionPending) {
            mapTransitionPending = false;
            mapTransitionStartMs = SDL_GetTicks();
        }
        if (moved) {
            std::cout << "[map] " << map.id << " " << map.name << " " << map.width << "x" << map.height << " from the server\n";
            musicOverrideActive = false;
            musicOverrideTrack.clear();
            ambientOverrideActive = false;
            ambientOverrideTrack.clear();
            lastAudioRegionTileX = -999;
            lastAudioRegionTileY = -999;
            syncRegionAudio(1.2f);
        }
        return moved;
    }

    void resetSessionUi() {
        autoGathering = false;
        chatOpen = false;
        chatExpanded = false;
        chatScrollOffset = 0;
        chatDraft.clear();
        inventoryOpen = false;
        characterOpen = false;
        questsOpen = false;
        settingsOpen = false;
        appearanceOpen = false;
        worldMapOpen = false;
        socialOpen = false;
        marketOpen = false;
        skillsOpen = false;
        selectedInvSlot = -1;
        hoveredInvSlot = -1;
        invPage = 0;
        selectedBankSlot = -1;
        selectedGuildBankSlot = -1;
        selectedEquipSlot.clear();
        selectedTargetId.clear();
        controllerMenuOpen = false;
        focusedMenuRow = 0;
        quickChatOpen = false;
        quickChatTab = 0;
        focusedShopRow = 0;
        focusedCraftRow = 0;
        focusedQuestIdx = 0;
        focusedSkillIdx = 0;
        focusedCharIdx = 0;
        focusedAppearanceRow = 0;
        focusedSocialItem = 0;
        focusedMarketRow = -1;
        focusedTradeBtn = 0;
        focusedStallItem = 0;
        focusedCreateRow = 0;
        deleteCharConfirmUntilMs = 0;
        menuNavDirX = 0;
        menuNavDirY = 0;
        menuNavNextRepeatMs = 0;
        unackedMoves.clear();
        watchdog.reset();
    }

    void logout() {
        ws.disconnect();
        resumeToken.clear();
        sessionResumable = false;
        online = false;
        charSyncedOnce = false;
        worldState = state::WorldState{};
        resetSessionUi();
        touchState.resetAll();
        touchDx = 0.0f;
        touchDy = 0.0f;
#ifdef __EMSCRIPTEN__
        screen = ClientScreen::AUTH_FAILED;
        statusBanner = tr("Signed out.");
        EM_ASM({ window.__morganaOnLogout?.(); });
#else
        screen = ClientScreen::LOGIN;
        loginFocus = 2;
        statusBanner = tr("Logged out.");
#endif
    }

    void connectOnline(const std::string& spec, bool useTls, const std::string& user, const std::string& pass) {
        ws.disconnect();
        resumeToken.clear();
        sessionResumable = false;
        charSyncedOnce = false;
        worldState = state::WorldState{};
        resetSessionUi();
        touchState.resetAll();
        touchDx = 0.0f;
        touchDy = 0.0f;
        clearGameContent();
        lastNotifiedScreen = ClientScreen::CONNECTING;
        username = user.empty() ? tr("Admin") : user;
        std::string host;
        int port = 7002;
        if (parseHostPort(spec, host, port) && ws.connect(host, port, useTls)) {
            online = true;
            connectHost = host;
            connectPort = port;
            connectTls = useTls;
            screen = ClientScreen::CONNECTING;
            statusBanner = trf("Authenticating as {username}...", {{"username", username}});
            authenticatingBanner = statusBanner;
            ws.sendText(protocol::encodeClientJson(protocol::AuthenticatePacket{username, pass.empty() ? "password" : pass}));
        } else {
            online = true;
            screen = ClientScreen::AUTH_FAILED;
            statusBanner = trf("Failed to connect to {spec}: {lastError}", {{"spec", spec}, {"lastError", ws.lastError()}});
        }
    }

    void startOffline() {
        ws.disconnect();
        resumeToken.clear();
        sessionResumable = false;
        online = false;
        charSyncedOnce = false;
        worldState = state::WorldState{};
        resetSessionUi();
        touchState.resetAll();
        touchDx = 0.0f;
        touchDy = 0.0f;
        clearGameContent();
        loadLocalContent(0);
        screen = ClientScreen::IN_WORLD;
        statusBanner.clear();
    }

    void toggleCrafting() {
        if (screen != ClientScreen::IN_WORLD) return;
        if (worldState.activeCraftingStation.empty()) {
            worldState.activeCraftingStation = "ANYWHERE";
            craftScrollOffset = 0;
        } else {
            worldState.activeCraftingStation.clear();
        }
    }

    static core::GlyphFamily detectGamepadFamily(SDL_Gamepad* pad) {
        if (!pad) return core::GlyphFamily::XBOX;
        switch (SDL_GetGamepadType(pad)) {
            case SDL_GAMEPAD_TYPE_PS3:
            case SDL_GAMEPAD_TYPE_PS4:
            case SDL_GAMEPAD_TYPE_PS5:
                return core::GlyphFamily::PLAYSTATION;
            case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
            case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
            case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
            case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
                return core::GlyphFamily::NINTENDO;
            default:
                break;
        }
        if (const char* rawName = SDL_GetGamepadName(pad)) {
            std::string lower(rawName);
            for (char& ch : lower) {
                if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
            }
            if (lower.find("dualsense") != std::string::npos ||
                lower.find("dualshock") != std::string::npos ||
                lower.find("ps5") != std::string::npos ||
                lower.find("ps4") != std::string::npos ||
                lower.find("playstation") != std::string::npos ||
                lower.find("054c") != std::string::npos ||
                lower.find("wireless controller") != std::string::npos) {
                return core::GlyphFamily::PLAYSTATION;
            }
            if (lower.find("nintendo") != std::string::npos ||
                lower.find("switch") != std::string::npos ||
                lower.find("pro controller") != std::string::npos ||
                lower.find("joy-con") != std::string::npos ||
                lower.find("057e") != std::string::npos) {
                return core::GlyphFamily::NINTENDO;
            }
        }
        return core::GlyphFamily::XBOX;
    }

    void triggerRumble(Uint16 lowFreq, Uint16 highFreq, Uint32 durationMs) {
        if (gamepad && rumbleEnabled) {
            SDL_RumbleGamepad(gamepad, lowFreq, highFreq, durationMs);
        }
    }

    void cycleHostileTarget() {
        struct Cand { std::string id; float dist; };
        std::vector<Cand> cands;
        for (const auto& [nid, ne] : worldState.npcs) {
            if (!ne.alive || !isHostileNpc(ne)) continue;
            const float d = std::hypot(ne.visX - localTileX, ne.visY - localTileY);
            if (d <= 14.0f) cands.push_back(Cand{nid, d});
        }
        if (cands.empty()) {
            selectedTargetId.clear();
            lockOnCamEnabled = false;
            return;
        }
        std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) {
            if (std::abs(a.dist - b.dist) > 0.05f) return a.dist < b.dist;
            return a.id < b.id;
        });
        for (std::size_t i = 0; i < cands.size(); ++i) {
            if (cands[i].id == selectedTargetId) {
                if (i + 1 < cands.size()) {
                    selectedTargetId = cands[i + 1].id;
                } else {
                    // Cycled through all nearby enemies: unlock completely before wrapping around.
                    selectedTargetId.clear();
                    lockOnCamEnabled = false;
                }
                return;
            }
        }
        selectedTargetId = cands.front().id;
    }

    void triggerUnstuck() {
        closeActiveModal();
        controllerMenuOpen = false;
        touchState.menuOpen = false;
        if (online && ws.isConnected()) {
            ws.sendText(protocol::encodeClientJson(protocol::SendChatPacket{"MAP", "/unstuck"}));
        }
    }

    bool closeActiveModal() {
        if (worldState.activeDialogue.has_value()) { worldState.activeDialogue.reset(); return true; }
        if (worldState.offlineTrainingReport.has_value()) { worldState.offlineTrainingReport.reset(); return true; }
        if (worldState.activePicture.has_value()) { worldState.activePicture.reset(); return true; }
        if (worldState.tradeSession.has_value()) {
            if (online && ws.isConnected()) {
                ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"CANCEL", "", 0, 1}));
            }
            worldState.tradeSession.reset();
            return true;
        }
        if (worldState.activeShopId > 0) { worldState.activeShopId = 0; return true; }
        if (!worldState.activeCraftingStation.empty()) { worldState.activeCraftingStation.clear(); return true; }
        if (worldState.bankOpen) { worldState.bankOpen = false; return true; }
        if (worldState.guildBankOpen) { worldState.guildBankOpen = false; return true; }
        if (skillsOpen) { skillsOpen = false; return true; }
        if (questsOpen) { questsOpen = false; return true; }
        if (listeningAction.has_value()) { listeningAction.reset(); return true; }
        if (controlsOpen) { controlsOpen = false; return true; }
        if (settingsOpen) { settingsOpen = false; return true; }
        if (appearanceOpen) { appearanceOpen = false; return true; }
        if (worldMapOpen) { worldMapOpen = false; return true; }
        if (socialOpen) { socialOpen = false; return true; }
        if (marketOpen) { marketOpen = false; return true; }
        if (characterOpen) { characterOpen = false; return true; }
        if (inventoryOpen) { inventoryOpen = false; return true; }
        if (controllerMenuOpen) { controllerMenuOpen = false; return true; }
        if (quickChatOpen) { quickChatOpen = false; return true; }
        return false;
    }

    static constexpr const char* kQuickChatPresets[6] = {
        N_("Hello!"), N_("Thanks!"), N_("Follow me"), N_("Help!"), N_("Ready!"), N_("Wait a sec")
    };
    static constexpr const char* kPartyCmdLabels[6] = {
        N_("Heal!"), N_("Attack!"), N_("Revive!"), N_("Hold!"), N_("Escape!"), N_("Cycle Tactics")
    };
    static constexpr const char* kPartyCmdTexts[6] = {
        "/cmd heal", "/cmd attack", "/cmd revive", "/cmd hold", "/cmd escape", "/order next"
    };

    std::vector<ui::TouchMenuRow> buildControllerMenuRows() const {
        std::vector<ui::TouchMenuRow> rows;
        bool hasCustomTrade = false;
        const auto hudSt = customHudState();
        std::vector<int> menuHudIdx;
        if (!game.hud.empty()) {
            menuHudIdx = ui::menuButtons(game.hud, hudSt);
            for (int bi : menuHudIdx) {
                const auto& b = game.hud.buttons[static_cast<std::size_t>(bi)];
                if (b.id == "trades" || b.label == "Trade" || b.label == i18n::localizer().localizeContent("Trade")) hasCustomTrade = true;
            }
        }
        rows.push_back({"hdr_menu", tr("// MENU"), false, true, false, -1});
        rows.push_back({"bag", tr("Items"), true, false, false, -1});
        rows.push_back({"skills", tr("Skills"), true, false, false, -1});
        rows.push_back({"quests", tr("Quests"), true, false, false, -1});
        rows.push_back({"char", tr("Status"), true, false, false, -1});
        for (int bi : menuHudIdx) {
            const auto& b = game.hud.buttons[static_cast<std::size_t>(bi)];
            rows.push_back({"hud", b.label.empty() ? "?" : b.label, ui::conditionHolds(b.enableWhen, hudSt), false, false, bi});
        }
        rows.push_back({"cmds", tr("Party Commands"), true, false, false, -1});
        rows.push_back({"chat", tr("Quick Chat"), true, false, false, -1});
        if (!worldState.worldMapOverview.empty()) {
            rows.push_back({"map", tr("Map"), true, false, false, -1});
        }
        rows.push_back({"social", tr("Party & Social"), true, false, false, -1});
        if (!hasCustomTrade) {
            rows.push_back({"market", tr("Market"), true, false, false, -1});
        }
        rows.push_back({"hdr_sys", tr("// SYSTEM"), false, true, false, -1});
        rows.push_back({"zoom", tr("Zoom"), true, false, false, -1});
        const std::string glyphName = gamepadMapping.glyphOverride == 1 ? tr("Xbox")
            : gamepadMapping.glyphOverride == 2 ? "PS"
            : gamepadMapping.glyphOverride == 3 ? tr("Switch") : tr("Auto");
        rows.push_back({"glyphs", std::string(tr("Prompts: ")) + glyphName, true, false, false, -1});
        rows.push_back({"hints", std::string(tr("Control Hints: ")) + (gamepadCheatSheetOpen ? tr("On") : tr("Off")), true, false, false, -1});
        rows.push_back({"settings", tr("Settings"), true, false, false, -1});
        rows.push_back({"controls", tr("Controller"), true, false, false, -1});
#ifdef __EMSCRIPTEN__
        rows.push_back({"fullscreen", tr("Fullscreen"), true, false, false, -1});
#endif
        rows.push_back({"mute", (audioEngine && audioEngine->isMuted()) ? tr("Unmute") : tr("Mute"), true, false, false, -1});
        rows.push_back({"unstuck", tr("Unstuck"), true, false, false, -1});
        rows.push_back({"logout", tr("Log Out"), true, false, true, -1});
        return rows;
    }

    void activateControllerMenuRow(const ui::TouchMenuRow& row) {
        if (row.isHeader || !row.enabled) return;
        const bool keepOpen = (row.id == "zoom" || row.id == "mute" || row.id == "glyphs" || row.id == "hints");
        if (!keepOpen) controllerMenuOpen = false;
        if (row.id == "bag") toggleInventory();
        else if (row.id == "skills") toggleSkills();
        else if (row.id == "quests") toggleQuests();
        else if (row.id == "char") toggleCharacter();
        else if (row.id == "hud") runHudButton(row.hudButtonIndex);
        else if (row.id == "cmds") { quickChatOpen = true; quickChatTab = 0; quickChatIdx = 0; }
        else if (row.id == "chat") { quickChatOpen = true; quickChatTab = 1; quickChatIdx = 0; }
        else if (row.id == "map") toggleWorldMap();
        else if (row.id == "social") toggleSocial();
        else if (row.id == "market") toggleMarket();
        else if (row.id == "zoom") { zoomSetting = core::WorldZoom::nextSetting(zoomSetting); savePersistedSettings(); }
        else if (row.id == "glyphs") {
            gamepadMapping.glyphOverride = (gamepadMapping.glyphOverride + 1) % 4;
            savePersistedSettings();
        }
        else if (row.id == "hints") {
            gamepadCheatSheetOpen = !gamepadCheatSheetOpen;
        }
#ifdef __EMSCRIPTEN__
        else if (row.id == "fullscreen") {
            EM_ASM({ document.getElementById('fs-btn')?.click(); });
        }
#endif
        else if (row.id == "settings") toggleSettings();
        else if (row.id == "controls") { controlsOpen = true; listeningAction.reset(); focusedControlRow = 0; }
        else if (row.id == "mute") toggleMute();
        else if (row.id == "unstuck") triggerUnstuck();
        else if (row.id == "logout") logout();
    }

    // ---- Language ---------------------------------------------------------------------------------------------
    /** The player's choice ("" = follow the system), persisted with the other settings. */
    std::string languageSetting;
    /** The game's labels as sent, before translation (setGame translates a copy into [game]). */
    world::GameMetadata rawGame;
    /** The engine font the client started with; always in the font chain. */
    std::string engineFontPath;
    /** Where the engine's language files were found (`client-cpp/assets/lang`, `engine_assets/lang`, ...). */
    std::string engineLangDir;

    static std::string systemLanguage() {
        int count = 0;
        SDL_Locale** locales = SDL_GetPreferredLocales(&count);
        std::string tag;
        if (locales && count > 0 && locales[0] && locales[0]->language) {
            tag = locales[0]->language;
            if (locales[0]->country && *locales[0]->country) tag += std::string("-") + locales[0]->country;
        }
        if (locales) SDL_free(locales);
        return tag;
    }

    std::string effectiveLanguage() const { return languageSetting.empty() ? systemLanguage() : languageSetting; }

    std::string currentLanguageName() const {
        auto& loc = i18n::localizer();
        const std::string active = loc.language().empty() ? "en" : loc.language();
        std::string name = active;
        for (const auto& l : loc.availableLanguages()) if (l.tag == active) name = l.name;
        if (languageSetting.empty()) return name + " (" + tr("System") + ")";
        return name;
    }

    static std::optional<std::string> readTextFile(const std::string& path) {
        std::size_t size = 0;
        void* raw = SDL_LoadFile(path.c_str(), &size);
        if (!raw) return std::nullopt;
        std::string text(static_cast<const char*>(raw), size);
        SDL_free(raw);
        return text;
    }

    /** Reads the engine's language files once, from the first folder that exists. */
    void loadEngineLanguages() {
        std::vector<std::string> dirs;
        if (const char* base = SDL_GetBasePath()) {
            dirs.push_back(std::string(base) + "assets/lang");
            dirs.push_back(std::string(base) + "engine_assets/lang");
            dirs.push_back(std::string(base) + "../assets/lang");
        }
        for (const char* d : {"/engine_assets/lang", "engine_assets/lang", "assets/lang", "../assets/lang", "client-cpp/assets/lang"}) dirs.emplace_back(d);
        for (const auto& dir : dirs) {
            std::error_code ec;
            if (!std::filesystem::is_directory(dir, ec)) continue;
            int loaded = 0;
            for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
                const auto path = entry.path();
                if (path.extension() != ".json" || path.stem() == "template") continue;
                const auto text = readTextFile(path.string());
                if (!text) continue;
                try {
                    i18n::localizer().addEngineCatalog(i18n::Catalog::parseText(*text));
                    ++loaded;
                } catch (const std::exception& ex) {
                    clientLog.warn("Language file " + path.string() + ": " + ex.what());
                }
            }
            engineLangDir = dir;
            clientLog.info("Loaded " + std::to_string(loaded) + " engine language file(s) from " + dir);
            break;
        }
    }

    /** The game's own `assets/lang/<tag>.json` files: from its folder offline, from the server's manifest online. */
    void reloadGameLanguages() {
        auto& loc = i18n::localizer();
        loc.clearGameCatalogs();
        std::vector<std::string> paths;
        if (!activeManifest.empty()) {
            for (const auto& e : activeManifest) {
                if (e.path.rfind("lang/", 0) == 0 && e.path != "lang/template.json" && e.path.size() > 10 && e.path.substr(e.path.size() - 5) == ".json") {
                    const std::string file = library.resolve(e.path);
                    if (!file.empty()) paths.push_back(file);
                }
            }
        } else if (!online && !gameDir.empty()) {
            std::error_code ec;
            const std::filesystem::path dir = std::filesystem::path(gameDir) / "assets" / "lang";
            if (std::filesystem::is_directory(dir, ec)) {
                for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
                    if (entry.path().extension() == ".json" && entry.path().stem() != "template") paths.push_back(entry.path().string());
                }
            }
        }
        std::sort(paths.begin(), paths.end());
        for (const auto& path : paths) {
            const auto text = readTextFile(path);
            if (!text) continue;
            try {
                loc.addGameCatalog(i18n::Catalog::parseText(*text));
            } catch (const std::exception& ex) {
                clientLog.warn("Game language file " + path + ": " + ex.what());
            }
        }
        applyLanguage(true);
    }

    /** System fonts that cover other scripts, most fitting for [lang] first. Opened only when a glyph needs one. */
    static std::vector<std::string> systemFallbackFonts(const std::string& lang) {
        std::vector<std::string> cjkJa, cjkZh, cjkKo, other;
#if defined(_WIN32)
        const std::string w = "C:/Windows/Fonts/";
        cjkJa = {w + "YuGothM.ttc", w + "meiryo.ttc", w + "msgothic.ttc"};
        cjkZh = {w + "msyh.ttc", w + "msjh.ttc", w + "simsun.ttc"};
        cjkKo = {w + "malgun.ttf", w + "gulim.ttc"};
        other = {w + "segoeui.ttf", w + "arial.ttf", w + "tahoma.ttf", w + "Nirmala.ttf", w + "seguisym.ttf"};
#elif defined(__ANDROID__)
        const std::string a = "/system/fonts/";
        cjkJa = {a + "NotoSansCJK-Regular.ttc"};
        cjkZh = {a + "NotoSansCJK-Regular.ttc", a + "NotoSansSC-Regular.otf"};
        cjkKo = {a + "NotoSansCJK-Regular.ttc"};
        other = {a + "Roboto-Regular.ttf", a + "NotoSans-Regular.ttf", a + "NotoNaskhArabic-Regular.ttf",
                 a + "NotoSansDevanagari-Regular.ttf", a + "NotoSansThai-Regular.ttf", a + "NotoSansHebrew-Regular.ttf"};
#elif defined(__APPLE__)
        cjkJa = {"/System/Library/Fonts/Hiragino Sans GB.ttc"};
        cjkZh = {"/System/Library/Fonts/PingFang.ttc", "/System/Library/Fonts/Hiragino Sans GB.ttc"};
        cjkKo = {"/System/Library/Fonts/AppleSDGothicNeo.ttc"};
        other = {"/System/Library/Fonts/Helvetica.ttc", "/System/Library/Fonts/Supplemental/Arial Unicode.ttf",
                 "/Library/Fonts/Arial Unicode.ttf"};
#elif !defined(__EMSCRIPTEN__)
        const std::vector<std::string> noto = {"/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
            "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc", "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc"};
        cjkJa = noto;
        cjkZh = noto;
        cjkKo = noto;
        other = {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf",
                 "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf", "/usr/share/fonts/noto/NotoSans-Regular.ttf",
                 "/usr/share/fonts/truetype/freefont/FreeSans.ttf"};
#endif
        const std::string primary = lang.substr(0, lang.find('-'));
        std::vector<std::string> out = other;
        auto addAll = [&](const std::vector<std::string>& v) {
            for (const auto& f : v) if (std::find(out.begin(), out.end(), f) == out.end()) out.push_back(f);
        };
        if (primary == "ja") { addAll(cjkJa); addAll(cjkZh); addAll(cjkKo); }
        else if (primary == "ko") { addAll(cjkKo); addAll(cjkJa); addAll(cjkZh); }
        else { addAll(cjkZh); addAll(cjkJa); addAll(cjkKo); }
        return out;
    }

    /** The font chain for the current language: its own fonts, the engine font, then system fonts on demand. */
    void rebuildFonts() {
        if (!uiFont || !renderer) return;
        std::vector<std::string> chain;
        for (const auto& f : i18n::localizer().fonts()) {
            // A game's language file names a font in its own assets ("fonts/NotoSansJP.ttf"); the engine's may too.
            const std::string resolved = library.resolve(f);
            if (!resolved.empty()) chain.push_back(resolved);
            if (!engineLangDir.empty()) chain.push_back(engineLangDir + "/../" + f);
            chain.push_back(f);
        }
        if (!engineFontPath.empty()) chain.push_back(engineFontPath);
        const auto fallbacks = systemFallbackFonts(i18n::localizer().language());
        if (!chain.empty() && uiFont->setFonts(renderer, chain, 13.0f)) {
            gUiFont = uiFont.get();
            for (const auto& f : fallbacks) uiFont->addLazyFallback(f);
        }
        editorUi.setFonts(chain, fallbacks, i18n::localizer().language());
    }

    /** Applies the chosen language: catalogs, fonts and every translated copy of the game's text. */
    void applyLanguage(bool force = false) {
        auto& loc = i18n::localizer();
        const auto before = loc.revision();
        loc.setLanguage(effectiveLanguage());
        if (!force && loc.revision() == before) return;
        rebuildFonts();
        // Translate again from the copies as sent.
        world::GameMetadata g = rawGame;
        i18n::localizeGameMetadata(g);
        game.name = g.name;
        game.attributes = g.attributes;
        game.vitals = g.vitals;
        game.equipmentSlots = g.equipmentSlots;
        game.equipmentPassives = g.equipmentPassives;
        game.hud = g.hud;
        if (g.appearance) appearanceCatalog = g.appearance;
        world::ContentCatalog c = contentCatalog;
        setCatalog(std::move(c));
    }

    /** Settings: the next language (the system's, then each available one). */
    void cycleLanguage() {
        const auto langs = i18n::localizer().availableLanguages();
        std::vector<std::string> order{""};
        for (const auto& l : langs) order.push_back(l.tag);
        auto it = std::find(order.begin(), order.end(), languageSetting);
        languageSetting = (it == order.end() || std::next(it) == order.end()) ? order.front() : *std::next(it);
        applyLanguage();
        savePersistedSettings();
    }

    void savePersistedSettings() const {
        core::ClientSettings s;
        if (audioEngine) {
            s.bgmVolume = audioEngine->bgmVolume();
            s.sfxVolume = audioEngine->sfxVolume();
            s.muted = audioEngine->isMuted();
        }
        s.minimapVisible = minimapVisible;
        s.zoomSetting = zoomSetting;
        s.ephemeralChat = ephemeralChat;
        s.autoLootEnabled = autoLootEnabled;
        s.autoGatherEnabled = autoGatherEnabled;
        s.autoPotionThresholdPercent = autoPotionThresholdPercent;
        s.screenShakeEnabled = screenShakeEnabled;
        s.cameraTilt = cameraTilt;
        s.cameraTiltChosen = cameraTiltChosen;
        s.rumbleEnabled = rumbleEnabled;
        s.tvSafeArea = tvSafeArea;
        s.colorblindPalette = colorblindPalette;
        s.crtOverlay = crtOverlay;
        s.reducedMotion = reducedMotion;
        s.highContrast = highContrast;
        s.soundCaptions = soundCaptions;
        s.language = languageSetting;
        s.uiScale = uiScale;
        s.lastServer = loginServer;
        s.lastUseTls = loginTls;
        s.lastUsername = loginUser;
        s.gamepadMapping = gamepadMapping;
        const std::string json = core::serializeClientSettings(s);
#ifdef __EMSCRIPTEN__
        EM_ASM({
            try { localStorage.setItem('morgana_settings_v1', UTF8ToString($0)); } catch (e) {}
        }, json.c_str());
#else
        if (char* pref = SDL_GetPrefPath("MorganaEngine", "Client")) {
            std::ofstream out(std::string(pref) + "morgana_settings.json", std::ios::binary);
            if (out) out << json;
            SDL_free(pref);
        }
#endif
    }

    void loadPersistedSettings() {
        std::string raw;
#ifdef __EMSCRIPTEN__
        if (char* ptr = reinterpret_cast<char*>(EM_ASM_PTR({
            try {
                var v = localStorage.getItem('morgana_settings_v1');
                return v ? stringToNewUTF8(v) : 0;
            } catch (e) { return 0; }
        }))) {
            raw = ptr;
            std::free(ptr);
        }
#else
        if (char* pref = SDL_GetPrefPath("MorganaEngine", "Client")) {
            std::ifstream in(std::string(pref) + "morgana_settings.json", std::ios::binary);
            if (in) {
                raw.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
            }
            SDL_free(pref);
        }
#endif
        if (raw.empty()) return;
        const auto s = core::parseClientSettings(raw);
        if (audioEngine) {
            audioEngine->setBgmVolume(s.bgmVolume);
            audioEngine->setSfxVolume(s.sfxVolume);
            audioEngine->setMuted(s.muted);
        }
        minimapVisible = s.minimapVisible;
        zoomSetting = s.zoomSetting;
        ephemeralChat = s.ephemeralChat;
        autoLootEnabled = s.autoLootEnabled;
        autoGatherEnabled = s.autoGatherEnabled;
        autoPotionThresholdPercent = s.autoPotionThresholdPercent;
        screenShakeEnabled = s.screenShakeEnabled;
        cameraTilt = s.cameraTilt;
        cameraTiltChosen = s.cameraTiltChosen;
        rumbleEnabled = s.rumbleEnabled;
        tvSafeArea = s.tvSafeArea;
        colorblindPalette = s.colorblindPalette;
        crtOverlay = s.crtOverlay;
        reducedMotion = s.reducedMotion;
        highContrast = s.highContrast;
        soundCaptions = s.soundCaptions;
        languageSetting = s.language;
        render::ui::setHighContrast(highContrast);
        uiScale = s.uiScale;
        gamepadMapping = s.gamepadMapping;
        if (!s.lastServer.empty()) loginServer = s.lastServer;
        loginTls = s.lastUseTls;
        if (!s.lastUsername.empty()) loginUser = s.lastUsername;
    }

    static std::string trimCopy(const std::string& v) {
        const std::size_t first = v.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return {};
        const std::size_t last = v.find_last_not_of(" \t\r\n");
        return v.substr(first, last - first + 1);
    }

    void submitLogin() {
        loginServer = trimCopy(loginServer);
        loginUser = trimCopy(loginUser);
        if (loginServer.empty()) {
            statusBanner = tr("Enter a server address (host:port).");
            loginFocus = 0;
            return;
        }
        if (loginUser.empty()) loginUser = tr("Admin");
        savePersistedSettings();
        connectOnline(loginServer, loginTls, loginUser, loginPass);
    }

    void saveEditedMapToServer() {
        if (!mapEditor.hasDraft() || !online || !ws.isConnected()) return;
        nlohmann::json pkt{
            {"pkt", "c_admin_save_map"},
            {"map", world::serializeMapDefinition(mapEditor.draft(), "pkt")}
        };
        ws.sendText(pkt.dump());
        mapEditor.markSaved();
        map = mapEditor.draft();
        clearMinimap();
        clientLog.info("Sent c_admin_save_map for map " + std::to_string(map.id));
    }

    void saveEditedMapLocal() {
        if (!mapEditor.hasDraft()) return;
        const std::string outPath = formatMapPath(gameDir, mapEditor.draft().id);
        std::ofstream out(outPath, std::ios::binary);
        if (out) {
            out << world::serializeMapDefinition(mapEditor.draft(), "_type").dump(2);
            mapEditor.markSaved();
            map = mapEditor.draft();
            clearMinimap();
            clientLog.info("Saved local map to " + outPath);
        }
    }

    void openOrCreateEventAtTile(int targetMapId, int tx, int ty) {
        if (targetMapId <= 0 || tx < 0 || ty < 0) return;
        int maxId = 0;
        for (const auto& [id, ev] : contentCatalog.events) {
            maxId = std::max(maxId, id);
            if (ev.value("mapId", 0) == targetMapId &&
                ev.value("tileX", -1) == tx &&
                ev.value("tileY", -1) == ty) {
                eventEditor.loadEvent(ev);
                editorUi.eventEditorUi().clearSelection();
                showEventEditor = true;
                return;
            }
        }
        eventEditor.createNewEvent(maxId + 1, targetMapId, tx, ty);
        editorUi.eventEditorUi().clearSelection();
        showEventEditor = true;
    }

    void createNewCommonEvent() {
        int maxId = 0;
        for (const auto& [id, ce] : contentCatalog.commonEvents) {
            maxId = std::max(maxId, id);
        }
        eventEditor.createNewCommonEvent(maxId + 1);
        editorUi.eventEditorUi().clearSelection();
        showEventEditor = true;
    }

    void saveEditedEventToServer() {
        if (!eventEditor.hasDraft() || !online || !ws.isConnected()) return;
        const auto pkt = eventEditor.buildSavePacket();
        ws.sendText(pkt.dump());
        const int id = eventEditor.draftId();
        if (id > 0) {
            if (eventEditor.isCommonEvent()) contentCatalog.commonEvents[id] = eventEditor.draft();
            else contentCatalog.events[id] = eventEditor.draft();
        }
        eventEditor.markSaved();
        clientLog.info(std::string("Sent ") + pkt.value("pkt", "") + " for id " + std::to_string(id));
    }

    void saveEditedEventLocal() {
        if (!eventEditor.hasDraft()) return;
        const int id = eventEditor.draftId();
        const std::string outPath = eventEditor.isCommonEvent()
            ? formatCommonEventPath(gameDir, id)
            : formatEventPath(gameDir, id);
        std::ofstream out(outPath, std::ios::binary);
        if (out) {
            out << eventEditor.toDiskJson().dump(4);
            if (id > 0) {
                if (eventEditor.isCommonEvent()) contentCatalog.commonEvents[id] = eventEditor.draft();
                else contentCatalog.events[id] = eventEditor.draft();
            }
            eventEditor.markSaved();
            clientLog.info("Saved local event to " + outPath);
        }
    }

    void testEditedEventOnServer() {
        if (!eventEditor.hasDraft() || !online || !ws.isConnected()) return;
        ws.sendText(eventEditor.buildTestPacket().dump());
        clientLog.info("Sent c_admin_test_event for id " + std::to_string(eventEditor.draftId()));
    }

    void selectContentRecord(editor::ContentKind kind, int id) {
        const auto& meta = editor::contentKindMeta(kind);
        if (kind == editor::ContentKind::GAME_RULES) {
            if (rawGameDefinition.is_object() && !rawGameDefinition.empty()) {
                contentEditor.load(kind, rawGameDefinition);
            } else {
                contentEditor.createNew(kind, 0);
            }
            return;
        }
        if (kind == editor::ContentKind::MODULES) {
            std::vector<std::string> disabled;
            if (rawGameDefinition.contains("disabledModules") && rawGameDefinition["disabledModules"].is_array()) {
                for (const auto& v : rawGameDefinition["disabledModules"]) {
                    if (v.is_string()) disabled.push_back(v.get<std::string>());
                }
            }
            contentEditor.loadModules(disabled);
            return;
        }
        auto mapIt = contentCatalog.rawByFolder.find(meta.folderKey);
        if (mapIt != contentCatalog.rawByFolder.end() && !mapIt->second.empty()) {
            if (id > 0) {
                auto recIt = mapIt->second.find(id);
                if (recIt != mapIt->second.end()) {
                    contentEditor.load(kind, recIt->second);
                    return;
                }
            } else {
                int minId = 0;
                for (const auto& [rid, _] : mapIt->second) {
                    if (minId == 0 || rid < minId) minId = rid;
                }
                if (minId > 0) {
                    contentEditor.load(kind, mapIt->second.at(minId));
                    return;
                }
            }
        }
        contentEditor.clear();
    }

    void createContentRecord(editor::ContentKind kind) {
        const auto& meta = editor::contentKindMeta(kind);
        if (meta.isSingleton) {
            selectContentRecord(kind, 0);
            return;
        }
        int maxId = 0;
        auto mapIt = contentCatalog.rawByFolder.find(meta.folderKey);
        if (mapIt != contentCatalog.rawByFolder.end()) {
            for (const auto& [id, _] : mapIt->second) maxId = std::max(maxId, id);
        }
        contentEditor.createNew(kind, maxId + 1);
    }

    void duplicateContentRecord() {
        if (!contentEditor.hasDraft()) return;
        const auto kind = contentEditor.kind();
        const auto& meta = editor::contentKindMeta(kind);
        if (meta.isSingleton) return;
        int maxId = 0;
        auto mapIt = contentCatalog.rawByFolder.find(meta.folderKey);
        if (mapIt != contentCatalog.rawByFolder.end()) {
            for (const auto& [id, _] : mapIt->second) maxId = std::max(maxId, id);
        }
        nlohmann::json copy = contentEditor.draft();
        copy["id"] = maxId + 1;
        if (copy.contains("name") && copy["name"].is_string()) {
            copy["name"] = trf("{copy} (Copy)", {{"copy", copy["name"].get<std::string>()}});
        }
        contentEditor.load(kind, copy);
    }

    void saveEditedContentToServer() {
        if (!contentEditor.hasDraft() || !online || !ws.isConnected()) return;
        const auto pkt = contentEditor.buildSavePacket();
        ws.sendText(pkt.dump());
        const auto kind = contentEditor.kind();
        const auto& meta = editor::contentKindMeta(kind);
        if (kind == editor::ContentKind::GAME_RULES) {
            rawGameDefinition = contentEditor.draft();
            objectSprites.load(rawGameDefinition);
        } else if (kind == editor::ContentKind::MODULES) {
            rawGameDefinition["disabledModules"] = contentEditor.draft().value("disabled", nlohmann::json::array());
        } else if (contentEditor.draftId() > 0) {
            contentCatalog.rawByFolder[meta.folderKey][contentEditor.draftId()] = contentEditor.draft();
        }
        contentEditor.markSaved();
        clientLog.info(std::string("Sent ") + pkt.value("pkt", "") + " for id " + std::to_string(contentEditor.draftId()));
    }

    void saveEditedContentLocal() {
        if (!contentEditor.hasDraft() || contentEditor.kind() == editor::ContentKind::MODULES) return;
        const std::string outPath = contentEditor.formatDiskPath(gameDir);
        if (outPath.empty()) return;
        std::ofstream out(outPath, std::ios::binary);
        if (out) {
            out << contentEditor.toDiskJson().dump(4);
            const auto kind = contentEditor.kind();
            const auto& meta = editor::contentKindMeta(kind);
            if (kind == editor::ContentKind::GAME_RULES) {
                rawGameDefinition = contentEditor.draft();
            objectSprites.load(rawGameDefinition);
            } else if (contentEditor.draftId() > 0) {
                contentCatalog.rawByFolder[meta.folderKey][contentEditor.draftId()] = contentEditor.draft();
            }
            contentEditor.markSaved();
            clientLog.info("Saved local content to " + outPath);
        }
    }

    bool toggleMute() {
        if (!audioEngine) return false;
        audioEngine->setMuted(!audioEngine->isMuted());
        savePersistedSettings();
        return audioEngine->isMuted();
    }

    static constexpr const char* kChatChannels[4] = {"MAP", "GLOBAL", "PARTY", "GUILD"};

    void sendChatMessage(const std::string& msg) {
        if (msg.empty() || !online || !ws.isConnected() || screen != ClientScreen::IN_WORLD) return;
        ws.sendText(protocol::encodeClientJson(protocol::SendChatPacket{kChatChannels[chatChannelIdx % 4], msg}));
    }

    struct QuickSlotInfo {
        std::string type;
        int targetId = 0;
        int iconId = 0;
        int count = -1;
        int cdSec = 0;
    };

    QuickSlotInfo resolveQuickSlot(int slotIndex, std::uint64_t nowMs) const {
        QuickSlotInfo out;
        if (slotIndex >= 0 && slotIndex < static_cast<int>(worldState.hotbar.size())) {
            const auto& hs = worldState.hotbar[static_cast<std::size_t>(slotIndex)];
            if (hs.targetId > 0) {
                out.type = hs.type;
                out.targetId = hs.targetId;
                if (hs.type == "ITEM") {
                    if (auto iit = itemCatalog.find(hs.targetId); iit != itemCatalog.end()) out.iconId = iit->second.iconId;
                    out.count = worldState.countItem(hs.targetId);
                } else if (hs.type == "SPELL") {
                    if (auto sit = spellCatalog.find(hs.targetId); sit != spellCatalog.end()) out.iconId = sit->second.iconId;
                    if (auto cdIt = worldState.spellCooldownUntilMs.find(hs.targetId);
                        cdIt != worldState.spellCooldownUntilMs.end() && cdIt->second > nowMs) {
                        out.cdSec = static_cast<int>((cdIt->second - nowMs + 999) / 1000);
                    }
                }
                return out;
            }
        }
        if (slotIndex != 0 && slotIndex != 1) return out;
        auto isHealConsumable = [](const world::ItemSummary& item) {
            std::string hay = item.name + " " + item.description;
            for (char& ch : hay) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            return hay.find("hp") != std::string::npos || hay.find("heal") != std::string::npos ||
                   hay.find("patch") != std::string::npos || hay.find("restore") != std::string::npos ||
                   hay.find("potion") != std::string::npos || hay.find("tonic") != std::string::npos ||
                   hay.find("elixir") != std::string::npos;
        };
        int slot0Id = 0;
        if (slotIndex == 1) {
            slot0Id = resolveQuickSlot(0, nowMs).targetId;
        }
        int fallbackId = 0;
        int fallbackIcon = 0;
        for (const auto& slOpt : worldState.inventorySlots) {
            if (!slOpt.has_value() || slOpt->itemId <= 0 || slOpt->amount <= 0) continue;
            auto iit = itemCatalog.find(slOpt->itemId);
            if (iit == itemCatalog.end() || iit->second.type != "CONSUMABLE") continue;
            if (slotIndex == 1 && slOpt->itemId == slot0Id) continue;
            if (slotIndex == 0 && isHealConsumable(iit->second)) {
                out.type = "ITEM";
                out.targetId = slOpt->itemId;
                out.iconId = iit->second.iconId;
                out.count = worldState.countItem(slOpt->itemId);
                return out;
            }
            if (fallbackId == 0) {
                fallbackId = slOpt->itemId;
                fallbackIcon = iit->second.iconId;
            }
        }
        if (fallbackId > 0) {
            out.type = "ITEM";
            out.targetId = fallbackId;
            out.iconId = fallbackIcon;
            out.count = worldState.countItem(fallbackId);
        }
        return out;
    }

    void activateHotbarSlot(int index, std::uint64_t nowMs) {
        if (screen != ClientScreen::IN_WORLD || !online || !ws.isConnected()) return;
        std::string hType;
        int hTarget = 0;
        if (index >= 0 && index < static_cast<int>(worldState.hotbar.size())) {
            hType = worldState.hotbar[static_cast<std::size_t>(index)].type;
            hTarget = worldState.hotbar[static_cast<std::size_t>(index)].targetId;
        }
        if (hTarget <= 0 && (index == 0 || index == 1)) {
            const auto q = resolveQuickSlot(index, nowMs);
            hType = q.type;
            hTarget = q.targetId;
        }
        if (hType == "ITEM" && hTarget > 0) {
            for (int i = 0; i < static_cast<int>(worldState.inventorySlots.size()); ++i) {
                const auto& slotOpt = worldState.inventorySlots[static_cast<std::size_t>(i)];
                if (slotOpt.has_value() && slotOpt->itemId == hTarget) {
                    ws.sendText(protocol::encodeClientJson(protocol::UseInventorySlotPacket{i}));
                    return;
                }
            }
        } else if (hType == "SPELL" && hTarget > 0) {
            const int tx = static_cast<int>(std::floor(localTileX + 0.5f));
            const int ty = static_cast<int>(std::floor(localTileY + 0.5f));
            ws.sendText(protocol::encodeClientJson(protocol::CastSpellPacket{hTarget, selectedTargetId, tx, ty}));
        }
    }

    /** Where the game's own HUD widgets were drawn this frame, for taps and clicks (`hud` in game.json). */
    std::vector<ui::HudPanelLayout> customHudLayout;
    /** Height the game's `unit_frame` HUD panels take under the status frame this frame (party frames and the quest tracker go below). */
    float hudUnitFrameExtra = 0.0f;

    ui::HudSourceState customHudState() const {
        ui::HudSourceState s;
        s.level = worldState.localLevel;
        s.xp = worldState.localXp;
        s.xpToNext = worldState.localXpToNext;
        s.points = worldState.unspentStatPoints;
        if (const auto* lp = worldState.localPlayer()) s.name = lp->name;
        s.map = map.name;
        s.combat = onCombatMap();
        s.position = std::to_string(static_cast<int>(std::floor(localTileX + 0.5f))) + ", " +
            std::to_string(static_cast<int>(std::floor(localTileY + 0.5f)));
        for (const auto& [id, v] : worldState.vitals) s.vitals[id] = ui::HudSourceState::Vital{v.cur, v.max};
        s.attributes = worldState.attributes;
        s.variables = worldState.variables;
        s.switches = worldState.switches;
        s.stringVariables = worldState.stringVariables;
        s.itemCount = [this](int itemId) {
            int n = 0;
            for (const auto& slot : worldState.inventorySlots) {
                if (slot.has_value() && slot->itemId == itemId) n += slot->amount;
            }
            return n;
        };
        if (game.clock.present && serverTickEstimate.known) {
            s.hasClock = true;
            s.clock = game.clock.at(serverTickEstimate.at(SDL_GetTicks()));
        }
        return s;
    }

    /**
     * How lit the scene is: a game with `clock.dayNight` lights outdoor maps from its clock (interiors stay lit); otherwise the
     * player's own Day / Night setting.
     */
    float sceneDaylight(std::uint64_t nowMs) const {
        if (online && game.clock.present && game.clock.def.dayNight && serverTickEstimate.known) {
            if (map.indoors) return 1.0f;
            return static_cast<float>(game.clock.at(serverTickEstimate.at(nowMs)).light) / 1000.0f;
        }
        return daylight;
    }

    /** Carries out a HUD button's `action` through the same paths the built-in controls use; the server stays in charge. */
    void runHudAction(const std::string& action, std::uint64_t nowMs) {
        if (screen != ClientScreen::IN_WORLD) return;
        const auto colon = action.find(':');
        const std::string kind = colon == std::string::npos ? action : action.substr(0, colon);
        const std::string arg = colon == std::string::npos ? "" : action.substr(colon + 1);
        auto toInt = [](const std::string& v) { try { return std::stoi(v); } catch (...) { return 0; } };
        if (kind == "command") {
            if (online && ws.isConnected() && !arg.empty()) {
                ws.sendText(protocol::encodeClientJson(protocol::SendChatPacket{"MAP", arg}));
            }
        } else if (kind == "input") {
            triggerActionToken(arg, nowMs);
        } else if (kind == "hotbar") {
            activateHotbarSlot(toInt(arg) - 1, nowMs);
        } else if (kind == "spell") {
            if (online && ws.isConnected() && toInt(arg) > 0) {
                const int tx = static_cast<int>(std::floor(localTileX + 0.5f));
                const int ty = static_cast<int>(std::floor(localTileY + 0.5f));
                ws.sendText(protocol::encodeClientJson(protocol::CastSpellPacket{toInt(arg), selectedTargetId, tx, ty}));
            }
        } else if (kind == "item") {
            const int itemId = toInt(arg);
            for (int i = 0; i < static_cast<int>(worldState.inventorySlots.size()); ++i) {
                const auto& slot = worldState.inventorySlots[static_cast<std::size_t>(i)];
                if (slot.has_value() && slot->itemId == itemId && online && ws.isConnected()) {
                    ws.sendText(protocol::encodeClientJson(protocol::UseInventorySlotPacket{i}));
                    break;
                }
            }
        } else if (kind == "do") {
            if (arg == "interact" || arg == "pickup") triggerInteract();
            else if (arg == "target") cycleHostileTarget();
            else if (arg == "attack") triggerActionToken("LMB", nowMs);
            else std::cerr << "[hud] action not supported yet: " << action << "\n";
        } else if (kind == "open") {
            if (arg == "inventory") toggleInventory();
            else if (arg == "character") toggleCharacter();
            else if (arg == "quests") toggleQuests();
            else if (arg == "settings" || arg == "controls") toggleSettings();
            else if (arg == "world_map" || arg == "minimap") toggleWorldMap();
            else if (arg == "crafting") toggleCrafting();
            else if (arg == "market") toggleMarket();
            else if (arg == "party" || arg == "guild" || arg == "friends") toggleSocial();
            else if (arg == "spells" || arg == "mastery") toggleSkills();
            else if (arg == "chat") { if (!onCombatMap()) { chatOpen = true; chatDraft.clear(); } }
            else std::cerr << "[hud] action not supported yet: " << action << "\n";
        }
    }

    bool handleChatTap(float mx, float my) {
        if (onCombatMap()) return false;
        if (lastChatBoxRect.w <= 0.0f || lastChatBoxRect.h <= 0.0f) return false;
        auto inR = [&](const SDL_FRect& r) {
            return r.w > 0.0f && r.h > 0.0f && mx >= r.x && mx <= r.x + r.w && my >= r.y && my <= r.y + r.h;
        };
        if (!inR(lastChatBoxRect)) return false;
        if (!chatExpanded) {
            if (!inR(chatExpandBtnRect)) return false;
            chatExpanded = true;
            chatScrollOffset = 0;
            return true;
        }
        if (inR(chatCloseBtnRect)) {
            chatExpanded = false;
            chatOpen = false;
            chatScrollOffset = 0;
            return true;
        }
        if (inR(chatUpBtnRect)) {
            const int maxLines = touchControlsVisible ? 8 : 12;
            const int maxOff = std::max(0, static_cast<int>(worldState.chatLog.size()) - maxLines);
            chatScrollOffset = std::min(maxOff, chatScrollOffset + 3);
            return true;
        }
        if (inR(chatDownBtnRect)) {
            chatScrollOffset = std::max(0, chatScrollOffset - 3);
            return true;
        }
#ifdef __EMSCRIPTEN__
        if (touchControlsVisible) {
            EM_ASM({ window.__morganaOpenMobileChat?.(); });
            return true;
        }
#endif
        chatOpen = true;
        return true;
    }

    /**
     * A tap or click at (x, y) on one of the game's own HUD buttons (or the interactive chat panel):
     * runs it and returns true, so the tap goes no further. Ignored while a dialogue, text box or plugin window has the screen.
     */
    bool tapCustomHud(float x, float y) {
        if (screen != ClientScreen::IN_WORLD || prevModalOpen || (worldState.activeShopId > 0) ||
            worldState.activeTextInput.has_value() || worldState.activePluginWindow.has_value() ||
            worldState.activeDialogue.has_value()) {
            return false;
        }
        for (const auto& pl : customHudLayout) {
            for (const auto& w : pl.widgets) {
                if (w.kind != ui::HudWidgetKind::BUTTON) continue;
                if (x < w.x || x > w.x + w.w || y < w.y || y > w.y + w.h) continue;
                if (w.enabled) runHudAction(game.hud.buttons[static_cast<std::size_t>(w.index)].action, SDL_GetTicks());
                return true;
            }
        }
        if (handleChatTap(x, y)) return true;
        return false;
    }

    /** A HUD button whose `key` matches this key press; runs it and returns true. */
    bool runHudKey(SDL_Keycode key, std::uint64_t nowMs) {
        if (game.hud.buttons.empty()) return false;
        const std::string pressed = SDL_GetKeyName(key);
        if (pressed.empty()) return false;
        const auto state = customHudState();
        for (const auto& b : game.hud.buttons) {
            if (b.key.empty() || ui::sdlKeyName(b.key) != pressed) continue;
            if (!ui::conditionHolds(b.showWhen, state)) continue;
            if (ui::conditionHolds(b.enableWhen, state)) runHudAction(b.action, nowMs);
            return true;
        }
        return false;
    }

    void chooseDialogue(int choiceIndex) {
        if (!worldState.activeDialogue.has_value()) return;
        const int eventId = worldState.activeDialogue->eventId;
        worldState.activeDialogue.reset();
        if (online && ws.isConnected()) {
            ws.sendText(protocol::encodeClientJson(protocol::SelectDialogueChoicePacket{eventId, choiceIndex}));
            watchdog.expectResponse(SDL_GetTicks(), tr("dialogue choice"));
        }
    }

    void tick() {
        const std::uint64_t nowMs = SDL_GetTicks();
        const float rawMs = static_cast<float>(nowMs - lastMs);
        if (rawMs > 0.0f && rawMs < 1000.0f) {
            lastFrameMs = rawMs;
            const float instFps = 1000.0f / rawMs;
            fpsSmoothed = fpsSmoothed * 0.9f + instFps * 0.1f;
        }
        const float dt = std::min(0.05f, rawMs / 1000.0f);
        lastMs = nowMs;

        if (online) pumpAssets();
        if (online && ws.isActive()) {
            if (ws.isConnected() && nowMs - lastPingSentMs >= 5000) {
                lastPingSentMs = nowMs;
                const auto pingJson = protocol::encodeClientJson(protocol::PingPacket{static_cast<long long>(nowMs)});
                recordPacket("->", pingJson);
                ws.sendText(pingJson);
                watchdog.onPingSent(nowMs);
            }

            inbox.clear();
            ws.pollMessages(inbox);
            for (const auto& raw : inbox) {
                recordPacket("<-", raw);
                try {
                    auto pkt = protocol::decodeServerJson(raw);
                    i18n::localizeServerPacket(pkt);
                    if (std::holds_alternative<protocol::AuthResultPacket>(pkt)) {
                        const auto& res = std::get<protocol::AuthResultPacket>(pkt);
                        if (!res.success) {
                            screen = ClientScreen::AUTH_FAILED;
                            statusBanner = res.message.empty() ? tr("Authentication failed.") : res.message;
                            std::cerr << "[auth] rejected: " << statusBanner << "\n";
                        } else {
                            std::cout << "[auth] ok: " << res.message << "\n";
                            if (!res.resumeToken.empty()) resumeToken = res.resumeToken;
                            reconnectAttempts = 0;
                            sessionResumable = true;
                            if (!res.characterId.empty()) {
                                statusBanner = tr("Loading world...");
                            }
                        }
                    } else if (std::holds_alternative<protocol::SessionEndedPacket>(pkt)) {
                        const auto& se = std::get<protocol::SessionEndedPacket>(pkt);
                        sessionResumable = se.resumable;
                        if (!se.resumable) {
                            resumeToken.clear();
                            screen = ClientScreen::AUTH_FAILED;
                            statusBanner = se.reason.empty() ? tr("Session ended.") : se.reason;
                        }
                    } else if (std::holds_alternative<protocol::CharacterListPacket>(pkt)) {
                        const auto& cl = std::get<protocol::CharacterListPacket>(pkt);
                        charList = cl;
                        if (cl.appearance.has_value()) {
                            appearanceCatalog = cl.appearance;
                            choice = appearanceCatalog->normalize(choice);
                            localBaseLayers = appearanceCatalog->resolveBaseLayers(choice);
                            clearPreview();
                        }
                        statusBanner = cl.message;
#ifdef __EMSCRIPTEN__
                        for (const auto& s : cl.characters) {
                            if (cachedCharLayers.find(s.id) != cachedCharLayers.end()) continue;
                            char* raw = reinterpret_cast<char*>(EM_ASM_PTR({
                                try {
                                    const k = 'morgana_char_layers_' + UTF8ToString($0);
                                    const v = localStorage.getItem(k);
                                    if (!v) return 0;
                                    const len = lengthBytesUTF8(v) + 1;
                                    const ptr = _malloc(len);
                                    stringToUTF8(v, ptr, len);
                                    return ptr;
                                } catch (e) { return 0; }
                            }, s.id.c_str()));
                            if (raw) {
                                try {
                                    const auto j = nlohmann::json::parse(raw);
                                    if (j.is_array()) {
                                        std::vector<protocol::PaperdollLayer> parsed;
                                        for (const auto& jl : j) {
                                            protocol::PaperdollLayer l;
                                            l.slot = static_cast<protocol::PaperdollSlot>(jl.value("slot", 0));
                                            l.spriteId = jl.value("spriteId", 0);
                                            if (jl.contains("tintHex") && jl["tintHex"].is_string()) {
                                                l.tintHex = jl["tintHex"].get<std::string>();
                                            }
                                            if (l.spriteId > 0) parsed.push_back(std::move(l));
                                        }
                                        if (!parsed.empty()) {
                                            cachedCharLayers[s.id] = std::move(parsed);
                                        }
                                    }
                                } catch (...) {}
                                std::free(raw);
                            }
                        }
#endif

                        const protocol::CharacterSlot* matchedPreferred = nullptr;
                        if (!preferredChar.empty()) {
                            for (const auto& s : cl.characters) {
                                if (s.name == preferredChar) {
                                    matchedPreferred = &s;
                                    break;
                                }
                            }
                        }

                        if (!matchedPreferred && !preferredChar.empty() && cl.characters.empty() && cl.message.empty() && !preferredCharCreateSent) {
                            // --char on an account with no characters (a developer or test login): make it, class 1.
                            preferredCharCreateSent = true;
                            ws.sendText(protocol::encodeClientJson(protocol::CreateCharacterPacket{preferredChar, 1, 0, std::nullopt}));
                            statusBanner = trf("Creating {preferredChar}...", {{"preferredChar", preferredChar}});
                        } else if (matchedPreferred) {
                            ws.sendText(protocol::encodeClientJson(protocol::ChooseCharacterPacket{matchedPreferred->id}));
                            statusBanner = trf("Entering world as {matchedPreferred}...", {{"matchedPreferred", matchedPreferred->name}});
                            screen = ClientScreen::CONNECTING;
                        } else {
                            // A refused create comes back as a fresh list with the reason in its message:
                            // stay on the form (keeping the name and look) so the player can fix it.
                            const bool wasCreating = creatingChar;
                            screen = ClientScreen::CHARACTER_SELECT;
                            selectedCharIdx = std::clamp(selectedCharIdx, 0, std::max(0, static_cast<int>(cl.characters.size()) - 1));
                            const bool canCreate = static_cast<int>(cl.characters.size()) < cl.maxCharacters;
                            if (cl.characters.empty() || (wasCreating && !cl.message.empty() && canCreate)) {
                                startCreating();
                                statusBanner = cl.message;  // startCreating clears it; the player needs the reason
                            } else {
                                stopCreating();
                            }
                            if (!preferredChar.empty() && newCharName.empty()) {
                                setCharName(preferredChar);
                            }
                        }
                    } else if (std::holds_alternative<protocol::PongPacket>(pkt)) {
                        const auto& pong = std::get<protocol::PongPacket>(pkt);
                        if (pong.serverTick > 0) serverTickEstimate.observe(pong.serverTick, nowMs);
                        emitWatchdogAlerts(
                            watchdog.onPongReceived(nowMs, pong.serverTick, pong.healthy, pong.degradedSystems),
                            nowMs
                        );
                    } else if (std::holds_alternative<protocol::ChatBroadcastPacket>(pkt)) {
                        const auto& cb = std::get<protocol::ChatBroadcastPacket>(pkt);
                        std::cout << "[chat] " << cb.senderName << ": " << cb.message << "\n";
                    }

                    const bool isInteractionResponse =
                        std::holds_alternative<protocol::OpenUiWindowPacket>(pkt) ||
                        std::holds_alternative<protocol::PluginWindowPacket>(pkt) ||
                        std::holds_alternative<protocol::PluginWindowClosePacket>(pkt) ||
                        std::holds_alternative<protocol::TextInputPromptPacket>(pkt) ||
                        std::holds_alternative<protocol::ChatBroadcastPacket>(pkt) ||
                        std::holds_alternative<protocol::FloatingTextPacket>(pkt) ||
                        std::holds_alternative<protocol::MapStateSnapshotPacket>(pkt) ||
                        std::holds_alternative<protocol::GroundItemsUpdatedPacket>(pkt) ||
                        std::holds_alternative<protocol::CharacterSyncPacket>(pkt) ||
                        std::holds_alternative<protocol::ResourceNodeUpdatedPacket>(pkt) ||
                        std::holds_alternative<protocol::WorldObjectsUpdatedPacket>(pkt) ||
                        std::holds_alternative<protocol::TriggerAnimationPacket>(pkt) ||
                        std::holds_alternative<protocol::PlaySoundPacket>(pkt) ||
                        std::holds_alternative<protocol::PlayMusicPacket>(pkt) ||
                        std::holds_alternative<protocol::PlayAmbientPacket>(pkt);
                    if (isInteractionResponse) {
                        watchdog.onResponseReceived();
                    }

                    const int prevMapId = map.id;
                    applyContent(pkt);
                    const bool mapChanged = worldState.apply(pkt, nowMs);
                    if (!worldState.localCharacterId.empty()) {
                        screen = ClientScreen::IN_WORLD;
                    }

                    const auto prevOffIt = (prevMapId > 0 && prevMapId != worldState.activeMapId)
                        ? worldState.neighborOffsets.find(prevMapId)
                        : worldState.neighborOffsets.end();
                    const bool seamlessMove = (prevOffIt != worldState.neighborOffsets.end());
                    // Arriving on a new map (not stepping onto a seamless neighbour) plays the game's map transition once
                    // the new map is on screen (its data may arrive a little later).
                    if (mapChanged && !seamlessMove && prevMapId > 0) mapTransitionPending = true;

                    if (std::holds_alternative<protocol::CharacterSyncPacket>(pkt)) {
                        const auto& sync = std::get<protocol::CharacterSyncPacket>(pkt);
                        while (!unackedMoves.empty() && unackedMoves.front().seq <= sync.ackMoveSeq) {
                            unackedMoves.pop_front();
                        }
                        const float ts = static_cast<float>(std::max(1, map.tileSize));
                        float srvPx = sync.position.subPixel
                            ? sync.position.pixelX
                            : static_cast<float>(sync.position.tileX) * ts;
                        float srvPy = sync.position.subPixel
                            ? sync.position.pixelY
                            : static_cast<float>(sync.position.tileY) * ts;
                        int srvZ = sync.position.zLevel;
                        if (!charSyncedOnce || (mapChanged && !seamlessMove)) {
                            unackedMoves.clear();
                            predPx = srvPx;
                            predPy = srvPy;
                            predZ = srvZ;
                            localTileX = srvPx / ts;
                            localTileY = srvPy / ts;
                            camTileX = localTileX;
                            camTileY = localTileY;
                        } else {
                            if (mapChanged && seamlessMove) {
                                showActiveMap();
                                camTileX += static_cast<float>(prevOffIt->second.dx);
                                camTileY += static_cast<float>(prevOffIt->second.dy);
                                localTileX += static_cast<float>(prevOffIt->second.dx);
                                localTileY += static_cast<float>(prevOffIt->second.dy);
                            }
                            for (const auto& step : unackedMoves) {
                                predictSubTileStep(srvPx, srvPy, srvZ, step, map, &worldState.neighborOffsets, &mapCache);
                            }
                            predPx = srvPx;
                            predPy = srvPy;
                            predZ = srvZ;
                        }
                        charSyncedOnce = true;
                    }

                    if (showActiveMap()) {
                        if (seamlessMove) {
                            const float ts = static_cast<float>(std::max(1, map.tileSize));
                            camTileX += static_cast<float>(prevOffIt->second.dx);
                            camTileY += static_cast<float>(prevOffIt->second.dy);
                            localTileX += static_cast<float>(prevOffIt->second.dx);
                            localTileY += static_cast<float>(prevOffIt->second.dy);
                            predPx += static_cast<float>(prevOffIt->second.dx) * ts;
                            predPy += static_cast<float>(prevOffIt->second.dy) * ts;
                        } else {
                            unackedMoves.clear();
                            if (const auto* lp = worldState.localPlayer()) {
                                const float ts = static_cast<float>(std::max(1, map.tileSize));
                                localTileX = lp->visX;
                                localTileY = lp->visY;
                                camTileX = localTileX;
                                camTileY = localTileY;
                                predPx = localTileX * ts;
                                predPy = localTileY * ts;
                            }
                        }
                    }

                    if (!worldState.localBaseLayers.empty()) {
                        localBaseLayers = worldState.localBaseLayers;
                    }
                } catch (const std::exception& ex) {
                    std::cerr << "[error] packet failed: " << ex.what() << " (" << raw.substr(0, 40) << ")\n";
                } catch (...) {
                    std::cerr << "[error] packet failed (" << raw.substr(0, 40) << ")\n";
                }
            }
            if (reducedMotion) {
                worldState.pendingShake = 0.0f;
                worldState.pendingHitStopSec = 0.0f;
                worldState.pendingGlitchBurst = false;
                worldState.pendingFlashAlpha = 0.0f;
                shakeIntensity = 0.0f;
                hitStopRemainingSec = 0.0f;
                screenFlashAlpha = 0.0f;
                glitchBurstStartMs = 0;
            } else {
                if (worldState.pendingShake > 0.0f) {
                    if (screenShakeEnabled) {
                        shakeIntensity = std::max(shakeIntensity, worldState.pendingShake);
                    }
                    const Uint16 lo = static_cast<Uint16>(std::min(65535.0f, worldState.pendingShake * 8000.0f));
                    const Uint16 hi = static_cast<Uint16>(std::min(65535.0f, worldState.pendingShake * 6500.0f));
                    triggerRumble(lo, hi, 110);
                    worldState.pendingShake = 0.0f;
                }
                if (worldState.pendingHitStopSec > 0.0f) {
                    hitStopRemainingSec = std::max(hitStopRemainingSec, worldState.pendingHitStopSec);
                    triggerRumble(38000, 26000, 140);
                    worldState.pendingHitStopSec = 0.0f;
                }
                if (worldState.pendingGlitchBurst) {
                    glitchBurstStartMs = nowMs;
                    worldState.pendingGlitchBurst = false;
                }
                if (worldState.pendingFlashAlpha > 0.0f) {
                    if (worldState.pendingFlashAlpha >= screenFlashAlpha) {
                        screenFlashAlpha = worldState.pendingFlashAlpha;
                        screenFlashR = worldState.pendingFlashR;
                        screenFlashG = worldState.pendingFlashG;
                        screenFlashB = worldState.pendingFlashB;
                    }
                    worldState.pendingFlashAlpha = 0.0f;
                }
                screenFlashAlpha = std::max(0.0f, screenFlashAlpha - dt * 1.45f);
            }
            float visualDt = dt;
            if (hitStopRemainingSec > 0.0f) {
                hitStopRemainingSec = std::max(0.0f, hitStopRemainingSec - dt);
                visualDt = dt * 0.15f;
            }
            shakeIntensity = std::max(0.0f, shakeIntensity - dt * 18.0f);
            worldState.stepInterpolation(visualDt);
            if (screen == ClientScreen::IN_WORLD) {
                if (ws.isConnected()) {
                    emitWatchdogAlerts(watchdog.tick(nowMs), nowMs);
                }
                const float curLocalHpRatio = online
                    ? std::clamp(static_cast<float>(worldState.localHp) / static_cast<float>(std::max(1, worldState.localMaxHp)), 0.0f, 1.0f)
                    : 1.0f;
                if (curLocalHpRatio > localHpTrail) {
                    localHpTrail = curLocalHpRatio;
                } else {
                    localHpTrail = std::max(curLocalHpRatio, localHpTrail - 0.45f * dt);
                }

                if (selectedTargetId.empty()) {
                    lastTargetIdForTrail.clear();
                    targetHpTrail = 1.0f;
                } else {
                    float curTargetRatio = targetHpTrail;
                    bool targetFound = false;
                    if (auto nit = worldState.npcs.find(selectedTargetId); nit != worldState.npcs.end() && nit->second.alive) {
                        curTargetRatio = std::clamp(static_cast<float>(nit->second.hp) / static_cast<float>(std::max(1, nit->second.maxHp)), 0.0f, 1.0f);
                        targetFound = true;
                    } else if (auto pit = worldState.players.find(selectedTargetId); pit != worldState.players.end()) {
                        curTargetRatio = std::clamp(static_cast<float>(pit->second.hp) / static_cast<float>(std::max(1, pit->second.maxHp)), 0.0f, 1.0f);
                        targetFound = true;
                    }
                    if (targetFound) {
                        if (selectedTargetId != lastTargetIdForTrail || curTargetRatio > targetHpTrail) {
                            lastTargetIdForTrail = selectedTargetId;
                            targetHpTrail = curTargetRatio;
                        } else {
                            targetHpTrail = std::max(curTargetRatio, targetHpTrail - 0.45f * dt);
                        }
                    }
                }

                if (map.id > 0 && map.id != lastBannerMapId && !map.name.empty()) {
                    lastBannerMapId = map.id;
                    zoneBannerName = i18n::localizer().localizeContent(map.name);
                    zoneBannerStartMs = nowMs;
                    zoneBannerUntilMs = nowMs + 2800ULL;
                    clientLog.info("Entered map " + std::to_string(map.id) + " (" + map.name + ")");
                }
            }
            if (!worldState.pendingTileChanges.empty()) {
                for (const auto& tc : worldState.pendingTileChanges) {
                    map.applyTileChange(tc);
                }
                worldState.pendingTileChanges.clear();
                invalidateMinimapFor(map.id);
            }
            if (worldState.pendingMusicCue.has_value()) {
                const auto cue = *worldState.pendingMusicCue;
                worldState.pendingMusicCue.reset();
                const float fadeSec = std::max(0.05f, static_cast<float>(cue.fadeMs) / 1000.0f);
                if (cue.restoreDefault || cue.trackId.empty()) {
                    musicOverrideActive = false;
                    musicOverrideTrack.clear();
                } else {
                    musicOverrideActive = true;
                    musicOverrideTrack = cue.trackId;
                }
                syncRegionAudio(fadeSec);
            }
            if (worldState.pendingAmbientCue.has_value()) {
                const auto cue = *worldState.pendingAmbientCue;
                worldState.pendingAmbientCue.reset();
                const float fadeSec = std::max(0.05f, static_cast<float>(cue.fadeMs) / 1000.0f);
                if (cue.restoreDefault || cue.trackId.empty()) {
                    ambientOverrideActive = false;
                    ambientOverrideTrack.clear();
                } else {
                    ambientOverrideActive = true;
                    ambientOverrideTrack = cue.trackId;
                }
                syncRegionAudio(fadeSec);
            }
            if (audioEngine) {
                const int curTx = static_cast<int>(std::floor(localTileX));
                const int curTy = static_cast<int>(std::floor(localTileY));
                if (curTx != lastAudioRegionTileX || curTy != lastAudioRegionTileY) {
                    lastAudioRegionTileX = curTx;
                    lastAudioRegionTileY = curTy;
                    if (!map.regions.empty()) syncRegionAudio(1.2f);
                }
                for (const auto& cue : worldState.pendingSounds) {
                    if (cue.spatial) {
                        const float dx = static_cast<float>(cue.tileX) - localTileX;
                        const float dy = static_cast<float>(cue.tileY) - localTileY;
                        const float dist = std::hypot(dx, dy);
                        const float pan = std::clamp(dx / 10.0f, -0.85f, 0.85f);
                        const float distScale = std::clamp(1.0f / (1.0f + dist * 0.08f), 0.15f, 1.0f);
                        audioEngine->playSfxAt(cue.soundId, pan, distScale);
                    } else {
                        audioEngine->playSfx(cue.soundId);
                    }
                    if (soundCaptions) {
                        const std::string cap = captionForSoundId(cue.soundId);
                        if (!cap.empty()) {
                            const bool dup = !activeCaptions.empty() && activeCaptions.back().text == cap &&
                                             nowMs >= activeCaptions.back().createdMs &&
                                             (nowMs - activeCaptions.back().createdMs) < 400ULL;
                            if (!dup) {
                                activeCaptions.push_back(SoundCaptionEntry{cap, nowMs});
                                while (activeCaptions.size() > 3) activeCaptions.pop_front();
                            }
                        }
                    }
                }
            }
            worldState.pendingSounds.clear();
        } else if (online && !ws.isActive() && screen == ClientScreen::CHARACTER_SELECT) {
            // Lost while choosing: say so instead of leaving a form whose buttons can no longer do anything.
            stopCreating();
            screen = ClientScreen::AUTH_FAILED;
            statusBanner = tr("The connection to the server was lost. Please sign in again.");
            clientLog.warn("Connection lost on character select");
        } else if (online && !ws.isActive() && screen == ClientScreen::CONNECTING) {
            screen = ClientScreen::AUTH_FAILED;
            if (statusBanner.empty() || statusBanner == authenticatingBanner) {
                statusBanner = ws.lastError().empty() ? tr("Disconnected from server.") : ws.lastError();
            }
            clientLog.error("Connect/Auth failed: " + statusBanner);
        } else if (online && !ws.isActive() && screen == ClientScreen::IN_WORLD &&
                   sessionResumable && !resumeToken.empty() && reconnectAttempts < 5 && nowMs >= nextReconnectMs) {
            nextReconnectMs = nowMs + 2500;
            ++reconnectAttempts;
            if (ws.connect(connectHost, connectPort, connectTls)) {
                ws.sendText(protocol::encodeClientJson(protocol::ResumeSessionPacket{resumeToken}));
            }
        }

#ifdef __EMSCRIPTEN__
        const bool nameTyping = false;  // the page's own text box takes the name (see __morganaEditName)
#else
        const bool nameTyping = nameFocused;
#endif
        const bool wantTextInput = (screen == ClientScreen::LOGIN && loginFocus >= 0) ||
            (screen == ClientScreen::CHARACTER_SELECT && creatingChar && nameTyping) ||
            (screen == ClientScreen::IN_WORLD && (chatOpen || worldState.activeTextInput.has_value() ||
             (worldState.activePluginWindow.has_value() && !worldState.activePluginWindow->inputs.empty())));
        if (wantTextInput && !textInputActive) {
            SDL_StartTextInput(window);
            textInputActive = true;
        } else if (!wantTextInput && textInputActive) {
            SDL_StopTextInput(window);
            textInputActive = false;
        }

        syncWindowTitle();
        if (screen != lastNotifiedScreen) {
            lastNotifiedScreen = screen;
            if (screen != ClientScreen::IN_WORLD) {
                touchState.resetAll();
                touchDx = 0.0f;
                touchDy = 0.0f;
            }
#ifdef __EMSCRIPTEN__
            EM_ASM({ window.__morganaSetInWorld?.($0 !== 0); }, screen == ClientScreen::IN_WORLD ? 1 : 0);
            // The page's sign-in form is where you pick another world or try again, so a refused or lost sign-in goes back there.
            if (screen == ClientScreen::AUTH_FAILED && online) {
                EM_ASM({ window.__morganaOnSignInFailed?.(UTF8ToString($0)); }, statusBanner.c_str());
            }
#endif
        }
#ifdef __EMSCRIPTEN__
        {
            const bool anyUiOpen = (screen == ClientScreen::IN_WORLD) &&
                (characterOpen || inventoryOpen || questsOpen || worldMapOpen || socialOpen || marketOpen ||
                 skillsOpen || settingsOpen || (worldState.activeShopId > 0) || worldState.bankOpen ||
                 worldState.guildBankOpen || worldState.tradeSession.has_value() ||
                 worldState.activeDialogue.has_value() || !worldState.activeCraftingStation.empty() ||
                 worldState.activeTextInput.has_value() || worldState.activePluginWindow.has_value() || chatOpen ||
                 controllerMenuOpen || quickChatOpen);
            const int uiFlag = anyUiOpen ? 1 : 0;
            if (uiFlag != lastUiModalSync) {
                lastUiModalSync = uiFlag;
                EM_ASM({ window.__morganaSetUiModalOpen?.($0 !== 0); }, uiFlag);
            }
        }
        if (screen == ClientScreen::IN_WORLD && touchControlsVisible && nowMs - lastSkillSyncMs >= 150) {
            lastSkillSyncMs = nowMs;
            int atkIcon = 0, atkCd = 0;
            std::ostringstream skSs;
            skSs << "[";
            if (game.actionCombat) {
                const auto* wset = activeWeaponSet();
                const auto bar = skillBarSlots();
                if (wset != nullptr) {
                    if (!wset->entries.empty()) {
                        const auto& pri = wset->entries[0];
                        if (auto sit = actionSkillCatalog.find(pri.skillId); sit != actionSkillCatalog.end()) {
                            atkIcon = sit->second.iconId;
                        }
                        if (auto cdIt = worldState.skillCooldownUntilMs.find(pri.skillId);
                            cdIt != worldState.skillCooldownUntilMs.end() && cdIt->second > nowMs) {
                            atkCd = static_cast<int>((cdIt->second - nowMs + 999) / 1000);
                        }
                    }
                }
                for (int slot = 0; slot < 5; ++slot) {
                    if (slot > 0) skSs << ",";
                    const auto& bs = bar[static_cast<std::size_t>(slot)];
                    const int sid = bs.skillId;
                    std::string lbl = slot == 4 ? tr("Dash") : (slot == 3 && !bs.gear ? "ULT" : bs.token);
                    if (sid <= 0) {
                        if (slot < 4) skSs << "{\"l\":\"LOCK\",\"icon\":0,\"cd\":0,\"req\":0,\"locked\":1}";
                        else skSs << "{\"l\":\"\",\"icon\":0,\"cd\":0,\"req\":0}";
                        continue;
                    }
                    int iconId = 0;
                    int reqLv = 0;
                    if (auto sit = actionSkillCatalog.find(sid); sit != actionSkillCatalog.end()) {
                        if (auto b = world::skillButtonLabel(sit->second); !b.empty()) lbl = b;
                        iconId = sit->second.iconId;
                        if (!isActionSkillUnlocked(sid)) {
                            reqLv = sit->second.weaponProficiencyLevelReq > 0 ? sit->second.weaponProficiencyLevelReq : sit->second.levelReq;
                        }
                    }
                    int cdSec = 0;
                    if (auto cdIt = worldState.skillCooldownUntilMs.find(sid);
                        cdIt != worldState.skillCooldownUntilMs.end() && cdIt->second > nowMs) {
                        cdSec = static_cast<int>((cdIt->second - nowMs + 999) / 1000);
                    }
                    // "low": the skill costs more of a vital (stamina, mana) than you have right now.
                    int low = 0;
                    if (auto sit = actionSkillCatalog.find(sid); sit != actionSkillCatalog.end()) {
                        for (const auto& [vital, amount] : sit->second.costs) {
                            if (localVitalCur(vital) < amount) low = 1;
                        }
                    }
                    skSs << "{\"l\":\"" << lbl << "\",\"icon\":" << iconId << ",\"cd\":" << cdSec << ",\"req\":" << reqLv << ",\"low\":" << low << "}";
                }
            }
            skSs << "]";
            const auto q0 = resolveQuickSlot(0, nowMs);
            const auto q1 = resolveQuickSlot(1, nowMs);
            std::ostringstream fullSs;
            fullSs << "{\"atk\":{\"l\":\"ATK\",\"icon\":" << atkIcon << ",\"cd\":" << atkCd << "},"
                   << "\"skills\":" << skSs.str() << ","
                   << "\"pot\":{\"icon\":" << q0.iconId << ",\"cnt\":" << std::max(0, q0.count) << ",\"cd\":" << q0.cdSec << "},"
                   << "\"pot2\":{\"icon\":" << q1.iconId << ",\"cnt\":" << std::max(0, q1.count) << ",\"cd\":" << q1.cdSec << "},"
                   << "\"tgt\":" << (selectedTargetId.empty() ? 0 : 1) << ","
                   << "\"modal\":" << ((prevModalOpen || inventoryOpen || characterOpen || questsOpen) ? 1 : 0) << ","
                   << "\"combat\":" << (onCombatMap() ? 1 : 0) << ","
                   << "\"ctx\":\"" << touchContextAction() << "\",";
            {
                // The game's HUD buttons marked `menu`: rows of the phone Menu, run by morgana_hud_button(i).
                nlohmann::json menuRows = nlohmann::json::array();
                bool hasCustomTrade = false;
                if (!game.hud.empty()) {
                    const auto st = customHudState();
                    for (const int bi : ui::menuButtons(game.hud, st)) {
                        const auto& b = game.hud.buttons[static_cast<std::size_t>(bi)];
                        if (b.id == "trades" || b.label == "Trade" || b.label == i18n::localizer().localizeContent("Trade")) hasCustomTrade = true;
                        menuRows.push_back({{"i", bi}, {"l", b.label}, {"on", ui::conditionHolds(b.enableWhen, st) ? 1 : 0}});
                    }
                }
                int activeCompanions = 0;
                for (const auto& [nid, ne] : worldState.npcs) {
                    if (ne.alive && nid.rfind("companion-", 0) == 0) ++activeCompanions;
                }
                const int partyOrder = worldState.variables.count("party_order") ? static_cast<int>(worldState.variables.at("party_order")) : 0;
                int unreadMail = 0;
                for (const auto& mm : worldState.mailInbox) {
                    if (!mm.read) ++unreadMail;
                }
                fullSs << "\"unreadMail\":" << unreadMail << ","
                       << "\"activeCompanions\":" << activeCompanions << ","
                       << "\"partyOrder\":" << partyOrder << ","
                       << "\"hasWorldMap\":" << (worldState.worldMapOverview.empty() ? 0 : 1) << ","
                       << "\"hasCustomTrade\":" << (hasCustomTrade ? 1 : 0) << ","
                       << "\"inTown\":" << (onCombatMap() ? 0 : 1) << ","
                       << "\"skin\":" << nlohmann::json(game.uiSkin).dump() << ","
                       << "\"game\":" << nlohmann::json(game.name).dump() << ","
                       << "\"menu\":" << menuRows.dump() << "}";
            }
            const std::string skJson = fullSs.str();
            if (skJson != lastSkillSyncJson) {
                lastSkillSyncJson = skJson;
                EM_ASM({ window.__morganaSyncSkills?.(UTF8ToString($0)); }, skJson.c_str());
            }
        }
#endif

        int rawSw = 1280, rawSh = 720;
        SDL_GetWindowSize(window, &rawSw, &rawSh);
#ifdef __EMSCRIPTEN__
        {
            double cssW = 0.0, cssH = 0.0;
            if (emscripten_get_element_css_size("#app", &cssW, &cssH) == EMSCRIPTEN_RESULT_SUCCESS &&
                cssW > 1.0 && cssH > 1.0) {
                const int targetW = std::max(1, static_cast<int>(std::lround(cssW)));
                const int targetH = std::max(1, static_cast<int>(std::lround(cssH)));
                if (targetW != rawSw || targetH != rawSh) {
                    SDL_SetWindowSize(window, targetW, targetH);
                    SDL_GetWindowSize(window, &rawSw, &rawSh);
                }
            }
        }
#endif
        int pw = rawSw, ph = rawSh;
        SDL_GetWindowSizeInPixels(window, &pw, &ph);
        int sw = rawSw, sh = rawSh;
#ifdef __ANDROID__
        if (pw == rawSw && ph == rawSh) {
            const float ds = std::max(1.0f, SDL_GetWindowDisplayScale(window));
            if (ds > 1.01f) {
                sw = std::max(1, static_cast<int>(std::lround(static_cast<float>(pw) / ds)));
                sh = std::max(1, static_cast<int>(std::lround(static_cast<float>(ph) / ds)));
            }
        }
#endif
        // Large touch viewports (unfolded foldables, tablets): scale logical UI up 1.22x to match the web shell's
        // tablet media query so HUD frames, minimap, fonts, and custom HUD buttons stay proportional to folded phones.
        if (touchControlsVisible && sw >= 660 && sh >= 600) {
            constexpr float kTabletTouchScale = 1.22f;
            sw = std::max(1, static_cast<int>(std::lround(static_cast<float>(sw) / kTabletTouchScale)));
            sh = std::max(1, static_cast<int>(std::lround(static_cast<float>(sh) / kTabletTouchScale)));
        }
        const float mouseToLogicalX = static_cast<float>(sw) / static_cast<float>(std::max(1, rawSw));
        const float mouseToLogicalY = static_cast<float>(sh) / static_cast<float>(std::max(1, rawSh));

        const float loginW = std::min(460.0f, static_cast<float>(sw) - 24.0f);
        const float loginH = std::min(308.0f, static_cast<float>(sh) - 24.0f);
        const float loginX = std::max(12.0f, (static_cast<float>(sw) - loginW) * 0.5f);
        const float loginY = (touchControlsVisible || sh < 460)
            ? 12.0f
            : std::max(12.0f, (static_cast<float>(sh) - loginH) * 0.5f);
        const float loginInnerW = loginW - 36.0f;
        const float tlsW = 112.0f;
        const SDL_FRect serverBoxRect{loginX + 18.0f, loginY + 70.0f, std::max(120.0f, loginInnerW - tlsW - 8.0f), 32.0f};
        const SDL_FRect tlsBtnRect{serverBoxRect.x + serverBoxRect.w + 8.0f, serverBoxRect.y, tlsW, 32.0f};
        const SDL_FRect userBoxRect{loginX + 18.0f, loginY + 128.0f, loginInnerW, 32.0f};
        const SDL_FRect passBoxRect{loginX + 18.0f, loginY + 186.0f, loginInnerW, 32.0f};
        const SDL_FRect connectBtnRect{loginX + 18.0f, loginY + 234.0f, loginInnerW, 38.0f};
        const float statusBoxW = std::min(640.0f, static_cast<float>(sw) - 24.0f);
        const float statusBoxH = 192.0f;
        const SDL_FRect statusBoxRect{(static_cast<float>(sw) - statusBoxW) * 0.5f, (static_cast<float>(sh) - statusBoxH) * 0.5f, statusBoxW, statusBoxH};
        const SDL_FRect statusBackBtnRect{statusBoxRect.x + statusBoxRect.w - 172.0f, statusBoxRect.y + statusBoxRect.h - 48.0f, 150.0f, 34.0f};

        const float panelW = std::min(780.0f, static_cast<float>(sw) - 24.0f);
        const bool createForm = screen == ClientScreen::CHARACTER_SELECT && creatingChar;
        const float panelH = std::min(createForm ? 520.0f : 440.0f, static_cast<float>(sh) - 24.0f);
        const float panelX = std::max(12.0f, (static_cast<float>(sw) - panelW) * 0.5f);
        const float panelY = std::max(12.0f, (static_cast<float>(sh) - panelH) * 0.5f);
        const float innerH = std::max(160.0f, panelH - 150.0f);
        // The creation form needs about 340 px of height for one column of options. On a short screen (a phone
        // held sideways) it hides the character list and puts the options in two columns instead.
        constexpr int kCreateRows = 9;
        const bool compactForm = createForm && innerH < 76.0f + kCreateRows * 30.0f + 24.0f;
        const float leftW = compactForm ? 0.0f
                          : createForm ? std::clamp((panelW - 64.0f) * 0.3f, 150.0f, 220.0f)
                                       : std::clamp((panelW - 64.0f) * 0.46f, 150.0f, 340.0f);
        const float rightW = compactForm ? panelW - 48.0f : std::max(140.0f, panelW - 64.0f - leftW);
        const SDL_FRect leftRect{panelX + 24.0f, panelY + 76.0f, leftW, innerH};
        const SDL_FRect rightRect{compactForm ? panelX + 24.0f : panelX + 40.0f + leftW, panelY + 76.0f, rightW, innerH};
        const float btnY = panelY + panelH - 58.0f;
        const float halfBtnW = std::max(100.0f, (leftW - 12.0f) * 0.5f);
        const SDL_FRect playBtnRect{panelX + 24.0f, btnY, halfBtnW, 44.0f};
        // While creating, the buttons form one row under both panels: [Cancel] [Create Character] [Randomize].
        const bool showCancel = createForm && !charList.characters.empty();
        const SDL_FRect newBtnRect = createForm
            ? SDL_FRect{panelX + 24.0f, btnY, 110.0f, 44.0f}
            : SDL_FRect{panelX + 24.0f + halfBtnW + 12.0f, btnY, halfBtnW, 44.0f};
        const SDL_FRect deleteBtnRect{rightRect.x + rightRect.w - 138.0f, btnY, 138.0f, 44.0f};
        const float createBtnX = createForm ? (showCancel ? newBtnRect.x + newBtnRect.w + 12.0f : panelX + 24.0f) : rightRect.x + 12.0f;
        const SDL_FRect createBtnRect{std::max(createBtnX, compactForm ? createBtnX : rightRect.x + 12.0f), btnY, 180.0f, 44.0f};
        // The creation form (inside rightRect): a name box, then rows of "Label  <  value  >" (class, then the look).
        const SDL_FRect nameBoxRect{rightRect.x + 16.0f, rightRect.y + 34.0f, std::min(300.0f, rightW - 32.0f), 30.0f};
        const int createRowsPerCol = compactForm ? (kCreateRows + 1) / 2 : kCreateRows;
        const float createRowH = compactForm
            ? std::clamp((innerH - 80.0f) / static_cast<float>(createRowsPerCol), 22.0f, 30.0f)
            : 30.0f;
        constexpr float kCreateColW = 274.0f;
        auto createColX = [&](int row) {
            return rightRect.x + 16.0f + static_cast<float>(row / createRowsPerCol) * kCreateColW;
        };
        auto createRowY = [&](int row) {
            return rightRect.y + (compactForm ? 72.0f : 76.0f) + static_cast<float>(row % createRowsPerCol) * createRowH;
        };
        const float createBtnH = std::min(24.0f, createRowH - 2.0f);
        auto createPrevRect = [&](int row) { return SDL_FRect{createColX(row) + 92.0f, createRowY(row), 26.0f, createBtnH}; };
        auto createNextRect = [&](int row) { return SDL_FRect{createColX(row) + 234.0f, createRowY(row), 26.0f, createBtnH}; };
        // The look preview sits to the right of the options, smaller in the compact form.
        const float createOptionsRight = rightRect.x + 16.0f + (compactForm ? 2.0f : 1.0f) * kCreateColW;
        // cellW/cellH: one sprite cell. Right of the options when there is room (2x, or 1.5x compact); on a
        // narrow screen 1x in the top-right corner beside the name box, above the options.
        auto createPreviewRect = [&](float cellW, float cellH) {
            const float right = rightRect.x + rightRect.w - 12.0f;
            const float scale = compactForm ? 1.5f : 2.0f;
            if (createOptionsRight + 8.0f + cellW * scale <= right) {
                const float x = std::max(createOptionsRight + 8.0f, right - cellW * scale - 4.0f);
                return SDL_FRect{x, rightRect.y + (compactForm ? 34.0f : 76.0f), cellW * scale, cellH * scale};
            }
            return SDL_FRect{right - cellW, rightRect.y + 4.0f, cellW, cellH};
        };
        const SDL_FRect randomizeBtnRect{createBtnRect.x + createBtnRect.w + 12.0f, btnY, 140.0f, 44.0f};

        // Precompute In-World Dialogue, Inventory, Character, Shop & Hotbar rects for click/tap hit-testing
        const float closeW = touchControlsVisible ? 74.0f : 60.0f;
        const float closeH = touchControlsVisible ? 36.0f : 26.0f;
        const float dlgW = std::min(640.0f, static_cast<float>(sw) - 24.0f);
        // Up to kMaxDialogueChoices choices; more than four (or three on touch) go in two columns on a wide enough box.
        const int dlgChoiceCount = worldState.activeDialogue.has_value()
            ? std::min(kMaxDialogueChoices, static_cast<int>(worldState.activeDialogue->choiceLabels.size())) : 0;
        const bool dlgTwoCols = dlgChoiceCount > (touchControlsVisible ? 3 : 4) && dlgW >= 440.0f;
        const int dlgChoiceRows = dlgTwoCols ? (dlgChoiceCount + 1) / 2 : dlgChoiceCount;
        const float dlgChoiceH = touchControlsVisible ? 42.0f : 32.0f;
        const float dlgChoiceStep = dlgChoiceH + 6.0f;
        const float dlgH = std::min(static_cast<float>(sh) - 16.0f,
                                    std::max(196.0f, 108.0f + static_cast<float>(dlgChoiceRows) * dlgChoiceStep));
        const SDL_FRect dlgRect{(static_cast<float>(sw) - dlgW) * 0.5f, std::max(8.0f, static_cast<float>(sh) - dlgH - 18.0f), dlgW, dlgH};
        auto dlgChoiceRect = [&](int i) {
            if (!dlgTwoCols) {
                return SDL_FRect{dlgRect.x + 16.0f, dlgRect.y + 92.0f + static_cast<float>(i) * dlgChoiceStep, dlgRect.w - 32.0f, dlgChoiceH};
            }
            const float colW = (dlgRect.w - 40.0f) * 0.5f;
            const int col = i / dlgChoiceRows;
            const int row = i % dlgChoiceRows;
            return SDL_FRect{dlgRect.x + 16.0f + static_cast<float>(col) * (colW + 8.0f), dlgRect.y + 92.0f + static_cast<float>(row) * dlgChoiceStep, colW, dlgChoiceH};
        };

        const float invW = std::min(290.0f, static_cast<float>(sw) - 20.0f);
        const float invH = std::min(330.0f, static_cast<float>(sh) - 24.0f);
        const bool portraitModal = portraitTouchLayout(sw, sh);
        const float invX = portraitModal ? ((static_cast<float>(sw) - invW) * 0.5f) : (static_cast<float>(sw) - invW - 12.0f);
        const float invY = portraitModal
            ? std::clamp((static_cast<float>(sh) - invH) * 0.5f, 16.0f, std::max(16.0f, static_cast<float>(sh) - invH - 16.0f))
            : std::clamp(touchControlsVisible ? 16.0f : 52.0f, 12.0f, std::max(12.0f, static_cast<float>(sh) - invH - 12.0f));
        const SDL_FRect invRect{invX, invY, invW, invH};
        const SDL_FRect invCloseRect{invRect.x + invRect.w - closeW - 8.0f, invRect.y + 6.0f, closeW, closeH};
        const SDL_FRect invSortRect{invCloseRect.x - 56.0f, invRect.y + 6.0f, 50.0f, closeH};
        const int totalInvPages = std::max(1, (static_cast<int>(worldState.inventorySlots.size()) + 19) / 20);
        invPage = std::clamp(invPage, 0, totalInvPages - 1);
        const float pageBtnW = touchControlsVisible ? 32.0f : 22.0f;
        const SDL_FRect invPrevPageRect{invSortRect.x - pageBtnW * 2.0f - 18.0f, invRect.y + 6.0f, pageBtnW, closeH};
        const SDL_FRect invNextPageRect{invSortRect.x - pageBtnW - 6.0f, invRect.y + 6.0f, pageBtnW, closeH};
        const bool shopOpen = (worldState.activeShopId > 0);
        const bool bankOpen = worldState.bankOpen;
        const bool guildBankOpen = worldState.guildBankOpen;
        const bool invActionSplit = (shopOpen || bankOpen || guildBankOpen);
        const SDL_FRect invUseRect{invRect.x + 12.0f, invRect.y + invRect.h - 46.0f, 88.0f, 40.0f};
        const SDL_FRect invSellRect{invRect.x + 106.0f, invRect.y + invRect.h - 46.0f, 80.0f, 40.0f};
        const SDL_FRect invComposeRect{invRect.x + 106.0f, invRect.y + invRect.h - 46.0f, 88.0f, 40.0f};
        const SDL_FRect invDropRect{invRect.x + (invActionSplit ? 192.0f : 200.0f), invRect.y + invRect.h - 46.0f, invActionSplit ? 82.0f : 76.0f, 40.0f};

        const float charW = std::min(320.0f, static_cast<float>(sw) - 20.0f);
        const float charH = std::min(310.0f, static_cast<float>(sh) - (touchControlsVisible ? 86.0f : 24.0f));
        const float charX = portraitModal ? ((static_cast<float>(sw) - charW) * 0.5f) : 12.0f;
        const float charY = portraitModal
            ? std::clamp((static_cast<float>(sh) - charH) * 0.5f, 16.0f, std::max(16.0f, static_cast<float>(sh) - charH - 16.0f))
            : std::clamp(touchControlsVisible ? 74.0f : (static_cast<float>(sh) - charH) * 0.5f, 12.0f, std::max(12.0f, static_cast<float>(sh) - charH - 12.0f));
        const SDL_FRect charRect{charX, charY, charW, charH};
        const SDL_FRect charCloseRect{charRect.x + charRect.w - closeW - 8.0f, charRect.y + 6.0f, closeW, closeH};
        const SDL_FRect charUnequipRect{charRect.x + charRect.w - 108.0f, charRect.y + charRect.h - 44.0f, 94.0f, 38.0f};

        if (worldState.activeShopId != lastActiveShopId) {
            shopTab = 0;
            shopScrollOffset = 0;
            focusedShopRow = 0;
            lastActiveShopId = worldState.activeShopId;
        }
        const float shopW = std::min(430.0f, static_cast<float>(sw) - 24.0f);
        const float shopH = std::min(392.0f, static_cast<float>(sh) - 20.0f);
        const float shopY = std::clamp(50.0f, 10.0f, std::max(10.0f, static_cast<float>(sh) - shopH - 10.0f));
        const SDL_FRect shopRect{std::max(12.0f, (static_cast<float>(sw) - shopW) * 0.5f - (inventoryOpen && sw > 780 ? 130.0f : 0.0f)), shopY, shopW, shopH};
        const SDL_FRect shopCloseRect{shopRect.x + shopRect.w - closeW - 8.0f, shopRect.y + 6.0f, closeW, closeH};
        const SDL_FRect shopBagRect{shopCloseRect.x - 56.0f, shopRect.y + 6.0f, 50.0f, closeH};
        const SDL_FRect shopBuyTabRect{shopRect.x + 12.0f, shopRect.y + 36.0f, 58.0f, 24.0f};
        const SDL_FRect shopSellTabRect{shopBuyTabRect.x + shopBuyTabRect.w + 4.0f, shopRect.y + 36.0f, 58.0f, 24.0f};
        const SDL_FRect shopBuybackTabRect{shopSellTabRect.x + shopSellTabRect.w + 4.0f, shopRect.y + 36.0f, 74.0f, 24.0f};
        const int shopPageSize = std::max(3, static_cast<int>((shopH - 152.0f) / 40.0f));
        const SDL_FRect shopPrevRect{shopRect.x + 12.0f, shopRect.y + shopRect.h - 46.0f, 66.0f, 26.0f};
        const SDL_FRect shopNextRect{shopRect.x + 84.0f, shopRect.y + shopRect.h - 46.0f, 66.0f, 26.0f};
        struct ShopSellEntry {
            int slotIdx = -1;
            protocol::InventorySlot slot;
            const world::ItemSummary* def = nullptr;
            int unitPayout = 0;
            bool bound = false;
        };
        auto buildSellableEntries = [&](int shopCurrencyId, int sellRatePercent) {
            std::vector<ShopSellEntry> out;
            for (std::size_t i = 0; i < worldState.inventorySlots.size(); ++i) {
                const auto& opt = worldState.inventorySlots[i];
                if (!opt.has_value() || opt->itemId <= 0 || opt->amount <= 0) continue;
                if (opt->itemId == shopCurrencyId) continue;
                auto iit = itemCatalog.find(opt->itemId);
                const world::ItemSummary* def = (iit != itemCatalog.end()) ? &iit->second : nullptr;
                const int basePrice = def ? def->price : 1;
                const int payout = std::max(1, (basePrice * sellRatePercent) / 100);
                const bool bound = def ? def->boundOnPickup : false;
                out.push_back({static_cast<int>(i), *opt, def, payout, bound});
            }
            return out;
        };

        // Desktop combat dock (action combat, no touch controls): the touch cluster's buttons in the same order and
        // colours, in one row: [ATK S1 S2 S3 ULT] [Dash Pot] [Use Target]. Hotbar slot 1 is the Pot button, so the
        // item bar above the dock shows slots 2-10 (keys 5-0 reach slots 5-10; 1-4 are skill keys).
        const bool desktopDock = game.actionCombat && !touchControlsVisible;
        constexpr float kDockBig = 52.0f, kDockSlot = 44.0f, kDockGap = 6.0f, kDockGroupGap = 16.0f;
        const float dockW = 12.0f + kDockBig + 4.0f * (kDockGap + kDockSlot) + kDockGroupGap + kDockSlot + kDockGap + kDockSlot
                          + kDockGroupGap + kDockSlot + kDockGap + kDockSlot + 12.0f;
        const float dockH = kDockBig + 12.0f;
        const float dockX = (static_cast<float>(sw) - dockW) * 0.5f;
        const float dockY = static_cast<float>(sh) - dockH - 10.0f;
        auto dockSlotRect = [&](int i) -> SDL_FRect {
            // i: 0 ATK, 1-3 skills, 4 ULT, 5 Dash, 6 Pot, 7 Use, 8 Target
            float x = dockX + 12.0f;
            if (i == 0) return SDL_FRect{x, dockY + 6.0f, kDockBig, kDockBig};
            x += kDockBig + kDockGap;
            const float y = dockY + 6.0f + (kDockBig - kDockSlot);
            if (i <= 4) return SDL_FRect{x + static_cast<float>(i - 1) * (kDockSlot + kDockGap), y, kDockSlot, kDockSlot};
            x += 4.0f * (kDockSlot + kDockGap) - kDockGap + kDockGroupGap;
            if (i <= 6) return SDL_FRect{x + static_cast<float>(i - 5) * (kDockSlot + kDockGap), y, kDockSlot, kDockSlot};
            x += 2.0f * (kDockSlot + kDockGap) - kDockGap + kDockGroupGap;
            return SDL_FRect{x + static_cast<float>(i - 7) * (kDockSlot + kDockGap), y, kDockSlot, kDockSlot};
        };
        const int hotbarFirst = desktopDock ? 1 : 0;
        const float hotbarSlotSize = desktopDock ? 36.0f : 42.0f;
        const float hotbarGap = 4.0f;
        const float hotbarW = static_cast<float>(10 - hotbarFirst) * (hotbarSlotSize + hotbarGap) - hotbarGap + 12.0f;
        const float hotbarX = (static_cast<float>(sw) - hotbarW) * 0.5f;
        const float hotbarY = desktopDock ? (dockY - hotbarSlotSize - 12.0f - 6.0f) : (static_cast<float>(sh) - 58.0f);
        const bool craftOpen = !worldState.activeCraftingStation.empty();
        const bool modalOpen = controllerMenuOpen || quickChatOpen || worldState.activeDialogue.has_value() || shopOpen || craftOpen || bankOpen || guildBankOpen || settingsOpen || controlsOpen || appearanceOpen || worldMapOpen || socialOpen || marketOpen || skillsOpen || worldState.tradeSession.has_value() || worldState.activeStall.has_value() || worldState.activeTextInput.has_value() || worldState.activePluginWindow.has_value() || worldState.offlineTrainingReport.has_value();
        if (modalOpen != prevModalOpen) {
            if (modalOpen) modalOpenMs = nowMs;
            fingers.clear();
            fingerLastMs.clear();
            pinchStartDist = 0.0f;
        }
        prevModalOpen = modalOpen;
        const float modalT = modalOpen ? std::clamp(static_cast<float>(nowMs - modalOpenMs) / 140.0f, 0.0f, 1.0f) : 0.0f;
        const float modalEase = 1.0f - (1.0f - modalT) * (1.0f - modalT) * (1.0f - modalT);
        const bool showHotbar = !modalOpen && !touchControlsVisible && (sw >= static_cast<int>(hotbarW) + 20);
        const bool showActionBar = desktopDock && !modalOpen && onCombatMap() && (sw >= static_cast<int>(dockW) + 20);
        auto hotbarSlotRect = [&](int idx) -> SDL_FRect {
            return SDL_FRect{hotbarX + 6.0f + static_cast<float>(idx - hotbarFirst) * (hotbarSlotSize + hotbarGap), hotbarY + 6.0f, hotbarSlotSize, hotbarSlotSize};
        };
        const bool anyTouchModalOpen = modalOpen || inventoryOpen || characterOpen || questsOpen;
        if (anyTouchModalOpen && (touchState.joyActive || touchState.camJoyPending || touchState.camJoyActive || touchState.atkHeld || touchState.menuOpen)) {
            touchState.resetAll();
            touchDx = 0.0f;
            touchDy = 0.0f;
            touchCamActive = false;
            endCameraTiltDrag();
        }
        // The skill a dock slot fires (0 when empty), with its token: same mapping as the touch buttons.
        auto dockSkill = [&](int i) -> std::pair<std::string, int> {
            const auto* wset = activeWeaponSet();
            if (i == 0) {
                if (wset) for (const auto& e : wset->entries) if (e.input == "LMB") return {"LMB", e.skillId};
                return {"LMB", 0};
            }
            if (i >= 1 && i <= 5) {
                const auto bar = skillBarSlots();
                const auto& bs = bar[static_cast<std::size_t>(i - 1)];
                return {bs.token, bs.skillId};
            }
            return {"", 0};
        };

#ifndef __EMSCRIPTEN__
        const auto touchBarSlots = skillBarSlots();
        const std::string touchCtx = touchContextAction();
        const bool touchCombatMap = onCombatMap();
        ui::TouchLayout touchLayout{};
        std::vector<ui::TouchMenuRow> touchMenuRows;
        if (screen == ClientScreen::IN_WORLD && touchControlsVisible) {
            float safeTop = 0.0f, safeRight = 0.0f, safeBottom = 0.0f, safeLeft = 0.0f;
            SDL_Rect safeRect{};
            if (SDL_GetWindowSafeArea(window, &safeRect) && safeRect.w > 0 && safeRect.h > 0) {
                safeLeft = std::max(0.0f, static_cast<float>(safeRect.x) * mouseToLogicalX);
                safeTop = std::max(0.0f, static_cast<float>(safeRect.y) * mouseToLogicalY);
                safeRight = std::max(0.0f, static_cast<float>(rawSw - (safeRect.x + safeRect.w)) * mouseToLogicalX);
                safeBottom = std::max(0.0f, static_cast<float>(rawSh - (safeRect.y + safeRect.h)) * mouseToLogicalY);
            }
            ui::TouchLayoutInput tIn;
            tIn.screenW = static_cast<float>(sw);
            tIn.screenH = static_cast<float>(sh);
            tIn.safeTop = safeTop;
            tIn.safeRight = safeRight;
            tIn.safeBottom = safeBottom;
            tIn.safeLeft = safeLeft;
            lastSafeLeft = safeLeft;
            lastSafeTop = safeTop;
            lastSafeRight = safeRight;
            lastSafeBottom = safeBottom;
            tIn.combatMap = touchCombatMap;
            tIn.portraitLayout = portraitTouchLayout(sw, sh);
            tIn.contextAction = touchCtx;
            if (game.actionCombat) {
                for (int s = 0; s < 5; ++s) {
                    tIn.skillVisible[static_cast<std::size_t>(s)] = (s < 4) || (touchBarSlots[static_cast<std::size_t>(s)].skillId > 0);
                }
            }
            tIn.hasPotion = resolveQuickSlot(0, nowMs).iconId > 0;
            tIn.hasPotion2 = resolveQuickSlot(1, nowMs).iconId > 0;
            tIn.cmdWheelOpen = touchState.cmdWheelOpen;
            touchLayout = ui::computeTouchLayout(tIn);

            if (touchState.menuOpen) {
                const bool isTerm = (render::ui::skinMode() == render::ui::SkinMode::Terminal);
                bool hasCustomTrade = false;
                const auto hudSt = customHudState();
                std::vector<int> menuHudIdx;
                if (!game.hud.empty()) {
                    menuHudIdx = ui::menuButtons(game.hud, hudSt);
                    for (int bi : menuHudIdx) {
                        const auto& b = game.hud.buttons[static_cast<std::size_t>(bi)];
                        if (b.id == "trades" || b.label == "Trade" || b.label == i18n::localizer().localizeContent("Trade")) hasCustomTrade = true;
                    }
                }
                touchMenuRows.push_back({"hdr_menu", tr("// MENU"), false, true, false, -1});
                touchMenuRows.push_back({"bag", tr("Items"), true, false, false, -1});
                touchMenuRows.push_back({"skills", tr("Skills"), true, false, false, -1});
                touchMenuRows.push_back({"quests", tr("Quests"), true, false, false, -1});
                touchMenuRows.push_back({"char", tr("Status"), true, false, false, -1});
                for (int bi : menuHudIdx) {
                    const auto& b = game.hud.buttons[static_cast<std::size_t>(bi)];
                    touchMenuRows.push_back({"hud", b.label.empty() ? "?" : b.label, ui::conditionHolds(b.enableWhen, hudSt), false, false, bi});
                }
                touchMenuRows.push_back({"chat", tr("Chat"), true, false, false, -1});
                if (!worldState.worldMapOverview.empty()) {
                    touchMenuRows.push_back({"map", tr("Map"), true, false, false, -1});
                }
                touchMenuRows.push_back({"social", tr("Party & Social"), true, false, false, -1});
                if (!hasCustomTrade) {
                    touchMenuRows.push_back({"market", tr("Market"), true, false, false, -1});
                }
                touchMenuRows.push_back({"hdr_sys", tr("// SYSTEM"), false, true, false, -1});
                touchMenuRows.push_back({"zoom", tr("Zoom"), true, false, false, -1});
                touchMenuRows.push_back({"settings", tr("Settings"), true, false, false, -1});
                touchMenuRows.push_back({"mute", (audioEngine && audioEngine->isMuted()) ? tr("Unmute") : tr("Mute"), true, false, false, -1});
                touchMenuRows.push_back({"unstuck", tr("Unstuck"), true, false, false, -1});
                touchMenuRows.push_back({"logout", tr("Log Out"), true, false, true, -1});
            }
        }
#endif

        const float wMapW = std::min(660.0f, static_cast<float>(sw) - 24.0f);
        const float wMapH = std::min(420.0f, static_cast<float>(sh) - 24.0f);
        const SDL_FRect wMapRect{(static_cast<float>(sw) - wMapW) * 0.5f, (static_cast<float>(sh) - wMapH) * 0.5f, wMapW, wMapH};
        const SDL_FRect wMapCloseRect{wMapRect.x + wMapRect.w - closeW - 8.0f, wMapRect.y + 6.0f, closeW, closeH};

        const float socW = std::min(460.0f, static_cast<float>(sw) - 24.0f);
        const float socH = 360.0f;
        const SDL_FRect socialRect{(static_cast<float>(sw) - socW) * 0.5f, (static_cast<float>(sh) - socH) * 0.5f, socW, socH};
        const SDL_FRect socialCloseRect{socialRect.x + socialRect.w - closeW - 8.0f, socialRect.y + 6.0f, closeW, closeH};

        const float tradeW = std::min(440.0f, static_cast<float>(sw) - 24.0f);
        const float tradeH = 320.0f;
        const SDL_FRect tradeRect{(static_cast<float>(sw) - tradeW) * 0.5f, (static_cast<float>(sh) - tradeH) * 0.5f, tradeW, tradeH};

        const float mktW = std::min(480.0f, static_cast<float>(sw) - 24.0f);
        const float mktH = 360.0f;
        const SDL_FRect marketRect{(static_cast<float>(sw) - mktW) * 0.5f, (static_cast<float>(sh) - mktH) * 0.5f, mktW, mktH};
        const SDL_FRect marketCloseRect{marketRect.x + marketRect.w - closeW - 8.0f, marketRect.y + 6.0f, closeW, closeH};
        const SDL_FRect marketRefreshRect{marketCloseRect.x - 80.0f, marketRect.y + 6.0f, 74.0f, closeH};
        const SDL_FRect marketPrevRect{marketRect.x + 16.0f, marketRect.y + marketRect.h - 44.0f, 74.0f, 38.0f};
        const SDL_FRect marketNextRect{marketRect.x + 98.0f, marketRect.y + marketRect.h - 44.0f, 74.0f, 38.0f};

        const float stlW = std::min(420.0f, static_cast<float>(sw) - 24.0f);
        const float stlH = 320.0f;
        const SDL_FRect stallRect{(static_cast<float>(sw) - stlW) * 0.5f, (static_cast<float>(sh) - stlH) * 0.5f, stlW, stlH};
        const SDL_FRect stallCloseRect{stallRect.x + stallRect.w - closeW - 8.0f, stallRect.y + 6.0f, closeW, closeH};

        const float textInW = std::min(400.0f, static_cast<float>(sw) - 24.0f);
        const float textInH = 170.0f;
        const SDL_FRect textInRect{(static_cast<float>(sw) - textInW) * 0.5f, (static_cast<float>(sh) - textInH) * 0.5f, textInW, textInH};

        struct GateUiLayout {
            SDL_FRect win{}, close{}, partTabs[3]{}, wordPanel{}, wordClip{}, wordScrollUp{}, wordScrollDn{}, statusPanel{}, questRow{}, bookmarkRow{}, eventRow{}, recentRow{};
            std::vector<SDL_FRect> footerBtns;
            std::vector<SDL_FRect> wordRects;
            std::vector<int> wordIndices;
            std::string partWords[3];
            int partPickedRow[3] = {-1, -1, -1};
            int questRowIdx = -1;
            int bookmarkRowIdx = -1;
            int eventRowIdx = -1;
            int recentRowIdx = -1;
            ui::GateWindowText text;  // the script's Theme/Shape/Danger/Depth/Party lines, for the STATUS panel
            std::string helperText;
            float maxScroll = 0.0f;
            bool scrollable = false;
        };
        auto layoutGateUi = [&](const protocol::PluginWindowDto& pw) -> GateUiLayout {
            GateUiLayout g;
            const float winW = std::min(740.0f, static_cast<float>(sw) - 20.0f);
            const float winH = std::min(440.0f, static_cast<float>(sh) - 20.0f);
            g.win = SDL_FRect{(static_cast<float>(sw) - winW) * 0.5f, (static_cast<float>(sh) - winH) * 0.5f, winW, winH};
            g.close = SDL_FRect{g.win.x + winW - 84.0f, g.win.y + 8.0f, 74.0f, 34.0f};

            // Top 3 Part A / B / C slot tabs
            const float slotsY = g.win.y + 46.0f;
            const float slotsH = 48.0f;
            const float slotGap = 8.0f;
            const float slotW = (winW - 28.0f - 2.0f * slotGap) / 3.0f;
            for (int p = 0; p < 3; ++p) {
                g.partTabs[p] = SDL_FRect{g.win.x + 14.0f + static_cast<float>(p) * (slotW + slotGap), slotsY, slotW, slotsH};
            }

            // Middle: left WORD panel (~42%) + right STATUS panel (~55%)
            const float midY = slotsY + slotsH + 10.0f;
            const float botH = 86.0f;
            const float midH = std::max(140.0f, g.win.y + winH - botH - midY - 6.0f);
            const float leftW = std::floor((winW - 36.0f) * 0.43f);
            const float rightW = (winW - 36.0f) - leftW;
            g.wordPanel = SDL_FRect{g.win.x + 14.0f, midY, leftW, midH};
            g.statusPanel = SDL_FRect{g.wordPanel.x + leftW + 8.0f, midY, rightW, midH};

            // Parse rows by prefix ("t:", "s:", "d:", "e", "r:")
            std::vector<int> partBuckets[3];
            for (int i = 0; i < static_cast<int>(pw.rows.size()); ++i) {
                const auto& r = pw.rows[static_cast<std::size_t>(i)];
                auto extractWord = [](const std::string& val) {
                    const auto pos = val.find(" - ");
                    return pos == std::string::npos ? val : val.substr(0, pos);
                };
                if (r.action.rfind("t:", 0) == 0 || r.label.find("Theme") != std::string::npos) {
                    partBuckets[0].push_back(i);
                    if (r.label.rfind("> ", 0) == 0) { g.partPickedRow[0] = i; g.partWords[0] = extractWord(r.value); }
                } else if (r.action.rfind("s:", 0) == 0 || r.label.find("Shape") != std::string::npos) {
                    partBuckets[1].push_back(i);
                    if (r.label.rfind("> ", 0) == 0) { g.partPickedRow[1] = i; g.partWords[1] = extractWord(r.value); }
                } else if (r.action.rfind("d:", 0) == 0 || r.label.find("Danger") != std::string::npos) {
                    partBuckets[2].push_back(i);
                    if (r.label.rfind("> ", 0) == 0) { g.partPickedRow[2] = i; g.partWords[2] = extractWord(r.value); }
                } else if (r.action.rfind("q:", 0) == 0 && g.questRowIdx < 0) {
                    g.questRowIdx = i;
                } else if (r.action == "e") {
                    g.eventRowIdx = i;
                } else if (r.action.rfind("b:", 0) == 0 && g.bookmarkRowIdx < 0) {
                    g.bookmarkRowIdx = i;
                } else if (r.action.rfind("r:", 0) == 0 && g.recentRowIdx < 0) {
                    g.recentRowIdx = i;
                }
            }
            g.text = ui::parseGateWindowLines(pw.lines);
            bool filled[3] = {!g.partWords[0].empty(), !g.partWords[1].empty(), !g.partWords[2].empty()};
            g.helperText = ui::gateHelperText(g.text, gateActivePart, filled);

            const int activePart = std::clamp(gateActivePart, 0, 2);
            const auto& activeRows = partBuckets[activePart];
            const float listTop = g.wordPanel.y + 26.0f;
            const float listH = std::max(40.0f, g.wordPanel.h - 32.0f);
            constexpr float rowH = 38.0f;
            constexpr float rowGap = 4.0f;
            const float totalH = static_cast<float>(activeRows.size()) * (rowH + rowGap);
            g.scrollable = totalH > listH + 1.0f;
            g.maxScroll = g.scrollable ? std::max(0.0f, totalH - listH) : 0.0f;
            const float scrollClamped = std::clamp(gateWordScroll, 0.0f, g.maxScroll);
            const float scrollColW = g.scrollable ? 44.0f : 0.0f;
            g.wordClip = SDL_FRect{g.wordPanel.x + 6.0f, listTop, g.wordPanel.w - 12.0f - scrollColW, listH};
            if (g.scrollable) {
                g.wordScrollUp = SDL_FRect{g.wordPanel.x + g.wordPanel.w - 44.0f, listTop, 38.0f, 38.0f};
                g.wordScrollDn = SDL_FRect{g.wordPanel.x + g.wordPanel.w - 44.0f, listTop + listH - 38.0f, 38.0f, 38.0f};
            }
            for (std::size_t idx = 0; idx < activeRows.size(); ++idx) {
                const float ry = listTop + static_cast<float>(idx) * (rowH + rowGap) - scrollClamped;
                const SDL_FRect rr{g.wordClip.x, ry, g.wordClip.w, rowH};
                if (rr.y + rr.h >= g.wordClip.y && rr.y <= g.wordClip.y + g.wordClip.h) {
                    g.wordRects.push_back(rr);
                    g.wordIndices.push_back(activeRows[idx]);
                }
            }

            // Bookmark, Event Gate & Recent quick rows at bottom of STATUS panel
            float quickY = g.statusPanel.y + g.statusPanel.h - 6.0f;
            if (g.recentRowIdx >= 0) {
                quickY -= 26.0f;
                g.recentRow = SDL_FRect{g.statusPanel.x + 8.0f, quickY, g.statusPanel.w - 16.0f, 24.0f};
                quickY -= 3.0f;
            }
            if (g.eventRowIdx >= 0) {
                quickY -= 26.0f;
                g.eventRow = SDL_FRect{g.statusPanel.x + 8.0f, quickY, g.statusPanel.w - 16.0f, 24.0f};
                quickY -= 3.0f;
            }
            if (g.bookmarkRowIdx >= 0) {
                quickY -= 26.0f;
                g.bookmarkRow = SDL_FRect{g.statusPanel.x + 8.0f, quickY, g.statusPanel.w - 16.0f, 24.0f};
                quickY -= 3.0f;
            }
            if (g.questRowIdx >= 0) {
                quickY -= 26.0f;
                g.questRow = SDL_FRect{g.statusPanel.x + 8.0f, quickY, g.statusPanel.w - 16.0f, 24.0f};
            }

            // Footer buttons (up to 6: Gate In, Save/Unsave, Random, Share, Clear, Close)
            const int nBtns = std::min(6, static_cast<int>(pw.buttons.size()));
            if (nBtns > 0) {
                const float btnY = g.win.y + winH - 46.0f;
                const float btnGap = 6.0f;
                const float btnW = (winW - 28.0f - static_cast<float>(nBtns - 1) * btnGap) / static_cast<float>(nBtns);
                for (int bi = 0; bi < nBtns; ++bi) {
                    g.footerBtns.push_back(SDL_FRect{g.win.x + 14.0f + static_cast<float>(bi) * (btnW + btnGap), btnY, btnW, 38.0f});
                }
            }
            return g;
        };

        struct ForgeUiLayout {
            SDL_FRect win{}, close{};
            SDL_FRect gearPanel{}, typePanel{}, matPanel{};
            SDL_FRect gearClip{}, gearScrollUp{}, gearScrollDn{};
            std::vector<SDL_FRect> gearRects, typeRects, matRects, footerBtns;
            std::vector<int> gearIndices, typeIndices, matIndices;
            float maxScroll = 0.0f;
            bool scrollable = false;
        };
        auto layoutForgeUi = [&](const protocol::PluginWindowDto& pw) -> ForgeUiLayout {
            ForgeUiLayout f;
            const float winW = std::min(760.0f, static_cast<float>(sw) - 20.0f);
            const float winH = std::min(440.0f, static_cast<float>(sh) - 20.0f);
            f.win = SDL_FRect{(static_cast<float>(sw) - winW) * 0.5f, (static_cast<float>(sh) - winH) * 0.5f, winW, winH};
            f.close = SDL_FRect{f.win.x + winW - 84.0f, f.win.y + 8.0f, 74.0f, 34.0f};

            const float bannerY = f.win.y + 46.0f;
            const float bannerH = 42.0f;
            const float midY = bannerY + bannerH + 8.0f;
            const float botH = 52.0f;
            const float midH = std::max(140.0f, f.win.y + winH - botH - midY - 6.0f);
            const float innerW = winW - 44.0f;
            const float w1 = std::floor(innerW * 0.35f);
            const float w2 = std::floor(innerW * 0.31f);
            const float w3 = innerW - w1 - w2;
            f.gearPanel = SDL_FRect{f.win.x + 14.0f, midY, w1, midH};
            f.typePanel = SDL_FRect{f.gearPanel.x + w1 + 8.0f, midY, w2, midH};
            f.matPanel = SDL_FRect{f.typePanel.x + w2 + 8.0f, midY, w3, midH};

            std::vector<int> gearRows;
            for (int i = 0; i < static_cast<int>(pw.rows.size()); ++i) {
                const auto& r = pw.rows[static_cast<std::size_t>(i)];
                if (r.action.rfind("g:", 0) == 0) gearRows.push_back(i);
                else if (r.action.rfind("t:", 0) == 0) f.typeIndices.push_back(i);
                else if (r.action.rfind("m:", 0) == 0) f.matIndices.push_back(i);
            }

            const float listTop = f.gearPanel.y + 26.0f;
            const float listH = std::max(40.0f, f.gearPanel.h - 32.0f);
            constexpr float rowH = 38.0f;
            constexpr float rowGap = 4.0f;
            const float totalH = static_cast<float>(gearRows.size()) * (rowH + rowGap);
            f.scrollable = totalH > listH + 1.0f;
            f.maxScroll = f.scrollable ? std::max(0.0f, totalH - listH) : 0.0f;
            const float sc = std::clamp(forgeGearScroll, 0.0f, f.maxScroll);
            const float scrollColW = f.scrollable ? 40.0f : 0.0f;
            f.gearClip = SDL_FRect{f.gearPanel.x + 6.0f, listTop, f.gearPanel.w - 12.0f - scrollColW, listH};
            if (f.scrollable) {
                f.gearScrollUp = SDL_FRect{f.gearPanel.x + f.gearPanel.w - 40.0f, listTop, 34.0f, 34.0f};
                f.gearScrollDn = SDL_FRect{f.gearPanel.x + f.gearPanel.w - 40.0f, listTop + listH - 34.0f, 34.0f, 34.0f};
            }
            for (std::size_t idx = 0; idx < gearRows.size(); ++idx) {
                const float ry = listTop + static_cast<float>(idx) * (rowH + rowGap) - sc;
                const SDL_FRect rr{f.gearClip.x, ry, f.gearClip.w, rowH};
                if (rr.y + rr.h >= f.gearClip.y && rr.y <= f.gearClip.y + f.gearClip.h) {
                    f.gearRects.push_back(rr);
                    f.gearIndices.push_back(gearRows[idx]);
                }
            }
            for (std::size_t idx = 0; idx < f.typeIndices.size(); ++idx) {
                const float ry = listTop + static_cast<float>(idx) * (rowH + rowGap);
                f.typeRects.push_back(SDL_FRect{f.typePanel.x + 6.0f, ry, f.typePanel.w - 12.0f, rowH});
            }
            for (std::size_t idx = 0; idx < f.matIndices.size(); ++idx) {
                const float ry = listTop + static_cast<float>(idx) * (rowH + rowGap);
                f.matRects.push_back(SDL_FRect{f.matPanel.x + 6.0f, ry, f.matPanel.w - 12.0f, rowH});
            }

            const int nBtns = std::min(4, static_cast<int>(pw.buttons.size()));
            if (nBtns > 0) {
                const float btnY = f.win.y + winH - 46.0f;
                const float btnGap = 8.0f;
                const float btnW = (winW - 28.0f - static_cast<float>(nBtns - 1) * btnGap) / static_cast<float>(nBtns);
                for (int bi = 0; bi < nBtns; ++bi) {
                    f.footerBtns.push_back(SDL_FRect{f.win.x + 14.0f + static_cast<float>(bi) * (btnW + btnGap), btnY, btnW, 38.0f});
                }
            }
            return f;
        };

        ui::PluginWindowLayout plugLayout;
        GateUiLayout gateLayout;
        ForgeUiLayout forgeLayout;
        const bool isGateUi = worldState.activePluginWindow.has_value() &&
            (worldState.activePluginWindow->id == "gate" || worldState.activePluginWindow->id == "script:gate");
        const bool isForgeUi = worldState.activePluginWindow.has_value() &&
            (worldState.activePluginWindow->id == "forge" || worldState.activePluginWindow->id == "script:forge");
        if (isForgeUi && !prevForgeUiOpen) {
            forgeStep = 0;
            forgeGearIdx = 0;
            forgeTypeIdx = 0;
            forgeBtnIdx = 0;
        }
        prevForgeUiOpen = isForgeUi;
        if (worldState.activePluginWindow.has_value()) {
            const auto& pwin = *worldState.activePluginWindow;
            if (worldState.pluginWindowSerial != pluginWindowSeen) {
                pluginWindowSeen = worldState.pluginWindowSerial;
                const std::string key = pwin.id + "\n" + pwin.title;
                if (key != pluginViewKey) {
                    pluginScroll = 0.0f;
                    gateWordScroll = 0.0f;
                    forgeGearScroll = 0.0f;
                    gateActivePart = 0;
                    focusedPluginButton = 0;
                }
                pluginViewKey = key;
                activePluginInputIdx = 0;
            }
            if (isGateUi) {
                gateLayout = layoutGateUi(pwin);
                gateWordScroll = std::clamp(gateWordScroll, 0.0f, gateLayout.maxScroll);
            } else if (isForgeUi) {
                forgeLayout = layoutForgeUi(pwin);
                forgeGearScroll = std::clamp(forgeGearScroll, 0.0f, forgeLayout.maxScroll);
            } else {
                plugLayout = ui::layoutPluginWindow(pwin, static_cast<float>(sw), static_cast<float>(sh), pluginScroll, measureUiText);
                pluginScroll = plugLayout.scroll;
            }
        } else {
            pluginViewKey.clear();
        }
        const SDL_FRect plugRect{plugLayout.window.x, plugLayout.window.y, plugLayout.window.w, plugLayout.window.h};

        const float trW = std::min(380.0f, static_cast<float>(sw) - 24.0f);
        const float trH = 210.0f;
        const SDL_FRect trainRepRect{(static_cast<float>(sw) - trW) * 0.5f, (static_cast<float>(sh) - trH) * 0.5f, trW, trH};

        bool hasUltimates = !worldState.learnedUltimateSkillIds.empty();
        if (!hasUltimates) {
            for (const auto& [_, sk] : actionSkillCatalog) {
                if (!sk.ultimateStyle.empty()) { hasUltimates = true; break; }
            }
        }
        const bool hasPassives = !game.equipmentPassives.empty();
        const float skW = std::min(500.0f, static_cast<float>(sw) - 24.0f);
        const float desiredSkH = 210.0f + (hasUltimates ? 104.0f : 0.0f) + (hasPassives ? 126.0f : 0.0f);
        const float skH = std::min(desiredSkH, static_cast<float>(sh) - (touchControlsVisible ? 84.0f : 24.0f));
        const float skY = std::clamp((static_cast<float>(sh) - skH) * 0.5f, touchControlsVisible ? 74.0f : 12.0f, std::max(12.0f, static_cast<float>(sh) - skH - 12.0f));
        const SDL_FRect skillsRect{(static_cast<float>(sw) - skW) * 0.5f, skY, skW, skH};
        const SDL_FRect skillsCloseRect{skillsRect.x + skillsRect.w - closeW - 8.0f, skillsRect.y + 6.0f, closeW, closeH};

        const float setW = std::min(340.0f, static_cast<float>(sw) - 24.0f);
        const float setH = std::min(534.0f, static_cast<float>(sh) - 16.0f);
        const SDL_FRect setRect{(static_cast<float>(sw) - setW) * 0.5f, std::max(8.0f, (static_cast<float>(sh) - setH) * 0.5f), setW, setH};
        const SDL_FRect setCloseRect{setRect.x + setRect.w - closeW - 8.0f, setRect.y + 6.0f, closeW, closeH};

        const float ctlW = std::min(560.0f, static_cast<float>(sw) - 24.0f);
        const float ctlH = std::min(430.0f, static_cast<float>(sh) - 16.0f);
        const SDL_FRect controlsRect{(static_cast<float>(sw) - ctlW) * 0.5f, std::max(8.0f, (static_cast<float>(sh) - ctlH) * 0.5f), ctlW, ctlH};
        const SDL_FRect controlsCloseRect{controlsRect.x + controlsRect.w - closeW - 8.0f, controlsRect.y + 6.0f, closeW, closeH};

        const float appW = std::min(420.0f, static_cast<float>(sw) - 24.0f);
        const float appH = std::min(356.0f, static_cast<float>(sh) - 16.0f);
        const SDL_FRect appRect{(static_cast<float>(sw) - appW) * 0.5f, (static_cast<float>(sh) - appH) * 0.5f, appW, appH};
        const SDL_FRect appCloseRect{appRect.x + appRect.w - closeW - 8.0f, appRect.y + 6.0f, closeW, closeH};

        const float bankW = std::min(290.0f, static_cast<float>(sw) - 20.0f);
        const float bankH = 330.0f;
        const SDL_FRect bankRect{std::max(12.0f, (static_cast<float>(sw) - bankW) * 0.5f - (inventoryOpen && sw > 720 ? 155.0f : 0.0f)), 58.0f, bankW, bankH};
        const SDL_FRect bankCloseRect{bankRect.x + bankRect.w - closeW - 8.0f, bankRect.y + 6.0f, closeW, closeH};
        const SDL_FRect bankBagRect{bankCloseRect.x - 56.0f, bankRect.y + 6.0f, 50.0f, closeH};
        const SDL_FRect bankWithdrawRect{bankRect.x + 12.0f, bankRect.y + bankRect.h - 46.0f, 128.0f, 40.0f};

        const float craftW = std::min(390.0f, static_cast<float>(sw) - 24.0f);
        const float craftH = 340.0f;
        const SDL_FRect craftRect{std::max(12.0f, (static_cast<float>(sw) - craftW) * 0.5f), 58.0f, craftW, craftH};
        const SDL_FRect craftCloseRect{craftRect.x + craftRect.w - closeW - 8.0f, craftRect.y + 6.0f, closeW, closeH};
        const SDL_FRect craftPrevRect{craftRect.x + 14.0f, craftRect.y + craftRect.h - 44.0f, 74.0f, 38.0f};
        const SDL_FRect craftNextRect{craftRect.x + 96.0f, craftRect.y + craftRect.h - 44.0f, 74.0f, 38.0f};

        const float questW = std::min(340.0f, static_cast<float>(sw) - 24.0f);
        const float questH = 300.0f;
        const float questX = portraitModal ? ((static_cast<float>(sw) - questW) * 0.5f) : 12.0f;
        const float questY = portraitModal
            ? std::clamp((static_cast<float>(sh) - questH) * 0.5f, 16.0f, std::max(16.0f, static_cast<float>(sh) - questH - 16.0f))
            : 128.0f;
        const SDL_FRect questRect{questX, questY, questW, questH};
        const SDL_FRect questCloseRect{questRect.x + questRect.w - closeW - 8.0f, questRect.y + 6.0f, closeW, closeH};

        auto filteredRecipes = [&]() {
            std::vector<const world::RecipeSummary*> out;
            const std::string& st = worldState.activeCraftingStation;
            for (const auto& [_, r] : recipeCatalog) {
                if (st.empty() || st == "ANYWHERE" || r.stationType == st || r.stationType == "ANYWHERE") {
                    out.push_back(&r);
                }
            }
            std::sort(out.begin(), out.end(), [](const auto* a, const auto* b) { return a->id < b->id; });
            return out;
        };

        auto handleWorldTap = [&](float mx, float my, bool fromMouse = false) {
            if (tapCustomHud(mx, my)) return;
            if (worldState.activeTextInput.has_value()) {
                const SDL_FRect okBtn{textInRect.x + 16.0f, textInRect.y + textInRect.h - 42.0f, 120.0f, 28.0f};
                const SDL_FRect cancelBtn{textInRect.x + textInRect.w - 136.0f, textInRect.y + textInRect.h - 42.0f, 120.0f, 28.0f};
                if (pointInRect(mx, my, okBtn)) {
                    const int eid = worldState.activeTextInput->eventId;
                    const std::string val = worldState.textInputDraft;
                    worldState.activeTextInput.reset();
                    worldState.textInputDraft.clear();
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::SubmitTextInputPacket{eid, val, false}));
                    }
                } else if (pointInRect(mx, my, cancelBtn)) {
                    const int eid = worldState.activeTextInput->eventId;
                    worldState.activeTextInput.reset();
                    worldState.textInputDraft.clear();
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::SubmitTextInputPacket{eid, "", true}));
                    }
                }
                return;
            }
            if (worldState.activePluginWindow.has_value() && isGateUi) {
                const auto& pw = *worldState.activePluginWindow;
                if (pointInRect(mx, my, gateLayout.close)) {
                    const std::string wid = pw.id;
                    worldState.activePluginWindow.reset();
                    worldState.pluginInputValues.clear();
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::PluginWindowClosedPacket{wid}));
                    }
                    return;
                }
                for (int p = 0; p < 3; ++p) {
                    if (pointInRect(mx, my, gateLayout.partTabs[p])) {
                        gateActivePart = p;
                        gateWordScroll = 0.0f;
#ifdef __EMSCRIPTEN__
                        EM_ASM({ window.__morganaPlayTone?.('gate_lock'); });
#endif
                        return;
                    }
                }
                if (gateLayout.scrollable && pointInRect(mx, my, gateLayout.wordScrollUp)) {
                    gateWordScroll = std::max(0.0f, gateWordScroll - 84.0f);
                    return;
                }
                if (gateLayout.scrollable && pointInRect(mx, my, gateLayout.wordScrollDn)) {
                    gateWordScroll = std::min(gateLayout.maxScroll, gateWordScroll + 84.0f);
                    return;
                }
                if (online && ws.isConnected()) {
                    for (std::size_t wi = 0; wi < gateLayout.wordRects.size(); ++wi) {
                        if (pointInRect(mx, my, gateLayout.wordRects[wi]) && pointInRect(mx, my, gateLayout.wordClip)) {
                            const auto& row = pw.rows[static_cast<std::size_t>(gateLayout.wordIndices[wi])];
                            if (!row.action.empty()) {
                                sendPluginAction(pw.id, row.action);
#ifdef __EMSCRIPTEN__
                                EM_ASM({ window.__morganaPlayTone?.('gate_lock'); });
#endif
                                // Auto-advance to the next empty Part slot for smooth 3-tap gate entry.
                                for (int step = 1; step <= 2; ++step) {
                                    const int nextP = (gateActivePart + step) % 3;
                                    if (gateLayout.partWords[nextP].empty()) {
                                        gateActivePart = nextP;
                                        gateWordScroll = 0.0f;
                                        break;
                                    }
                                }
                            }
                            return;
                        }
                    }
                    if (gateLayout.questRowIdx >= 0 && pointInRect(mx, my, gateLayout.questRow)) {
                        sendPluginAction(pw.id, pw.rows[static_cast<std::size_t>(gateLayout.questRowIdx)].action);
#ifdef __EMSCRIPTEN__
                        EM_ASM({ window.__morganaPlayTone?.('gate_warp'); });
#endif
                        return;
                    }
                    if (gateLayout.bookmarkRowIdx >= 0 && pointInRect(mx, my, gateLayout.bookmarkRow)) {
                        sendPluginAction(pw.id, pw.rows[static_cast<std::size_t>(gateLayout.bookmarkRowIdx)].action);
#ifdef __EMSCRIPTEN__
                        EM_ASM({ window.__morganaPlayTone?.('gate_warp'); });
#endif
                        return;
                    }
                    if (gateLayout.eventRowIdx >= 0 && pointInRect(mx, my, gateLayout.eventRow)) {
                        sendPluginAction(pw.id, pw.rows[static_cast<std::size_t>(gateLayout.eventRowIdx)].action);
#ifdef __EMSCRIPTEN__
                        EM_ASM({ window.__morganaPlayTone?.('gate_warp'); });
#endif
                        return;
                    }
                    if (gateLayout.recentRowIdx >= 0 && pointInRect(mx, my, gateLayout.recentRow)) {
                        sendPluginAction(pw.id, pw.rows[static_cast<std::size_t>(gateLayout.recentRowIdx)].action);
#ifdef __EMSCRIPTEN__
                        EM_ASM({ window.__morganaPlayTone?.('gate_warp'); });
#endif
                        return;
                    }
                    for (std::size_t bi = 0; bi < gateLayout.footerBtns.size(); ++bi) {
                        const auto& btn = pw.buttons[bi];
                        if (btn.enabled && pointInRect(mx, my, gateLayout.footerBtns[bi])) {
                            sendPluginAction(pw.id, btn.id);
#ifdef __EMSCRIPTEN__
                            if (btn.id == "open") EM_ASM({ window.__morganaPlayTone?.('gate_warp'); });
                            else EM_ASM({ window.__morganaPlayTone?.('gate_lock'); });
#endif
                            return;
                        }
                    }
                }
                if (pointInRect(mx, my, gateLayout.win)) return;
            }
            if (worldState.activePluginWindow.has_value() && isForgeUi) {
                const auto& pw = *worldState.activePluginWindow;
                if (pw.lines.size() >= 4) {
                    worldState.pluginInputValues["gear_key"] = pw.lines[2];
                    worldState.pluginInputValues["utype"] = pw.lines[3];
                }
                if (pointInRect(mx, my, forgeLayout.close)) {
                    const std::string wid = pw.id;
                    worldState.activePluginWindow.reset();
                    worldState.pluginInputValues.clear();
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::PluginWindowClosedPacket{wid}));
                    }
                    return;
                }
                if (forgeLayout.scrollable && pointInRect(mx, my, forgeLayout.gearScrollUp)) {
                    forgeGearScroll = std::max(0.0f, forgeGearScroll - 84.0f);
                    return;
                }
                if (forgeLayout.scrollable && pointInRect(mx, my, forgeLayout.gearScrollDn)) {
                    forgeGearScroll = std::min(forgeLayout.maxScroll, forgeGearScroll + 84.0f);
                    return;
                }
                if (online && ws.isConnected()) {
                    for (std::size_t gi = 0; gi < forgeLayout.gearRects.size(); ++gi) {
                        if (pointInRect(mx, my, forgeLayout.gearRects[gi]) && pointInRect(mx, my, forgeLayout.gearClip)) {
                            const auto& row = pw.rows[static_cast<std::size_t>(forgeLayout.gearIndices[gi])];
                            if (!row.action.empty() && row.action != "g:NONE") sendPluginAction(pw.id, row.action);
                            return;
                        }
                    }
                    for (std::size_t ti = 0; ti < forgeLayout.typeRects.size(); ++ti) {
                        if (pointInRect(mx, my, forgeLayout.typeRects[ti])) {
                            const auto& row = pw.rows[static_cast<std::size_t>(forgeLayout.typeIndices[ti])];
                            if (!row.action.empty()) sendPluginAction(pw.id, row.action);
                            return;
                        }
                    }
                    for (std::size_t bi = 0; bi < forgeLayout.footerBtns.size(); ++bi) {
                        const auto& btn = pw.buttons[bi];
                        if (btn.enabled && pointInRect(mx, my, forgeLayout.footerBtns[bi])) {
                            sendPluginAction(pw.id, btn.id);
                            return;
                        }
                    }
                }
                if (pointInRect(mx, my, forgeLayout.win)) return;
            }
            if (worldState.activePluginWindow.has_value()) {
                const auto& pw = *worldState.activePluginWindow;
                if (plugLayout.close.contains(mx, my)) {
                    const std::string wid = pw.id;
                    worldState.activePluginWindow.reset();
                    worldState.pluginInputValues.clear();
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::PluginWindowClosedPacket{wid}));
                    }
                    return;
                }
                if (plugLayout.scrollable && plugLayout.scrollUp.contains(mx, my)) {
                    pluginScroll = std::max(0.0f, pluginScroll - plugLayout.content.h * 0.75f);
                    return;
                }
                if (plugLayout.scrollable && plugLayout.scrollDown.contains(mx, my)) {
                    pluginScroll = std::min(plugLayout.maxScroll, pluginScroll + plugLayout.content.h * 0.75f);
                    return;
                }
                for (std::size_t i = 0; i < plugLayout.inputs.size(); ++i) {
                    if (plugLayout.inputs[i].contains(mx, my)) {
                        activePluginInputIdx = static_cast<int>(i);
                        return;
                    }
                }
                if (online && ws.isConnected()) {
                    for (std::size_t i = 0; i < plugLayout.buttons.size(); ++i) {
                        const auto& btn = pw.buttons[i];
                        if (btn.enabled && plugLayout.buttons[i].contains(mx, my)) {
                            sendPluginAction(pw.id, btn.id);
                            return;
                        }
                    }
                    for (const auto& tr : plugLayout.tapRows) {
                        if (tr.rect.contains(mx, my)) {
                            sendPluginAction(pw.id, tr.action);
                            return;
                        }
                    }
                }
                if (pointInRect(mx, my, plugRect)) return;
            }
            if (worldState.offlineTrainingReport.has_value()) {
                worldState.offlineTrainingReport.reset();
                return;
            }
            if (worldState.activePicture.has_value()) {
                worldState.activePicture.reset();
                return;
            }
            if (worldState.activeDialogue.has_value()) {
                const auto& dlg = *worldState.activeDialogue;
                if (dlg.choiceLabels.empty()) {
                    const SDL_FRect contRect{dlgRect.x + dlgRect.w - 172.0f, dlgRect.y + dlgRect.h - 44.0f, 156.0f, 34.0f};
                    if (pointInRect(mx, my, contRect) || pointInRect(mx, my, dlgRect)) {
                        chooseDialogue(-1);
                    }
                } else {
                    for (int i = 0; i < dlgChoiceCount; ++i) {
                        const SDL_FRect chRect = dlgChoiceRect(i);
                        if (pointInRect(mx, my, chRect)) {
                            chooseDialogue(i);
                            break;
                        }
                    }
                }
                return;
            }
            if (socialOpen) {
                if (pointInRect(mx, my, socialCloseRect)) {
                    socialOpen = false;
                    return;
                }
                const float tabW = (socialRect.w - 32.0f - 18.0f) / 4.0f;
                for (int t = 0; t < 4; ++t) {
                    const SDL_FRect tabR{socialRect.x + 16.0f + static_cast<float>(t) * (tabW + 6.0f), socialRect.y + 40.0f, tabW, 26.0f};
                    if (pointInRect(mx, my, tabR)) {
                        socialTab = t;
                        return;
                    }
                }
                const float btnY = socialRect.y + socialRect.h - 40.0f;
                const std::string targetName = selectedTargetPlayerName();
                if (socialTab == 0) {
                    const SDL_FRect xpBtn{socialRect.x + 16.0f, btnY, 102.0f, 28.0f};
                    const SDL_FRect invBtn{socialRect.x + 124.0f, btnY, 114.0f, 28.0f};
                    const SDL_FRect accBtn{socialRect.x + 244.0f, btnY, 96.0f, 28.0f};
                    const SDL_FRect lveBtn{socialRect.x + socialRect.w - 102.0f, btnY, 86.0f, 28.0f};
                    if (online && ws.isConnected()) {
                        if (pointInRect(mx, my, xpBtn)) { ws.sendText(protocol::encodeClientJson(protocol::PartyActionPacket{"TOGGLE_XP_SHARE", ""})); return; }
                        if (pointInRect(mx, my, invBtn) && !targetName.empty()) { ws.sendText(protocol::encodeClientJson(protocol::PartyActionPacket{"INVITE", targetName})); return; }
                        if (pointInRect(mx, my, accBtn)) { ws.sendText(protocol::encodeClientJson(protocol::PartyActionPacket{"ACCEPT", ""})); return; }
                        if (pointInRect(mx, my, lveBtn)) { ws.sendText(protocol::encodeClientJson(protocol::PartyActionPacket{"LEAVE", ""})); return; }
                    }
                } else if (socialTab == 1) {
                    const SDL_FRect refBtn{socialRect.x + 16.0f, btnY, 102.0f, 28.0f};
                    const SDL_FRect accBtn{socialRect.x + 124.0f, btnY, 108.0f, 28.0f};
                    const SDL_FRect lveBtn{socialRect.x + socialRect.w - 108.0f, btnY, 92.0f, 28.0f};
                    if (online && ws.isConnected()) {
                        if (pointInRect(mx, my, refBtn)) { ws.sendText(protocol::encodeClientJson(protocol::GuildActionPacket{"REFRESH", "", ""})); return; }
                        if (pointInRect(mx, my, accBtn)) { ws.sendText(protocol::encodeClientJson(protocol::GuildActionPacket{"ACCEPT", "", ""})); return; }
                        if (pointInRect(mx, my, lveBtn)) { ws.sendText(protocol::encodeClientJson(protocol::GuildActionPacket{"LEAVE", "", ""})); return; }
                    }
                } else if (socialTab == 2) {
                    const int fCount = std::min(6, static_cast<int>(worldState.friends.size()));
                    for (int i = 0; i < fCount; ++i) {
                        const SDL_FRect remBtn{socialRect.x + socialRect.w - 46.0f, socialRect.y + 78.0f + static_cast<float>(i) * 26.0f, 28.0f, 22.0f};
                        if (pointInRect(mx, my, remBtn) && online && ws.isConnected()) {
                            ws.sendText(protocol::encodeClientJson(protocol::FriendActionPacket{"REMOVE", worldState.friends[static_cast<std::size_t>(i)].name}));
                            return;
                        }
                    }
                    const SDL_FRect addBtn{socialRect.x + 16.0f, btnY, 120.0f, 28.0f};
                    const SDL_FRect ignBtn{socialRect.x + 142.0f, btnY, 128.0f, 28.0f};
                    const SDL_FRect refBtn{socialRect.x + socialRect.w - 102.0f, btnY, 86.0f, 28.0f};
                    if (online && ws.isConnected()) {
                        if (pointInRect(mx, my, addBtn) && !targetName.empty()) { ws.sendText(protocol::encodeClientJson(protocol::FriendActionPacket{"ADD", targetName})); return; }
                        if (pointInRect(mx, my, ignBtn) && !targetName.empty()) { ws.sendText(protocol::encodeClientJson(protocol::IgnoreActionPacket{"ADD", targetName})); return; }
                        if (pointInRect(mx, my, refBtn)) {
                            ws.sendText(protocol::encodeClientJson(protocol::FriendActionPacket{"REFRESH", ""}));
                            ws.sendText(protocol::encodeClientJson(protocol::IgnoreActionPacket{"REFRESH", ""}));
                            return;
                        }
                    }
                } else if (socialTab == 3) {
                    const int mCount = std::min(5, static_cast<int>(worldState.mailInbox.size()));
                    for (int i = 0; i < mCount; ++i) {
                        const SDL_FRect rowR{socialRect.x + 16.0f, socialRect.y + 76.0f + static_cast<float>(i) * 28.0f, socialRect.w - 32.0f, 24.0f};
                        if (pointInRect(mx, my, rowR)) {
                            selectedMailIdx = i;
                            const auto& mm = worldState.mailInbox[static_cast<std::size_t>(i)];
                            if (!mm.read && online && ws.isConnected()) {
                                ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{"READ", mm.id}));
                            }
                            return;
                        }
                    }
                    const SDL_FRect refBtn{socialRect.x + 16.0f, btnY, 96.0f, 28.0f};
                    const SDL_FRect clmBtn{socialRect.x + 120.0f, btnY, 108.0f, 28.0f};
                    const SDL_FRect delBtn{socialRect.x + socialRect.w - 108.0f, btnY, 92.0f, 28.0f};
                    if (online && ws.isConnected()) {
                        if (pointInRect(mx, my, refBtn)) { ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{"REFRESH", ""})); return; }
                        if (selectedMailIdx >= 0 && selectedMailIdx < static_cast<int>(worldState.mailInbox.size())) {
                            const auto& mm = worldState.mailInbox[static_cast<std::size_t>(selectedMailIdx)];
                            if (pointInRect(mx, my, clmBtn) && mm.attachedItem.has_value() && !mm.claimed) {
                                ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{"CLAIM", mm.id}));
                                return;
                            }
                            if (pointInRect(mx, my, delBtn)) {
                                ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{"DELETE", mm.id}));
                                return;
                            }
                        }
                    }
                }
                if (pointInRect(mx, my, socialRect)) return;
            }
            if (worldState.tradeSession.has_value()) {
                const float btnY = tradeRect.y + tradeRect.h - 40.0f;
                const SDL_FRect addBtn{tradeRect.x + 16.0f, btnY, 100.0f, 28.0f};
                const SDL_FRect lockBtn{tradeRect.x + 122.0f, btnY, 94.0f, 28.0f};
                const SDL_FRect confBtn{tradeRect.x + 222.0f, btnY, 100.0f, 28.0f};
                const SDL_FRect cancBtn{tradeRect.x + tradeRect.w - 102.0f, btnY, 86.0f, 28.0f};
                if (online && ws.isConnected()) {
                    if (pointInRect(mx, my, addBtn)) {
                        if (selectedInvSlot >= 0 && selectedInvSlot < static_cast<int>(worldState.inventorySlots.size()) &&
                            worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)].has_value()) {
                            ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"ADD_ITEM", "", selectedInvSlot, 1}));
                        } else if (!inventoryOpen) {
                            toggleInventory();
                        }
                        return;
                    }
                    if (pointInRect(mx, my, lockBtn)) { ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"LOCK", "", 0, 1})); return; }
                    if (pointInRect(mx, my, confBtn)) { ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"CONFIRM", "", 0, 1})); return; }
                    if (pointInRect(mx, my, cancBtn)) { ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"CANCEL", "", 0, 1})); return; }
                }
                if (pointInRect(mx, my, tradeRect)) return;
            }
            if (worldState.activeStall.has_value()) {
                if (pointInRect(mx, my, stallCloseRect)) {
                    worldState.activeStall.reset();
                    return;
                }
                const auto& st = *worldState.activeStall;
                const int gCount = std::min(6, static_cast<int>(st.goods.size()));
                for (int i = 0; i < gCount; ++i) {
                    const SDL_FRect actBtn{stallRect.x + stallRect.w - 76.0f, stallRect.y + 48.0f + static_cast<float>(i) * 36.0f + 4.0f, 60.0f, 26.0f};
                    if (pointInRect(mx, my, actBtn) && online && ws.isConnected()) {
                        const auto& g = st.goods[static_cast<std::size_t>(i)];
                        if (st.own) {
                            ws.sendText(protocol::encodeClientJson(protocol::SendChatPacket{"MAP", "/stall remove " + std::to_string(g.number)}));
                        } else {
                            ws.sendText(protocol::encodeClientJson(protocol::SendChatPacket{"MAP", "/stall buy " + st.ownerName + " " + std::to_string(g.number) + " 1"}));
                        }
                        return;
                    }
                }
                if (st.own && online && ws.isConnected()) {
                    const SDL_FRect toggleBtn{stallRect.x + 16.0f, stallRect.y + stallRect.h - 40.0f, 130.0f, 28.0f};
                    if (pointInRect(mx, my, toggleBtn)) {
                        ws.sendText(protocol::encodeClientJson(protocol::SendChatPacket{"MAP", st.open ? "/stall close" : "/stall open"}));
                        return;
                    }
                }
                if (pointInRect(mx, my, stallRect)) return;
            }
            if (marketOpen) {
                if (pointInRect(mx, my, marketCloseRect)) {
                    marketOpen = false;
                    return;
                }
                if (pointInRect(mx, my, marketRefreshRect) && online && ws.isConnected()) {
                    ws.sendText(protocol::encodeClientJson(protocol::MarketActionPacket{"BROWSE", "", -1, 1, 0}));
                    return;
                }
                const int total = static_cast<int>(worldState.marketListings.size());
                const int pageSize = 6;
                if (pointInRect(mx, my, marketPrevRect) && marketScrollOffset > 0) {
                    marketScrollOffset = std::max(0, marketScrollOffset - pageSize);
                    return;
                }
                if (pointInRect(mx, my, marketNextRect) && marketScrollOffset + pageSize < total) {
                    marketScrollOffset += pageSize;
                    return;
                }
                for (int row = 0; row < pageSize; ++row) {
                    const int idx = marketScrollOffset + row;
                    if (idx >= total) break;
                    const SDL_FRect actBtn{marketRect.x + marketRect.w - 82.0f, marketRect.y + 46.0f + static_cast<float>(row) * 42.0f + 6.0f, 66.0f, 28.0f};
                    if (pointInRect(mx, my, actBtn) && online && ws.isConnected()) {
                        const auto& ml = worldState.marketListings[static_cast<std::size_t>(idx)];
                        const std::string act = (ml.sellerCharacterId == worldState.localCharacterId) ? "CANCEL" : "BUY";
                        ws.sendText(protocol::encodeClientJson(protocol::MarketActionPacket{act, ml.id, -1, 1, 0}));
                        return;
                    }
                }
                if (pointInRect(mx, my, marketRect)) return;
            }
            if (guildBankOpen) {
                if (pointInRect(mx, my, bankCloseRect)) {
                    worldState.guildBankOpen = false;
                    selectedGuildBankSlot = -1;
                    return;
                }
                if (pointInRect(mx, my, bankBagRect)) {
                    toggleInventory();
                    return;
                }
                const float gridX = bankRect.x + 16.0f;
                const float gridY = bankRect.y + 40.0f;
                for (int i = 0; i < 20; ++i) {
                    const int col = i % 5;
                    const int row = i / 5;
                    const SDL_FRect slotRect{gridX + col * 52.0f, gridY + row * 52.0f, 46.0f, 46.0f};
                    if (pointInRect(mx, my, slotRect)) {
                        selectedGuildBankSlot = i;
                        return;
                    }
                }
                if (worldState.guild.has_value() && selectedGuildBankSlot >= 0 &&
                    selectedGuildBankSlot < static_cast<int>(worldState.guild->bankSlots.size()) &&
                    worldState.guild->bankSlots[static_cast<std::size_t>(selectedGuildBankSlot)].has_value() &&
                    pointInRect(mx, my, bankWithdrawRect) && online && ws.isConnected()) {
                    ws.sendText(protocol::encodeClientJson(protocol::GuildBankWithdrawPacket{selectedGuildBankSlot, 1}));
                    return;
                }
                const SDL_FRect upgBtn{bankRect.x + bankRect.w - 118.0f, bankRect.y + bankRect.h - 42.0f, 104.0f, 32.0f};
                if (pointInRect(mx, my, upgBtn) && online && ws.isConnected()) {
                    ws.sendText(protocol::encodeClientJson(protocol::GuildBankUpgradePacket{}));
                    return;
                }
                if (pointInRect(mx, my, bankRect)) return;
            }
            if (shopOpen) {
                if (pointInRect(mx, my, shopCloseRect)) {
                    worldState.activeShopId = 0;
                    shopScrollOffset = 0;
                    shopTab = 0;
                    return;
                }
                if (pointInRect(mx, my, shopBagRect)) {
                    toggleInventory();
                    return;
                }
                const auto sit = shopCatalog.find(worldState.activeShopId);
                const bool hasBuyback = (worldState.buybackShopId == worldState.activeShopId && !worldState.shopBuybacks.empty());
                if (!hasBuyback && shopTab == 2) shopTab = 0;
                if (pointInRect(mx, my, shopBuyTabRect)) {
                    shopTab = 0; shopScrollOffset = 0; focusedShopRow = 0; return;
                }
                if (pointInRect(mx, my, shopSellTabRect)) {
                    shopTab = 1; shopScrollOffset = 0; focusedShopRow = 0; return;
                }
                if (hasBuyback && pointInRect(mx, my, shopBuybackTabRect)) {
                    shopTab = 2; shopScrollOffset = 0; focusedShopRow = 0; return;
                }
                const int shopCurrencyId = (sit != shopCatalog.end() && sit->second.currencyItemId > 0)
                    ? sit->second.currencyItemId : currencyItemId;
                const int sellRatePct = (sit != shopCatalog.end()) ? sit->second.sellRatePercent : 50;
                if (shopTab == 1) {
                    const auto sellables = buildSellableEntries(shopCurrencyId, sellRatePct);
                    const int total = static_cast<int>(sellables.size());
                    if (pointInRect(mx, my, shopPrevRect) && shopScrollOffset > 0) {
                        shopScrollOffset = std::max(0, shopScrollOffset - shopPageSize);
                        return;
                    }
                    if (pointInRect(mx, my, shopNextRect) && shopScrollOffset + shopPageSize < total) {
                        shopScrollOffset += shopPageSize;
                        return;
                    }
                    for (int row = 0; row < shopPageSize; ++row) {
                        const int entryIdx = shopScrollOffset + row;
                        if (entryIdx >= total) break;
                        const float ry = shopRect.y + 66.0f + static_cast<float>(row) * 40.0f;
                        const SDL_FRect rowR{shopRect.x + 12.0f, ry, shopRect.w - 24.0f, 36.0f};
                        const SDL_FRect sellBtn{shopRect.x + shopRect.w - 76.0f, ry + 4.0f, 60.0f, 28.0f};
                        const auto& se = sellables[static_cast<std::size_t>(entryIdx)];
                        if (pointInRect(mx, my, sellBtn) && !se.bound && online && ws.isConnected()) {
                            focusedShopRow = entryIdx;
                            ws.sendText(protocol::encodeClientJson(protocol::ShopSellPacket{worldState.activeShopId, se.slotIdx, 1}));
                            return;
                        }
                        if (pointInRect(mx, my, rowR)) {
                            focusedShopRow = entryIdx;
                            return;
                        }
                    }
                } else if (shopTab == 2 && hasBuyback) {
                    const int total = static_cast<int>(worldState.shopBuybacks.size());
                    if (pointInRect(mx, my, shopPrevRect) && shopScrollOffset > 0) {
                        shopScrollOffset = std::max(0, shopScrollOffset - shopPageSize);
                        return;
                    }
                    if (pointInRect(mx, my, shopNextRect) && shopScrollOffset + shopPageSize < total) {
                        shopScrollOffset += shopPageSize;
                        return;
                    }
                    for (int row = 0; row < shopPageSize; ++row) {
                        const int entryIdx = shopScrollOffset + row;
                        if (entryIdx >= total) break;
                        const float ry = shopRect.y + 66.0f + static_cast<float>(row) * 40.0f;
                        const SDL_FRect buyBtn{shopRect.x + shopRect.w - 76.0f, ry + 4.0f, 60.0f, 28.0f};
                        if (pointInRect(mx, my, buyBtn) && online && ws.isConnected()) {
                            focusedShopRow = entryIdx;
                            ws.sendText(protocol::encodeClientJson(protocol::ShopBuybackPacket{worldState.activeShopId, entryIdx}));
                            return;
                        }
                    }
                } else if (sit != shopCatalog.end()) {
                    const auto& shop = sit->second;
                    const int total = static_cast<int>(shop.entries.size());
                    if (pointInRect(mx, my, shopPrevRect) && shopScrollOffset > 0) {
                        shopScrollOffset = std::max(0, shopScrollOffset - shopPageSize);
                        return;
                    }
                    if (pointInRect(mx, my, shopNextRect) && shopScrollOffset + shopPageSize < total) {
                        shopScrollOffset += shopPageSize;
                        return;
                    }
                    for (int row = 0; row < shopPageSize; ++row) {
                        const int entryIdx = shopScrollOffset + row;
                        if (entryIdx >= total) break;
                        const float ry = shopRect.y + 66.0f + static_cast<float>(row) * 40.0f;
                        const SDL_FRect buyBtn{shopRect.x + shopRect.w - 76.0f, ry + 4.0f, 60.0f, 28.0f};
                        if (pointInRect(mx, my, buyBtn) && online && ws.isConnected()) {
                            focusedShopRow = entryIdx;
                            ws.sendText(protocol::encodeClientJson(protocol::ShopBuyPacket{shop.id, entryIdx, 1}));
                            return;
                        }
                    }
                }
                if (pointInRect(mx, my, shopRect)) return;
            }
            if (worldMapOpen) {
                if (pointInRect(mx, my, wMapCloseRect)) {
                    worldMapOpen = false;
                    return;
                }
                if (pointInRect(mx, my, wMapRect)) return;
            }
            if (skillsOpen) {
                if (pointInRect(mx, my, skillsCloseRect)) {
                    skillsOpen = false;
                    return;
                }
                const int nUlts = std::min(6, static_cast<int>(worldState.learnedUltimateSkillIds.size()));
                if (nUlts > 0) {
                    const float ultStartY = skillsRect.y + 216.0f;
                    const float uw = (skillsRect.w - 40.0f) * 0.5f;
                    for (int i = 0; i < nUlts; ++i) {
                        const int col = i % 2;
                        const int row = i / 2;
                        const SDL_FRect uR{skillsRect.x + 16.0f + static_cast<float>(col) * (uw + 8.0f), ultStartY + static_cast<float>(row) * 44.0f, uw, 38.0f};
                        if (pointInRect(mx, my, uR)) {
                            const int sid = worldState.learnedUltimateSkillIds[static_cast<std::size_t>(i)];
                            const int nextSid = (worldState.equippedUltimateSkillId == sid) ? 0 : sid;
                            if (online && ws.isConnected()) {
                                ws.sendText(protocol::encodeClientJson(protocol::EquipUltimatePacket{nextSid}));
                            }
                            return;
                        }
                    }
                }
                if (pointInRect(mx, my, skillsRect)) return;
            }
            if (settingsOpen) {
                if (pointInRect(mx, my, setCloseRect)) {
                    settingsOpen = false;
                    return;
                }
                const SDL_FRect bgmMinus{setRect.x + 170.0f, setRect.y + 52.0f, 28.0f, 24.0f};
                const SDL_FRect bgmPlus{setRect.x + 280.0f, setRect.y + 52.0f, 28.0f, 24.0f};
                const SDL_FRect sfxMinus{setRect.x + 170.0f, setRect.y + 88.0f, 28.0f, 24.0f};
                const SDL_FRect sfxPlus{setRect.x + 280.0f, setRect.y + 88.0f, 28.0f, 24.0f};
                const SDL_FRect muteBtnR{setRect.x + 16.0f, setRect.y + 124.0f, 146.0f, 28.0f};
                const SDL_FRect mmBtnR{setRect.x + 176.0f, setRect.y + 124.0f, 146.0f, 28.0f};
                const SDL_FRect nightBtnR{setRect.x + 16.0f, setRect.y + 158.0f, 146.0f, 28.0f};
                const SDL_FRect zoomBtnR{setRect.x + 176.0f, setRect.y + 158.0f, 146.0f, 28.0f};
                const SDL_FRect chatFadeBtnR{setRect.x + 16.0f, setRect.y + 192.0f, 146.0f, 28.0f};
                const SDL_FRect autoLootBtnR{setRect.x + 176.0f, setRect.y + 192.0f, 146.0f, 28.0f};
                const SDL_FRect shakeBtnR{setRect.x + 16.0f, setRect.y + 226.0f, 146.0f, 28.0f};
                const SDL_FRect rumbleBtnR{setRect.x + 176.0f, setRect.y + 226.0f, 146.0f, 28.0f};
                const SDL_FRect safeBtnR{setRect.x + 16.0f, setRect.y + 260.0f, 146.0f, 28.0f};
                const SDL_FRect appBtnR{setRect.x + 176.0f, setRect.y + 260.0f, 146.0f, 28.0f};
                const SDL_FRect autoPotBtnR{setRect.x + 16.0f, setRect.y + 298.0f, 146.0f, 28.0f};
                const SDL_FRect cbBtnR{setRect.x + 176.0f, setRect.y + 298.0f, 146.0f, 28.0f};
                const SDL_FRect camBtnR{setRect.x + 16.0f, setRect.y + 336.0f, 146.0f, 28.0f};
                const SDL_FRect crtBtnR{setRect.x + 176.0f, setRect.y + 336.0f, 146.0f, 28.0f};
                const SDL_FRect redMotionBtnR{setRect.x + 16.0f, setRect.y + 374.0f, 146.0f, 28.0f};
                const SDL_FRect hcBtnR{setRect.x + 176.0f, setRect.y + 374.0f, 146.0f, 28.0f};
                const SDL_FRect captionsBtnR{setRect.x + 16.0f, setRect.y + 412.0f, 146.0f, 28.0f};
                const SDL_FRect controlsBtnR{setRect.x + 176.0f, setRect.y + 412.0f, 146.0f, 28.0f};
                const SDL_FRect languageBtnR{setRect.x + 16.0f, setRect.y + 450.0f, 306.0f, 28.0f};
                const SDL_FRect logoutBtnR{setRect.x + 16.0f, setRect.y + 488.0f, 306.0f, 30.0f};
                if (pointInRect(mx, my, languageBtnR)) { cycleLanguage(); return; }
                if (pointInRect(mx, my, camBtnR)) {
                    if (!game.cameraLock) {
                        cameraTilt = (cameraTilt + 1) % 3;
                        cameraTiltChosen = true;
                        savePersistedSettings();
                    }
                    return;
                }
                if (pointInRect(mx, my, crtBtnR)) { crtOverlay = !crtOverlay; savePersistedSettings(); return; }
                if (pointInRect(mx, my, redMotionBtnR)) {
                    reducedMotion = !reducedMotion;
                    if (reducedMotion) {
                        shakeIntensity = 0.0f;
                        hitStopRemainingSec = 0.0f;
                        screenFlashAlpha = 0.0f;
                        glitchBurstStartMs = 0;
                    }
                    savePersistedSettings();
                    return;
                }
                if (pointInRect(mx, my, hcBtnR)) {
                    highContrast = !highContrast;
                    render::ui::setHighContrast(highContrast);
                    savePersistedSettings();
                    return;
                }
                if (pointInRect(mx, my, captionsBtnR)) {
                    soundCaptions = !soundCaptions;
                    if (!soundCaptions) activeCaptions.clear();
                    savePersistedSettings();
                    return;
                }
                if (pointInRect(mx, my, controlsBtnR)) {
                    controlsOpen = true;
                    settingsOpen = false;
                    listeningAction.reset();
                    focusedControlRow = 0;
                    return;
                }
                if (audioEngine && pointInRect(mx, my, bgmMinus)) { audioEngine->setBgmVolume(audioEngine->bgmVolume() - 0.1f); savePersistedSettings(); return; }
                if (audioEngine && pointInRect(mx, my, bgmPlus)) { audioEngine->setBgmVolume(audioEngine->bgmVolume() + 0.1f); savePersistedSettings(); return; }
                if (audioEngine && pointInRect(mx, my, sfxMinus)) { audioEngine->setSfxVolume(audioEngine->sfxVolume() - 0.1f); savePersistedSettings(); return; }
                if (audioEngine && pointInRect(mx, my, sfxPlus)) { audioEngine->setSfxVolume(audioEngine->sfxVolume() + 0.1f); savePersistedSettings(); return; }
                if (pointInRect(mx, my, muteBtnR)) { toggleMute(); return; }
                if (pointInRect(mx, my, mmBtnR)) { minimapVisible = !minimapVisible; savePersistedSettings(); return; }
                if (pointInRect(mx, my, nightBtnR)) { nightMode = !nightMode; daylight = nightMode ? 0.35f : 1.0f; return; }
                if (pointInRect(mx, my, zoomBtnR)) { zoomSetting = core::WorldZoom::nextSetting(zoomSetting); savePersistedSettings(); return; }
                if (pointInRect(mx, my, chatFadeBtnR)) { ephemeralChat = !ephemeralChat; savePersistedSettings(); return; }
                if (pointInRect(mx, my, autoLootBtnR)) { autoLootEnabled = !autoLootEnabled; savePersistedSettings(); return; }
                if (pointInRect(mx, my, shakeBtnR)) { screenShakeEnabled = !screenShakeEnabled; if (!screenShakeEnabled) shakeIntensity = 0.0f; savePersistedSettings(); return; }
                if (pointInRect(mx, my, rumbleBtnR)) { rumbleEnabled = !rumbleEnabled; savePersistedSettings(); return; }
                if (pointInRect(mx, my, safeBtnR)) { tvSafeArea = !tvSafeArea; savePersistedSettings(); return; }
                if (pointInRect(mx, my, autoPotBtnR)) {
                    autoPotionThresholdPercent = (autoPotionThresholdPercent == 0) ? 35 : (autoPotionThresholdPercent == 35 ? 50 : 0);
                    savePersistedSettings();
                    return;
                }
                if (pointInRect(mx, my, cbBtnR)) { colorblindPalette = !colorblindPalette; savePersistedSettings(); return; }
                if (appearanceCatalog.has_value() && pointInRect(mx, my, appBtnR)) { toggleAppearance(); return; }
                if (pointInRect(mx, my, logoutBtnR)) { logout(); return; }
            }
            if (controlsOpen) {
                if (pointInRect(mx, my, controlsCloseRect) || !pointInRect(mx, my, controlsRect)) {
                    listeningAction.reset();
                    controlsOpen = false;
                    return;
                }
                const SDL_FRect glyphBtnR{controlsRect.x + 16.0f, controlsRect.y + 72.0f, 166.0f, 28.0f};
                const SDL_FRect dzMinusR{controlsRect.x + 286.0f, controlsRect.y + 72.0f, 28.0f, 28.0f};
                const SDL_FRect dzPlusR{controlsRect.x + 368.0f, controlsRect.y + 72.0f, 28.0f, 28.0f};
                const SDL_FRect resetBtnR{controlsRect.x + 410.0f, controlsRect.y + 72.0f, 134.0f, 28.0f};
                if (pointInRect(mx, my, glyphBtnR)) {
                    gamepadMapping.glyphOverride = (gamepadMapping.glyphOverride + 1) % 4;
                    savePersistedSettings();
                    return;
                }
                if (pointInRect(mx, my, dzMinusR)) {
                    gamepadMapping.stickDeadzone -= 0.05f;
                    gamepadMapping.clampThresholds();
                    savePersistedSettings();
                    return;
                }
                if (pointInRect(mx, my, dzPlusR)) {
                    gamepadMapping.stickDeadzone += 0.05f;
                    gamepadMapping.clampThresholds();
                    savePersistedSettings();
                    return;
                }
                if (pointInRect(mx, my, resetBtnR)) {
                    gamepadMapping.resetDefaults();
                    listeningAction.reset();
                    savePersistedSettings();
                    return;
                }
                const float colW = (controlsRect.w - 44.0f) * 0.5f;
                for (std::size_t i = 0; i < core::GamepadMapping::kActionCount; ++i) {
                    const int col = static_cast<int>(i / 6);
                    const int row = static_cast<int>(i % 6);
                    const float rx = controlsRect.x + 16.0f + static_cast<float>(col) * (colW + 12.0f);
                    const float ry = controlsRect.y + 114.0f + static_cast<float>(row) * 44.0f;
                    const SDL_FRect bindBtnR{rx + colW - 110.0f, ry + 4.0f, 108.0f, 30.0f};
                    if (pointInRect(mx, my, bindBtnR)) {
                        const auto act = static_cast<core::GamepadAction>(i);
                        if (listeningAction.has_value() && *listeningAction == act) {
                            listeningAction.reset();
                        } else {
                            listeningAction = act;
                            focusedControlRow = static_cast<int>(i);
                        }
                        return;
                    }
                }
                return;
            }
            if (quickChatOpen) {
                const float qcW = 240.0f;
                const float qcH = 224.0f;
                const SDL_FRect qcRect{(static_cast<float>(sw) - qcW) * 0.5f, (static_cast<float>(sh) - qcH) * 0.5f, qcW, qcH};
                if (!pointInRect(mx, my, qcRect)) {
                    quickChatOpen = false;
                    return;
                }
                for (int qi = 0; qi < 6; ++qi) {
                    const SDL_FRect rowR{qcRect.x + 12.0f, qcRect.y + 38.0f + static_cast<float>(qi) * 28.0f, qcW - 24.0f, 24.0f};
                    if (pointInRect(mx, my, rowR)) {
                        sendChatMessage(quickChatTab == 0 ? std::string(kPartyCmdTexts[qi]) : tr(kQuickChatPresets[qi]));
                        quickChatOpen = false;
                        return;
                    }
                }
                return;
            }
            if (appearanceOpen && appearanceCatalog.has_value()) {
                if (pointInRect(mx, my, appCloseRect)) {
                    appearanceOpen = false;
                    return;
                }
                auto cycleOption = [&](std::string& idField, const auto& vec, int delta) {
                    if (vec.empty()) return;
                    int cur = 0;
                    for (int i = 0; i < static_cast<int>(vec.size()); ++i) {
                        if (vec[static_cast<std::size_t>(i)].id == idField) { cur = i; break; }
                    }
                    const int next = (cur + delta + static_cast<int>(vec.size())) % static_cast<int>(vec.size());
                    idField = vec[static_cast<std::size_t>(next)].id;
                    applyAppearanceChange();
                };
                for (int row = 0; row < 8; ++row) {
                    const float ry = appRect.y + 46.0f + static_cast<float>(row) * 32.0f;
                    const SDL_FRect prevB{appRect.x + 132.0f, ry, 28.0f, 24.0f};
                    const SDL_FRect nextB{appRect.x + 168.0f, ry, 28.0f, 24.0f};
                    int delta = 0;
                    if (pointInRect(mx, my, prevB)) delta = -1;
                    else if (pointInRect(mx, my, nextB)) delta = 1;
                    if (delta != 0) {
                        if (row == 0) cycleOption(choice.skinColorId, appearanceCatalog->skinTones, delta);
                        else if (row == 1) cycleOption(choice.hairStyleId, appearanceCatalog->hairStyles, delta);
                        else if (row == 2) cycleOption(choice.hairColorId, appearanceCatalog->hairColors, delta);
                        else if (row == 3) cycleOption(choice.shirtStyleId, appearanceCatalog->shirtStyles, delta);
                        else if (row == 4) cycleOption(choice.shirtColorId, appearanceCatalog->shirtColors, delta);
                        else if (row == 5) cycleOption(choice.pantsStyleId, appearanceCatalog->pantsStyles, delta);
                        else if (row == 6) cycleOption(choice.pantsColorId, appearanceCatalog->pantsColors, delta);
                        else if (row == 7) cycleOption(choice.eyeColorId, appearanceCatalog->eyeColors, delta);
                        return;
                    }
                }
                const SDL_FRect randB{appRect.x + 16.0f, appRect.y + appRect.h - 42.0f, 130.0f, 30.0f};
                const SDL_FRect saveB{appRect.x + appRect.w - 146.0f, appRect.y + appRect.h - 42.0f, 130.0f, 30.0f};
                if (pointInRect(mx, my, randB)) { randomizeAppearance(); applyAppearanceChange(); return; }
                if (pointInRect(mx, my, saveB)) { appearanceOpen = false; return; }
            }
            if (bankOpen) {
                if (pointInRect(mx, my, bankCloseRect)) {
                    worldState.bankOpen = false;
                    selectedBankSlot = -1;
                    return;
                }
                if (pointInRect(mx, my, bankBagRect)) {
                    toggleInventory();
                    return;
                }
                const float gridX = bankRect.x + 16.0f;
                const float gridY = bankRect.y + 40.0f;
                for (int i = 0; i < 20; ++i) {
                    const int col = i % 5;
                    const int row = i / 5;
                    const SDL_FRect slotRect{gridX + col * 52.0f, gridY + row * 52.0f, 46.0f, 46.0f};
                    if (pointInRect(mx, my, slotRect)) {
                        selectedBankSlot = i;
                        return;
                    }
                }
                if (selectedBankSlot >= 0 && selectedBankSlot < static_cast<int>(worldState.bankSlots.size()) &&
                    worldState.bankSlots[static_cast<std::size_t>(selectedBankSlot)].has_value() &&
                    pointInRect(mx, my, bankWithdrawRect) && online && ws.isConnected()) {
                    ws.sendText(protocol::encodeClientJson(protocol::BankWithdrawPacket{selectedBankSlot, 1}));
                    return;
                }
            }
            if (craftOpen) {
                if (pointInRect(mx, my, craftCloseRect)) {
                    worldState.activeCraftingStation.clear();
                    craftScrollOffset = 0;
                    return;
                }
                const auto recipes = filteredRecipes();
                const int total = static_cast<int>(recipes.size());
                const int pageSize = 5;
                if (pointInRect(mx, my, craftPrevRect) && craftScrollOffset > 0) {
                    craftScrollOffset = std::max(0, craftScrollOffset - pageSize);
                    return;
                }
                if (pointInRect(mx, my, craftNextRect) && craftScrollOffset + pageSize < total) {
                    craftScrollOffset += pageSize;
                    return;
                }
                for (int row = 0; row < pageSize; ++row) {
                    const int idx = craftScrollOffset + row;
                    if (idx >= total) break;
                    const SDL_FRect craftBtn{craftRect.x + craftRect.w - 76.0f, craftRect.y + 46.0f + static_cast<float>(row) * 48.0f + 8.0f, 62.0f, 28.0f};
                    if (pointInRect(mx, my, craftBtn) && online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::CraftRecipePacket{recipes[static_cast<std::size_t>(idx)]->id}));
                        return;
                    }
                }
            }
            if (questsOpen && pointInRect(mx, my, questCloseRect)) {
                questsOpen = false;
                return;
            }
            if (characterOpen) {
                if (pointInRect(mx, my, charCloseRect)) {
                    toggleCharacter();
                    return;
                }
                if (worldState.unspentStatPoints > 0 && online && ws.isConnected()) {
                    const int attrCount = std::min(6, static_cast<int>(game.attributes.size()));
                    for (int i = 0; i < attrCount; ++i) {
                        if (!game.attributes[static_cast<std::size_t>(i)].allocatable) continue;
                        const SDL_FRect plusBtn{charRect.x + 122.0f, charRect.y + 42.0f + static_cast<float>(i) * 24.0f, 28.0f, 20.0f};
                        if (pointInRect(mx, my, plusBtn)) {
                            ws.sendText(protocol::encodeClientJson(protocol::AllocateStatPointPacket{game.attributes[static_cast<std::size_t>(i)].id}));
                            return;
                        }
                    }
                }
                const float eqX = charRect.x + 162.0f;
                const float eqY = charRect.y + 42.0f;
                const auto eqSlots = activeEquipSlots();
                const int eqCount = std::min(12, static_cast<int>(eqSlots.size()));
                for (int i = 0; i < eqCount; ++i) {
                    const int col = i % 3;
                    const int row = i / 3;
                    const SDL_FRect slotRect{eqX + static_cast<float>(col) * 48.0f, eqY + static_cast<float>(row) * 48.0f, 44.0f, 44.0f};
                    if (pointInRect(mx, my, slotRect)) {
                        selectedEquipSlot = eqSlots[static_cast<std::size_t>(i)].id;
                        return;
                    }
                }
                if (!selectedEquipSlot.empty() && worldState.equipped.contains(selectedEquipSlot) &&
                    pointInRect(mx, my, charUnequipRect) && online && ws.isConnected()) {
                    ws.sendText(protocol::encodeClientJson(protocol::UnequipSlotPacket{selectedEquipSlot}));
                    return;
                }
                if (worldState.offlineTrainingReport.has_value() || worldState.localAfkTraining) {
                    const SDL_FRect afkBtn{charRect.x + 14.0f, charRect.y + charRect.h - 72.0f, 128.0f, 26.0f};
                    if (pointInRect(mx, my, afkBtn) && online && ws.isConnected()) {
                        worldState.localAfkTraining = !worldState.localAfkTraining;
                        ws.sendText(protocol::encodeClientJson(protocol::ToggleAfkTrainingPacket{worldState.localAfkTraining}));
                        return;
                    }
                }
            }
            if (inventoryOpen) {
                if (pointInRect(mx, my, invCloseRect)) {
                    toggleInventory();
                    return;
                }
                if (totalInvPages > 1 && pointInRect(mx, my, invPrevPageRect)) {
                    invPage = (invPage > 0) ? (invPage - 1) : (totalInvPages - 1);
                    return;
                }
                if (totalInvPages > 1 && pointInRect(mx, my, invNextPageRect)) {
                    invPage = (invPage + 1) % totalInvPages;
                    return;
                }
                if (pointInRect(mx, my, invSortRect) && online && ws.isConnected()) {
                    ws.sendText(protocol::encodeClientJson(protocol::SortInventoryPacket{}));
                    return;
                }
                const float gridX = invRect.x + 16.0f;
                const float gridY = invRect.y + 40.0f;
                auto equipScoreDelta = [&](const world::ItemSummary& def, const protocol::InventorySlot& slot, bool& outComparable) -> int {
                    outComparable = false;
                    std::string cmpSlot = def.equipSlot;
                    if (cmpSlot.empty() && def.type == "WEAPON") cmpSlot = "WEAPON";
                    if (cmpSlot.empty()) return 0;
                    outComparable = true;
                    int score = def.attackDamage + def.armorDefense;
                    for (const auto& fa : def.fixedAffixes) {
                        if (fa.stat == "ATTACK_DAMAGE" || fa.stat == "ARMOR_DEFENSE") score += fa.value;
                    }
                    for (const auto& ra : slot.affixes) {
                        if (ra.stat == "ATTACK_DAMAGE" || ra.stat == "ARMOR_DEFENSE") score += ra.value;
                    }
                    auto eqIt = worldState.equipped.find(cmpSlot);
                    if (eqIt == worldState.equipped.end() && cmpSlot == "MAIN_HAND") eqIt = worldState.equipped.find("WEAPON");
                    if (eqIt == worldState.equipped.end() || eqIt->second.itemId <= 0) return std::max(1, score);
                    if (auto eqDefIt = itemCatalog.find(eqIt->second.itemId); eqDefIt != itemCatalog.end()) {
                        int eqScore = eqDefIt->second.attackDamage + eqDefIt->second.armorDefense;
                        for (const auto& fa : eqDefIt->second.fixedAffixes) {
                            if (fa.stat == "ATTACK_DAMAGE" || fa.stat == "ARMOR_DEFENSE") eqScore += fa.value;
                        }
                        for (const auto& ra : eqIt->second.affixes) {
                            if (ra.stat == "ATTACK_DAMAGE" || ra.stat == "ARMOR_DEFENSE") eqScore += ra.value;
                        }
                        return score - eqScore;
                    }
                    return 0;
                };
                for (int i = 0; i < 20; ++i) {
                    const int slotIdx = invPage * 20 + i;
                    const int col = i % 5;
                    const int row = i / 5;
                    const SDL_FRect slotRect{gridX + col * 52.0f, gridY + row * 52.0f, 46.0f, 46.0f};
                    if (pointInRect(mx, my, slotRect)) {
                        if (composeTargetSlot >= 0) {
                            if (slotIdx != composeTargetSlot &&
                                slotIdx < static_cast<int>(worldState.inventorySlots.size()) &&
                                worldState.inventorySlots[static_cast<std::size_t>(slotIdx)].has_value() &&
                                online && ws.isConnected()) {
                                ws.sendText(protocol::encodeClientJson(protocol::MergeGearPacket{composeTargetSlot, slotIdx}));
                            }
                            composeTargetSlot = -1;
                        }
                        selectedInvSlot = slotIdx;
                        return;
                    }
                }
                if (selectedInvSlot >= 0 && selectedInvSlot < static_cast<int>(worldState.inventorySlots.size()) &&
                    worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)].has_value()) {
                    if (pointInRect(mx, my, invUseRect) && online && ws.isConnected()) {
                        composeTargetSlot = -1;
                        ws.sendText(protocol::encodeClientJson(protocol::UseInventorySlotPacket{selectedInvSlot}));
                        return;
                    } else if (!invActionSplit && pointInRect(mx, my, invComposeRect)) {
                        composeTargetSlot = (composeTargetSlot == selectedInvSlot) ? -1 : selectedInvSlot;
                        return;
                    } else if (shopOpen && pointInRect(mx, my, invSellRect) && online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::ShopSellPacket{worldState.activeShopId, selectedInvSlot, 1}));
                        return;
                    } else if (bankOpen && pointInRect(mx, my, invSellRect) && online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::BankDepositPacket{selectedInvSlot, 1}));
                        return;
                    } else if (guildBankOpen && pointInRect(mx, my, invSellRect) && online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::GuildBankDepositPacket{selectedInvSlot, 1, -1}));
                        return;
                    } else if (pointInRect(mx, my, invDropRect) && online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::DropInventorySlotPacket{selectedInvSlot, 1}));
                        return;
                    }
                }
                if (pointInRect(mx, my, invRect)) {
                    return;
                }
            }
            if (showHotbar) {
                for (int i = hotbarFirst; i < 10; ++i) {
                    if (pointInRect(mx, my, hotbarSlotRect(i))) {
                        activateHotbarSlot(i, nowMs);
                        return;
                    }
                }
            }
            if (showActionBar) {
                for (int i = 0; i < 9; ++i) {
                    if (!pointInRect(mx, my, dockSlotRect(i))) continue;
                    if (i == 0) triggerAttack(nowMs);
                    else if (i <= 5) triggerActionSkillIndex(i == 5 ? 5 : i, nowMs);
                    else if (i == 6) activateHotbarSlot(0, nowMs);
                    else if (i == 7) triggerInteract();
                    else cycleHostileTarget();
                    return;
                }
            }
            if (!touchControlsVisible) {
                const float safePadX = tvSafeArea ? static_cast<float>(sw) * 0.045f : 0.0f;
                const float safePadY = tvSafeArea ? static_cast<float>(sh) * 0.045f : 0.0f;
                constexpr float btnW = 54.0f;
                constexpr float btnH = 26.0f;
                constexpr float btnGap = 5.0f;
                const float barStartX = static_cast<float>(sw) - 12.0f - safePadX - (7.0f * btnW + 6.0f * btnGap);
                const float barY = 10.0f + safePadY;
                for (int bi = 0; bi < 7; ++bi) {
                    if (bi == 4 && worldState.worldMapOverview.empty()) continue;
                    const SDL_FRect bRect{barStartX + static_cast<float>(bi) * (btnW + btnGap), barY, btnW, btnH};
                    if (pointInRect(mx, my, bRect)) {
                        switch (bi) {
                            case 0: toggleInventory(); break;
                            case 1: toggleCharacter(); break;
                            case 2: toggleQuests(); break;
                            case 3: toggleSkills(); break;
                            case 4: toggleWorldMap(); break;
                            case 5: toggleSocial(); break;
                            case 6: toggleSettings(); break;
                            default: break;
                        }
                        return;
                    }
                }
            }
            if (!modalOpen && ghostReturnBtnRect.w > 0.0f && pointInRect(mx, my, ghostReturnBtnRect)) {
                if (const auto* escBtn = findEscapeHudButton()) {
                    runHudAction(escBtn->action, SDL_GetTicks());
                } else {
                    toggleInventory();
                }
                return;
            }
            if (!modalOpen && ((questCardRect.w > 0.0f && pointInRect(mx, my, questCardRect)) || pointInRect(mx, my, questCardInfoBtnRect))) {
                toggleQuests();
                return;
            }
            if (!modalOpen && targetFrameRect.w > 0.0f && pointInRect(mx, my, targetFrameRect)) {
                cycleHostileTarget();
                return;
            }
            if (!modalOpen) {
                for (const auto& hit : partyCardHits) {
                    if (pointInRect(mx, my, hit.rect)) {
                        if (!hit.entityId.empty() && selectedTargetId != hit.entityId) {
                            selectedTargetId = hit.entityId;
                        } else {
                            toggleSocial();
                        }
                        return;
                    }
                }
            }
            if (minimapVisible && !inventoryOpen && !modalOpen && map.width > 0 && map.height > 0) {
                const SDL_FRect mmBox = minimapBoxRect(sw, sh);
                if (pointInRect(mx, my, mmBox)) {
                    toggleWorldMap();
                    return;
                }
            }
            if (phoneStripHitRect.w > 0.0f && pointInRect(mx, my, phoneStripHitRect)) {
                toggleCharacter();
                return;
            }
            if (online && screen == ClientScreen::IN_WORLD) {
                // Through screenToWorldPx so a tap picks the right tile under the tilted camera too.
                const float ts = static_cast<float>(std::max(1, map.tileSize));
                float tapWx = 0.0f, tapWy = 0.0f;
                if (!screenToWorldPx(mx, my, sw, sh, tapWx, tapWy)) return;
                const float tapTileX = tapWx / ts - 0.5f;
                const float tapTileY = tapWy / ts - 0.5f;
                std::string bestId;
                float bestDist = 1.15f;
                bool bestFriendly = false;
                float bestFriendlyDist = 999.0f;
                for (const auto& [nid, ne] : worldState.npcs) {
                    if (!ne.alive) continue;
                    float d = std::hypot(ne.visX - tapTileX, ne.visY - tapTileY);
                    if (mapRenderer) {
                        float nsx = 0.0f, nsy = 0.0f, nsk = 1.0f;
                        if (mapRenderer->worldToScreen((ne.visX + 0.5f) * ts, (ne.visY + 0.5f) * ts, nsx, nsy, nsk)) {
                            const float halfW = 24.0f * nsk;
                            const float topH = 60.0f * nsk;
                            const float botH = 10.0f * nsk;
                            if (mx >= nsx - halfW && mx <= nsx + halfW && my >= nsy - topH && my <= nsy + botH) {
                                const float screenNorm = std::hypot((mx - nsx) / std::max(1.0f, halfW), (my - (nsy - topH * 0.45f)) / std::max(1.0f, topH));
                                d = std::min(d, screenNorm * 0.5f);
                            }
                        }
                    }
                    if (d < bestDist) {
                        bestDist = d;
                        bestId = nid;
                        bestFriendly = !isHostileKind(ne);
                        bestFriendlyDist = std::hypot(ne.visX - localTileX, ne.visY - localTileY);
                    }
                }
                for (const auto& [pid, pe] : worldState.players) {
                    if (pid == worldState.localCharacterId) continue;
                    const float d = std::hypot(pe.visX - tapTileX, pe.visY - tapTileY);
                    if (d < bestDist) {
                        bestDist = d;
                        bestId = pid;
                        bestFriendly = false;
                    }
                }
                selectedTargetId = bestId;
                if (!modalOpen && !editorMode) {
                    if (!onCombatMap()) {
                        bool hitObj = false;
                        float targetX = tapTileX;
                        float targetY = tapTileY;
                        if (bestFriendly) {
                            auto nit = worldState.npcs.find(bestId);
                            if (nit != worldState.npcs.end()) {
                                targetX = nit->second.visX;
                                targetY = nit->second.visY;
                                hitObj = true;
                            }
                        } else {
                            float bestObjDist = 0.95f;
                            for (const auto& [_, wo] : worldState.worldObjects) {
                                const float d = std::hypot(static_cast<float>(wo.tileX) - tapTileX, static_cast<float>(wo.tileY) - tapTileY);
                                if (d < bestObjDist) {
                                    bestObjDist = d;
                                    targetX = static_cast<float>(wo.tileX);
                                    targetY = static_cast<float>(wo.tileY);
                                    hitObj = true;
                                }
                            }
                        }
                        const float playerDist = std::hypot(targetX - localTileX, targetY - localTileY);
                        if (hitObj && playerDist <= 1.65f) {
                            cancelAutoWalk();
                            faceToward(targetX, targetY);
                            triggerInteract();
                        } else if (playerDist > 0.35f) {
                            autoWalkActive = true;
                            autoWalkInteract = hitObj;
                            autoWalkMapId = worldState.activeMapId;
                            autoWalkTileX = targetX;
                            autoWalkTileY = targetY;
                            autoWalkLastDist = playerDist;
                            autoWalkProgressMs = nowMs;
                        } else {
                            cancelAutoWalk();
                        }
                    } else if (fromMouse) {
                        if (bestFriendly && bestFriendlyDist <= 2.6f) {
                            triggerInteract();
                        } else {
                            hasMousePos = true;
                            lastMouseX = mx;
                            lastMouseY = my;
                            lmbAttackHeld = true;
                            float wx = 0.0f, wy = 0.0f;
                            if (screenToWorldPx(mx, my, sw, sh, wx, wy)) {
                                triggerAttack(nowMs, &wx, &wy);
                            } else {
                                triggerAttack(nowMs);
                            }
                        }
                    }
                }
            }
        };

        auto handleLoginTap = [&](float mx, float my) {
            if (pointInRect(mx, my, serverBoxRect)) {
                loginFocus = 0;
            } else if (pointInRect(mx, my, userBoxRect)) {
                loginFocus = 1;
            } else if (pointInRect(mx, my, passBoxRect)) {
                loginFocus = 2;
            } else if (pointInRect(mx, my, tlsBtnRect)) {
                loginTls = !loginTls;
            } else if (pointInRect(mx, my, connectBtnRect)) {
                loginFocus = -1;
                submitLogin();
            } else {
                loginFocus = -1;
            }
        };

        auto handleCharSelectTap = [&](float mx, float my) {
            if (creatingChar) {
                if (pointInRect(mx, my, nameBoxRect)) {
                    focusNameBox(nameBoxRect);
                    return;
                }
                blurNameBox();
                for (int row = 0; row < kCreateRows; ++row) {
                    if (createRowText(row).first.empty()) continue;
                    if (pointInRect(mx, my, createPrevRect(row))) { cycleCreateRow(row, -1); return; }
                    if (pointInRect(mx, my, createNextRect(row))) { cycleCreateRow(row, +1); return; }
                }
                if (pointInRect(mx, my, createBtnRect)) { sendCreateCharacter(); return; }
                if (appearanceCatalog.has_value() && pointInRect(mx, my, randomizeBtnRect)) {
                    randomizeAppearance();
                    return;
                }
            }
            if (!charList.characters.empty()) {
                for (int i = 0; i < static_cast<int>(charList.characters.size()); ++i) {
                    SDL_FRect rowRect{leftRect.x + 8.0f, leftRect.y + 8.0f + i * 52.0f, leftRect.w - 16.0f, 44.0f};
                    if (pointInRect(mx, my, rowRect)) {
                        if (selectedCharIdx != i) confirmDeleteCharId.clear();
                        selectedCharIdx = i;
                        stopCreating();
                    }
                }
                if (!creatingChar && pointInRect(mx, my, playBtnRect)) {
                    sendChooseSelected();
                    return;
                }
                if (!creatingChar && pointInRect(mx, my, deleteBtnRect)) {
                    const int idx = std::clamp(selectedCharIdx, 0, static_cast<int>(charList.characters.size()) - 1);
                    const auto& slot = charList.characters[static_cast<std::size_t>(idx)];
                    if (confirmDeleteCharId == slot.id) {
                        sendDeleteSelected();
                    } else {
                        confirmDeleteCharId = slot.id;
                        statusBanner = trf("Tap Confirm Del? again to delete {slot} permanently.", {{"slot", slot.name}});
                    }
                    return;
                }
            }
            const bool canCreate = static_cast<int>(charList.characters.size()) < charList.maxCharacters;
            if (pointInRect(mx, my, newBtnRect)) {
                confirmDeleteCharId.clear();
                if (creatingChar) {
                    if (!charList.characters.empty()) stopCreating();
                } else if (canCreate) {
                    startCreating();
                    focusNameBox(nameBoxRect);
                } else {
                    statusBanner = tr("This account already has the most characters allowed.");
                }
            }
        };

        auto handleLoginGamepadButton = [&](Uint8 btn) {
            if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) {
                loginFocus = (loginFocus < 0) ? 2 : (loginFocus + 2) % 3;
            } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
                loginFocus = (loginFocus < 0) ? 0 : (loginFocus + 1) % 3;
            } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH || btn == SDL_GAMEPAD_BUTTON_START) {
                loginFocus = -1;
                submitLogin();
            } else if (btn == SDL_GAMEPAD_BUTTON_NORTH) {
                startOffline();
            }
        };

        auto handleCharSelectGamepadButton = [&](Uint8 btn) {
            if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) {
                if (!creatingChar && !charList.characters.empty()) {
                    confirmDeleteCharId.clear();
                    deleteCharConfirmUntilMs = 0;
                    selectedCharIdx = (selectedCharIdx + static_cast<int>(charList.characters.size()) - 1) %
                        static_cast<int>(charList.characters.size());
                } else if (creatingChar) {
                    for (int step = 1; step <= kCreateRows; ++step) {
                        const int next = (focusedCreateRow - step + kCreateRows * 2) % kCreateRows;
                        if (!createRowText(next).first.empty()) { focusedCreateRow = next; break; }
                    }
                }
            } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
                if (!creatingChar && !charList.characters.empty()) {
                    confirmDeleteCharId.clear();
                    deleteCharConfirmUntilMs = 0;
                    selectedCharIdx = (selectedCharIdx + 1) % static_cast<int>(charList.characters.size());
                } else if (creatingChar) {
                    for (int step = 1; step <= kCreateRows; ++step) {
                        const int next = (focusedCreateRow + step) % kCreateRows;
                        if (!createRowText(next).first.empty()) { focusedCreateRow = next; break; }
                    }
                }
            } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                if (creatingChar) sendCreateCharacter();
                else sendChooseSelected();
            } else if (btn == SDL_GAMEPAD_BUTTON_NORTH && !creatingChar &&
                       static_cast<int>(charList.characters.size()) < charList.maxCharacters) {
                confirmDeleteCharId.clear();
                deleteCharConfirmUntilMs = 0;
                focusedCreateRow = 0;
                startCreating();
            } else if (btn == SDL_GAMEPAD_BUTTON_WEST && !creatingChar && !charList.characters.empty()) {
                const int idx = std::clamp(selectedCharIdx, 0, static_cast<int>(charList.characters.size()) - 1);
                const auto& slot = charList.characters[static_cast<std::size_t>(idx)];
                if (confirmDeleteCharId == slot.id && nowMs < deleteCharConfirmUntilMs) {
                    deleteCharConfirmUntilMs = 0;
                    sendDeleteSelected();
                } else {
                    confirmDeleteCharId = slot.id;
                    deleteCharConfirmUntilMs = nowMs + 3000ULL;
                    statusBanner = trf("Press X again to delete {slot}", {{"slot", slot.name}});
                }
            } else if (btn == SDL_GAMEPAD_BUTTON_EAST && creatingChar && !charList.characters.empty()) {
                stopCreating();
            } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT && creatingChar) {
                cycleCreateRow(focusedCreateRow, -1);
            } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT && creatingChar) {
                cycleCreateRow(focusedCreateRow, +1);
            }
        };

        auto handleInWorldGamepadButton = [&](Uint8 btn) {
            const bool rtHeld = gamepad && isCoreButtonHeld(gamepad, gamepadMapping.buttonFor(core::GamepadAction::SKILL_MOD), gamepadMapping.triggerThreshold);
            const bool ltHeld = gamepad && isCoreButtonHeld(gamepad, gamepadMapping.buttonFor(core::GamepadAction::ITEM_MOD), gamepadMapping.triggerThreshold);

            if (controlsOpen && listeningAction.has_value()) {
                const auto mapped = sdlButtonToCore(btn);
                if (mapped != core::GamepadButton::NONE) {
                    gamepadMapping.rebind(*listeningAction, mapped);
                    listeningAction.reset();
                    savePersistedSettings();
                }
            } else if (controlsOpen) {
                const int minRow = -3; // -3: Glyphs, -2: Deadzone, -1: Reset Defaults, 0..kActionCount-1: actions
                const int maxRow = static_cast<int>(core::GamepadMapping::kActionCount) - 1;
                const int span = maxRow - minRow + 1;
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) {
                    focusedControlRow = (focusedControlRow - minRow + span - 1) % span + minRow;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
                    focusedControlRow = (focusedControlRow - minRow + 1) % span + minRow;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) {
                    if (focusedControlRow == -3) {
                        gamepadMapping.glyphOverride = (gamepadMapping.glyphOverride + 3) % 4;
                        savePersistedSettings();
                    } else if (focusedControlRow == -2) {
                        gamepadMapping.stickDeadzone -= 0.02f;
                        gamepadMapping.clampThresholds();
                        savePersistedSettings();
                    } else if (focusedControlRow >= 0) {
                        focusedControlRow = (focusedControlRow + 6) % static_cast<int>(core::GamepadMapping::kActionCount);
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
                    if (focusedControlRow == -3) {
                        gamepadMapping.glyphOverride = (gamepadMapping.glyphOverride + 1) % 4;
                        savePersistedSettings();
                    } else if (focusedControlRow == -2) {
                        gamepadMapping.stickDeadzone += 0.02f;
                        gamepadMapping.clampThresholds();
                        savePersistedSettings();
                    } else if (focusedControlRow >= 0) {
                        focusedControlRow = (focusedControlRow + 6) % static_cast<int>(core::GamepadMapping::kActionCount);
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                    if (focusedControlRow == -3) {
                        gamepadMapping.glyphOverride = (gamepadMapping.glyphOverride + 1) % 4;
                        savePersistedSettings();
                    } else if (focusedControlRow == -1) {
                        gamepadMapping.resetDefaults();
                        savePersistedSettings();
                    } else if (focusedControlRow >= 0) {
                        listeningAction = static_cast<core::GamepadAction>(focusedControlRow);
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_NORTH) {
                    gamepadMapping.resetDefaults();
                    savePersistedSettings();
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    controlsOpen = false;
                }
            } else if (worldState.activeTextInput.has_value()) {
                const int eid = worldState.activeTextInput->eventId;
                if (btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                    const std::string val = worldState.textInputDraft;
                    worldState.activeTextInput.reset();
                    worldState.textInputDraft.clear();
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::SubmitTextInputPacket{eid, val, false}));
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    worldState.activeTextInput.reset();
                    worldState.textInputDraft.clear();
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::SubmitTextInputPacket{eid, "", true}));
                    }
                }
            } else if (controllerMenuOpen) {
                const auto rows = buildControllerMenuRows();
                const int totalRows = static_cast<int>(rows.size());
                float rowH = 26.0f;
                float gap = 4.0f;
                const float availH = std::max(120.0f, static_cast<float>(sh) - 96.0f);
                const bool twoCols = (totalRows * (rowH + gap) > availH && totalRows > 6);
                const int half = twoCols ? (totalRows + 1) / 2 : totalRows;
                auto isNav = [&](int idx) {
                    return idx >= 0 && idx < totalRows && !rows[static_cast<std::size_t>(idx)].isHeader && rows[static_cast<std::size_t>(idx)].enabled;
                };
                std::vector<int> navIdx;
                navIdx.reserve(rows.size());
                for (int i = 0; i < totalRows; ++i) {
                    if (isNav(i)) navIdx.push_back(i);
                }
                if (navIdx.empty()) {
                    for (int i = 0; i < totalRows; ++i) {
                        if (!rows[static_cast<std::size_t>(i)].isHeader) navIdx.push_back(i);
                    }
                }
                const int n = static_cast<int>(navIdx.size());
                if (n > 0) {
                    int pos = 0;
                    for (int k = 0; k < n; ++k) {
                        if (navIdx[static_cast<std::size_t>(k)] == focusedMenuRow) { pos = k; break; }
                    }
                    focusedMenuRow = navIdx[static_cast<std::size_t>(pos)];
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) {
                        pos = (pos + n - 1) % n;
                        focusedMenuRow = navIdx[static_cast<std::size_t>(pos)];
                    } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
                        pos = (pos + 1) % n;
                        focusedMenuRow = navIdx[static_cast<std::size_t>(pos)];
                    } else if (twoCols && (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT || btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) {
                        const int curCol = (focusedMenuRow < half) ? 0 : 1;
                        const int curR = (curCol == 0) ? focusedMenuRow : (focusedMenuRow - half);
                        const int targetCol = (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) ? 0 : 1;
                        if (targetCol != curCol) {
                            int bestIdx = focusedMenuRow;
                            int bestDist = 9999;
                            for (int cand : navIdx) {
                                const int cCol = (cand < half) ? 0 : 1;
                                if (cCol != targetCol) continue;
                                const int cR = (cCol == 0) ? cand : (cand - half);
                                const int dist = std::abs(cR - curR);
                                if (dist < bestDist) { bestDist = dist; bestIdx = cand; }
                            }
                            focusedMenuRow = bestIdx;
                        }
                    } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                        activateControllerMenuRow(rows[static_cast<std::size_t>(focusedMenuRow)]);
                    }
                }
                if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_BACK || btn == SDL_GAMEPAD_BUTTON_START) {
                    controllerMenuOpen = false;
                }
            } else if (worldState.offlineTrainingReport.has_value()) {
                if (btn == SDL_GAMEPAD_BUTTON_SOUTH || btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    worldState.offlineTrainingReport.reset();
                }
            } else if (worldState.activePicture.has_value()) {
                if (btn == SDL_GAMEPAD_BUTTON_SOUTH || btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    worldState.activePicture.reset();
                }
            } else if (appearanceOpen && appearanceCatalog.has_value()) {
                const int totalApp = 10; // 0..7 appearance rows, 8 Randomize, 9 Done
                focusedAppearanceRow = std::clamp(focusedAppearanceRow, 0, totalApp - 1);
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) {
                    focusedAppearanceRow = (focusedAppearanceRow + totalApp - 1) % totalApp;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
                    focusedAppearanceRow = (focusedAppearanceRow + 1) % totalApp;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) {
                    if (focusedAppearanceRow < 8) cycleCreateRow(focusedAppearanceRow + 1, -1);
                    else focusedAppearanceRow = (focusedAppearanceRow == 8) ? 9 : 8;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
                    if (focusedAppearanceRow < 8) cycleCreateRow(focusedAppearanceRow + 1, +1);
                    else focusedAppearanceRow = (focusedAppearanceRow == 8) ? 9 : 8;
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                    if (focusedAppearanceRow < 8) cycleCreateRow(focusedAppearanceRow + 1, +1);
                    else if (focusedAppearanceRow == 8) randomizeAppearance();
                    else appearanceOpen = false;
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    appearanceOpen = false;
                }
            } else if (socialOpen) {
                const std::string targetName = selectedTargetPlayerName();
                if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                    const int dir = (btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) ? 1 : 3;
                    socialTab = (socialTab + dir) % 4;
                    focusedSocialItem = 0;
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    socialOpen = false;
                } else {
                    const int fCount = std::min(6, static_cast<int>(worldState.friends.size()));
                    const int mCount = std::min(5, static_cast<int>(worldState.mailInbox.size()));
                    int count = 4;
                    if (socialTab == 0) count = 4;
                    else if (socialTab == 1) count = 3;
                    else if (socialTab == 2) count = fCount + 3;
                    else if (socialTab == 3) count = mCount + 3;
                    focusedSocialItem = std::clamp(focusedSocialItem, 0, count - 1);
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP || btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) {
                        focusedSocialItem = (focusedSocialItem + count - 1) % count;
                    } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN || btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
                        focusedSocialItem = (focusedSocialItem + 1) % count;
                    } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && online && ws.isConnected()) {
                        if (socialTab == 0) {
                            if (focusedSocialItem == 0) ws.sendText(protocol::encodeClientJson(protocol::PartyActionPacket{"TOGGLE_XP_SHARE", ""}));
                            else if (focusedSocialItem == 1 && !targetName.empty()) ws.sendText(protocol::encodeClientJson(protocol::PartyActionPacket{"INVITE", targetName}));
                            else if (focusedSocialItem == 2) ws.sendText(protocol::encodeClientJson(protocol::PartyActionPacket{"ACCEPT", ""}));
                            else if (focusedSocialItem == 3) ws.sendText(protocol::encodeClientJson(protocol::PartyActionPacket{"LEAVE", ""}));
                        } else if (socialTab == 1) {
                            if (focusedSocialItem == 0) ws.sendText(protocol::encodeClientJson(protocol::GuildActionPacket{"REFRESH", "", ""}));
                            else if (focusedSocialItem == 1) ws.sendText(protocol::encodeClientJson(protocol::GuildActionPacket{"ACCEPT", "", ""}));
                            else if (focusedSocialItem == 2) ws.sendText(protocol::encodeClientJson(protocol::GuildActionPacket{"LEAVE", "", ""}));
                        } else if (socialTab == 2) {
                            if (focusedSocialItem < fCount) {
                                ws.sendText(protocol::encodeClientJson(protocol::FriendActionPacket{"REMOVE", worldState.friends[static_cast<std::size_t>(focusedSocialItem)].name}));
                            } else {
                                const int bi = focusedSocialItem - fCount;
                                if (bi == 0 && !targetName.empty()) ws.sendText(protocol::encodeClientJson(protocol::FriendActionPacket{"ADD", targetName}));
                                else if (bi == 1 && !targetName.empty()) ws.sendText(protocol::encodeClientJson(protocol::IgnoreActionPacket{"ADD", targetName}));
                                else if (bi == 2) {
                                    ws.sendText(protocol::encodeClientJson(protocol::FriendActionPacket{"REFRESH", ""}));
                                    ws.sendText(protocol::encodeClientJson(protocol::IgnoreActionPacket{"REFRESH", ""}));
                                }
                            }
                        } else if (socialTab == 3) {
                            if (focusedSocialItem < mCount) {
                                selectedMailIdx = focusedSocialItem;
                                const auto& mm = worldState.mailInbox[static_cast<std::size_t>(selectedMailIdx)];
                                if (!mm.read) ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{"READ", mm.id}));
                            } else {
                                const int bi = focusedSocialItem - mCount;
                                if (bi == 0) ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{"REFRESH", ""}));
                                else if (bi == 1 && selectedMailIdx >= 0 && selectedMailIdx < static_cast<int>(worldState.mailInbox.size())) {
                                    const auto& mm = worldState.mailInbox[static_cast<std::size_t>(selectedMailIdx)];
                                    if (mm.attachedItem.has_value() && !mm.claimed) {
                                        ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{"CLAIM", mm.id}));
                                    }
                                } else if (bi == 2 && selectedMailIdx >= 0 && selectedMailIdx < static_cast<int>(worldState.mailInbox.size())) {
                                    const auto& mm = worldState.mailInbox[static_cast<std::size_t>(selectedMailIdx)];
                                    ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{"DELETE", mm.id}));
                                }
                            }
                        }
                    }
                }
            } else if (marketOpen) {
                const int total = static_cast<int>(worldState.marketListings.size());
                const int pageSize = 6;
                focusedMarketRow = std::clamp(focusedMarketRow, -1, total - 1);
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) {
                    focusedMarketRow = (focusedMarketRow <= -1) ? (total - 1) : (focusedMarketRow - 1);
                    if (focusedMarketRow >= 0) marketScrollOffset = (focusedMarketRow / pageSize) * pageSize;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
                    focusedMarketRow = (focusedMarketRow >= total - 1) ? -1 : (focusedMarketRow + 1);
                    if (focusedMarketRow >= 0) marketScrollOffset = (focusedMarketRow / pageSize) * pageSize;
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && online && ws.isConnected()) {
                    if (focusedMarketRow < 0) {
                        ws.sendText(protocol::encodeClientJson(protocol::MarketActionPacket{"BROWSE", "", -1, 1, 0}));
                    } else if (focusedMarketRow < total) {
                        const auto& ml = worldState.marketListings[static_cast<std::size_t>(focusedMarketRow)];
                        const std::string act = (ml.sellerCharacterId == worldState.localCharacterId) ? "CANCEL" : "BUY";
                        ws.sendText(protocol::encodeClientJson(protocol::MarketActionPacket{act, ml.id, -1, 1, 0}));
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    marketOpen = false;
                }
            } else if (worldState.tradeSession.has_value()) {
                focusedTradeBtn = std::clamp(focusedTradeBtn, 0, 3);
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT || btn == SDL_GAMEPAD_BUTTON_DPAD_UP) {
                    focusedTradeBtn = (focusedTradeBtn + 3) % 4;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT || btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
                    focusedTradeBtn = (focusedTradeBtn + 1) % 4;
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && online && ws.isConnected()) {
                    if (focusedTradeBtn == 0) {
                        if (selectedInvSlot >= 0 && selectedInvSlot < static_cast<int>(worldState.inventorySlots.size()) &&
                            worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)].has_value()) {
                            ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"ADD_ITEM", "", selectedInvSlot, 1}));
                        } else if (!inventoryOpen) {
                            toggleInventory();
                        }
                    } else if (focusedTradeBtn == 1) {
                        ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"LOCK", "", 0, 1}));
                    } else if (focusedTradeBtn == 2) {
                        ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"CONFIRM", "", 0, 1}));
                    } else if (focusedTradeBtn == 3) {
                        ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"CANCEL", "", 0, 1}));
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST) {
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"CANCEL", "", 0, 1}));
                    }
                    worldState.tradeSession.reset();
                }
            } else if (worldState.activeStall.has_value()) {
                const auto& st = *worldState.activeStall;
                const int gCount = std::min(6, static_cast<int>(st.goods.size()));
                const int count = gCount + (st.own ? 1 : 0);
                if (count > 0) {
                    focusedStallItem = std::clamp(focusedStallItem, 0, count - 1);
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) focusedStallItem = (focusedStallItem + count - 1) % count;
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) focusedStallItem = (focusedStallItem + 1) % count;
                    else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && online && ws.isConnected()) {
                        if (focusedStallItem < gCount) {
                            const auto& g = st.goods[static_cast<std::size_t>(focusedStallItem)];
                            if (st.own) {
                                ws.sendText(protocol::encodeClientJson(protocol::SendChatPacket{"MAP", "/stall remove " + std::to_string(g.number)}));
                            } else {
                                ws.sendText(protocol::encodeClientJson(protocol::SendChatPacket{"MAP", "/stall buy " + st.ownerName + " " + std::to_string(g.number) + " 1"}));
                            }
                        } else if (st.own) {
                            ws.sendText(protocol::encodeClientJson(protocol::SendChatPacket{"MAP", st.open ? "/stall close" : "/stall open"}));
                        }
                    }
                }
                if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    worldState.activeStall.reset();
                }
            } else if (worldState.activeDialogue.has_value()) {
                const auto& dlg = *worldState.activeDialogue;
                const int choiceCount = std::min(kMaxDialogueChoices, static_cast<int>(dlg.choiceLabels.size()));
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP && choiceCount > 0) {
                    focusedDialogueChoice = (focusedDialogueChoice + choiceCount - 1) % choiceCount;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN && choiceCount > 0) {
                    focusedDialogueChoice = (focusedDialogueChoice + 1) % choiceCount;
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                    if (choiceCount == 0) {
                        chooseDialogue(-1);
                    } else {
                        chooseDialogue(std::clamp(focusedDialogueChoice, 0, choiceCount - 1));
                    }
                    focusedDialogueChoice = 0;
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST) {
                    worldState.activeDialogue.reset();
                    focusedDialogueChoice = 0;
                }
            } else if (settingsOpen) {
                const int numSettings = 22; // 0-1 vol, 2-19 2-col toggles/buttons, 20 Language, 21 Log Out
                const bool hasApp = appearanceCatalog.has_value();
                auto isSettingValid = [&](int idx) { return idx != 11 || hasApp; };
                if (!isSettingValid(focusedSettingIdx)) focusedSettingIdx = 10;
                focusedSettingIdx = std::clamp(focusedSettingIdx, 0, numSettings - 1);
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) {
                    do { focusedSettingIdx = (focusedSettingIdx + numSettings - 1) % numSettings; } while (!isSettingValid(focusedSettingIdx));
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
                    do { focusedSettingIdx = (focusedSettingIdx + 1) % numSettings; } while (!isSettingValid(focusedSettingIdx));
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT || btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
                    if ((focusedSettingIdx == 0 || focusedSettingIdx == 1) && audioEngine) {
                        const float delta = (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) ? 0.1f : -0.1f;
                        if (focusedSettingIdx == 0) audioEngine->setBgmVolume(audioEngine->bgmVolume() + delta);
                        else audioEngine->setSfxVolume(audioEngine->sfxVolume() + delta);
                        savePersistedSettings();
                    } else if (focusedSettingIdx >= 2 && focusedSettingIdx <= 19) {
                        const int flipped = focusedSettingIdx ^ 1;
                        if (isSettingValid(flipped)) focusedSettingIdx = flipped;
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                    switch (focusedSettingIdx) {
                        case 2: toggleMute(); break;
                        case 3: minimapVisible = !minimapVisible; savePersistedSettings(); break;
                        case 4: nightMode = !nightMode; daylight = nightMode ? 0.35f : 1.0f; break;
                        case 5: zoomSetting = core::WorldZoom::nextSetting(zoomSetting); savePersistedSettings(); break;
                        case 6: ephemeralChat = !ephemeralChat; savePersistedSettings(); break;
                        case 7: autoLootEnabled = !autoLootEnabled; savePersistedSettings(); break;
                        case 8: screenShakeEnabled = !screenShakeEnabled; if (!screenShakeEnabled) shakeIntensity = 0.0f; savePersistedSettings(); break;
                        case 9: rumbleEnabled = !rumbleEnabled; savePersistedSettings(); triggerRumble(22000, 22000, 90); break;
                        case 10: tvSafeArea = !tvSafeArea; savePersistedSettings(); break;
                        case 11:
                            if (hasApp) {
                                appearanceOpen = true;
                                settingsOpen = false;
                                focusedAppearanceRow = 0;
                            }
                            break;
                        case 12:
                            autoPotionThresholdPercent = (autoPotionThresholdPercent == 0) ? 35 : (autoPotionThresholdPercent == 35 ? 50 : 0);
                            savePersistedSettings();
                            break;
                        case 13: colorblindPalette = !colorblindPalette; savePersistedSettings(); break;
                        case 14:
                            cameraTilt = (cameraTilt + 1) % 3;
                            cameraTiltChosen = true;
                            savePersistedSettings();
                            break;
                        case 15:
                            crtOverlay = !crtOverlay;
                            savePersistedSettings();
                            break;
                        case 16:
                            reducedMotion = !reducedMotion;
                            if (reducedMotion) {
                                shakeIntensity = 0.0f;
                                hitStopRemainingSec = 0.0f;
                                screenFlashAlpha = 0.0f;
                                glitchBurstStartMs = 0;
                            }
                            savePersistedSettings();
                            break;
                        case 17:
                            highContrast = !highContrast;
                            render::ui::setHighContrast(highContrast);
                            savePersistedSettings();
                            break;
                        case 18:
                            soundCaptions = !soundCaptions;
                            if (!soundCaptions) activeCaptions.clear();
                            savePersistedSettings();
                            break;
                        case 19:
                            controlsOpen = true;
                            settingsOpen = false;
                            listeningAction.reset();
                            focusedControlRow = 0;
                            break;
                        case 20:
                            cycleLanguage();
                            break;
                        case 21:
                            settingsOpen = false;
                            logout();
                            break;
                        default: break;
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    settingsOpen = false;
                } else if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                    settingsOpen = false;
                    if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) skillsOpen = true;
                    else { inventoryOpen = true; if (selectedInvSlot < 0) selectFirstInventorySlotOnPage(); }
                }
            } else if (inventoryOpen) {
                if (selectedInvSlot < 0) selectedInvSlot = 0;
                if (ltHeld) {
                    if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) {
                        if (totalInvPages > 1) {
                            invPage = (invPage > 0) ? (invPage - 1) : (totalInvPages - 1);
                            selectedInvSlot = invPage * 20;
                        }
                    } else if (btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
                        if (totalInvPages > 1) {
                            invPage = (invPage + 1) % totalInvPages;
                            selectedInvSlot = invPage * 20;
                        }
                    } else {
                        int hbSlot = -1;
                        if (btn == SDL_GAMEPAD_BUTTON_WEST) hbSlot = 0;
                        else if (btn == SDL_GAMEPAD_BUTTON_NORTH) hbSlot = 1;
                        else if (btn == SDL_GAMEPAD_BUTTON_EAST) hbSlot = 2;
                        else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) hbSlot = 3;
                        if (hbSlot >= 0 && selectedInvSlot >= 0 &&
                            selectedInvSlot < static_cast<int>(worldState.inventorySlots.size()) &&
                            worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)].has_value() &&
                            online && ws.isConnected()) {
                            const int itemId = worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)]->itemId;
                            ws.sendText(protocol::encodeClientJson(protocol::SetHotbarSlotPacket{hbSlot, "ITEM", itemId}));
                        }
                    }
                } else {
                    const int pageBase = invPage * 20;
                    const int localIdx = std::clamp(selectedInvSlot - pageBase, 0, 19);
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) selectedInvSlot = pageBase + core::moveGridFocus(localIdx, 5, 20, -1, 0);
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) selectedInvSlot = pageBase + core::moveGridFocus(localIdx, 5, 20, +1, 0);
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) selectedInvSlot = pageBase + core::moveGridFocus(localIdx, 5, 20, 0, -1);
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) selectedInvSlot = pageBase + core::moveGridFocus(localIdx, 5, 20, 0, +1);
                    else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                        if (selectedInvSlot >= 0 && selectedInvSlot < static_cast<int>(worldState.inventorySlots.size()) &&
                            worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)].has_value() && online && ws.isConnected()) {
                            ws.sendText(protocol::encodeClientJson(protocol::UseInventorySlotPacket{selectedInvSlot}));
                        }
                    } else if (btn == SDL_GAMEPAD_BUTTON_NORTH && online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::SortInventoryPacket{}));
                    } else if (btn == SDL_GAMEPAD_BUTTON_WEST) {
                        if (selectedInvSlot >= 0 && selectedInvSlot < static_cast<int>(worldState.inventorySlots.size()) &&
                            worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)].has_value() && online && ws.isConnected()) {
                            if (shopOpen) ws.sendText(protocol::encodeClientJson(protocol::ShopSellPacket{worldState.activeShopId, selectedInvSlot, 1}));
                            else if (bankOpen) ws.sendText(protocol::encodeClientJson(protocol::BankDepositPacket{selectedInvSlot, 1}));
                            else if (guildBankOpen) ws.sendText(protocol::encodeClientJson(protocol::GuildBankDepositPacket{selectedInvSlot, 1}));
                            else ws.sendText(protocol::encodeClientJson(protocol::DropInventorySlotPacket{selectedInvSlot, 1}));
                        }
                    } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) {
                        inventoryOpen = false;
                    } else if (btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                        inventoryOpen = false;
                        characterOpen = true;
                    }
                }
            } else if (shopOpen) {
                const auto sit = shopCatalog.find(worldState.activeShopId);
                const bool hasBuyback = (worldState.buybackShopId == worldState.activeShopId && !worldState.shopBuybacks.empty());
                const int tabCount = hasBuyback ? 3 : 2;
                if (shopTab >= tabCount) shopTab = 0;
                const int shopCurrencyId = (sit != shopCatalog.end() && sit->second.currencyItemId > 0)
                    ? sit->second.currencyItemId : currencyItemId;
                const int sellRatePct = (sit != shopCatalog.end()) ? sit->second.sellRatePercent : 50;
                const auto sellables = (shopTab == 1) ? buildSellableEntries(shopCurrencyId, sellRatePct) : std::vector<ShopSellEntry>{};
                int total = 0;
                if (shopTab == 1) total = static_cast<int>(sellables.size());
                else if (shopTab == 2 && hasBuyback) total = static_cast<int>(worldState.shopBuybacks.size());
                else if (sit != shopCatalog.end()) total = static_cast<int>(sit->second.entries.size());
                if (total > 0) focusedShopRow = std::clamp(focusedShopRow, 0, total - 1);
                else focusedShopRow = 0;
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP && total > 0) {
                    focusedShopRow = (focusedShopRow + total - 1) % total;
                    shopScrollOffset = (focusedShopRow / shopPageSize) * shopPageSize;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN && total > 0) {
                    focusedShopRow = (focusedShopRow + 1) % total;
                    shopScrollOffset = (focusedShopRow / shopPageSize) * shopPageSize;
                } else if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) {
                    shopTab = (shopTab + tabCount - 1) % tabCount;
                    shopScrollOffset = 0;
                    focusedShopRow = 0;
                } else if (btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                    shopTab = (shopTab + 1) % tabCount;
                    shopScrollOffset = 0;
                    focusedShopRow = 0;
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && total > 0 && online && ws.isConnected()) {
                    if (shopTab == 1) {
                        const auto& se = sellables[static_cast<std::size_t>(focusedShopRow)];
                        if (!se.bound) {
                            ws.sendText(protocol::encodeClientJson(protocol::ShopSellPacket{worldState.activeShopId, se.slotIdx, 1}));
                        }
                    } else if (shopTab == 2 && hasBuyback) {
                        ws.sendText(protocol::encodeClientJson(protocol::ShopBuybackPacket{worldState.activeShopId, focusedShopRow}));
                    } else {
                        ws.sendText(protocol::encodeClientJson(protocol::ShopBuyPacket{worldState.activeShopId, focusedShopRow, 1}));
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_WEST) {
                    if (shopTab == 0) {
                        shopTab = 1;
                        shopScrollOffset = 0;
                        focusedShopRow = 0;
                    } else if (shopTab == 1 && total > 0 && online && ws.isConnected()) {
                        const auto& se = sellables[static_cast<std::size_t>(focusedShopRow)];
                        if (!se.bound) {
                            ws.sendText(protocol::encodeClientJson(protocol::ShopSellPacket{worldState.activeShopId, se.slotIdx, std::max(1, se.slot.amount)}));
                        }
                    } else {
                        toggleInventory();
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    worldState.activeShopId = 0;
                    shopScrollOffset = 0;
                    shopTab = 0;
                }
            } else if (bankOpen) {
                if (selectedBankSlot < 0) selectedBankSlot = 0;
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) selectedBankSlot = core::moveGridFocus(selectedBankSlot, 5, 20, -1, 0);
                else if (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) selectedBankSlot = core::moveGridFocus(selectedBankSlot, 5, 20, +1, 0);
                else if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) selectedBankSlot = core::moveGridFocus(selectedBankSlot, 5, 20, 0, -1);
                else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) selectedBankSlot = core::moveGridFocus(selectedBankSlot, 5, 20, 0, +1);
                else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && online && ws.isConnected()) {
                    if (selectedBankSlot >= 0 && selectedBankSlot < static_cast<int>(worldState.bankSlots.size()) &&
                        worldState.bankSlots[static_cast<std::size_t>(selectedBankSlot)].has_value()) {
                        ws.sendText(protocol::encodeClientJson(protocol::BankWithdrawPacket{selectedBankSlot, 1}));
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_WEST) {
                    toggleInventory();
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    worldState.bankOpen = false;
                    selectedBankSlot = -1;
                }
            } else if (guildBankOpen) {
                if (selectedGuildBankSlot < 0) selectedGuildBankSlot = 0;
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) selectedGuildBankSlot = core::moveGridFocus(selectedGuildBankSlot, 5, 20, -1, 0);
                else if (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) selectedGuildBankSlot = core::moveGridFocus(selectedGuildBankSlot, 5, 20, +1, 0);
                else if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) selectedGuildBankSlot = core::moveGridFocus(selectedGuildBankSlot, 5, 20, 0, -1);
                else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) selectedGuildBankSlot = core::moveGridFocus(selectedGuildBankSlot, 5, 20, 0, +1);
                else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && online && ws.isConnected()) {
                    if (worldState.guild.has_value() && selectedGuildBankSlot >= 0 &&
                        selectedGuildBankSlot < static_cast<int>(worldState.guild->bankSlots.size()) &&
                        worldState.guild->bankSlots[static_cast<std::size_t>(selectedGuildBankSlot)].has_value()) {
                        ws.sendText(protocol::encodeClientJson(protocol::GuildBankWithdrawPacket{selectedGuildBankSlot, 1}));
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_WEST) {
                    toggleInventory();
                } else if (btn == SDL_GAMEPAD_BUTTON_NORTH && online && ws.isConnected()) {
                    ws.sendText(protocol::encodeClientJson(protocol::GuildBankUpgradePacket{}));
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    worldState.guildBankOpen = false;
                    selectedGuildBankSlot = -1;
                }
            } else if (craftOpen) {
                const auto recipes = filteredRecipes();
                const int total = static_cast<int>(recipes.size());
                const int pageSize = 5;
                if (total > 0) focusedCraftRow = std::clamp(focusedCraftRow, 0, total - 1);
                else focusedCraftRow = 0;
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP && total > 0) {
                    focusedCraftRow = (focusedCraftRow + total - 1) % total;
                    craftScrollOffset = (focusedCraftRow / pageSize) * pageSize;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN && total > 0) {
                    focusedCraftRow = (focusedCraftRow + 1) % total;
                    craftScrollOffset = (focusedCraftRow / pageSize) * pageSize;
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && total > 0 && online && ws.isConnected()) {
                    ws.sendText(protocol::encodeClientJson(protocol::CraftRecipePacket{recipes[static_cast<std::size_t>(focusedCraftRow)]->id}));
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    worldState.activeCraftingStation.clear();
                    craftScrollOffset = 0;
                }
            } else if (questsOpen) {
                const int total = static_cast<int>(worldState.quests.size());
                if (total > 0) {
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) focusedQuestIdx = (focusedQuestIdx + total - 1) % total;
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) focusedQuestIdx = (focusedQuestIdx + 1) % total;
                }
                if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    questsOpen = false;
                } else if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                    questsOpen = false;
                    if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) characterOpen = true;
                    else skillsOpen = true;
                }
            } else if (skillsOpen) {
                const int nUlts = std::min(6, static_cast<int>(worldState.learnedUltimateSkillIds.size()));
                if (nUlts > 0) {
                    focusedSkillIdx = std::clamp(focusedSkillIdx, 0, nUlts - 1);
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) focusedSkillIdx = core::moveGridFocus(focusedSkillIdx, 2, nUlts, -1, 0);
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) focusedSkillIdx = core::moveGridFocus(focusedSkillIdx, 2, nUlts, +1, 0);
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) focusedSkillIdx = core::moveGridFocus(focusedSkillIdx, 2, nUlts, 0, -1);
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) focusedSkillIdx = core::moveGridFocus(focusedSkillIdx, 2, nUlts, 0, +1);
                    else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && online && ws.isConnected()) {
                        const int sid = worldState.learnedUltimateSkillIds[static_cast<std::size_t>(focusedSkillIdx)];
                        const int nextSid = (worldState.equippedUltimateSkillId == sid) ? 0 : sid;
                        ws.sendText(protocol::encodeClientJson(protocol::EquipUltimatePacket{nextSid}));
                    }
                }
                if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    skillsOpen = false;
                } else if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                    skillsOpen = false;
                    if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) questsOpen = true;
                    else settingsOpen = true;
                }
            } else if (characterOpen) {
                std::vector<int> allocAttrs;
                if (worldState.unspentStatPoints > 0) {
                    const int attrCount = std::min(6, static_cast<int>(game.attributes.size()));
                    for (int i = 0; i < attrCount; ++i) {
                        if (game.attributes[static_cast<std::size_t>(i)].allocatable) allocAttrs.push_back(i);
                    }
                }
                const auto eqSlots = activeEquipSlots();
                const int eqCount = std::min(12, static_cast<int>(eqSlots.size()));
                const bool showAfk = (worldState.offlineTrainingReport.has_value() || worldState.localAfkTraining);
                const int nAlloc = static_cast<int>(allocAttrs.size());
                const int total = nAlloc + eqCount + (showAfk ? 1 : 0);
                if (total > 0) {
                    focusedCharIdx = std::clamp(focusedCharIdx, 0, total - 1);
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP || btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) {
                        focusedCharIdx = (focusedCharIdx + total - 1) % total;
                    } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN || btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
                        focusedCharIdx = (focusedCharIdx + 1) % total;
                    }
                    if (focusedCharIdx >= nAlloc && focusedCharIdx < nAlloc + eqCount) {
                        selectedEquipSlot = eqSlots[static_cast<std::size_t>(focusedCharIdx - nAlloc)].id;
                    }
                    if (btn == SDL_GAMEPAD_BUTTON_SOUTH && online && ws.isConnected()) {
                        if (focusedCharIdx < nAlloc) {
                            const int aIdx = allocAttrs[static_cast<std::size_t>(focusedCharIdx)];
                            ws.sendText(protocol::encodeClientJson(protocol::AllocateStatPointPacket{game.attributes[static_cast<std::size_t>(aIdx)].id}));
                        } else if (showAfk && focusedCharIdx == nAlloc + eqCount) {
                            worldState.localAfkTraining = !worldState.localAfkTraining;
                            ws.sendText(protocol::encodeClientJson(protocol::ToggleAfkTrainingPacket{worldState.localAfkTraining}));
                        }
                    } else if (btn == SDL_GAMEPAD_BUTTON_WEST && !selectedEquipSlot.empty() &&
                               worldState.equipped.contains(selectedEquipSlot) && online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::UnequipSlotPacket{selectedEquipSlot}));
                    }
                }
                if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    characterOpen = false;
                } else if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                    characterOpen = false;
                    if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) { inventoryOpen = true; if (selectedInvSlot < 0) selectFirstInventorySlotOnPage(); }
                    else questsOpen = true;
                }
            } else if (quickChatOpen) {
                if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER ||
                    btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT || btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
                    quickChatTab = 1 - quickChatTab;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) {
                    quickChatIdx = (quickChatIdx + 5) % 6;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
                    quickChatIdx = (quickChatIdx + 1) % 6;
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                    const int qi = std::clamp(quickChatIdx, 0, 5);
                    if (quickChatTab == 0) sendChatMessage(kPartyCmdTexts[qi]);
                    else sendChatMessage(tr(kQuickChatPresets[qi]));
                    quickChatOpen = false;
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_LEFT_STICK) {
                    quickChatOpen = false;
                }
            } else if (worldState.activePluginWindow.has_value() && isGateUi) {
                const auto& pw = *worldState.activePluginWindow;
                enum class GateFocusKind { WORD, QUICK, FOOTER };
                struct GateFocusItem { GateFocusKind kind; int index; };
                std::vector<GateFocusItem> items;
                items.reserve(gateLayout.wordIndices.size() + 4 + gateLayout.footerBtns.size());
                for (std::size_t wi = 0; wi < gateLayout.wordIndices.size(); ++wi) {
                    items.push_back({GateFocusKind::WORD, static_cast<int>(wi)});
                }
                for (int qrIdx : {gateLayout.questRowIdx, gateLayout.bookmarkRowIdx, gateLayout.eventRowIdx, gateLayout.recentRowIdx}) {
                    if (qrIdx >= 0) items.push_back({GateFocusKind::QUICK, qrIdx});
                }
                for (std::size_t bi = 0; bi < gateLayout.footerBtns.size(); ++bi) {
                    items.push_back({GateFocusKind::FOOTER, static_cast<int>(bi)});
                }
                const int total = static_cast<int>(items.size());
                if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                    const int dir = (btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) ? 1 : 2;
                    gateActivePart = (gateActivePart + dir) % 3;
                    gateWordScroll = 0.0f;
                    focusedPluginButton = 0;
                } else if ((btn == SDL_GAMEPAD_BUTTON_DPAD_UP || btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) && total > 0) {
                    focusedPluginButton = (focusedPluginButton + total - 1) % total;
                } else if ((btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN || btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) && total > 0) {
                    focusedPluginButton = (focusedPluginButton + 1) % total;
                } else if (btn == SDL_GAMEPAD_BUTTON_WEST) {
                    for (std::size_t bi = 0; bi < gateLayout.footerBtns.size(); ++bi) {
                        const auto& b = pw.buttons[bi];
                        if (b.id == "open" && b.enabled) {
                            sendPluginAction(pw.id, b.id);
                            break;
                        }
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && total > 0) {
                    const auto& it = items[static_cast<std::size_t>(std::clamp(focusedPluginButton, 0, total - 1))];
                    if (it.kind == GateFocusKind::WORD) {
                        const int rowIdx = gateLayout.wordIndices[static_cast<std::size_t>(it.index)];
                        const auto& row = pw.rows[static_cast<std::size_t>(rowIdx)];
                        if (!row.action.empty()) {
                            sendPluginAction(pw.id, row.action);
                            for (int step = 1; step <= 2; ++step) {
                                const int nextP = (gateActivePart + step) % 3;
                                if (gateLayout.partWords[nextP].empty()) {
                                    gateActivePart = nextP;
                                    gateWordScroll = 0.0f;
                                    focusedPluginButton = 0;
                                    break;
                                }
                            }
                        }
                    } else if (it.kind == GateFocusKind::QUICK) {
                        const auto& row = pw.rows[static_cast<std::size_t>(it.index)];
                        if (!row.action.empty()) sendPluginAction(pw.id, row.action);
                    } else {
                        const auto& b = pw.buttons[static_cast<std::size_t>(it.index)];
                        if (b.enabled) sendPluginAction(pw.id, b.id);
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    const std::string wid = pw.id;
                    worldState.activePluginWindow.reset();
                    worldState.pluginInputValues.clear();
                    focusedPluginButton = 0;
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::PluginWindowClosedPacket{wid}));
                    }
                }
                if (total > 0 && gateLayout.scrollable) {
                    const auto& it = items[static_cast<std::size_t>(std::clamp(focusedPluginButton, 0, total - 1))];
                    if (it.kind == GateFocusKind::WORD) {
                        const auto& wr = gateLayout.wordRects[static_cast<std::size_t>(it.index)];
                        if (wr.y < gateLayout.wordClip.y) {
                            gateWordScroll = std::max(0.0f, gateWordScroll - (gateLayout.wordClip.y - wr.y) - 6.0f);
                        } else if (wr.y + wr.h > gateLayout.wordClip.y + gateLayout.wordClip.h) {
                            gateWordScroll = std::min(gateLayout.maxScroll, gateWordScroll + (wr.y + wr.h - (gateLayout.wordClip.y + gateLayout.wordClip.h)) + 6.0f);
                        }
                    }
                }
            } else if (worldState.activePluginWindow.has_value() && isForgeUi) {
                const auto& pw = *worldState.activePluginWindow;
                std::vector<int> navGearIndices;
                for (std::size_t gi = 0; gi < forgeLayout.gearIndices.size(); ++gi) {
                    const auto& row = pw.rows[static_cast<std::size_t>(forgeLayout.gearIndices[gi])];
                    if (!row.action.empty() && row.action != "g:NONE") navGearIndices.push_back(static_cast<int>(gi));
                }
                const int gearCount = static_cast<int>(navGearIndices.size());
                const int typeCount = static_cast<int>(forgeLayout.typeIndices.size());
                const int btnCount = static_cast<int>(forgeLayout.footerBtns.size());
                forgeStep = std::clamp(forgeStep, 0, 2);
                if (gearCount > 0) forgeGearIdx = std::clamp(forgeGearIdx, 0, gearCount - 1); else forgeGearIdx = 0;
                if (typeCount > 0) forgeTypeIdx = std::clamp(forgeTypeIdx, 0, typeCount - 1); else forgeTypeIdx = 0;
                if (btnCount > 0) forgeBtnIdx = std::clamp(forgeBtnIdx, 0, btnCount - 1); else forgeBtnIdx = 0;

                auto syncForgeGearScroll = [&]() {
                    if (!forgeLayout.scrollable || gearCount <= 0) return;
                    const int gi = navGearIndices[static_cast<std::size_t>(forgeGearIdx)];
                    const auto& gr = forgeLayout.gearRects[static_cast<std::size_t>(gi)];
                    if (gr.y < forgeLayout.gearClip.y) {
                        forgeGearScroll = std::max(0.0f, forgeGearScroll - (forgeLayout.gearClip.y - gr.y) - 6.0f);
                    } else if (gr.y + gr.h > forgeLayout.gearClip.y + forgeLayout.gearClip.h) {
                        forgeGearScroll = std::min(forgeLayout.maxScroll, forgeGearScroll + (gr.y + gr.h - (forgeLayout.gearClip.y + forgeLayout.gearClip.h)) + 6.0f);
                    }
                };
                auto syncTypeToPicked = [&]() {
                    for (int ti = 0; ti < typeCount; ++ti) {
                        const auto& row = pw.rows[static_cast<std::size_t>(forgeLayout.typeIndices[static_cast<std::size_t>(ti)])];
                        if (row.label.rfind("> ", 0) == 0) { forgeTypeIdx = ti; return; }
                    }
                    forgeTypeIdx = 0;
                };
                auto closeForge = [&]() {
                    const std::string wid = pw.id;
                    worldState.activePluginWindow.reset();
                    worldState.pluginInputValues.clear();
                    focusedPluginButton = 0;
                    forgeStep = 0;
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::PluginWindowClosedPacket{wid}));
                    }
                };

                if (btn == SDL_GAMEPAD_BUTTON_START) {
                    closeForge();
                } else if (forgeStep == 0) {
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP && gearCount > 0) {
                        forgeGearIdx = (forgeGearIdx + gearCount - 1) % gearCount;
                        syncForgeGearScroll();
                    } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN && gearCount > 0) {
                        forgeGearIdx = (forgeGearIdx + 1) % gearCount;
                        syncForgeGearScroll();
                    } else if ((btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) && typeCount > 0) {
                        forgeStep = 1;
                        syncTypeToPicked();
                    } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && gearCount > 0) {
                        if (pw.lines.size() >= 4) {
                            worldState.pluginInputValues["gear_key"] = pw.lines[2];
                            worldState.pluginInputValues["utype"] = pw.lines[3];
                        }
                        const int gi = navGearIndices[static_cast<std::size_t>(forgeGearIdx)];
                        const auto& row = pw.rows[static_cast<std::size_t>(forgeLayout.gearIndices[static_cast<std::size_t>(gi)])];
                        if (!row.action.empty() && row.action != "g:NONE") sendPluginAction(pw.id, row.action);
                        if (typeCount > 0) {
                            forgeStep = 1;
                            syncTypeToPicked();
                        }
                    } else if (btn == SDL_GAMEPAD_BUTTON_EAST) {
                        closeForge();
                    }
                } else if (forgeStep == 1) {
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP && typeCount > 0) {
                        forgeTypeIdx = (forgeTypeIdx + typeCount - 1) % typeCount;
                    } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN && typeCount > 0) {
                        forgeTypeIdx = (forgeTypeIdx + 1) % typeCount;
                    } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT || btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_EAST) {
                        forgeStep = 0;
                    } else if ((btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) && btnCount > 0) {
                        forgeStep = 2;
                        forgeBtnIdx = 0;
                    } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && typeCount > 0) {
                        if (pw.lines.size() >= 4) {
                            worldState.pluginInputValues["gear_key"] = pw.lines[2];
                            worldState.pluginInputValues["utype"] = pw.lines[3];
                        }
                        const auto& row = pw.rows[static_cast<std::size_t>(forgeLayout.typeIndices[static_cast<std::size_t>(forgeTypeIdx)])];
                        if (!row.action.empty()) sendPluginAction(pw.id, row.action);
                        if (btnCount > 0) {
                            forgeStep = 2;
                            forgeBtnIdx = 0;
                        }
                    }
                } else {
                    if ((btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT || btn == SDL_GAMEPAD_BUTTON_DPAD_UP) && btnCount > 0) {
                        forgeBtnIdx = (forgeBtnIdx + btnCount - 1) % btnCount;
                    } else if ((btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT || btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) && btnCount > 0) {
                        forgeBtnIdx = (forgeBtnIdx + 1) % btnCount;
                    } else if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_EAST) {
                        forgeStep = (typeCount > 0) ? 1 : 0;
                    } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && btnCount > 0) {
                        if (pw.lines.size() >= 4) {
                            worldState.pluginInputValues["gear_key"] = pw.lines[2];
                            worldState.pluginInputValues["utype"] = pw.lines[3];
                        }
                        const auto& b = pw.buttons[static_cast<std::size_t>(forgeBtnIdx)];
                        if (b.enabled) sendPluginAction(pw.id, b.id);
                    }
                }
            } else if (worldState.activePluginWindow.has_value()) {
                const auto& pw = *worldState.activePluginWindow;
                const int rowCount = static_cast<int>(plugLayout.tapRows.size());
                const int btnCount = static_cast<int>(pw.buttons.size());
                const int total = rowCount + btnCount;
                if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER && plugLayout.scrollable) {
                    pluginScroll = std::max(0.0f, pluginScroll - plugLayout.content.h * 0.75f);
                } else if (btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER && plugLayout.scrollable) {
                    pluginScroll = std::min(plugLayout.maxScroll, pluginScroll + plugLayout.content.h * 0.75f);
                } else if ((btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT || btn == SDL_GAMEPAD_BUTTON_DPAD_UP) && total > 0) {
                    focusedPluginButton = (focusedPluginButton + total - 1) % total;
                } else if ((btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT || btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) && total > 0) {
                    focusedPluginButton = (focusedPluginButton + 1) % total;
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && total > 0) {
                    const int idx = std::clamp(focusedPluginButton, 0, total - 1);
                    if (idx < rowCount) {
                        const auto& tr = plugLayout.tapRows[static_cast<std::size_t>(idx)];
                        if (!tr.action.empty()) sendPluginAction(pw.id, tr.action);
                    } else {
                        const auto& b = pw.buttons[static_cast<std::size_t>(idx - rowCount)];
                        if (b.enabled) sendPluginAction(pw.id, b.id);
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    const std::string wid = pw.id;
                    worldState.activePluginWindow.reset();
                    worldState.pluginInputValues.clear();
                    focusedPluginButton = 0;
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::PluginWindowClosedPacket{wid}));
                    }
                }
                if (total > 0 && plugLayout.scrollable) {
                    const int idx = std::clamp(focusedPluginButton, 0, total - 1);
                    if (idx < rowCount) {
                        const auto& tr = plugLayout.tapRows[static_cast<std::size_t>(idx)].rect;
                        if (tr.y < plugLayout.content.y) {
                            pluginScroll = std::max(0.0f, pluginScroll - (plugLayout.content.y - tr.y) - 6.0f);
                        } else if (tr.y + tr.h > plugLayout.content.y + plugLayout.content.h) {
                            pluginScroll = std::min(plugLayout.maxScroll, pluginScroll + (tr.y + tr.h - (plugLayout.content.y + plugLayout.content.h)) + 6.0f);
                        }
                    }
                }
            } else if (modalOpen) {
                if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    closeActiveModal();
                } else if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                    const int dir = (btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) ? 1 : -1;
                    int cur = 0;
                    if (characterOpen) cur = 1;
                    else if (questsOpen) cur = 2;
                    else if (skillsOpen) cur = 3;
                    else if (settingsOpen) cur = 4;
                    closeActiveModal();
                    const int next = (cur + dir + 5) % 5;
                    if (next == 0) { inventoryOpen = true; if (selectedInvSlot < 0) selectFirstInventorySlotOnPage(); }
                    else if (next == 1) characterOpen = true;
                    else if (next == 2) questsOpen = true;
                    else if (next == 3) skillsOpen = true;
                    else if (next == 4) settingsOpen = true;
                }
            } else if (online && worldState.localIsGhost && btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                if (const auto* escBtn = findEscapeHudButton()) runHudAction(escBtn->action, nowMs);
                else toggleInventory();
            } else {
                if (rtHeld) {
                    if (btn == SDL_GAMEPAD_BUTTON_WEST) triggerActionSkillIndex(1, nowMs);
                    else if (btn == SDL_GAMEPAD_BUTTON_NORTH) triggerActionSkillIndex(2, nowMs);
                    else if (btn == SDL_GAMEPAD_BUTTON_EAST) triggerActionSkillIndex(3, nowMs);
                    else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) triggerActionSkillIndex(4, nowMs);
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP || btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT ||
                           btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN || btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) {
                    const auto hudBtns = visibleKeyboundHudButtons();
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP && hudBtns.size() > 0) runHudButton(hudBtns[0]);
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT && hudBtns.size() > 1) runHudButton(hudBtns[1]);
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN && hudBtns.size() > 2) runHudButton(hudBtns[2]);
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT && hudBtns.size() > 3) runHudButton(hudBtns[3]);
                } else if (btn == SDL_GAMEPAD_BUTTON_START) {
#ifdef __EMSCRIPTEN__
                    EM_ASM({ window.__morganaCloseMenuDrawer?.(); });
#endif
                    controllerMenuOpen = true;
                    const auto mrows = buildControllerMenuRows();
                    focusedMenuRow = 0;
                    for (std::size_t ri = 0; ri < mrows.size(); ++ri) {
                        if (!mrows[ri].isHeader && mrows[ri].enabled) { focusedMenuRow = static_cast<int>(ri); break; }
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_BACK) {
                    gamepadCheatSheetOpen = !gamepadCheatSheetOpen;
                } else if (btn == SDL_GAMEPAD_BUTTON_LEFT_STICK) {
                    // No-op in world to prevent accidental popups while pushing the stick; Party Cmds & Quick Chat live in the Start menu.
                } else {
                    const auto mappedAction = gamepadMapping.actionFor(sdlButtonToCore(btn), false);
                    if (mappedAction.has_value()) {
                        switch (*mappedAction) {
                            case core::GamepadAction::ATTACK: triggerAttack(nowMs); break;
                            case core::GamepadAction::INTERACT: triggerInteract(); break;
                            case core::GamepadAction::DODGE_OR_SKILL5: triggerActionSkillIndex(5, nowMs); break;
                            case core::GamepadAction::HOTBAR_1: activateHotbarSlot(0, nowMs); break;
                            case core::GamepadAction::CYCLE_TARGET:
                                cycleHostileTarget();
                                if (cameraTilt != 0) lockOnCamEnabled = !selectedTargetId.empty();
                                break;
                            case core::GamepadAction::INVENTORY: toggleInventory(); break;
                            case core::GamepadAction::ZOOM:
                                if (cameraTilt != 0) {
                                    if (lockOnCamEnabled) {
                                        lockOnCamEnabled = false;
                                        selectedTargetId.clear();
                                    } else {
                                        if (selectedTargetId.empty()) cycleHostileTarget();
                                        if (!selectedTargetId.empty()) lockOnCamEnabled = true;
                                        else cameraYawTargetRad = 0.0f;
                                    }
                                } else {
                                    zoomSetting = core::WorldZoom::nextSetting(zoomSetting);
                                    savePersistedSettings();
                                }
                                break;
                            case core::GamepadAction::CHARACTER:
                            case core::GamepadAction::SETTINGS:
                            case core::GamepadAction::QUICK_CHAT:
                            case core::GamepadAction::SKILL_MOD:
                            case core::GamepadAction::ITEM_MOD:
                            case core::GamepadAction::COUNT:
                                break;
                        }
                    }
                }
            }
        };

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (editorMode && screen == ClientScreen::IN_WORLD) {
                editorUi.processEvent(ev);
            }
            if (ev.type == SDL_EVENT_KEY_DOWN ||
                (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.which != SDL_TOUCH_MOUSEID)) {
                gamepadActive = false;
                gamepadDisconnectUntilMs = 0;
            } else if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                gamepadActive = true;
                gamepadDisconnectUntilMs = 0;
            } else if (ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
                if (std::abs(ev.gaxis.value) > 8500) {
                    gamepadActive = true;
                    gamepadDisconnectUntilMs = 0;
                }
                if (controlsOpen && listeningAction.has_value()) {
                    const bool isLt = (ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
                    const bool isRt = (ev.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
                    if (isLt) {
                        const bool down = ev.gaxis.value > 16000;
                        if (down && !ltWasDownForRebind) {
                            gamepadMapping.rebind(*listeningAction, core::GamepadButton::LEFT_TRIGGER);
                            listeningAction.reset();
                            savePersistedSettings();
                        }
                        ltWasDownForRebind = down;
                    } else if (isRt) {
                        const bool down = ev.gaxis.value > 16000;
                        if (down && !rtWasDownForRebind) {
                            gamepadMapping.rebind(*listeningAction, core::GamepadButton::RIGHT_TRIGGER);
                            listeningAction.reset();
                            savePersistedSettings();
                        }
                        rtWasDownForRebind = down;
                    }
                }
            }

            if (ev.type == SDL_EVENT_QUIT) {
                running = false;
            } else if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                lmbAttackHeld = false;
                fingers.clear();
                fingerLastMs.clear();
                pinchStartDist = 0.0f;
                touchState.resetAll();
                touchDx = 0.0f;
                touchDy = 0.0f;
            } else if (ev.type == SDL_EVENT_WILL_ENTER_BACKGROUND || ev.type == SDL_EVENT_DID_ENTER_BACKGROUND) {
                lmbAttackHeld = false;
                fingers.clear();
                fingerLastMs.clear();
                pinchStartDist = 0.0f;
                if (audioEngine) audioEngine->setSuspended(true);
                touchState.resetAll();
                touchDx = 0.0f;
                touchDy = 0.0f;
            } else if (ev.type == SDL_EVENT_WILL_ENTER_FOREGROUND || ev.type == SDL_EVENT_DID_ENTER_FOREGROUND) {
                if (audioEngine) audioEngine->setSuspended(false);
                lastMs = SDL_GetTicks();
                if (online && !ws.isActive() && sessionResumable && !resumeToken.empty()) {
                    reconnectAttempts = 0;
                    nextReconnectMs = 0;
                }
            } else if (ev.type == SDL_EVENT_GAMEPAD_ADDED && !gamepad) {
                gamepad = SDL_OpenGamepad(ev.gdevice.which);
                gamepadFamily = detectGamepadFamily(gamepad);
                gamepadDisconnectUntilMs = 0;
            } else if (ev.type == SDL_EVENT_GAMEPAD_REMOVED && gamepad) {
                SDL_CloseGamepad(gamepad);
                gamepad = nullptr;
                if (gamepadActive) {
                    gamepadDisconnectUntilMs = nowMs + 5000ULL;
                }
            } else if (screen == ClientScreen::LOGIN) {
                auto activeLoginField = [&]() -> std::string* {
                    if (loginFocus == 0) return &loginServer;
                    if (loginFocus == 1) return &loginUser;
                    if (loginFocus == 2) return &loginPass;
                    return nullptr;
                };
                auto maxLoginFieldLen = [&]() -> std::size_t {
                    if (loginFocus == 0) return 128;
                    if (loginFocus == 1) return 32;
                    return 64;
                };
                if (ev.type == SDL_EVENT_TEXT_INPUT) {
                    if (std::string* dst = activeLoginField()) {
                        const std::string added = ev.text.text ? ev.text.text : "";
                        const std::size_t cap = maxLoginFieldLen();
                        for (char ch : added) {
                            if (ch >= 32 && ch < 127 && dst->size() < cap) dst->push_back(ch);
                        }
                    }
                } else if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                    handleLoginGamepadButton(ev.gbutton.button);
                } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT && ev.button.which != SDL_TOUCH_MOUSEID) {
                    handleLoginTap(ev.button.x * mouseToLogicalX, ev.button.y * mouseToLogicalY);
                } else if (ev.type == SDL_EVENT_FINGER_DOWN) {
                    touchSeen = true;
                    handleLoginTap(ev.tfinger.x * static_cast<float>(sw), ev.tfinger.y * static_cast<float>(sh));
                } else if (ev.type == SDL_EVENT_KEY_DOWN) {
                    if (ev.key.key == SDLK_BACKSPACE) {
                        if (std::string* dst = activeLoginField(); dst && !dst->empty()) {
                            i18n::utf8::popBack(*dst);
                        }
                    } else if (!ev.key.repeat) {
                        if (ev.key.key == SDLK_TAB) {
                            loginFocus = (loginFocus + 1) % 3;
                        } else if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) {
                            if (loginFocus >= 0 && loginFocus < 2) {
                                ++loginFocus;
                            } else {
                                loginFocus = -1;
                                submitLogin();
                            }
                        } else if (ev.key.key == SDLK_V && (ev.key.mod & SDL_KMOD_CTRL)) {
                            if (std::string* dst = activeLoginField()) {
                                if (char* clip = SDL_GetClipboardText()) {
                                    const std::size_t cap = maxLoginFieldLen();
                                    for (const char* p = clip; *p && dst->size() < cap; ++p) {
                                        if (*p >= 32 && *p < 127) dst->push_back(*p);
                                    }
                                    SDL_free(clip);
                                }
                            }
                        } else if (ev.key.key == SDLK_ESCAPE || ev.key.key == SDLK_AC_BACK) {
                            if (loginFocus >= 0) {
                                loginFocus = -1;
                            } else {
                                running = false;
                            }
                        }
                    }
                }
            } else if (screen == ClientScreen::CHARACTER_SELECT) {
                if (ev.type == SDL_EVENT_TEXT_INPUT && creatingChar && nameFocused) {
                    appendCharName(ev.text.text ? ev.text.text : "");
                } else if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                    handleCharSelectGamepadButton(ev.gbutton.button);
                } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT && ev.button.which != SDL_TOUCH_MOUSEID) {
                    handleCharSelectTap(ev.button.x * mouseToLogicalX, ev.button.y * mouseToLogicalY);
                } else if (ev.type == SDL_EVENT_FINGER_DOWN) {
                    touchSeen = true;
                    handleCharSelectTap(ev.tfinger.x * static_cast<float>(sw), ev.tfinger.y * static_cast<float>(sh));
                } else if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                    if (ev.key.key == SDLK_ESCAPE) {
                        // Esc leaves the name box first, then the form, then (with nothing open) quits.
                        if (creatingChar && nameFocused) {
                            blurNameBox();
                        } else if (creatingChar && !charList.characters.empty()) {
                            stopCreating();
                        } else {
                            running = false;
                        }
                    } else if (creatingChar) {
                        if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) {
                            sendCreateCharacter();
                        } else if (nameFocused) {
                            // Typing a name: letters arrive as text input, so no letter shortcuts here.
                            if (ev.key.key == SDLK_BACKSPACE && !newCharName.empty()) {
                                i18n::utf8::popBack(newCharName);
                            } else if (ev.key.key == SDLK_TAB) {
                                blurNameBox();
                            } else if (ev.key.key == SDLK_V && (ev.key.mod & SDL_KMOD_CTRL)) {
                                if (char* clip = SDL_GetClipboardText()) {
                                    appendCharName(clip);
                                    SDL_free(clip);
                                }
                            }
                        } else if ((ev.key.key == SDLK_TAB || ev.key.key == SDLK_RIGHT) && !charList.classes.empty()) {
                            cycleCreateRow(0, +1);
                        } else if (ev.key.key == SDLK_LEFT && !charList.classes.empty()) {
                            cycleCreateRow(0, -1);
                        } else if (ev.key.key == SDLK_H) {
                            cycleCreateRow(2, +1);
                        } else if (ev.key.key == SDLK_C) {
                            randomizeAppearance();
                        } else if (ev.key.key == SDLK_N) {
                            focusNameBox(nameBoxRect);
                        }
                    } else {
                        if (ev.key.key == SDLK_UP && !charList.characters.empty()) {
                            confirmDeleteCharId.clear();
                            selectedCharIdx = (selectedCharIdx + static_cast<int>(charList.characters.size()) - 1) %
                                static_cast<int>(charList.characters.size());
                        } else if (ev.key.key == SDLK_DOWN && !charList.characters.empty()) {
                            confirmDeleteCharId.clear();
                            selectedCharIdx = (selectedCharIdx + 1) % static_cast<int>(charList.characters.size());
                        } else if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) {
                            sendChooseSelected();
                        } else if (ev.key.key == SDLK_DELETE && !charList.characters.empty()) {
                            const int idx = std::clamp(selectedCharIdx, 0, static_cast<int>(charList.characters.size()) - 1);
                            const auto& slot = charList.characters[static_cast<std::size_t>(idx)];
                            if (confirmDeleteCharId == slot.id) sendDeleteSelected();
                            else {
                                confirmDeleteCharId = slot.id;
                                statusBanner = trf("Press Delete again to delete {slot} permanently.", {{"slot", slot.name}});
                            }
                        } else if (ev.key.key == SDLK_N &&
                                   static_cast<int>(charList.characters.size()) < charList.maxCharacters) {
                            confirmDeleteCharId.clear();
                            startCreating();
                            focusNameBox(nameBoxRect);
                        }
                    }
                }
            } else if (screen == ClientScreen::CONNECTING || screen == ClientScreen::AUTH_FAILED) {
                auto returnToLogin = [&]() {
                    ws.disconnect();
                    online = false;
                    if (screen == ClientScreen::CONNECTING) statusBanner.clear();
                    screen = ClientScreen::LOGIN;
                    loginFocus = 2;
                };
                if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT && ev.button.which != SDL_TOUCH_MOUSEID) {
                    if (pointInRect(ev.button.x * mouseToLogicalX, ev.button.y * mouseToLogicalY, statusBackBtnRect)) {
                        returnToLogin();
                    }
                } else if (ev.type == SDL_EVENT_FINGER_DOWN) {
                    touchSeen = true;
                    if (pointInRect(ev.tfinger.x * static_cast<float>(sw), ev.tfinger.y * static_cast<float>(sh), statusBackBtnRect)) {
                        returnToLogin();
                    }
                } else if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                    if (ev.key.key == SDLK_ESCAPE || ev.key.key == SDLK_AC_BACK ||
                        (screen == ClientScreen::AUTH_FAILED && (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER))) {
#ifdef __EMSCRIPTEN__
                        running = false;
#else
                        returnToLogin();
#endif
                    }
                }
            } else if (ev.type == SDL_EVENT_TEXT_INPUT && (chatOpen || worldState.activeTextInput.has_value() ||
                       (worldState.activePluginWindow.has_value() && !worldState.activePluginWindow->inputs.empty()))) {
                const std::string added = ev.text.text ? ev.text.text : "";
                if (worldState.activeTextInput.has_value()) {
                    const auto& ti = *worldState.activeTextInput;
                    const std::size_t maxLen = static_cast<std::size_t>(std::max(1, ti.maxLength));
                    for (char ch : added) {
                        if (worldState.textInputDraft.size() >= maxLen) break;
                        if (!ti.isNumeric) break;
                        if ((ch >= '0' && ch <= '9') || (ch == '-' && worldState.textInputDraft.empty())) {
                            worldState.textInputDraft.push_back(ch);
                        }
                    }
                    if (!ti.isNumeric) appendTyped(worldState.textInputDraft, added, maxLen);
                } else if (worldState.activePluginWindow.has_value() && !worldState.activePluginWindow->inputs.empty()) {
                    const auto& pw = *worldState.activePluginWindow;
                    const int idx = std::clamp(activePluginInputIdx, 0, static_cast<int>(pw.inputs.size()) - 1);
                    const auto& inp = pw.inputs[static_cast<std::size_t>(idx)];
                    std::string& val = worldState.pluginInputValues[inp.id];
                    const std::size_t maxLen = static_cast<std::size_t>(std::max(1, inp.maxLength));
                    appendTyped(val, added, maxLen);
                } else if (chatOpen) {
                    appendTyped(chatDraft, added, 120);
                }
            } else if (ev.type == SDL_EVENT_MOUSE_MOTION && ev.motion.which != SDL_TOUCH_MOUSEID) {
                const float lx = ev.motion.x * mouseToLogicalX;
                const float ly = ev.motion.y * mouseToLogicalY;
                hasMousePos = true;
                lastMouseX = lx;
                lastMouseY = ly;
                if (!editorMode && cameraTilt != 0 && !game.cameraLock) {
                    if (actionCamEnabled && !modalOpen) {
                        cameraYawTargetRad += ev.motion.xrel * 0.0045f;
                        if (std::abs(ev.motion.xrel) > 2.0f) lockOnCamEnabled = false;
                    }
                    if (rmbCamDown) {
                        if (!rmbCamDragging && std::hypot(lx - rmbCamDownX, ly - rmbCamDownY) >= 6.0f) {
                            rmbCamDragging = true;
                            lockOnCamEnabled = false;
                            beginCameraTiltDrag();
                        }
                        if (rmbCamDragging) {
                            cameraYawCustomized = true;
                            cameraYawTargetRad += (lx - rmbCamLastX) * 0.0065f;
                            cameraTiltDragTarget = std::clamp(cameraTiltDragTarget + (ly - rmbCamLastY) * 0.0030f, 0.35f, 1.0f);
                        }
                        rmbCamLastX = lx;
                        rmbCamLastY = ly;
                    }
                    if (mmbCamDown) {
                        if (!mmbCamDragging && std::hypot(lx - mmbCamDownX, ly - mmbCamDownY) >= 6.0f) {
                            mmbCamDragging = true;
                            lockOnCamEnabled = false;
                            beginCameraTiltDrag();
                        }
                        if (mmbCamDragging) {
                            cameraYawCustomized = true;
                            cameraYawTargetRad += (lx - mmbCamLastX) * 0.0065f;
                            cameraTiltDragTarget = std::clamp(cameraTiltDragTarget + (ly - mmbCamLastY) * 0.0030f, 0.35f, 1.0f);
                        }
                        mmbCamLastX = lx;
                        mmbCamLastY = ly;
                    }
                }
                if (editorMode) {
                    const float density = SDL_GetWindowDisplayScale(window);
                    const float scale = core::WorldZoom::resolveScale(zoomSetting, sw, sh, density, map.width, map.height, map.tileSize);
                    const float ts = static_cast<float>(std::max(1, map.tileSize));
                    const float vw = static_cast<float>(sw) / scale;
                    const float vh = static_cast<float>(sh) / scale;
                    const float padX = vw * 0.30f, padY = vh * 0.30f;
                    const float minCx = -padX, maxCx = map.width * ts - vw + padX;
                    const float minCy = -padY, maxCy = map.height * ts - vh + padY;
                    const float cx = (minCx >= maxCx) ? (map.width * ts - vw) * 0.5f : std::clamp((camTileX + 0.5f) * ts - vw * 0.5f, minCx, maxCx);
                    const float cy = (minCy >= maxCy) ? (map.height * ts - vh) * 0.5f : std::clamp((camTileY + 0.5f) * ts - vh * 0.5f, minCy, maxCy);
                    editorHoverTileX = static_cast<int>(std::floor((lx / scale + cx) / ts));
                    editorHoverTileY = static_cast<int>(std::floor((ly / scale + cy) / ts));
                    if (editorStrokeActive && !editorUi.wantCaptureMouse() &&
                        mapEditor.tool != editor::MapEditorTool::RECTANGLE &&
                        mapEditor.apply(editorHoverTileX, editorHoverTileY, editorStrokeSecondary)) {
                        map = mapEditor.draft();
                        clearMinimap();
                    }
                }
                hoveredInvSlot = -1;
                if (inventoryOpen && pointInRect(lx, ly, invRect)) {
                    const float gridX = invRect.x + 16.0f;
                    const float gridY = invRect.y + 40.0f;
                    for (int i = 0; i < 20; ++i) {
                        const int col = i % 5;
                        const int row = i / 5;
                        const SDL_FRect sr{gridX + col * 52.0f, gridY + row * 52.0f, 46.0f, 46.0f};
                        if (pointInRect(lx, ly, sr)) {
                            hoveredInvSlot = invPage * 20 + i;
                            break;
                        }
                    }
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.which != SDL_TOUCH_MOUSEID && editorMode) {
                if (!editorUi.wantCaptureMouse() &&
                    (ev.button.button == SDL_BUTTON_LEFT || ev.button.button == SDL_BUTTON_RIGHT)) {
                    const float lx = ev.button.x * mouseToLogicalX;
                    const float ly = ev.button.y * mouseToLogicalY;
                    const float density = SDL_GetWindowDisplayScale(window);
                    const float scale = core::WorldZoom::resolveScale(zoomSetting, sw, sh, density, map.width, map.height, map.tileSize);
                    const float ts = static_cast<float>(std::max(1, map.tileSize));
                    const float vw = static_cast<float>(sw) / scale;
                    const float vh = static_cast<float>(sh) / scale;
                    const float padX = vw * 0.30f, padY = vh * 0.30f;
                    const float minCx = -padX, maxCx = map.width * ts - vw + padX;
                    const float minCy = -padY, maxCy = map.height * ts - vh + padY;
                    const float cx = (minCx >= maxCx) ? (map.width * ts - vw) * 0.5f : std::clamp((camTileX + 0.5f) * ts - vw * 0.5f, minCx, maxCx);
                    const float cy = (minCy >= maxCy) ? (map.height * ts - vh) * 0.5f : std::clamp((camTileY + 0.5f) * ts - vh * 0.5f, minCy, maxCy);
                    const int tx = static_cast<int>(std::floor((lx / scale + cx) / ts));
                    const int ty = static_cast<int>(std::floor((ly / scale + cy) / ts));
                    editorHoverTileX = tx;
                    editorHoverTileY = ty;
                    const bool sec = (ev.button.button == SDL_BUTTON_RIGHT);
                    if (mapEditor.tool == editor::MapEditorTool::EVENT) {
                        if (!sec) openOrCreateEventAtTile(map.id, tx, ty);
                    } else if (mapEditor.tool == editor::MapEditorTool::RECTANGLE) {
                        mapEditor.beginRect(tx, ty, sec);
                    } else {
                        editorStrokeActive = true;
                        editorStrokeSecondary = sec;
                        mapEditor.beginStroke();
                        if (mapEditor.apply(tx, ty, sec)) {
                            map = mapEditor.draft();
                            clearMinimap();
                        }
                    }
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.which != SDL_TOUCH_MOUSEID && editorMode) {
                if (mapEditor.hasRectAnchor()) {
                    if (mapEditor.finishRect(editorHoverTileX, editorHoverTileY)) {
                        map = mapEditor.draft();
                        clearMinimap();
                    }
                }
                if (editorStrokeActive) {
                    mapEditor.endStroke();
                    editorStrokeActive = false;
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.button == SDL_BUTTON_LEFT && ev.button.which != SDL_TOUCH_MOUSEID && !editorMode) {
                lmbAttackHeld = false;
            } else if (ev.type == SDL_EVENT_MOUSE_WHEEL && worldState.activePluginWindow.has_value()) {
                if (isGateUi) {
                    gateWordScroll = std::clamp(gateWordScroll - ev.wheel.y * 42.0f, 0.0f, gateLayout.maxScroll);
                } else if (isForgeUi) {
                    forgeGearScroll = std::clamp(forgeGearScroll - ev.wheel.y * 42.0f, 0.0f, forgeLayout.maxScroll);
                } else {
                    pluginScroll = std::clamp(pluginScroll - ev.wheel.y * ui::kPwScrollStep, 0.0f, plugLayout.maxScroll);
                }
            } else if (ev.type == SDL_EVENT_MOUSE_WHEEL && chatExpanded) {
                const int maxLines = touchControlsVisible ? 8 : 12;
                const int maxOff = std::max(0, static_cast<int>(worldState.chatLog.size()) - maxLines);
                chatScrollOffset = std::clamp(chatScrollOffset + (ev.wheel.y > 0.0f ? 2 : -2), 0, maxOff);
            } else if (ev.type == SDL_EVENT_MOUSE_WHEEL && !modalOpen && !editorMode) {
                const int delta = (ev.wheel.y > 0.0f) ? 1 : (ev.wheel.y < 0.0f ? -1 : 0);
                if (delta != 0) {
                    const int current = core::WorldZoom::resolve(zoomSetting, sw, sh, SDL_GetWindowDisplayScale(window));
                    zoomSetting = core::WorldZoom::step(current, delta);
                    savePersistedSettings();
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT && ev.button.which != SDL_TOUCH_MOUSEID) {
                handleWorldTap(ev.button.x * mouseToLogicalX, ev.button.y * mouseToLogicalY, true);
                if (touchControlsVisible) {
                    touchHoldActive = true;
                    touchHoldStartMs = nowMs;
                    touchHoldX = ev.button.x * mouseToLogicalX;
                    touchHoldY = ev.button.y * mouseToLogicalY;
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.button == SDL_BUTTON_LEFT && ev.button.which != SDL_TOUCH_MOUSEID) {
                touchHoldActive = false;
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_RIGHT && ev.button.which != SDL_TOUCH_MOUSEID) {
                const float lx = ev.button.x * mouseToLogicalX;
                const float ly = ev.button.y * mouseToLogicalY;
                if (!modalOpen && !editorMode && cameraTilt != 0 && !game.cameraLock) {
                    rmbCamDown = true;
                    rmbCamDragging = false;
                    rmbCamDownX = rmbCamLastX = lx;
                    rmbCamDownY = rmbCamLastY = ly;
                } else if (game.actionCombat && !modalOpen && !editorMode) {
                    float wx = 0.0f, wy = 0.0f;
                    if (screenToWorldPx(lx, ly, sw, sh, wx, wy)) {
                        triggerActionToken("RMB", nowMs, 0, &wx, &wy);
                    } else {
                        triggerActionToken("RMB", nowMs);
                    }
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.button == SDL_BUTTON_RIGHT && ev.button.which != SDL_TOUCH_MOUSEID) {
                if (rmbCamDown) {
                    if (!rmbCamDragging && game.actionCombat && !modalOpen && !editorMode) {
                        const float lx = ev.button.x * mouseToLogicalX;
                        const float ly = ev.button.y * mouseToLogicalY;
                        float wx = 0.0f, wy = 0.0f;
                        if (screenToWorldPx(lx, ly, sw, sh, wx, wy)) {
                            triggerActionToken("RMB", nowMs, 0, &wx, &wy);
                        } else {
                            triggerActionToken("RMB", nowMs);
                        }
                    }
                    if (rmbCamDragging) {
                        endCameraTiltDrag();
                    }
                    rmbCamDown = false;
                    rmbCamDragging = false;
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_MIDDLE && ev.button.which != SDL_TOUCH_MOUSEID) {
                if (!modalOpen && !editorMode && cameraTilt != 0 && !game.cameraLock) {
                    const float lx = ev.button.x * mouseToLogicalX;
                    const float ly = ev.button.y * mouseToLogicalY;
                    mmbCamDown = true;
                    mmbCamDragging = false;
                    mmbCamDownX = mmbCamLastX = lx;
                    mmbCamDownY = mmbCamLastY = ly;
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.button == SDL_BUTTON_MIDDLE && ev.button.which != SDL_TOUCH_MOUSEID) {
                if (mmbCamDown) {
                    if (mmbCamDragging) {
                        endCameraTiltDrag();
                    } else if (!modalOpen && !editorMode && cameraTilt != 0) {
                        if (selectedTargetId.empty()) cycleHostileTarget();
                        else lockOnCamEnabled = !lockOnCamEnabled;
                        if (!selectedTargetId.empty() && lockOnCamEnabled == false && !mmbCamDragging) {
                            // Keep toggled state when target already existed; enable when newly cycled.
                        }
                    }
                }
                mmbCamDown = false;
                mmbCamDragging = false;
            } else if (ev.type == SDL_EVENT_FINGER_DOWN) {
                touchSeen = true;
                for (auto it = fingerLastMs.begin(); it != fingerLastMs.end();) {
                    if (nowMs > it->second + 4000ULL) {
                        fingers.erase(it->first);
                        it = fingerLastMs.erase(it);
                    } else {
                        ++it;
                    }
                }
                const float fx = ev.tfinger.x * static_cast<float>(sw);
                const float fy = ev.tfinger.y * static_cast<float>(sh);
                touchHoldActive = true;
                touchHoldStartMs = nowMs;
                touchHoldX = fx;
                touchHoldY = fy;
                bool consumedByTouchUi = false;
#ifndef __EMSCRIPTEN__
                if (touchControlsVisible) {
                    const std::int64_t fid = static_cast<std::int64_t>(ev.tfinger.fingerID);
                    if (anyTouchModalOpen) {
                        touchState.resetAll();
                        touchDx = 0.0f;
                        touchDy = 0.0f;
                        touchCamActive = false;
                        endCameraTiltDrag();
                    } else if (touchState.menuOpen) {
                        const auto drawer = ui::computeTouchMenuDrawer(touchLayout, static_cast<float>(sh), touchMenuRows);
                        for (std::size_t ri = 0; ri < touchMenuRows.size(); ++ri) {
                            const auto& row = touchMenuRows[ri];
                            if (row.isHeader || !row.enabled || !drawer.rowRects[ri].contains(fx, fy)) continue;
                            if (row.id == "bag") toggleInventory();
                            else if (row.id == "skills") toggleSkills();
                            else if (row.id == "quests") toggleQuests();
                            else if (row.id == "char") toggleCharacter();
                            else if (row.id == "hud") runHudButton(row.hudButtonIndex);
                            else if (row.id == "chat") { chatOpen = true; chatDraft.clear(); }
                            else if (row.id == "map") toggleWorldMap();
                            else if (row.id == "social") toggleSocial();
                            else if (row.id == "market") toggleMarket();
                            else if (row.id == "zoom") { zoomSetting = core::WorldZoom::nextSetting(zoomSetting); savePersistedSettings(); }
                            else if (row.id == "settings") toggleSettings();
                            else if (row.id == "mute") toggleMute();
                            else if (row.id == "unstuck") triggerUnstuck();
                            else if (row.id == "logout") logout();
                            if (row.id != "zoom" && row.id != "mute") touchState.menuOpen = false;
                            consumedByTouchUi = true;
                            break;
                        }
                        if (!consumedByTouchUi) {
                            touchState.menuOpen = false;
                            consumedByTouchUi = true;
                        }
                    } else {
                        const auto hit = touchState.hitTestButton(touchLayout, fx, fy);
                        if (hit == ui::TouchButtonId::MenuBtn) {
                            touchState.menuOpen = true;
                            consumedByTouchUi = true;
                        } else if (hit == ui::TouchButtonId::Atk) {
                            touchState.startAtkHold(fid, nowMs);
                            lastCombatInputMs = nowMs;
                            triggerAttack(nowMs);
                            consumedByTouchUi = true;
                        } else if (hit >= ui::TouchButtonId::Skill1 && hit <= ui::TouchButtonId::Skill5) {
                            const int sIdx = static_cast<int>(hit) - static_cast<int>(ui::TouchButtonId::Skill1) + 1;
                            lastCombatInputMs = nowMs;
                            triggerActionSkillIndex(sIdx, nowMs);
                            consumedByTouchUi = true;
                        } else if (hit == ui::TouchButtonId::Context) {
                            if (touchCtx == "tgt") {
                                cycleHostileTarget();
                                if (cameraTilt != 0 && !selectedTargetId.empty()) lockOnCamEnabled = true;
                            } else {
                                triggerInteract();
                            }
                            consumedByTouchUi = true;
                        } else if (hit == ui::TouchButtonId::Potion) {
                            activateHotbarSlot(0, nowMs);
                            consumedByTouchUi = true;
                        } else if (hit == ui::TouchButtonId::Potion2) {
                            activateHotbarSlot(1, nowMs);
                            consumedByTouchUi = true;
                        } else if (hit == ui::TouchButtonId::CmdToggle) {
                            touchState.cmdWheelOpen = !touchState.cmdWheelOpen;
                            consumedByTouchUi = true;
                        } else if (hit >= ui::TouchButtonId::CmdHeal && hit <= ui::TouchButtonId::CmdEscape) {
                            static constexpr const char* kCmdNames[5] = {
                                "/cmd heal", "/cmd attack", "/cmd revive", "/cmd hold", "/cmd escape"
                            };
                            const int cIdx = static_cast<int>(hit) - static_cast<int>(ui::TouchButtonId::CmdHeal);
                            sendChatMessage(kCmdNames[std::clamp(cIdx, 0, 4)]);
                            touchState.cmdWheelOpen = false;
                            consumedByTouchUi = true;
                        } else if (!touchState.joyActive && touchState.inJoyArea(touchLayout, fx, fy)) {
                            if (!tapCustomHud(fx, fy)) {
                                touchState.startJoystick(fid, fx, fy);
                                touchDx = touchState.moveX;
                                touchDy = touchState.moveY;
                            }
                            consumedByTouchUi = true;
                        } else if (!touchState.camJoyPending && !touchState.camJoyActive && cameraTilt != 0 && touchState.inCamJoyArea(touchLayout, fx, fy)) {
                            if (!tapCustomHud(fx, fy)) {
                                touchState.beginCamJoystick(fid, fx, fy);
                            }
                            consumedByTouchUi = true;
                        }
                    }
                }
#endif
                if (!consumedByTouchUi) {
                    if (anyTouchModalOpen) {
                        pinchStartDist = 0.0f;
                        handleWorldTap(fx, fy, false);
                    } else {
                        fingers[ev.tfinger.fingerID] = SDL_FPoint{fx, fy};
                        fingerLastMs[ev.tfinger.fingerID] = nowMs;
                        if (fingers.size() == 2) {
                            // A second finger starts a pinch rather than a second tap.
                            const SDL_FPoint a = fingers.begin()->second, b = std::next(fingers.begin())->second;
                            pinchStartDist = std::hypot(a.x - b.x, a.y - b.y);
                        } else if (fingers.size() == 1) {
                            handleWorldTap(fx, fy, false);
                        }
                    }
                }
            } else if (ev.type == SDL_EVENT_FINGER_MOTION) {
                const float fx = ev.tfinger.x * static_cast<float>(sw);
                const float fy = ev.tfinger.y * static_cast<float>(sh);
                const std::int64_t fid = static_cast<std::int64_t>(ev.tfinger.fingerID);
                if (touchState.joyActive && fid == touchState.joyFingerId) {
                    touchState.updateJoystick(fx, fy);
                    touchDx = touchState.moveX;
                    touchDy = touchState.moveY;
                } else if ((touchState.camJoyPending || touchState.camJoyActive) && fid == touchState.camJoyFingerId) {
                    touchState.updateCamJoystick(fx, fy);
                    if (touchState.camJoyActive && cameraTilt != 0 && !game.cameraLock) {
                        touchCamActive = true;
                        lockOnCamEnabled = false;
                        beginCameraTiltDrag();
                        cameraYawCustomized = true;
                        cameraYawTargetRad += touchState.camDeltaX * 0.0065f;
                        cameraTiltDragTarget = std::clamp(cameraTiltDragTarget + touchState.camDeltaY * 0.0030f, 0.35f, 1.0f);
                    }
                } else if (touchState.atkHeld && fid == touchState.atkFingerId) {
                    // Attack finger stays bound to the ATK button.
                } else {
                    auto it = fingers.find(ev.tfinger.fingerID);
                    if (it != fingers.end()) {
                        it->second = SDL_FPoint{fx, fy};
                        fingerLastMs[ev.tfinger.fingerID] = nowMs;
                        if (!modalOpen && fingers.size() == 2 && pinchStartDist > 0.0f) {
                            const SDL_FPoint a = fingers.begin()->second, b = std::next(fingers.begin())->second;
                            const float d = std::hypot(a.x - b.x, a.y - b.y);
                            const int delta = core::WorldZoom::pinchDelta(pinchStartDist, d);
                            if (delta != 0) {
                                const int current = core::WorldZoom::resolve(zoomSetting, sw, sh, SDL_GetWindowDisplayScale(window));
                                zoomSetting = core::WorldZoom::step(current, delta);
                                savePersistedSettings();
                                pinchStartDist = d;
                            }
                        }
                    }
                }
            } else if (ev.type == SDL_EVENT_FINGER_UP || ev.type == SDL_EVENT_FINGER_CANCELED) {
                touchHoldActive = false;
                const std::int64_t fid = static_cast<std::int64_t>(ev.tfinger.fingerID);
                if (touchState.joyActive && fid == touchState.joyFingerId) {
                    touchState.resetJoystick();
                    touchDx = 0.0f;
                    touchDy = 0.0f;
                }
                if ((touchState.camJoyPending || touchState.camJoyActive) && fid == touchState.camJoyFingerId) {
                    if (touchState.camJoyPending && !touchState.camJoyActive) {
                        const float fx = ev.tfinger.x * static_cast<float>(sw);
                        const float fy = ev.tfinger.y * static_cast<float>(sh);
                        handleWorldTap(fx, fy, false);
                    }
                    if (touchCamActive || touchState.camJoyActive) {
                        endCameraTiltDrag();
                    }
                    touchCamActive = false;
                    touchState.resetCamJoystick();
                }
                if (touchState.atkHeld && fid == touchState.atkFingerId) {
                    touchState.stopAtkHold();
                }
                fingers.erase(ev.tfinger.fingerID);
                fingerLastMs.erase(ev.tfinger.fingerID);
                if (fingers.size() < 2 && pinchStartDist > 0.0f) {
                    pinchStartDist = 0.0f;
                    savePersistedSettings();
                }
            } else if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                if (ev.key.key == SDLK_F7 && !chatOpen && !worldState.activeTextInput.has_value()) {
                    cameraTilt = (cameraTilt + 1) % 3;
                    cameraTiltChosen = true;
                    savePersistedSettings();
                }
                if (ev.key.key == SDLK_F8 && !chatOpen && !worldState.activeTextInput.has_value() && !modalOpen && !editorMode && cameraTilt != 0) {
                    actionCamEnabled = !actionCamEnabled;
#ifndef __EMSCRIPTEN__
                    SDL_SetWindowRelativeMouseMode(window, actionCamEnabled);
#endif
                }
                if (ev.key.key == SDLK_F3 && !chatOpen && !worldState.activeTextInput.has_value()) {
                    debugOverlay = !debugOverlay;
                }
                if (ev.key.key == SDLK_F4 && !chatOpen && !worldState.activeTextInput.has_value()) {
                    debugBounds = !debugBounds;
                }
                if (ev.key.key == SDLK_F1 && !chatOpen && !worldState.activeTextInput.has_value()) {
                    editorMode = !editorMode;
                    editorStrokeActive = false;
                    mapEditor.cancelRect();
                    if (editorMode && (!mapEditor.hasDraft() || mapEditor.draft().id != map.id)) {
                        mapEditor.load(map);
                    }
                } else if (editorMode && (ev.key.mod & SDL_KMOD_CTRL)) {
                    const bool undoEvent = showEventEditor && eventEditor.hasDraft() &&
                        (mapEditor.tool == editor::MapEditorTool::EVENT || editorUi.wantCaptureKeyboard());
                    if (ev.key.key == SDLK_Z) {
                        if (undoEvent) {
                            eventEditor.undo();
                        } else if (mapEditor.undo()) {
                            map = mapEditor.draft();
                            clearMinimap();
                        }
                    } else if (ev.key.key == SDLK_Y) {
                        if (undoEvent) {
                            eventEditor.redo();
                        } else if (mapEditor.redo()) {
                            map = mapEditor.draft();
                            clearMinimap();
                        }
                    } else if (ev.key.key == SDLK_S) {
                        saveEditedMapToServer();
                    }
                } else if (editorMode && editorUi.wantCaptureKeyboard()) {
                    // ImGui input field owns the keyboard.
                } else if (editorMode && !(ev.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT))) {
                    switch (ev.key.key) {
                        case SDLK_B: mapEditor.tool = editor::MapEditorTool::BRUSH; break;
                        case SDLK_E: mapEditor.tool = editor::MapEditorTool::ERASER; break;
                        case SDLK_G: mapEditor.tool = editor::MapEditorTool::FLOOD_FILL; break;
                        case SDLK_I: mapEditor.tool = editor::MapEditorTool::EYEDROPPER; break;
                        case SDLK_R: mapEditor.tool = editor::MapEditorTool::RECTANGLE; break;
                        case SDLK_K: mapEditor.tool = editor::MapEditorTool::BLOCK_ATTR; break;
                        case SDLK_L: mapEditor.tool = editor::MapEditorTool::LIGHT; break;
                        case SDLK_W: mapEditor.tool = editor::MapEditorTool::WARP; break;
                        case SDLK_N: mapEditor.tool = editor::MapEditorTool::NPC_SPAWN; break;
                        case SDLK_1: mapEditor.layer = world::MapLayer::GROUND; break;
                        case SDLK_2: mapEditor.layer = world::MapLayer::MASK_1; break;
                        case SDLK_3: mapEditor.layer = world::MapLayer::MASK_2; break;
                        case SDLK_4: mapEditor.layer = world::MapLayer::FRINGE_1; break;
                        case SDLK_5: mapEditor.layer = world::MapLayer::FRINGE_2; break;
                        default: break;
                    }
                } else if (worldState.activeTextInput.has_value()) {
                    const int eid = worldState.activeTextInput->eventId;
                    if (ev.key.key == SDLK_ESCAPE) {
                        worldState.activeTextInput.reset();
                        worldState.textInputDraft.clear();
                        if (online && ws.isConnected()) {
                            ws.sendText(protocol::encodeClientJson(protocol::SubmitTextInputPacket{eid, "", true}));
                        }
                    } else if (ev.key.key == SDLK_BACKSPACE && !worldState.textInputDraft.empty()) {
                        i18n::utf8::popBack(worldState.textInputDraft);
                    } else if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) {
                        const std::string val = worldState.textInputDraft;
                        worldState.activeTextInput.reset();
                        worldState.textInputDraft.clear();
                        if (online && ws.isConnected()) {
                            ws.sendText(protocol::encodeClientJson(protocol::SubmitTextInputPacket{eid, val, false}));
                        }
                    }
                } else if (worldState.activePluginWindow.has_value() && isForgeUi) {
                    if (ev.key.key == SDLK_ESCAPE) {
                        const std::string wid = worldState.activePluginWindow->id;
                        worldState.activePluginWindow.reset();
                        worldState.pluginInputValues.clear();
                        forgeStep = 0;
                        if (online && ws.isConnected()) {
                            ws.sendText(protocol::encodeClientJson(protocol::PluginWindowClosedPacket{wid}));
                        }
                    }
                } else if (worldState.activePluginWindow.has_value()) {
                    const auto& pw = *worldState.activePluginWindow;
                    if (ev.key.key == SDLK_ESCAPE) {
                        const std::string wid = pw.id;
                        worldState.activePluginWindow.reset();
                        worldState.pluginInputValues.clear();
                        if (online && ws.isConnected()) {
                            ws.sendText(protocol::encodeClientJson(protocol::PluginWindowClosedPacket{wid}));
                        }
                    } else if (ev.key.key == SDLK_TAB && !pw.inputs.empty()) {
                        activePluginInputIdx = (activePluginInputIdx + 1) % static_cast<int>(pw.inputs.size());
                    } else if (ev.key.key == SDLK_BACKSPACE && !pw.inputs.empty()) {
                        const int idx = std::clamp(activePluginInputIdx, 0, static_cast<int>(pw.inputs.size()) - 1);
                        std::string& val = worldState.pluginInputValues[pw.inputs[static_cast<std::size_t>(idx)].id];
                        if (!val.empty()) i18n::utf8::popBack(val);
                    }
                } else if (chatOpen) {
                    if (ev.key.key == SDLK_ESCAPE) {
                        chatOpen = false;
                        chatDraft.clear();
                    } else if (ev.key.key == SDLK_TAB) {
                        chatChannelIdx = (chatChannelIdx + 1) % 4;
                    } else if (ev.key.key == SDLK_BACKSPACE && !chatDraft.empty()) {
                        i18n::utf8::popBack(chatDraft);
                    } else if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) {
                        sendChatMessage(chatDraft);
                        chatOpen = false;
                        chatDraft.clear();
                    }
                } else if (worldState.activeDialogue.has_value()) {
                    const auto& dlg = *worldState.activeDialogue;
                    if (ev.key.key == SDLK_ESCAPE) {
                        worldState.activeDialogue.reset();
                    } else if (dlg.choiceLabels.empty() && (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER || ev.key.key == SDLK_SPACE || ev.key.key == SDLK_E)) {
                        chooseDialogue(-1);
                    } else if (!dlg.choiceLabels.empty() && ev.key.key >= SDLK_1 && ev.key.key <= SDLK_9) {
                        const int idx = static_cast<int>(ev.key.key - SDLK_1);
                        if (idx < std::min(kMaxDialogueChoices, static_cast<int>(dlg.choiceLabels.size()))) chooseDialogue(idx);
                    }
                } else {
                    if (ev.key.key == SDLK_ESCAPE || ev.key.key == SDLK_AC_BACK) {
                        if (touchState.menuOpen) {
                            touchState.menuOpen = false;
                        } else if (quickChatOpen) {
                            quickChatOpen = false;
                        } else if (worldState.offlineTrainingReport.has_value()) {
                            worldState.offlineTrainingReport.reset();
                        } else if (worldState.activePicture.has_value()) {
                            worldState.activePicture.reset();
                        } else if (worldState.tradeSession.has_value()) {
                            if (online && ws.isConnected()) {
                                ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"CANCEL", "", 0, 1}));
                            }
                            worldState.tradeSession.reset();
                        } else if (worldState.activeStall.has_value()) {
                            worldState.activeStall.reset();
                        } else if (marketOpen) {
                            marketOpen = false;
                        } else if (skillsOpen) {
                            skillsOpen = false;
                        } else if (worldState.guildBankOpen) {
                            worldState.guildBankOpen = false;
                            selectedGuildBankSlot = -1;
                        } else if (socialOpen) {
                            socialOpen = false;
                        } else if (worldMapOpen) {
                            worldMapOpen = false;
                        } else if (appearanceOpen) {
                            appearanceOpen = false;
                        } else if (settingsOpen) {
                            settingsOpen = false;
                        } else if (worldState.activeShopId > 0) {
                            worldState.activeShopId = 0;
                            shopScrollOffset = 0;
                        } else if (!worldState.activeCraftingStation.empty()) {
                            worldState.activeCraftingStation.clear();
                            craftScrollOffset = 0;
                        } else if (worldState.bankOpen) {
                            worldState.bankOpen = false;
                            selectedBankSlot = -1;
                        } else if (questsOpen) {
                            questsOpen = false;
                        } else if (characterOpen) {
                            characterOpen = false;
                            selectedEquipSlot.clear();
                        } else if (inventoryOpen) {
                            inventoryOpen = false;
                            selectedInvSlot = -1;
                            hoveredInvSlot = -1;
                            invPage = 0;
                        } else if (chatExpanded) {
                            chatExpanded = false;
                        } else if (!selectedTargetId.empty()) {
                            selectedTargetId.clear();
                        } else {
                            settingsOpen = true;
                        }
                    } else if (quickChatOpen) {
                        if (ev.key.key == SDLK_UP) quickChatIdx = (quickChatIdx + 5) % 6;
                        else if (ev.key.key == SDLK_DOWN) quickChatIdx = (quickChatIdx + 1) % 6;
                        else if (ev.key.key == SDLK_V) quickChatOpen = false;
                        else if (ev.key.key >= SDLK_1 && ev.key.key <= SDLK_6) {
                            sendChatMessage(tr(kQuickChatPresets[ev.key.key - SDLK_1]));
                            quickChatOpen = false;
                        } else if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) {
                            sendChatMessage(tr(kQuickChatPresets[std::clamp(quickChatIdx, 0, 5)]));
                            quickChatOpen = false;
                        }
                    } else if (touchState.cmdWheelOpen && ev.key.key >= SDLK_1 && ev.key.key <= SDLK_5) {
                        static constexpr const char* kCmdNames[5] = {
                            "/cmd heal", "/cmd attack", "/cmd revive", "/cmd hold", "/cmd escape"
                        };
                        sendChatMessage(kCmdNames[ev.key.key - SDLK_1]);
                        touchState.cmdWheelOpen = false;
                    } else if (runHudKey(ev.key.key, SDL_GetTicks())) {
                        // A key the game's own HUD binds (`hud.buttons[].key`) wins over the engine's binding.
                    } else if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) {
                        if (!onCombatMap()) {
                            chatOpen = true;
                            chatDraft.clear();
                        }
                    } else if (ev.key.key == SDLK_I) toggleInventory();
                    else if (ev.key.key == SDLK_V && !modalOpen) {
                        quickChatOpen = true;
                        quickChatIdx = 0;
                    }
                    else if (ev.key.key == SDLK_C && !modalOpen && onCombatMap()) {
                        touchState.cmdWheelOpen = !touchState.cmdWheelOpen;
                    }
                    else if (ev.key.key == SDLK_P) toggleCharacter();
                    else if (ev.key.key == SDLK_Q) {
                        if (game.actionCombat) { if (!modalOpen) triggerActionToken("Q", nowMs); }
                        else toggleQuests();
                    }
                    else if (ev.key.key == SDLK_J) toggleQuests();
                    else if (ev.key.key == SDLK_K) toggleCrafting();
                    else if (ev.key.key == SDLK_O) toggleSettings();
                    else if (ev.key.key == SDLK_G) toggleAppearance();
                    else if (ev.key.key == SDLK_L) toggleSocial();
                    else if (ev.key.key == SDLK_B) toggleMarket();
                    else if (ev.key.key == SDLK_U) toggleSkills();
                    else if (ev.key.key == SDLK_T && !modalOpen) requestTradeWithTarget();
                    else if (ev.key.key == SDLK_TAB && !modalOpen) {
                        cycleHostileTarget();
                    }
                    else if (ev.key.key == SDLK_M) {
                        if (ev.key.mod & SDL_KMOD_SHIFT) {
                            minimapVisible = !minimapVisible;
                            savePersistedSettings();
                        } else {
                            toggleWorldMap();
                        }
                    }
                    else if (ev.key.key == SDLK_R && game.actionCombat && !modalOpen) activateHotbarSlot(0, nowMs);
                    else if (ev.key.key == SDLK_E && !modalOpen) triggerInteract();
                    else if (ev.key.key == SDLK_Z) { zoomSetting = core::WorldZoom::nextSetting(zoomSetting); savePersistedSettings(); }
                    else if (ev.key.key == SDLK_MINUS && !modalOpen) {
                        const int current = core::WorldZoom::resolve(zoomSetting, sw, sh, SDL_GetWindowDisplayScale(window));
                        zoomSetting = core::WorldZoom::step(current, -1);
                        savePersistedSettings();
                    }
                    else if (ev.key.key == SDLK_EQUALS && !modalOpen) {
                        const int current = core::WorldZoom::resolve(zoomSetting, sw, sh, SDL_GetWindowDisplayScale(window));
                        zoomSetting = core::WorldZoom::step(current, 1);
                        savePersistedSettings();
                    }
                    else if (ev.key.key == SDLK_N) { nightMode = !nightMode; daylight = nightMode ? 0.35f : 1.0f; }
                    else if (ev.key.key == SDLK_HOME && !modalOpen && cameraTilt != 0 && !game.cameraLock) {
                        constexpr float kTwoPi = 6.28318530718f;
                        cameraYawTargetRad = game.defaultCameraYawRad + std::round((cameraYawTargetRad - game.defaultCameraYawRad) / kTwoPi) * kTwoPi;
                        lockOnCamEnabled = false;
                    }
                    else if (ev.key.key == SDLK_F && game.actionCombat && !modalOpen) triggerActionToken("F", nowMs);
                    else if (ev.key.key == SDLK_LSHIFT && game.actionCombat && !modalOpen) triggerActionToken("SPACE", nowMs);
                    else if (ev.key.key == SDLK_SPACE && !modalOpen) {
                        if (game.actionCombat) triggerActionToken("SPACE", nowMs);
                        else triggerAttack(nowMs);
                    }
                    else if ((ev.key.key == SDLK_LCTRL || ev.key.key == SDLK_RCTRL) &&
                             !ev.key.repeat && !modalOpen && !editorMode) {
                        triggerAttack(nowMs);
                    }
                    else if (ev.key.key >= SDLK_1 && ev.key.key <= SDLK_9) {
                        const int hbIdx = static_cast<int>(ev.key.key - SDLK_1);
                        if (inventoryOpen && selectedInvSlot >= 0 &&
                            selectedInvSlot < static_cast<int>(worldState.inventorySlots.size()) &&
                            worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)].has_value() &&
                            online && ws.isConnected()) {
                            const int itemId = worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)]->itemId;
                            ws.sendText(protocol::encodeClientJson(protocol::SetHotbarSlotPacket{hbIdx, "ITEM", itemId}));
                        } else if (game.actionCombat && hbIdx >= 0 && hbIdx < 4 && !modalOpen) {
                            triggerActionSkillIndex(hbIdx + 1, nowMs);
                        } else if (!modalOpen) {
                            activateHotbarSlot(hbIdx, nowMs);
                        }
                    } else if (ev.key.key == SDLK_0) {
                        if (inventoryOpen && selectedInvSlot >= 0 &&
                            selectedInvSlot < static_cast<int>(worldState.inventorySlots.size()) &&
                            worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)].has_value() &&
                            online && ws.isConnected()) {
                            const int itemId = worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)]->itemId;
                            ws.sendText(protocol::encodeClientJson(protocol::SetHotbarSlotPacket{9, "ITEM", itemId}));
                        } else if (!modalOpen) {
                            activateHotbarSlot(9, nowMs);
                        }
                    } else if (ev.key.key == SDLK_H && appearanceCatalog.has_value() && !appearanceCatalog->hairStyles.empty()) {
                        hairIdx = (hairIdx + 1) % static_cast<int>(appearanceCatalog->hairStyles.size());
                        choice.hairStyleId = appearanceCatalog->hairStyles[static_cast<std::size_t>(hairIdx)].id;
                        applyAppearanceChange();
                    } else if (ev.key.key == SDLK_C) {
                        randomizeAppearance();
                        if (online && ws.isConnected() && screen == ClientScreen::IN_WORLD && !worldState.localCharacterId.empty()) {
                            ws.sendText(protocol::encodeClientJson(protocol::UpdateAppearancePacket{choice}));
                        }
                    }
                }
            } else if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                handleInWorldGamepadButton(ev.gbutton.button);
            }
        }

        // Sync gamepadActive to Web shell so mobile touch controls auto-hide while playing on controller
        if (gamepadActive != prevGamepadActiveForWeb) {
            prevGamepadActiveForWeb = gamepadActive;
#ifdef __EMSCRIPTEN__
            EM_ASM({ if (window.__morganaSetGamepadActive) window.__morganaSetGamepadActive($0 !== 0); }, gamepadActive ? 1 : 0);
#endif
        }

        // Left-Stick menu navigation, D-Pad/stick hold-to-repeat, and Right-Stick Y plugin scrolling
        if (gamepad) {
            const bool anyNavOpen =
                (screen == ClientScreen::LOGIN) ||
                (screen == ClientScreen::CHARACTER_SELECT) ||
                (screen == ClientScreen::IN_WORLD && (
                    modalOpen || inventoryOpen || characterOpen || questsOpen ||
                    controllerMenuOpen || quickChatOpen || controlsOpen || settingsOpen ||
                    worldState.activeDialogue.has_value() || worldState.activePluginWindow.has_value() ||
                    worldState.activeTextInput.has_value()));
            if (anyNavOpen) {
                const bool dpL = SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_LEFT);
                const bool dpR = SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
                const bool dpU = SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_UP);
                const bool dpD = SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_DPAD_DOWN);
                const float lx = static_cast<float>(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTX)) / 32767.0f;
                const float ly = static_cast<float>(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTY)) / 32767.0f;
                const int stX = (lx < -0.55f) ? -1 : ((lx > 0.55f) ? 1 : 0);
                const int stY = (ly < -0.55f) ? -1 : ((ly > 0.55f) ? 1 : 0);
                const int dpX = (dpL ? -1 : 0) + (dpR ? 1 : 0);
                const int dpY = (dpU ? -1 : 0) + (dpD ? 1 : 0);
                const int dirX = (dpX != 0) ? dpX : stX;
                const int dirY = (dpY != 0) ? dpY : stY;
                const bool fromStickOnly = (dpX == 0 && dpY == 0 && (dirX != 0 || dirY != 0));
                auto dispatchNav = [&](int dxN, int dyN) {
                    Uint8 navBtn = 0;
                    bool hasNav = true;
                    if (dyN < 0) navBtn = SDL_GAMEPAD_BUTTON_DPAD_UP;
                    else if (dyN > 0) navBtn = SDL_GAMEPAD_BUTTON_DPAD_DOWN;
                    else if (dxN < 0) navBtn = SDL_GAMEPAD_BUTTON_DPAD_LEFT;
                    else if (dxN > 0) navBtn = SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
                    else hasNav = false;
                    if (!hasNav) return;
                    gamepadActive = true;
                    gamepadDisconnectUntilMs = 0;
                    if (screen == ClientScreen::LOGIN) handleLoginGamepadButton(navBtn);
                    else if (screen == ClientScreen::CHARACTER_SELECT) handleCharSelectGamepadButton(navBtn);
                    else handleInWorldGamepadButton(navBtn);
                };
                if (dirX != menuNavDirX || dirY != menuNavDirY) {
                    menuNavDirX = dirX;
                    menuNavDirY = dirY;
                    if (dirX != 0 || dirY != 0) {
                        if (fromStickOnly) dispatchNav(dirX, dirY);
                        menuNavNextRepeatMs = nowMs + 320ULL;
                    }
                } else if ((dirX != 0 || dirY != 0) && nowMs >= menuNavNextRepeatMs) {
                    dispatchNav(dirX, dirY);
                    menuNavNextRepeatMs = nowMs + 110ULL;
                }
                if (screen == ClientScreen::IN_WORLD && worldState.activePluginWindow.has_value()) {
                    const float ry = static_cast<float>(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTY)) / 32767.0f;
                    if (std::abs(ry) > gamepadMapping.stickDeadzone) {
                        const float delta = ry * 340.0f * dt;
                        if (isGateUi && gateLayout.scrollable) {
                            gateWordScroll = std::clamp(gateWordScroll + delta, 0.0f, gateLayout.maxScroll);
                        } else if (isForgeUi && forgeLayout.scrollable) {
                            forgeGearScroll = std::clamp(forgeGearScroll + delta, 0.0f, forgeLayout.maxScroll);
                        } else if (plugLayout.scrollable) {
                            pluginScroll = std::clamp(pluginScroll + delta, 0.0f, plugLayout.maxScroll);
                        }
                    }
                }
            } else {
                menuNavDirX = 0;
                menuNavDirY = 0;
            }
        }

        if (screen == ClientScreen::IN_WORLD) {
            const bool* keys = SDL_GetKeyboardState(nullptr);
            float dx = 0.0f, dy = 0.0f;
            if (!modalOpen && !chatOpen && !worldState.activeTextInput.has_value() && !worldState.activePluginWindow.has_value()) {
                if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]) dx -= 1.0f;
                if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) dx += 1.0f;
                if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) dy -= 1.0f;
                if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) dy += 1.0f;
                if (cameraTilt != 0 && !game.cameraLock) {
                    if (keys[SDL_SCANCODE_LEFTBRACKET]) { cameraYawCustomized = true; cameraYawTargetRad -= 2.2f * dt; }
                    if (keys[SDL_SCANCODE_RIGHTBRACKET]) { cameraYawCustomized = true; cameraYawTargetRad += 2.2f * dt; }
                }
            }
            if (actionCamEnabled && (modalOpen || chatOpen || editorMode || worldState.activeTextInput.has_value() ||
                                     worldState.activePluginWindow.has_value() || cameraTilt == 0)) {
                actionCamEnabled = false;
#ifndef __EMSCRIPTEN__
                SDL_SetWindowRelativeMouseMode(window, false);
#endif
            }
            if (cameraTilt == 0) {
                cameraYawRad = 0.0f;
                cameraYawTargetRad = 0.0f;
                cameraTiltCurrent = 0.0f;
                cameraTiltDragging = false;
                lockOnCamEnabled = false;
            } else {
                if (lockOnCamEnabled && !rmbCamDragging && !mmbCamDragging && !touchCamActive && !actionCamEnabled) {
                    bool foundTarget = false;
                    float tx = 0.0f, ty = 0.0f;
                    if (!selectedTargetId.empty()) {
                        if (auto nit = worldState.npcs.find(selectedTargetId); nit != worldState.npcs.end() && nit->second.alive) {
                            tx = nit->second.visX;
                            ty = nit->second.visY;
                            foundTarget = true;
                        } else if (auto pit = worldState.players.find(selectedTargetId); pit != worldState.players.end()) {
                            tx = pit->second.visX;
                            ty = pit->second.visY;
                            foundTarget = true;
                        }
                    }
                    if (!foundTarget) {
                        lockOnCamEnabled = false;
                    } else {
                        const float vx = tx - localTileX;
                        const float vy = ty - localTileY;
                        if (std::hypot(vx, vy) > 0.35f) {
                            const float desiredYaw = std::atan2(vx, -vy);
                            const float diff = std::atan2(std::sin(desiredYaw - cameraYawTargetRad), std::cos(desiredYaw - cameraYawTargetRad));
                            cameraYawTargetRad += diff * std::clamp(dt * 4.5f, 0.0f, 1.0f);
                        }
                    }
                }
                const float presetTilt = (cameraTilt == 1) ? 0.6f : 1.0f;
                const float goalTilt = cameraTiltDragging ? cameraTiltDragTarget : presetTilt;
                if (cameraTiltCurrent <= 0.001f) {
                    cameraTiltCurrent = goalTilt;
                } else {
                    cameraTiltCurrent += (goalTilt - cameraTiltCurrent) * std::clamp(dt * (cameraTiltDragging ? 18.0f : 10.0f), 0.0f, 1.0f);
                }
                cameraYawRad += (cameraYawTargetRad - cameraYawRad) * std::clamp(dt * 14.0f, 0.0f, 1.0f);
                constexpr float kTwoPi = 6.28318530718f;
                if (std::abs(cameraYawRad) > kTwoPi && std::abs(cameraYawTargetRad) > kTwoPi) {
                    const float shift = std::trunc(cameraYawRad / kTwoPi) * kTwoPi;
                    cameraYawRad -= shift;
                    cameraYawTargetRad -= shift;
                }
            }

            if (gamepad && !modalOpen && !chatOpen && !worldState.activeTextInput.has_value() && !worldState.activePluginWindow.has_value()) {
                const bool rtHeld = isCoreButtonHeld(gamepad, gamepadMapping.buttonFor(core::GamepadAction::SKILL_MOD), gamepadMapping.triggerThreshold);
                const float lx = static_cast<float>(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTX)) / 32767.0f;
                const float ly = static_cast<float>(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTY)) / 32767.0f;
                const auto stick = core::applyRadialDeadzone(lx, ly, gamepadMapping.stickDeadzone);
                if (stick.magnitude > 0.0f) {
                    dx += stick.x;
                    dy += stick.y;
                }
                if (cameraTilt != 0) {
                    const float rx = static_cast<float>(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTX)) / 32767.0f;
                    const float ry = static_cast<float>(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTY)) / 32767.0f;
                    const auto rstick = core::applyRadialDeadzone(rx, ry, gamepadMapping.stickDeadzone);
                    if (rstick.magnitude > 0.0f) {
                        cameraYawTargetRad += rstick.x * 2.4f * dt;
                    }
                }
                if (isCoreButtonHeld(gamepad, gamepadMapping.buttonFor(core::GamepadAction::ATTACK), gamepadMapping.triggerThreshold) &&
                    !rtHeld &&
                    nowMs >= attackUntilMs) {
                    triggerAttack(nowMs);
                }
            }

            const bool ctrlAttackHeld = (keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_RCTRL]);
            if (modalOpen || editorMode || chatOpen || worldState.activeTextInput.has_value() ||
                worldState.activePluginWindow.has_value()) {
                lmbAttackHeld = false;
            } else if ((lmbAttackHeld || ctrlAttackHeld) && nowMs >= attackUntilMs) {
                float wx = 0.0f, wy = 0.0f;
                if (lmbAttackHeld && hasMousePos && screenToWorldPx(lastMouseX, lastMouseY, sw, sh, wx, wy)) {
                    triggerAttack(nowMs, &wx, &wy);
                } else {
                    triggerAttack(nowMs);
                }
            }

            if (std::hypot(touchDx, touchDy) > 0.15f) {
                dx += touchDx;
                dy += touchDy;
            }
            const bool manualMove = (dx != 0.0f || dy != 0.0f);
            if (manualMove || modalOpen || editorMode || chatOpen || worldState.activeTextInput.has_value() ||
                worldState.activePluginWindow.has_value() || (autoWalkActive && autoWalkMapId != worldState.activeMapId)) {
                cancelAutoWalk();
            }
            const float rawInputDx = dx, rawInputDy = dy;
            bool usedAutoWalkWorldDir = false;
            if (!manualMove && autoWalkActive && online && !worldState.localCharacterId.empty()) {
                const float vx = autoWalkTileX - localTileX;
                const float vy = autoWalkTileY - localTileY;
                const float dist = std::hypot(vx, vy);
                const float stopDist = autoWalkInteract ? 1.05f : 0.30f;
                if (dist <= stopDist) {
                    const bool doInteract = autoWalkInteract;
                    const float tx = autoWalkTileX, ty = autoWalkTileY;
                    cancelAutoWalk();
                    if (doInteract) {
                        faceToward(tx, ty);
                        triggerInteract();
                    }
                } else {
                    if (dist < autoWalkLastDist - 0.08f) {
                        autoWalkLastDist = dist;
                        autoWalkProgressMs = nowMs;
                    } else if (nowMs > autoWalkProgressMs + 700ULL) {
                        cancelAutoWalk();
                    }
                    if (autoWalkActive) {
                        dx = vx / dist;
                        dy = vy / dist;
                        usedAutoWalkWorldDir = true;
                    }
                }
            }
            if (!usedAutoWalkWorldDir && cameraTilt != 0 && std::abs(cameraYawRad) > 0.0001f && (dx != 0.0f || dy != 0.0f)) {
                const float c = std::cos(cameraYawRad);
                const float s = std::sin(cameraYawRad);
                const float wx = dx * c - dy * s;
                const float wy = dx * s + dy * c;
                dx = wx;
                dy = wy;
            }
#ifndef __EMSCRIPTEN__
            if (touchControlsVisible && !anyTouchModalOpen && touchCombatMap && touchState.shouldRepeatAttack(nowMs)) {
                triggerAttack(nowMs);
            }
#endif

            localMoving = (dx != 0.0f || dy != 0.0f);
            if (localMoving && !worldState.localIsGhost) {
                const auto* lp = worldState.localPlayer();
                const int gtx = lp ? static_cast<int>(std::floor(lp->visX + 0.5f)) : -999999;
                const int gty = lp ? static_cast<int>(std::floor(lp->visY + 0.5f)) : -999999;
                const auto* grassCell = lp ? map.cellAt(gtx, gty) : nullptr;
                const bool onTallGrass = (grassCell && grassCell->isTallGrass);
                const bool onShallowWater = (grassCell && grassCell->isShallowWater);
                const bool enteredNewGrass = onTallGrass && (gtx != lastLocalGrassTileX || gty != lastLocalGrassTileY);
                const bool enteredNewWater = onShallowWater && (gtx != lastLocalWaterTileX || gty != lastLocalWaterTileY);
                if (onTallGrass) {
                    lastLocalGrassTileX = gtx;
                    lastLocalGrassTileY = gty;
                } else {
                    lastLocalGrassTileX = -999999;
                    lastLocalGrassTileY = -999999;
                }
                if (onShallowWater) {
                    lastLocalWaterTileX = gtx;
                    lastLocalWaterTileY = gty;
                } else {
                    lastLocalWaterTileX = -999999;
                    lastLocalWaterTileY = -999999;
                }
                if (enteredNewGrass || enteredNewWater) {
                    footstepTimerSec = 0.0f;
                    if (enteredNewGrass) spawnGrassRustleFx(lp->visX, lp->visY, *grassCell);
                    if (enteredNewWater) spawnWaterSplashFx(lp->visX, lp->visY, *grassCell);
                } else {
                    footstepTimerSec += dt;
                    if (footstepTimerSec >= 0.38f) {
                        footstepTimerSec = 0.0f;
                        if (onTallGrass || onShallowWater) {
                            if (onTallGrass) spawnGrassRustleFx(lp->visX, lp->visY, *grassCell);
                            if (onShallowWater) spawnWaterSplashFx(lp->visX, lp->visY, *grassCell);
                        } else {
                            if (audioEngine) {
                                std::string surf;
                                if (lp) {
                                    surf = surfaceTagAt(static_cast<int>(std::floor(lp->visX)), static_cast<int>(std::floor(lp->visY)));
                                }
                                audioEngine->playFootstep(surf);
                            }
                            if (!reducedMotion && worldState.particles.size() < 240 && lp) {
                                state::ParticleEntry dust;
                                dust.tileX = lp->visX + ((rng() % 5) - 2) * 0.04f;
                                dust.tileY = lp->visY + 0.14f;
                                dust.vx = ((rng() % 7) - 3) * 0.08f;
                                dust.vy = -0.25f;
                                dust.size = 2.6f;
                                dust.r = 215;
                                dust.g = 210;
                                dust.b = 195;
                                dust.durationSec = 0.32f;
                                worldState.particles.push_back(dust);
                            }
                        }
                    }
                }
            } else {
                footstepTimerSec = 0.24f;
            }
            if (online && ws.isConnected() && !worldState.localCharacterId.empty()) {
                if (localMoving) {
                    const int ix = (dx < -0.25f) ? -1 : (dx > 0.25f ? 1 : 0);
                    const int iy = (dy < -0.25f) ? -1 : (dy > 0.25f ? 1 : 0);
                    if (ix != 0 || iy != 0) {
                        if (ix < 0 && iy < 0) localDir = protocol::Direction::UP_LEFT;
                        else if (ix > 0 && iy < 0) localDir = protocol::Direction::UP_RIGHT;
                        else if (ix < 0 && iy > 0) localDir = protocol::Direction::DOWN_LEFT;
                        else if (ix > 0 && iy > 0) localDir = protocol::Direction::DOWN_RIGHT;
                        else if (ix < 0) localDir = protocol::Direction::LEFT;
                        else if (ix > 0) localDir = protocol::Direction::RIGHT;
                        else if (iy < 0) localDir = protocol::Direction::UP;
                        else localDir = protocol::Direction::DOWN;

                        moveAccumSec = std::min(moveAccumSec + dt, 0.12f);
                        const float dLen = std::max(0.001f, std::hypot(dx, dy));
                        while (moveAccumSec >= 0.05f) {
                            moveAccumSec -= 0.05f;
                            const float dxPx = (dx / dLen) * 8.0f;
                            const float dyPx = (dy / dLen) * 8.0f;
                            protocol::MoveInputPacket pkt{
                                localDir, protocol::MovementMode::SUB_TILE, dxPx, dyPx, ++moveSeq
                            };
                            ws.sendText(protocol::encodeClientJson(pkt));
                            predictSubTileStep(predPx, predPy, predZ, pkt, map, &worldState.neighborOffsets, &mapCache);
                            unackedMoves.push_back(pkt);
                            if (unackedMoves.size() > 64) unackedMoves.pop_front();
                        }
                    } else {
                        moveAccumSec = 0.0f;
                    }
                } else {
                    moveAccumSec = 0.0f;
                }
                const float ts = static_cast<float>(std::max(1, map.tileSize));
                const float targetX = predPx / ts;
                const float targetY = predPy / ts;
                const float dxVis = targetX - localTileX;
                const float dyVis = targetY - localTileY;
                const float dist = std::hypot(dxVis, dyVis);
                if (dist > 3.0f) {
                    localTileX = targetX;
                    localTileY = targetY;
                } else if (dist > 0.001f) {
                    const float speed = 5.0f + (dist > 0.30f ? (dist - 0.30f) * 8.0f : 0.0f);
                    const float step = std::min(dist, speed * dt);
                    localTileX += (dxVis / dist) * step;
                    localTileY += (dyVis / dist) * step;
                }
            } else if (localMoving) {
                if (std::abs(dx) > std::abs(dy)) {
                    localDir = (dx < 0.0f) ? protocol::Direction::LEFT : protocol::Direction::RIGHT;
                } else {
                    localDir = (dy < 0.0f) ? protocol::Direction::UP : protocol::Direction::DOWN;
                }
                const float len = std::hypot(dx, dy);
                const float speedTilesPerSec = 5.0f;
                const float nx = localTileX + (dx / len) * speedTilesPerSec * dt;
                const float ny = localTileY + (dy / len) * speedTilesPerSec * dt;
                auto canStandAt = [&](float px, float py, int& outZ) -> bool {
                    const int lx = static_cast<int>(std::floor(px + 0.20f));
                    const int rx = static_cast<int>(std::floor(px + 0.80f));
                    const int ty = static_cast<int>(std::floor(py + 0.15f));
                    const int by = static_cast<int>(std::floor(py + 0.88f));
                    const int pts[4][2] = {{lx, ty}, {rx, ty}, {lx, by}, {rx, by}};
                    for (int k = 0; k < 4; ++k) {
                        const auto* c = map.cellAt(pts[k][0], pts[k][1]);
                        if (!c || c->isBlockedAtZ(outZ)) return false;
                    }
                    const int cx = static_cast<int>(std::floor(px + 0.5f));
                    const int cy = static_cast<int>(std::floor(py + 0.5f));
                    if (const auto* cc = map.cellAt(cx, cy); cc && cc->isZGateway) outZ = cc->zGatewayTarget;
                    return true;
                };
                if (canStandAt(nx, localTileY, predZ)) {
                    localTileX = std::clamp(nx, 0.0f, static_cast<float>(std::max(1, map.width) - 1));
                }
                if (canStandAt(localTileX, ny, predZ)) {
                    localTileY = std::clamp(ny, 0.0f, static_cast<float>(std::max(1, map.height) - 1));
                }
            }

            float lookAheadX = 0.0f, lookAheadY = 0.0f;
            if (localMoving && cameraTilt != 0 && (dx != 0.0f || dy != 0.0f)) {
                // Tilted, the camera leads along the way you are walking (diagonals too) so more of what lies ahead
                // is on screen; forward (into the distance) leads furthest, as the far side is drawn smaller.
                const float len = std::hypot(dx, dy);
                const float rawLen = std::max(0.001f, std::hypot(rawInputDx, rawInputDy));
                const float camForward = -rawInputDy / rawLen;
                const float lead = (camForward > 0.1f) ? (1.0f + 0.4f * camForward) : 0.8f;
                lookAheadX = (dx / len) * lead;
                lookAheadY = (dy / len) * lead;
            } else if (localMoving) {
                switch (protocol::primaryCardinal(localDir)) {
                    case protocol::Direction::LEFT: lookAheadX = -0.35f; break;
                    case protocol::Direction::RIGHT: lookAheadX = 0.35f; break;
                    case protocol::Direction::UP: lookAheadY = -0.35f; break;
                    case protocol::Direction::DOWN: lookAheadY = 0.35f; break;
                    default: break;
                }
            }
            float targetCamX = localTileX + lookAheadX;
            float targetCamY = localTileY + lookAheadY;
            // Spectating (fallen, /spectate): follow the watched player while they are here and standing.
            if (!worldState.spectateTargetId.empty()) {
                const auto watched = worldState.players.find(worldState.spectateTargetId);
                if (watched != worldState.players.end() && watched->second.hp > 0) {
                    targetCamX = watched->second.visX;
                    targetCamY = watched->second.visY;
                }
            }
            const float camDist = std::hypot(targetCamX - camTileX, targetCamY - camTileY);
            if (camDist > 4.0f) {
                camTileX = targetCamX;
                camTileY = targetCamY;
            } else if (camDist > 0.001f) {
                // Tilted, the camera eases more gently: a lean, not a jerk, when you turn.
                const float camAlpha = std::clamp(dt * (cameraTilt != 0 ? 5.0f : 10.0f), 0.0f, 1.0f);
                camTileX += (targetCamX - camTileX) * camAlpha;
                camTileY += (targetCamY - camTileY) * camAlpha;
            }

            if (online && ws.isConnected() && !worldState.localCharacterId.empty() && !worldState.localIsGhost && autoLootEnabled) {
                const int ptx = static_cast<int>(std::round(localTileX));
                const int pty = static_cast<int>(std::round(localTileY));
                std::ostringstream lootSig;
                for (const auto& gi : worldState.groundItems) {
                    if (std::max(std::abs(gi.tileX - ptx), std::abs(gi.tileY - pty)) <= 1) {
                        lootSig << gi.instanceId << ':' << gi.quantity << ',';
                    }
                }
                const std::string sig = lootSig.str();
                if (sig.empty()) {
                    lastAutoLootSig.clear();
                } else if (sig != lastAutoLootSig || (nowMs - lastAutoLootMs >= 3000ULL)) {
                    lastAutoLootSig = sig;
                    lastAutoLootMs = nowMs;
                    pickupStartMs = nowMs;
                    pickupUntilMs = nowMs + 340;
                    ws.sendText(protocol::encodeClientJson(protocol::PickupPacket{}));
                }
            } else {
                lastAutoLootSig.clear();
            }

            if (online && ws.isConnected() && !worldState.localCharacterId.empty() && !worldState.localIsGhost &&
                autoPotionThresholdPercent > 0 && worldState.localMaxHp > 0 &&
                (worldState.localHp * 100 <= worldState.localMaxHp * autoPotionThresholdPercent) &&
                (nowMs - lastAutoPotMs >= 2500ULL)) {
                lastAutoPotMs = nowMs;
                activateHotbarSlot(0, nowMs);
            }

            if (autoGathering) {
                bool keepGathering = online && ws.isConnected() && screen == ClientScreen::IN_WORLD &&
                    !worldState.localCharacterId.empty() && !worldState.localIsGhost && autoGatherEnabled;
                if (keepGathering) {
                    const int ptx = static_cast<int>(std::round(localTileX));
                    const int pty = static_cast<int>(std::round(localTileY));
                    if (std::max(std::abs(autoGatherNodeX - ptx), std::abs(autoGatherNodeY - pty)) > 1) {
                        keepGathering = false;
                    } else {
                        bool nodeActive = false;
                        for (const auto& [_, rn] : worldState.resources) {
                            if (!rn.depleted && (rn.mapId == 0 || rn.mapId == worldState.activeMapId) &&
                                rn.tileX == autoGatherNodeX && rn.tileY == autoGatherNodeY) {
                                nodeActive = true;
                                break;
                            }
                        }
                        if (!nodeActive) keepGathering = false;
                    }
                }
                if (!keepGathering) {
                    autoGathering = false;
                } else if (nowMs - lastAutoGatherMs >= 700ULL) {
                    lastAutoGatherMs = nowMs;
                    ws.sendText(protocol::encodeClientJson(protocol::InteractPacket{}));
                }
            }
        }

        const float dpiScaleX = (sw > 0) ? (static_cast<float>(pw) / static_cast<float>(sw)) : 1.0f;
        const float dpiScaleY = (sh > 0) ? (static_cast<float>(ph) / static_cast<float>(sh)) : 1.0f;
        SDL_SetRenderScale(renderer, dpiScaleX, dpiScaleY);
        if (screen == ClientScreen::IN_WORLD && !onCombatMap() && map.moral == "SAFE_ZONE") {
            SDL_SetRenderDrawColor(renderer, 58, 96, 46, 255);
        } else {
            SDL_SetRenderDrawColor(renderer, 16, 20, 28, 255);
        }
        SDL_RenderClear(renderer);
        if (screen != ClientScreen::IN_WORLD && mapRenderer && map.width > 0 && map.height > 0) {
            const float tSec = static_cast<float>(nowMs) * 0.001f;
            const float ampX = std::min(10.0f, static_cast<float>(map.width) * 0.22f);
            const float ampY = std::min(8.0f, static_cast<float>(map.height) * 0.22f);
            const float panX = static_cast<float>(map.width) * 0.5f + std::sin(tSec * 0.14f) * ampX;
            const float panY = static_cast<float>(map.height) * 0.5f + std::cos(tSec * 0.11f) * ampY;
            const float density = SDL_GetWindowDisplayScale(window);
            const float bgZoom = core::WorldZoom::resolveScale(zoomSetting, sw, sh, density, map.width, map.height, map.tileSize);
            mapRenderer->render(renderer, map, game.sprites, panX, panY, {}, sw, sh, bgZoom, nowMs, 0.82f, {});
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 8, 12, 22, 148);
            SDL_FRect veil{0.0f, 0.0f, static_cast<float>(sw), static_cast<float>(sh)};
            SDL_RenderFillRect(renderer, &veil);
        }
        if (!(screen == ClientScreen::CHARACTER_SELECT && creatingChar)) {
            // The creation form is gone (character made, cancelled, signed out): close its name box.
            nameFocused = false;
#ifdef __EMSCRIPTEN__
            if (nameBoxPublished) {
                nameBoxPublished = false;
                EM_ASM({ window.__morganaNameBoxState?.(0, 0, 0, 0, 0, ""); window.__morganaEndEditName?.(); });
            }
#endif
        }

        if (screen == ClientScreen::LOGIN) {
            drawPanel(renderer, SDL_FRect{loginX, loginY, loginW, loginH}, 22, 27, 39, 245);
            SDL_SetRenderDrawColor(renderer, 212, 174, 96, 210);
            SDL_RenderLine(renderer, loginX + 18.0f, loginY + 42.0f, loginX + loginW - 18.0f, loginY + 42.0f);
            SDL_SetRenderDrawColor(renderer, 235, 240, 250, 255);
            drawScaledDebugText(renderer, loginX + 18.0f, loginY + 14.0f, 1.8f, tr("Morgana Realms - Connect"));

            const bool caretOn = ((SDL_GetTicks() / 500) % 2 == 0);
            auto drawLoginField = [&](int idx, const SDL_FRect& r, const std::string& label, const std::string& val, const std::string& placeholder, bool masked) {
                SDL_SetRenderDrawColor(renderer, 175, 195, 225, 255);
                drawScaledDebugText(renderer, r.x, r.y - 16.0f, 1.0f, label);
                if (loginFocus == idx) {
                    drawPanel(renderer, SDL_FRect{r.x - 2.0f, r.y - 2.0f, r.w + 4.0f, r.h + 4.0f}, 90, 140, 220, 255);
                }
                drawPanel(renderer, r, 12, 15, 24, 255);
                std::string shown = masked ? std::string(val.size(), '*') : val;
                const int maxChars = std::max(8, static_cast<int>((r.w - 18.0f) / 8.0f));
                if (static_cast<int>(shown.size()) > maxChars) {
                    shown = shown.substr(shown.size() - static_cast<std::size_t>(maxChars));
                }
                if (shown.empty() && loginFocus != idx) {
                    SDL_SetRenderDrawColor(renderer, 130, 145, 170, 255);
                    drawScaledDebugText(renderer, r.x + 8.0f, r.y + 10.0f, 1.0f, placeholder);
                } else {
                    SDL_SetRenderDrawColor(renderer, 245, 248, 255, 255);
                    drawScaledDebugText(renderer, r.x + 8.0f, r.y + 10.0f, 1.0f, shown + ((loginFocus == idx && caretOn) ? "_" : ""));
                }
            };

            drawLoginField(0, serverBoxRect, tr("Server (host:port)"), loginServer, "127.0.0.1:7002", false);
            drawPanel(renderer, tlsBtnRect, loginTls ? 44 : 34, loginTls ? 105 : 46, loginTls ? 82 : 70, 245);
            SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
            drawScaledDebugText(renderer, tlsBtnRect.x + 12.0f, tlsBtnRect.y + 10.0f, 1.0f, loginTls ? tr("TLS: ON") : tr("TLS: OFF"));

            drawLoginField(1, userBoxRect, tr("Username"), loginUser, tr("Admin"), false);
            drawLoginField(2, passBoxRect, tr("Password"), loginPass, tr("(optional / password)"), true);

            drawPanel(renderer, connectBtnRect, 40, 118, 76, 245);
            SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
            const std::string connectLbl = tr("Connect");
            const float connectLblW = measureUiText(connectLbl);
            drawScaledDebugText(renderer, connectBtnRect.x + (connectBtnRect.w - connectLblW) * 0.5f, connectBtnRect.y + 12.0f, 1.0f, connectLbl);

            if (!statusBanner.empty()) {
                SDL_SetRenderDrawColor(renderer, 255, 150, 120, 255);
                const std::string msg = statusBanner.size() > 54 ? (clipChars(statusBanner, 51) + "...") : statusBanner;
                drawScaledDebugText(renderer, loginX + 18.0f, loginY + loginH - 22.0f, 1.0f, msg);
            }
        } else if (screen == ClientScreen::CONNECTING || screen == ClientScreen::AUTH_FAILED) {
            drawPanel(renderer, statusBoxRect, 24, 30, 44, 240);
            SDL_SetRenderDrawColor(renderer, screen == ClientScreen::AUTH_FAILED ? 255 : 220, screen == ClientScreen::AUTH_FAILED ? 110 : 230, 120, 255);
            drawScaledDebugText(
                renderer,
                statusBoxRect.x + 24.0f,
                statusBoxRect.y + 28.0f,
                2.0f,
                screen == ClientScreen::AUTH_FAILED ? tr("Connection / Auth Failed") : tr("Connecting to Realm...")
            );
            SDL_SetRenderDrawColor(renderer, 225, 232, 244, 255);
            const std::string shownBanner = statusBanner.size() > 68 ? (clipChars(statusBanner, 65) + "...") : statusBanner;
            drawScaledDebugText(renderer, statusBoxRect.x + 24.0f, statusBoxRect.y + 84.0f, 1.0f, shownBanner);
            SDL_SetRenderDrawColor(renderer, 150, 166, 194, 255);
            drawScaledDebugText(renderer, statusBoxRect.x + 24.0f, statusBoxRect.y + statusBoxRect.h - 36.0f, 1.0f,
#ifdef __EMSCRIPTEN__
                tr("Press ESC to exit")
#else
                tr("Esc: Back to Login")
#endif
            );
#ifndef __EMSCRIPTEN__
            drawPanel(renderer, statusBackBtnRect, 45, 64, 96, 245);
            SDL_SetRenderDrawColor(renderer, 235, 242, 255, 255);
            drawScaledDebugText(renderer, statusBackBtnRect.x + 22.0f, statusBackBtnRect.y + 10.0f, 1.0f,
                screen == ClientScreen::CONNECTING ? tr("Cancel") : tr("Back to Login"));
#endif
        } else if (screen == ClientScreen::CHARACTER_SELECT) {
            drawPanel(renderer, SDL_FRect{panelX, panelY, panelW, panelH}, 22, 27, 39, 245);
            SDL_SetRenderDrawColor(renderer, 212, 174, 96, 210);
            SDL_RenderLine(renderer, panelX + 24.0f, panelY + 46.0f, panelX + panelW - 24.0f, panelY + 46.0f);
            SDL_SetRenderDrawColor(renderer, 235, 240, 250, 255);
            drawScaledDebugText(renderer, panelX + 24.0f, panelY + 18.0f, 2.0f, trf("{game} - Character Select", {{"game", game.name}}));
            SDL_SetRenderDrawColor(renderer, 155, 175, 205, 255);
            drawScaledDebugText(
                renderer,
                panelX + 24.0f,
                panelY + 52.0f,
                1.0f,
                trf("Account: {username}{statusBanner}", {{"username", username}, {"statusBanner", (statusBanner.empty() ? "" : ("   |   " + statusBanner))}})
            );

            if (!compactForm) drawPanel(renderer, leftRect, 16, 20, 30, 230);
            if (compactForm) {
                // The compact creation form uses the whole width; the character list returns on Cancel.
            } else if (charList.characters.empty()) {
                SDL_SetRenderDrawColor(renderer, 170, 185, 210, 255);
                drawScaledDebugText(renderer, leftRect.x + 18.0f, leftRect.y + 24.0f, 1.0f, tr("No characters yet."));
            } else {
                for (int i = 0; i < static_cast<int>(charList.characters.size()); ++i) {
                    const auto& c = charList.characters[static_cast<std::size_t>(i)];
                    const bool sel = (i == selectedCharIdx && !creatingChar);
                    SDL_FRect rowRect{leftRect.x + 8.0f, leftRect.y + 8.0f + i * 52.0f, leftRect.w - 16.0f, 44.0f};
                    drawPanel(renderer, rowRect, sel ? 48 : 26, sel ? 68 : 32, sel ? 105 : 46, 240);
                    SDL_SetRenderDrawColor(renderer, 240, 245, 255, 255);
                    drawScaledDebugText(renderer, rowRect.x + 12.0f, rowRect.y + 10.0f, 1.0f, c.name);
                    SDL_SetRenderDrawColor(renderer, 175, 195, 225, 255);
                    drawScaledDebugText(
                        renderer,
                        rowRect.x + 12.0f,
                        rowRect.y + 26.0f,
                        1.0f,
                        trf("Lv.{c} {className}", {{"c", std::to_string(c.level)}, {"className", c.className}})
                    );
                }
            }

            if (!charList.characters.empty() && !creatingChar) {
                drawPanel(renderer, playBtnRect, 40, 110, 72, 245);
                SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                drawScaledDebugText(renderer, playBtnRect.x + 18.0f, playBtnRect.y + 17.0f, 1.0f, tr("Play (Enter)"));

                const int idx = std::clamp(selectedCharIdx, 0, static_cast<int>(charList.characters.size()) - 1);
                const bool confirmingDel = (confirmDeleteCharId == charList.characters[static_cast<std::size_t>(idx)].id);
                drawPanel(renderer, deleteBtnRect, confirmingDel ? 178 : 96, confirmingDel ? 36 : 34, confirmingDel ? 46 : 42, 245);
                SDL_SetRenderDrawColor(renderer, 255, 228, 228, 255);
                drawScaledDebugText(renderer, deleteBtnRect.x + (confirmingDel ? 16.0f : 38.0f), deleteBtnRect.y + 17.0f, 1.0f,
                                    confirmingDel ? tr("Confirm Del?") : tr("Delete"));
            }
            if (!creatingChar || !charList.characters.empty()) {
                drawPanel(renderer, newBtnRect, 45, 64, 96, 245);
                SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                drawScaledDebugText(renderer, newBtnRect.x + 16.0f, newBtnRect.y + 17.0f, 1.0f, creatingChar ? tr("Cancel") : tr("+ New (N)"));
            }

            drawPanel(renderer, rightRect, 16, 20, 30, 230);

            if (creatingChar) {
                SDL_SetRenderDrawColor(renderer, 235, 240, 255, 255);
                drawScaledDebugText(renderer, rightRect.x + 16.0f, rightRect.y + 14.0f, 1.0f, tr("Create New Character"));

                // Name box: click to type. Shows a caret while it has the keyboard.
                if (nameFocused) {
                    drawPanel(renderer, SDL_FRect{nameBoxRect.x - 2.0f, nameBoxRect.y - 2.0f, nameBoxRect.w + 4.0f, nameBoxRect.h + 4.0f}, 90, 140, 220, 255);
                }
                drawPanel(renderer, nameBoxRect, 12, 15, 24, 255);
                const bool caretOn = nameFocused && ((SDL_GetTicks() / 500) % 2 == 0);
                if (newCharName.empty() && !nameFocused) {
                    SDL_SetRenderDrawColor(renderer, 130, 145, 170, 255);
                    drawScaledDebugText(renderer, nameBoxRect.x + 8.0f, nameBoxRect.y + 11.0f, 1.0f, tr("Click here to type a name"));
                } else {
                    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
                    drawScaledDebugText(renderer, nameBoxRect.x + 8.0f, nameBoxRect.y + 11.0f, 1.0f, newCharName + (caretOn ? "_" : ""));
                }
#ifdef __EMSCRIPTEN__
                // Tell the page where the name box is (the layout changes when the form opens or the window
                // resizes), so a tap on it can open the page's text box inside the tap itself: phones only
                // show their keyboard for a text box focused during the user's own gesture.
                EM_ASM({ window.__morganaNameBoxState?.(1, $0, $1, $2, $3, UTF8ToString($4)); },
                    nameBoxRect.x, nameBoxRect.y, nameBoxRect.w, nameBoxRect.h, newCharName.c_str());
                nameBoxPublished = true;
#endif

                // Class and look: "Label   <  value  >".
                for (int row = 0; row < kCreateRows; ++row) {
                    const auto [label, value] = createRowText(row);
                    if (label.empty()) continue;
                    const float ry = createRowY(row);
                    const bool gpRowFocused = gamepadActive && (focusedCreateRow == row);
                    SDL_SetRenderDrawColor(renderer, gpRowFocused ? 250 : 185, gpRowFocused ? 215 : 205, gpRowFocused ? 110 : 235, 255);
                    const float textY = ry + (createBtnH - 8.0f) * 0.5f;
                    drawScaledDebugText(renderer, createColX(row), textY, 1.0f, label);
                    const SDL_FRect prevR = createPrevRect(row);
                    const SDL_FRect nextR = createNextRect(row);
                    drawPanel(renderer, prevR, gpRowFocused ? 52 : 34, gpRowFocused ? 68 : 48, gpRowFocused ? 104 : 74, 235);
                    drawPanel(renderer, nextR, gpRowFocused ? 52 : 34, gpRowFocused ? 68 : 48, gpRowFocused ? 104 : 74, 235);
                    if (gpRowFocused) {
                        const SDL_FRect rowFocusR{createColX(row) - 4.0f, ry - 1.0f, (nextR.x + nextR.w) - createColX(row) + 8.0f, createBtnH + 2.0f};
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 235);
                        SDL_RenderRect(renderer, &rowFocusR);
                    }
                    SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                    drawScaledDebugText(renderer, prevR.x + 9.0f, textY, 1.0f, "<");
                    drawScaledDebugText(renderer, nextR.x + 9.0f, textY, 1.0f, ">");
                    const float valueW = nextR.x - (prevR.x + prevR.w);
                    const std::string shown = value.size() > 13 ? clipChars(value, 12) + "." : value;
                    const float tx = prevR.x + prevR.w + (valueW - measureUiText(shown)) * 0.5f;
                    drawScaledDebugText(renderer, tx, textY, 1.0f, shown);
                }
                if (!compactForm) {
                    if (!charList.classes.empty()) {
                        const int cIdx = std::clamp(selectedClassIdx, 0, static_cast<int>(charList.classes.size()) - 1);
                        const std::string& desc = charList.classes[static_cast<std::size_t>(cIdx)].description;
                        if (!desc.empty()) {
                            const std::string shownDesc = desc.size() > 54 ? (clipChars(desc, 51) + "...") : desc;
                            SDL_SetRenderDrawColor(renderer, 185, 206, 235, 255);
                            drawScaledDebugText(renderer, rightRect.x + 16.0f, rightRect.y + 76.0f + kCreateRows * createRowH - 4.0f, 1.0f, shownDesc);
                        }
                    }
                    SDL_SetRenderDrawColor(renderer, 130, 145, 170, 255);
                    drawScaledDebugText(renderer, rightRect.x + 16.0f, rightRect.y + 76.0f + kCreateRows * createRowH + 14.0f, 1.0f,
                        charList.characters.empty() ? tr("Enter: create") : tr("Enter: create   Esc: back"));
                }

                drawPanel(renderer, createBtnRect, 48, 120, 80, 245);
                SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                drawScaledDebugText(renderer, createBtnRect.x + 20.0f, createBtnRect.y + 17.0f, 1.0f, tr("Create Character"));
                if (appearanceCatalog.has_value()) {
                    drawPanel(renderer, randomizeBtnRect, 45, 64, 96, 245);
                    SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                    drawScaledDebugText(renderer, randomizeBtnRect.x + 34.0f, randomizeBtnRect.y + 17.0f, 1.0f, tr("Randomize"));
                }
            } else {
                SDL_SetRenderDrawColor(renderer, 200, 215, 235, 255);
                drawScaledDebugText(renderer, rightRect.x + 16.0f, rightRect.y + 16.0f, 1.0f, tr("Up/Down: Select   Enter: Play"));
                drawScaledDebugText(renderer, rightRect.x + 16.0f, rightRect.y + 36.0f, 1.0f, tr("N: Create Character   Esc: Quit"));
            }

            // The selected character stands at the bottom of the info panel, under its class blurb: as large as fits
            // (half steps from 1.5x to 3x so pixels stay even).
            auto selectPreviewRect = [&](float cellW, float cellH) {
                const float room = rightRect.h - 172.0f;
                const float scale = std::clamp(std::floor(room / cellH * 2.0f) * 0.5f, 1.5f, 3.0f);
                const float w = cellW * scale, h = cellH * scale;
                return SDL_FRect{rightRect.x + (rightRect.w - w) * 0.5f, rightRect.y + rightRect.h - h - 10.0f, w, h};
            };
            const std::vector<protocol::PaperdollLayer>* previewLayers = &localBaseLayers;
            int previewSpriteFallback = 0;
            int previewBodySprite = 0;
            std::string previewSlotTag = "draft";
            if (!creatingChar && !charList.characters.empty()) {
                const int sIdx = std::clamp(selectedCharIdx, 0, static_cast<int>(charList.characters.size()) - 1);
                const auto& selSlot = charList.characters[static_cast<std::size_t>(sIdx)];
                SDL_SetRenderDrawColor(renderer, 235, 240, 255, 255);
                drawScaledDebugText(renderer, rightRect.x + 16.0f, rightRect.y + 68.0f, 1.0f, selSlot.name);
                SDL_SetRenderDrawColor(renderer, 175, 195, 225, 255);
                drawScaledDebugText(renderer, rightRect.x + 16.0f, rightRect.y + 88.0f, 1.0f, trf("Lv.{selSlot} {className}", {{"selSlot", std::to_string(selSlot.level)}, {"className", selSlot.className}}));
                if (auto cit = cachedCharLayers.find(selSlot.id); cit != cachedCharLayers.end() && !cit->second.empty()) {
                    previewLayers = &cit->second;
                    previewBodySprite = selSlot.spriteId;
                    previewSlotTag = "cached:" + selSlot.id + ":" + std::to_string(selSlot.spriteId);
                } else if (selSlot.spriteId > 0 && assets->getSpriteSheet(selSlot.spriteId) != nullptr) {
                    previewSpriteFallback = selSlot.spriteId;
                    previewSlotTag = "sprite:" + selSlot.id + ":" + std::to_string(selSlot.spriteId);
                }
                // The class blurb under the name, wrapped to the panel, so picking a character says what it plays like.
                for (const auto& cs : charList.classes) {
                    if (cs.id != selSlot.classId || cs.description.empty()) continue;
                    SDL_SetRenderDrawColor(renderer, 150, 170, 200, 255);
                    const float wrapW = rightRect.w - 32.0f;
                    std::istringstream words(cs.description);
                    std::string word, line;
                    float ly = rightRect.y + 110.0f;
                    int lines = 0;
                    while (words >> word && lines < 3) {
                        if (!line.empty() && measureUiText(line + " " + word) > wrapW) {
                            drawScaledDebugText(renderer, rightRect.x + 16.0f, ly, 1.0f, line);
                            ly += 16.0f;
                            ++lines;
                            line.clear();
                        }
                        line += (line.empty() ? "" : " ") + word;
                    }
                    if (!line.empty() && lines < 3) drawScaledDebugText(renderer, rightRect.x + 16.0f, ly, 1.0f, line);
                    break;
                }
            } else if (creatingChar && localBaseLayers.empty() && !charList.classes.empty()) {
                // No appearance options (the game gives each class its own body): show the chosen class's sprite.
                const auto& cs = charList.classes[static_cast<std::size_t>(
                    std::clamp(selectedClassIdx, 0, static_cast<int>(charList.classes.size()) - 1))];
                if (cs.spriteId > 0 && assets->getSpriteSheet(cs.spriteId) != nullptr) {
                    previewSpriteFallback = cs.spriteId;
                    previewSlotTag = "class:" + std::to_string(cs.id) + ":" + std::to_string(cs.spriteId);
                }
            }

            if (previewSpriteFallback > 0) {
                if (!previewTex || previewKey != previewSlotTag) {
                    clearPreview();
                    previewKey = previewSlotTag;
                    if (const auto* sheet = assets->getSpriteSheet(previewSpriteFallback)) {
                        const int cw = std::min(game.sprites.cellWidth, sheet->width);
                        const int ch = std::min(game.sprites.cellHeight, sheet->height);
                        const auto frame = sheet->crop(0, 0, cw, ch);
                        previewTex = assets->createNearestTexture(frame);
                    }
                }
                if (previewTex) {
                    const float pw = static_cast<float>(game.sprites.cellWidth) * 2.0f;
                    const float ph = static_cast<float>(game.sprites.cellHeight) * 2.0f;
                    SDL_FRect dst = creatingChar ? createPreviewRect(pw * 0.5f, ph * 0.5f) : selectPreviewRect(pw * 0.5f, ph * 0.5f);
                    SDL_RenderTexture(renderer, previewTex, nullptr, &dst);
                }
            } else if (!previewLayers->empty()) {
                std::ostringstream keySs;
                keySs << previewSlotTag << '|';
                for (const auto& l : *previewLayers) {
                    keySs << static_cast<int>(l.slot) << ':' << l.spriteId << ':' << (l.tintHex ? *l.tintHex : "") << ';';
                }
                if (!previewTex || previewKey != keySs.str()) {
                    clearPreview();
                    previewKey = keySs.str();
                    const auto composed = render::PaperdollComposer::resolveCharacterLayers(
                        *previewLayers, {}, protocol::Direction::DOWN
                    );
                    const auto frame = render::PaperdollComposer::composeCell(
                        composed, protocol::Direction::DOWN, game.sprites.cellWidth, game.sprites.cellHeight, 0, 0,
                        [this, previewBodySprite](int id) { return assets->getPaperdollSheet(id, previewBodySprite); },
                        previewBodySprite > 0 ? assets->getSpriteSheet(previewBodySprite) : nullptr
                    );
                    previewTex = assets->createNearestTexture(frame);
                }
                if (previewTex) {
                    const float pw = static_cast<float>(game.sprites.cellWidth) * 2.0f;
                    const float ph = static_cast<float>(game.sprites.cellHeight) * 2.0f;
                    SDL_FRect dst = creatingChar ? createPreviewRect(pw * 0.5f, ph * 0.5f) : selectPreviewRect(pw * 0.5f, ph * 0.5f);
                    SDL_RenderTexture(renderer, previewTex, nullptr, &dst);
                }
            }
        } else {
            auto bubbleFor = [&](const std::string& id) -> std::string {
                auto it = worldState.speechBubbles.find(id);
                if (it == worldState.speechBubbles.end()) return {};
                if (nowMs >= it->second.expiresMs) return {};
                return it->second.text;
            };

            std::vector<render::RenderEntity> entities;
            if (online && !worldState.localCharacterId.empty()) {
                for (const auto& [id, pe] : worldState.players) {
                    const bool isLocal = (id == worldState.localCharacterId);
                    float castProg = -1.0f;
                    if (pe.castingSpellId > 0 && pe.castTotalTicks > 0) {
                        castProg = std::clamp(1.0f - static_cast<float>(pe.castRemainingTicks) / static_cast<float>(pe.castTotalTicks), 0.0f, 1.0f);
                    }
                    entities.push_back(render::RenderEntity{
                        id,
                        pe.name,
                        pe.spriteId,
                        isLocal ? localTileX : pe.visX,
                        isLocal ? localTileY : pe.visY,
                        isLocal ? localDir : pe.direction,
                        isLocal ? localMoving : pe.moving,
                        isLocal ? (nowMs < attackUntilMs) : false,
                        pe.hp,
                        pe.maxHp,
                        pe.paperdollLayers.empty() && isLocal ? localBaseLayers : pe.paperdollLayers,
                        bubbleFor(id),
                        isLocal ? (pe.isGhost || worldState.localIsGhost) : pe.isGhost,
                        castProg,
                        isLocal ? attackStartMs : 0ULL,
                        isLocal ? (nowMs < pickupUntilMs) : false,
                        isLocal ? pickupStartMs : 0ULL,
                        pe.hitFlashSec
                    });
                    bool inParty = false;
                    if (worldState.party.has_value()) {
                        const auto& mem = worldState.party->memberCharacterIds;
                        inParty = std::find(mem.begin(), mem.end(), id) != mem.end();
                    }
                    entities.back().nameKind = isLocal ? render::NameKind::SELF : inParty ? render::NameKind::PARTY : render::NameKind::OTHER_PLAYER;
                    entities.back().hitRecoilX = pe.hitRecoilX;
                    entities.back().hitRecoilY = pe.hitRecoilY;
                    entities.back().zLevel = pe.zLevel;
                }
                const ui::HudButtonDef* rewriteBtn = nullptr;
                for (const auto& hb : game.hud.buttons) {
                    if (hb.action == "command:/rewrite") {
                        rewriteBtn = &hb;
                        break;
                    }
                }
                std::unordered_set<std::string> nextLiveCorrupted;
                for (const auto& [nid, ne] : worldState.npcs) {
                    const std::string resolvedName = resolveNpcName(ne.name, ne.npcId);
                    // Matched on the name as the game wrote it, not as translated.
                    std::string sourceName = ne.name;
                    if (sourceName.empty()) {
                        if (auto rit = contentCatalog.npcs.find(ne.npcId); rit != contentCatalog.npcs.end()) sourceName = rit->second.name;
                    }
                    const bool isCorr = (rewriteBtn != nullptr) && (sourceName.rfind("Corrupted ", 0) == 0);
                    if (!ne.alive) {
                        if (isCorr && liveCorruptedIds.count(nid) > 0) {
                            const float dx = ne.visX - localTileX;
                            const float dy = ne.visY - localTileY;
                            if (dx * dx + dy * dy <= 30.25f) {
                                glitchBurstStartMs = nowMs;
                            }
                        }
                        continue;
                    }
                    if (isCorr) nextLiveCorrupted.insert(nid);
                    std::string qm;
                    if (auto qit = worldState.npcQuestMarkers.find(ne.npcId); qit != worldState.npcQuestMarkers.end()) {
                        qm = qit->second;
                    }
                    entities.push_back(render::RenderEntity{
                        nid, resolvedName, resolveNpcSprite(ne.spriteId, ne.npcId),
                        ne.visX, ne.visY, ne.direction, ne.moving, (nowMs < ne.attackUntilMs), ne.hp, ne.maxHp, {}, bubbleFor(nid),
                        false, -1.0f, ne.attackStartMs, false, 0ULL, ne.hitFlashSec, std::move(qm), npcNameKind(ne)
                    });
                    entities.back().aura = npcAura(ne.npcId);
                    entities.back().corrupted = isCorr;
                    entities.back().hitRecoilX = ne.hitRecoilX;
                    entities.back().hitRecoilY = ne.hitRecoilY;
                }
                liveCorruptedIds = std::move(nextLiveCorrupted);
                for (const auto& sm : worldState.seamMaps) {
                    auto oit = worldState.neighborOffsets.find(sm.mapId);
                    if (oit == worldState.neighborOffsets.end()) continue;
                    const float odx = static_cast<float>(oit->second.dx);
                    const float ody = static_cast<float>(oit->second.dy);
                    for (const auto& sp : sm.players) {
                        const auto mit = worldState.seamMotion.find("p:" + sp.characterId);
                        const float px = (mit != worldState.seamMotion.end() ? mit->second.visX : (sp.position.subPixel ? sp.position.pixelX / 32.0f : static_cast<float>(sp.position.tileX))) + odx;
                        const float py = (mit != worldState.seamMotion.end() ? mit->second.visY : (sp.position.subPixel ? sp.position.pixelY / 32.0f : static_cast<float>(sp.position.tileY))) + ody;
                        const bool mv = (mit != worldState.seamMotion.end() && mit->second.moving);
                        entities.push_back(render::RenderEntity{
                            sp.characterId, sp.name, sp.spriteId, px, py, sp.position.direction, mv, false, sp.hp, sp.maxHp, sp.paperdollLayers, {}, sp.isGhost
                        });
                        entities.back().zLevel = sp.position.zLevel;
                    }
                    for (const auto& sn : sm.npcs) {
                        if (!sn.alive) continue;
                        const auto mit = worldState.seamMotion.find("n:" + sn.instanceId);
                        const float nx = (mit != worldState.seamMotion.end() ? mit->second.visX : (sn.subPixel ? sn.pixelX / 32.0f : static_cast<float>(sn.tileX))) + odx;
                        const float ny = (mit != worldState.seamMotion.end() ? mit->second.visY : (sn.subPixel ? sn.pixelY / 32.0f : static_cast<float>(sn.tileY))) + ody;
                        const bool mv = (mit != worldState.seamMotion.end() && mit->second.moving);
                        std::string qm;
                        if (auto qit = worldState.npcQuestMarkers.find(sn.npcId); qit != worldState.npcQuestMarkers.end()) {
                            qm = qit->second;
                        }
                        state::NpcEntity kindOf;
                        kindOf.npcId = sn.npcId;
                        kindOf.maxHp = sn.maxHp;
                        kindOf.ownerId = sn.ownerId;
                        entities.push_back(render::RenderEntity{
                            sn.instanceId, resolveNpcName(sn.name, sn.npcId), resolveNpcSprite(sn.spriteId, sn.npcId),
                            nx, ny, sn.direction, mv, false, sn.hp, sn.maxHp, {}, {},
                            false, -1.0f, 0ULL, false, 0ULL, 0.0f, std::move(qm), npcNameKind(kindOf)
                        });
                        entities.back().aura = npcAura(sn.npcId);
                    }
                }
            } else {
                entities.push_back(render::RenderEntity{
                    "local", "OfflineHero", 1, localTileX, localTileY, localDir, localMoving, (nowMs < attackUntilMs), 100, 100, localBaseLayers, {}, false, -1.0f, attackStartMs, (nowMs < pickupUntilMs), pickupStartMs
                });
            }

            if (touchControlsVisible && online) {
                // Phones show fewer names: yourself, your target, your party and companions, quest givers, people within
                // 5 tiles and monsters within 3 (the rest are told apart by their colour; tap one to see its name).
                for (auto& e : entities) {
                    if (e.name.empty() || e.id == worldState.localCharacterId || e.id == selectedTargetId || !e.questMarker.empty()) continue;
                    if (e.nameKind == render::NameKind::PARTY || e.nameKind == render::NameKind::SELF) continue;
                    const float reach = e.nameKind == render::NameKind::HOSTILE ? 3.0f : 5.0f;
                    if (std::hypot(e.tileX - localTileX, e.tileY - localTileY) > reach) e.name.clear();
                }
            }

            std::vector<render::NeighborMapDraw> nbDraws;
            for (const auto& [nbId, off] : worldState.neighborOffsets) {
                if (nbId <= 0 || nbId == map.id) continue;
                const auto* neighbor = mapCache.find(nbId);
                if (neighbor && neighbor->width > 0) {
                    nbDraws.push_back(render::NeighborMapDraw{neighbor, off.dx, off.dy});
                }
            }

            std::unordered_map<std::string, protocol::MapResourceState> renderResources = worldState.resources;
            for (const auto& sm : worldState.seamMaps) {
                auto oit = worldState.neighborOffsets.find(sm.mapId);
                if (oit == worldState.neighborOffsets.end()) continue;
                for (const auto& sr : sm.resources) {
                    protocol::MapResourceState shifted = sr;
                    shifted.tileX += oit->second.dx;
                    shifted.tileY += oit->second.dy;
                    renderResources["s:" + std::to_string(sm.mapId) + ":" + std::to_string(sr.tileX) + "," + std::to_string(sr.tileY)] = std::move(shifted);
                }
            }

            const float density = SDL_GetWindowDisplayScale(window);
            const float zoomScale = core::WorldZoom::resolveScale(zoomSetting, sw, sh, density, map.width, map.height, map.tileSize);
            int localZLevel = 0;
            if (online) {
                if (const auto pit = worldState.players.find(worldState.localCharacterId); pit != worldState.players.end()) {
                    localZLevel = pit->second.zLevel;
                }
            }
            render::RenderWorldExtras extras{
                &worldState.groundItems,
                &worldState.projectiles,
                &worldState.floatingTexts,
                &worldState.particles,
                &worldState.bossTelegraphs,
                &worldState.skillEffects,
                &worldState.healthOrbs,
                &renderResources,
                &worldState.activeAnimations,
                &animationCatalog,
                &worldState.worldObjects,
                &worldState.questGuides,
                selectedTargetId,
                uiFont.get(),
                &nbDraws,
                &itemCatalog,
                true,
                localTileX,
                localTileY,
                localZLevel
            };
            float shakeOffX = 0.0f, shakeOffY = 0.0f;
            if (screenShakeEnabled && shakeIntensity > 0.05f) {
                const float tS = static_cast<float>(nowMs) * 0.055f;
                shakeOffX = (std::sin(tS * 1.7f) * shakeIntensity) / 32.0f;
                shakeOffY = (std::cos(tS * 2.3f) * shakeIntensity) / 32.0f;
            }
            const bool isFitOverview = (zoomSetting == core::WorldZoom::FIT);
            extras.tilt = isFitOverview ? 0.0f : (cameraTilt == 0 ? 0.0f : cameraTiltCurrent);
            extras.cameraYawRad = isFitOverview ? 0.0f : (cameraTilt == 0 ? 0.0f : cameraYawRad);
            extras.lowQuality = touchSeen;
            extras.nameRangeTiles = game.nameRangeTiles;
            extras.colorblindPalette = colorblindPalette;
            extras.highContrast = highContrast;
            extras.reducedMotion = reducedMotion;
            extras.objectSprites = &objectSprites;
            extras.worldTick = serverTickEstimate.at(nowMs);
            std::unordered_set<int> safeZoneMapIds;
            for (const auto& [mid, md] : mapCache.all()) {
                if (md.moral == "SAFE_ZONE") safeZoneMapIds.insert(mid);
            }
            extras.safeZoneMapIds = &safeZoneMapIds;
            if (game.hasFarming && !onCombatMap() && !editorMode && map.width > 0 && map.height > 0 &&
                (game.tillableMapIds.empty() ||
                 std::find(game.tillableMapIds.begin(), game.tillableMapIds.end(), worldState.activeMapId) != game.tillableMapIds.end())) {
                int fdx = 0, fdy = 0;
                switch (localDir) {
                    case protocol::Direction::UP: fdy = -1; break;
                    case protocol::Direction::DOWN: fdy = 1; break;
                    case protocol::Direction::LEFT: fdx = -1; break;
                    case protocol::Direction::RIGHT: fdx = 1; break;
                    case protocol::Direction::UP_LEFT: fdx = -1; fdy = -1; break;
                    case protocol::Direction::UP_RIGHT: fdx = 1; fdy = -1; break;
                    case protocol::Direction::DOWN_LEFT: fdx = -1; fdy = 1; break;
                    case protocol::Direction::DOWN_RIGHT: fdx = 1; fdy = 1; break;
                }
                const int ftx = static_cast<int>(std::round(localTileX)) + fdx;
                const int fty = static_cast<int>(std::round(localTileY)) + fdy;
                if (ftx >= 0 && fty >= 0 && ftx < map.width && fty < map.height) {
                    int tone = 0; // green = tillable / plantable
                    if (const auto* cell = map.cellAt(ftx, fty); cell && cell->isBlockedAtZ(0)) {
                        tone = 3; // coral = blocked
                    } else {
                        for (const auto& [_, wo] : worldState.worldObjects) {
                            if (wo.tileX != ftx || wo.tileY != fty) continue;
                            const auto look = objectSprites.lookOf(wo, extras.worldTick);
                            if (look.ready) { tone = 2; break; } // gold = ready to harvest / collect
                            if (wo.kind == "soil") {
                                if (wo.data.count("crop") && !look.watered) tone = 1; // blue = needs water
                                else tone = 0;
                            } else {
                                tone = 2; // gold = interactive object
                            }
                            break;
                        }
                    }
                    extras.showTileCursor = true;
                    extras.cursorTileX = ftx;
                    extras.cursorTileY = fty;
                    extras.cursorTone = tone;
                }
            }
            for (const auto& hb : game.hud.buttons) {
                if (hb.action == "command:/rewrite") {
                    std::string lbl = hb.label;
                    for (char& ch : lbl) {
                        if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
                    }
                    if (!hb.key.empty() && !touchControlsVisible && !extras.lowQuality) {
                        extras.rewriteCallout = "[" + hb.key + "] " + lbl;
                    } else {
                        extras.rewriteCallout = lbl;
                    }
                    break;
                }
            }
            const float renderCamX = isFitOverview ? (map.width * 0.5f) : (camTileX + shakeOffX);
            const float renderCamY = isFitOverview ? (map.height * 0.5f) : (camTileY + shakeOffY);
            mapRenderer->render(renderer, map, game.sprites, renderCamX, renderCamY, entities, sw, sh, zoomScale, nowMs, sceneDaylight(nowMs), extras);
            if (mapTransitionStartMs != 0) {
                const int style = render::mapTransitionFrom(game.mapTransition);
                const float elapsed = static_cast<float>(nowMs - mapTransitionStartMs);
                if (elapsed >= render::mapTransitionDurationMs(style)) {
                    mapTransitionStartMs = 0;
                } else {
                    std::uint8_t tr = 60, tg = 170, tb = 230;
                    if (!map.motesStyle.empty() && !map.motesColorHex.empty()) {
                        const auto ms = render::moteStyleFrom(map.motesStyle, map.motesColorHex, 0.5f);
                        tr = ms.r; tg = ms.g; tb = ms.b;
                    } else if (map.grade && !map.gradeKeyHex.empty()) {
                        const auto ms = render::moteStyleFrom("data", map.gradeKeyHex, 0.5f);
                        tr = ms.r; tg = ms.g; tb = ms.b;
                    }
                    render::drawMapTransition(renderer, style, elapsed, static_cast<float>(sw), static_cast<float>(sh), tr, tg, tb);
                }
            }

            // Live Map Editor Viewport Overlays (grid, blocked tiles, brush footprint)
            if (editorMode && map.width > 0 && map.height > 0) {
                const float scale = zoomScale;
                const float ts = static_cast<float>(std::max(1, map.tileSize));
                const float vw = static_cast<float>(sw) / scale;
                const float vh = static_cast<float>(sh) / scale;
                const float padX = vw * 0.30f, padY = vh * 0.30f;
                const float minCx = -padX, maxCx = map.width * ts - vw + padX;
                const float minCy = -padY, maxCy = map.height * ts - vh + padY;
                const float camX = (minCx >= maxCx) ? (map.width * ts - vw) * 0.5f : std::clamp((camTileX + 0.5f) * ts - vw * 0.5f, minCx, maxCx);
                const float camY = (minCy >= maxCy) ? (map.height * ts - vh) * 0.5f : std::clamp((camTileY + 0.5f) * ts - vh * 0.5f, minCy, maxCy);
                const int vx0 = std::max(0, static_cast<int>(std::floor(camX / ts)));
                const int vx1 = std::min(map.width - 1, static_cast<int>(std::ceil((camX + vw) / ts)));
                const int vy0 = std::max(0, static_cast<int>(std::floor(camY / ts)));
                const int vy1 = std::min(map.height - 1, static_cast<int>(std::ceil((camY + vh) / ts)));
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                if (mapEditor.showGrid) {
                    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 36);
                    for (int gx = vx0; gx <= vx1 + 1; ++gx) {
                        const float sx = std::round((static_cast<float>(gx) * ts - camX) * scale);
                        SDL_RenderLine(renderer, sx, 0.0f, sx, static_cast<float>(sh));
                    }
                    for (int gy = vy0; gy <= vy1 + 1; ++gy) {
                        const float sy = std::round((static_cast<float>(gy) * ts - camY) * scale);
                        SDL_RenderLine(renderer, 0.0f, sy, static_cast<float>(sw), sy);
                    }
                }
                if (mapEditor.showBlocks || mapEditor.tool == editor::MapEditorTool::BLOCK_ATTR) {
                    SDL_SetRenderDrawColor(renderer, 235, 58, 58, 115);
                    for (int by = vy0; by <= vy1; ++by) {
                        for (int bx = vx0; bx <= vx1; ++bx) {
                            if (map.isBlocked(bx, by)) {
                                SDL_FRect br{
                                    std::round((static_cast<float>(bx) * ts - camX) * scale),
                                    std::round((static_cast<float>(by) * ts - camY) * scale),
                                    ts * scale, ts * scale
                                };
                                SDL_RenderFillRect(renderer, &br);
                            }
                        }
                    }
                }
                if (editorHoverTileX >= 0 && editorHoverTileY >= 0 &&
                    editorHoverTileX < map.width && editorHoverTileY < map.height) {
                    const int fw = (mapEditor.tool == editor::MapEditorTool::BRUSH) ? mapEditor.brushWidth : 1;
                    const int fh = (mapEditor.tool == editor::MapEditorTool::BRUSH) ? mapEditor.brushHeight : 1;
                    SDL_FRect hr{
                        std::round((static_cast<float>(editorHoverTileX) * ts - camX) * scale),
                        std::round((static_cast<float>(editorHoverTileY) * ts - camY) * scale),
                        static_cast<float>(fw) * ts * scale,
                        static_cast<float>(fh) * ts * scale
                    };
                    SDL_SetRenderDrawColor(renderer, 255, 218, 92, 235);
                    SDL_RenderRect(renderer, &hr);
                }
                // Event markers on current map
                for (const auto& [eid, ev] : contentCatalog.events) {
                    if (ev.value("mapId", 0) != map.id) continue;
                    const int ex = ev.value("tileX", -1);
                    const int ey = ev.value("tileY", -1);
                    if (ex < vx0 || ex > vx1 || ey < vy0 || ey > vy1) continue;
                    const bool isSel = eventEditor.hasDraft() && !eventEditor.isCommonEvent() && eventEditor.draftId() == eid;
                    SDL_FRect er{
                        std::round((static_cast<float>(ex) * ts - camX) * scale) + 2.0f,
                        std::round((static_cast<float>(ey) * ts - camY) * scale) + 2.0f,
                        ts * scale - 4.0f,
                        ts * scale - 4.0f
                    };
                    SDL_SetRenderDrawColor(renderer, isSel ? 255 : 230, isSel ? 225 : 175, isSel ? 80 : 50, isSel ? 120 : 72);
                    SDL_RenderFillRect(renderer, &er);
                    SDL_SetRenderDrawColor(renderer, 255, 225, 110, 235);
                    SDL_RenderRect(renderer, &er);
                    drawScaledDebugText(renderer, er.x + 3.0f, er.y + 2.0f, 1.0f, "E" + std::to_string(eid));
                }
                // Warp markers on current map
                if (mapEditor.showWarps || mapEditor.tool == editor::MapEditorTool::WARP) {
                    for (int wy = vy0; wy <= vy1; ++wy) {
                        for (int wx = vx0; wx <= vx1; ++wx) {
                            const auto* cell = map.cellAt(wx, wy);
                            if (!cell || !cell->isWarp) continue;
                            int targetMapId = 0;
                            for (const auto& a : cell->attributes) {
                                if (a.is_object() && a.value("_type", "") == "warp") {
                                    targetMapId = a.value("targetMapId", 0);
                                    break;
                                }
                            }
                            SDL_FRect wr{
                                std::round((static_cast<float>(wx) * ts - camX) * scale) + 2.0f,
                                std::round((static_cast<float>(wy) * ts - camY) * scale) + 2.0f,
                                ts * scale - 4.0f,
                                ts * scale - 4.0f
                            };
                            SDL_SetRenderDrawColor(renderer, 56, 189, 248, 72);
                            SDL_RenderFillRect(renderer, &wr);
                            SDL_SetRenderDrawColor(renderer, 56, 189, 248, 225);
                            SDL_RenderRect(renderer, &wr);
                            drawScaledDebugText(renderer, wr.x + 3.0f, wr.y + 2.0f, 1.0f, "W" + std::to_string(targetMapId));
                        }
                    }
                }
                // NPC spawn markers on current map
                if ((mapEditor.showSpawns || mapEditor.tool == editor::MapEditorTool::NPC_SPAWN) &&
                    map.extraFields.is_object() && map.extraFields.contains("npcSpawns") && map.extraFields["npcSpawns"].is_array()) {
                    for (const auto& sp : map.extraFields["npcSpawns"]) {
                        if (!sp.is_object()) continue;
                        const int sx = sp.value("x", -1);
                        const int sy = sp.value("y", -1);
                        const int nid = sp.value("npcId", 0);
                        if (sx < vx0 || sx > vx1 || sy < vy0 || sy > vy1) continue;
                        SDL_FRect nr{
                            std::round((static_cast<float>(sx) * ts - camX) * scale) + 3.0f,
                            std::round((static_cast<float>(sy) * ts - camY) * scale) + 3.0f,
                            ts * scale - 6.0f,
                            ts * scale - 6.0f
                        };
                        SDL_SetRenderDrawColor(renderer, 74, 222, 128, 72);
                        SDL_RenderFillRect(renderer, &nr);
                        SDL_SetRenderDrawColor(renderer, 74, 222, 128, 225);
                        SDL_RenderRect(renderer, &nr);
                        drawScaledDebugText(renderer, nr.x + 3.0f, nr.y + 2.0f, 1.0f, "N" + std::to_string(nid));
                    }
                }
            }

            {
                const auto desiredSkin = game.uiSkin == "terminal"
                    ? render::ui::SkinMode::Terminal
                    : (game.uiSkin == "cozy" ? render::ui::SkinMode::Cozy : render::ui::SkinMode::Classic);
                if (render::ui::skinMode() != desiredSkin) {
                    render::ui::setSkinMode(desiredSkin);
                    clearMinimap();
                }
            }

            // Top-left RPG Unit Frame (Player Portrait, Name, Level, Vitals, XP, Currency, Stat Pts)
            const auto* lp = worldState.localPlayer();
            if (lp && !lp->paperdollLayers.empty() && !worldState.localCharacterId.empty()) {
                cachedCharLayers[worldState.localCharacterId] = lp->paperdollLayers;
#ifdef __EMSCRIPTEN__
                nlohmann::json arr = nlohmann::json::array();
                for (const auto& l : lp->paperdollLayers) {
                    if (l.slot == protocol::PaperdollSlot::TOOL) continue;
                    nlohmann::json jl = {{"slot", static_cast<int>(l.slot)}, {"spriteId", l.spriteId}};
                    if (l.tintHex.has_value()) jl["tintHex"] = *l.tintHex;
                    arr.push_back(std::move(jl));
                }
                const std::string dump = arr.dump();
                if (cachedCharLayerJson[worldState.localCharacterId] != dump) {
                    cachedCharLayerJson[worldState.localCharacterId] = dump;
                    EM_ASM({
                        try {
                            localStorage.setItem('morgana_char_layers_' + UTF8ToString($0), UTF8ToString($1));
                        } catch (e) {}
                    }, worldState.localCharacterId.c_str(), dump.c_str());
                }
#endif
            }
            const std::string heroName = (lp && !lp->name.empty()) ? lp->name : (online ? username : "OfflineHero");
            const int lvl = online ? worldState.localLevel : 1;
            const long long xp = online ? worldState.localXp : 0;
            const int curMoney = (online && currencyItemId > 0) ? worldState.countItem(currencyItemId) : 0;
            const int vitalCount = game.vitals.empty() ? 2 : std::min(4, static_cast<int>(game.vitals.size()));
            // Unit frame: portrait with level badge | name + currency, HP, MP, then the other vitals as a pair of
            // half bars | a full-width EXP bar under it all | a footer for stat points and desktop key hints.
            const bool compactFrame = touchControlsVisible;
            const float frameW = compactFrame ? 236.0f : 268.0f;
            const bool showFooter = (worldState.unspentStatPoints > 0) || !compactFrame;
            // Phones get a thin status strip (name, level, HP and SP bars) instead of the portrait frame; experience and
            // stat points live in the Character window there (kPhoneStripW x kPhoneStripH, tapping it opens that window).
            const bool phoneStrip = touchControlsVisible;
            // `hud.hide: ["status"]`: the game draws its own (no unit frame, no phone strip, and nothing makes room for one).
            const bool statusHidden = game.hud.hides("status");
            float unitFrameH = statusHidden ? 0.0f : (phoneStrip ? kPhoneStripH : (showFooter ? 104.0f : 87.0f));

            const float barX = 16.0f + 52.0f + 10.0f; // right of the 52 px portrait at x 16
            const float barW = 10.0f + frameW - 8.0f - barX;
            questCardRect = SDL_FRect{0.0f, 0.0f, 0.0f, 0.0f};
            targetFrameRect = SDL_FRect{0.0f, 0.0f, 0.0f, 0.0f};
            phoneStripHitRect = SDL_FRect{0.0f, 0.0f, 0.0f, 0.0f};
            ghostReturnBtnRect = SDL_FRect{0.0f, 0.0f, 0.0f, 0.0f};
            partyCardHits.clear();
            if (statusHidden) {
                // Nothing: the game's own HUD shows what it wants.
            } else if (!phoneStrip) {
            const SDL_FRect unitRect{10.0f, 10.0f, frameW, unitFrameH};
            phoneStripHitRect = unitRect;
            drawPanel(renderer, unitRect, 12, 16, 26, 205);

            // Player Portrait Icon (click opens Character window)
            const SDL_FRect portraitR{16.0f, 16.0f, 52.0f, 52.0f};
            drawPanel(renderer, portraitR, 20, 28, 44, 240);
            const auto& portraitLayers = (lp && !lp->paperdollLayers.empty()) ? lp->paperdollLayers : localBaseLayers;
            if (!portraitLayers.empty()) {
                std::ostringstream keySs;
                keySs << "body:" << (lp ? lp->spriteId : 0) << '|';
                for (const auto& l : portraitLayers) {
                    keySs << static_cast<int>(l.slot) << ':' << l.spriteId << ':' << (l.tintHex ? *l.tintHex : "") << ';';
                }
                if (!previewTex || previewKey != keySs.str()) {
                    clearPreview();
                    previewKey = keySs.str();
                    const auto composed = render::PaperdollComposer::resolveCharacterLayers(
                        portraitLayers, {}, protocol::Direction::DOWN
                    );
                    const auto frame = render::PaperdollComposer::composeCell(
                        composed, protocol::Direction::DOWN, game.sprites.cellWidth, game.sprites.cellHeight, 0, 0,
                        [this, lp](int id) { return assets->getPaperdollSheet(id, lp ? lp->spriteId : 0); },
                        lp ? assets->getSpriteSheet(lp->spriteId) : nullptr
                    );
                    previewTex = assets->createNearestTexture(frame);
                }
                if (previewTex) {
                    const SDL_FRect src{8.0f, 0.0f, 48.0f, 48.0f};
                    const SDL_FRect dst{portraitR.x + 2.0f, portraitR.y + 2.0f, portraitR.w - 4.0f, portraitR.h - 4.0f};
                    SDL_RenderTexture(renderer, previewTex, &src, &dst);
                }
            } else if (lp && lp->spriteId > 0 && assets) {
                const std::string key = "sprite:" + std::to_string(lp->spriteId);
                if (!previewTex || previewKey != key) {
                    clearPreview();
                    previewKey = key;
                    if (const auto* sheet = assets->getSpriteSheet(lp->spriteId)) {
                        const int cw = std::clamp(game.sprites.cellWidth, 16, sheet->width);
                        const int ch = std::clamp(game.sprites.cellHeight, 16, sheet->height);
                        render::RgbaBuffer cell(cw, ch);
                        for (int y = 0; y < ch; ++y) {
                            for (int x = 0; x < cw; ++x) {
                                cell.pixels[static_cast<std::size_t>(y * cw + x)] =
                                    sheet->pixels[static_cast<std::size_t>(y * sheet->width + x)];
                            }
                        }
                        previewTex = assets->createNearestTexture(cell);
                    }
                }
                if (previewTex) {
                    const float cw = static_cast<float>(std::max(16, game.sprites.cellWidth));
                    const float ch = static_cast<float>(std::max(16, game.sprites.cellHeight));
                    const SDL_FRect src{cw * 0.16f, ch * 0.04f, cw * 0.68f, ch * 0.56f};
                    const SDL_FRect dst{portraitR.x + 2.0f, portraitR.y + 2.0f, portraitR.w - 4.0f, portraitR.h - 4.0f};
                    SDL_RenderTexture(renderer, previewTex, &src, &dst);
                }
            }
            render::ui::drawPortraitFrame(renderer, portraitR);

            // Level badge on the portrait's lower-right corner
            {
                const std::string lvTxt = std::to_string(lvl);
                const float lvW = std::max(22.0f, measureUiText(lvTxt) + 10.0f);
                const SDL_FRect lvR{portraitR.x + portraitR.w - lvW + 5.0f, portraitR.y + portraitR.h - 11.0f, lvW, 16.0f};
                render::ui::drawFantasyPanel(renderer, lvR, 72, 46, 14, 248, false);
                SDL_SetRenderDrawColor(renderer, 255, 226, 140, 255);
                drawScaledDebugText(renderer, lvR.x + (lvR.w - measureUiText(lvTxt)) * 0.5f, lvR.y + 4.0f, 1.0f, lvTxt);
            }

            {
                const std::string moneyTxt = (online && currencyItemId > 0) ? std::to_string(curMoney) + "g" : "";
                std::string nameTxt = heroName + (worldState.localIsGhost ? tr(" [GHOST]") : "");
                const std::size_t maxNameChars = static_cast<std::size_t>(std::max(4.0f, (barW - (moneyTxt.empty() ? 0.0f : measureUiText(moneyTxt) + 8.0f)) / 8.0f));
                if (nameTxt.size() > maxNameChars) nameTxt = nameTxt.substr(0, maxNameChars - 2) + "..";
                SDL_SetRenderDrawColor(renderer, worldState.localIsGhost ? 175 : 248, worldState.localIsGhost ? 200 : 236, worldState.localIsGhost ? 255 : 200, 255);
                drawScaledDebugText(renderer, barX, 17.0f, 1.0f, nameTxt);
                if (!moneyTxt.empty()) {
                    SDL_SetRenderDrawColor(renderer, 240, 200, 82, 255);
                    drawScaledDebugText(renderer, barX + barW - measureUiText(moneyTxt), 17.0f, 1.0f, moneyTxt);
                }
            }
            } // !phoneStrip

            struct VitalView { int cur; int max; Uint8 r; Uint8 g; Uint8 b; float trail; std::string shortName; std::string name; };
            std::vector<VitalView> vitalViews;
            if (game.vitals.empty()) {
                const Uint8 hpR = colorblindPalette ? 235 : 208;
                const Uint8 hpG = colorblindPalette ? 138 : 48;
                const Uint8 hpB = colorblindPalette ? 32 : 56;
                vitalViews.push_back({online ? worldState.localHp : 100, online ? std::max(1, worldState.localMaxHp) : 100, hpR, hpG, hpB, localHpTrail, "HP", tr("Health")});
                vitalViews.push_back({online ? worldState.localMp : 20, online ? std::max(1, worldState.localMaxMp) : 20, 44, 112, 218, 0.0f, "MP", tr("Mana")});
            } else {
                for (int i = 0; i < vitalCount; ++i) {
                    const auto& vd = game.vitals[static_cast<std::size_t>(i)];
                    int cur = 100, maxV = 100;
                    if (online) {
                        if (auto vit = worldState.vitals.find(vd.id); vit != worldState.vitals.end()) {
                            cur = vit->second.cur;
                            maxV = std::max(1, vit->second.max);
                        } else if (vd.id == "hp") {
                            cur = worldState.localHp; maxV = std::max(1, worldState.localMaxHp);
                        } else if (vd.id == "mp") {
                            cur = worldState.localMp; maxV = std::max(1, worldState.localMaxMp);
                        } else if (vd.id == "stamina") {
                            cur = worldState.localStamina; maxV = std::max(1, worldState.localMaxStamina);
                        }
                    }
                    Uint8 vr = 208, vg = 48, vb = 56;
                    parseHexColor(vd.colorHex, vr, vg, vb);
                    if (colorblindPalette && vd.id == "hp") {
                        vr = 235; vg = 138; vb = 32;
                    }
                    vitalViews.push_back({cur, maxV, vr, vg, vb, (vd.id == "hp") ? localHpTrail : 0.0f, vd.shortName, vd.name});
                }
            }
            auto vitalRatio = [](const VitalView& v) {
                return std::clamp(static_cast<float>(v.cur) / static_cast<float>(std::max(1, v.max)), 0.0f, 1.0f);
            };
            const bool isTermSkin = (render::ui::skinMode() == render::ui::SkinMode::Terminal);
            const float hudLeft = std::max(kHudMargin, lastSafeLeft + 4.0f);
            const float hudTop = std::max(kHudMargin, lastSafeTop + 4.0f);
            float mobileLeftBottomY = hudTop + unitFrameH + (phoneStrip ? hudUnitFrameExtra : 0.0f);
            if (statusHidden) {
                // No strip and no desktop bars: see `statusHidden` above.
            } else if (phoneStrip) {
                const SDL_FRect stripR{hudLeft, hudTop, kPhoneStripW, unitFrameH};
                phoneStripHitRect = stripR;
                drawPanel(renderer, stripR, 8, 18, 34, isTermSkin ? 205 : 190);
                if (!isTermSkin) {
                    SDL_SetRenderDrawColor(renderer, 92, 214, 236, 225);
                    SDL_RenderLine(renderer, stripR.x + 6.0f, stripR.y + 1.0f, stripR.x + stripR.w - 6.0f, stripR.y + 1.0f);
                }
                float contentX = stripR.x + 8.0f;
                if (isTermSkin) {
                    const SDL_FRect pPort{stripR.x + 8.0f, stripR.y + 11.0f, 46.0f, 46.0f};
                    render::ui::drawPortraitFrame(renderer, pPort);
                    const auto& portraitLayers = (lp && !lp->paperdollLayers.empty()) ? lp->paperdollLayers : localBaseLayers;
                    if (!portraitLayers.empty()) {
                        std::ostringstream keySs;
                        keySs << "body:" << (lp ? lp->spriteId : 0) << '|';
                        for (const auto& l : portraitLayers) {
                            keySs << static_cast<int>(l.slot) << ':' << l.spriteId << ':' << (l.tintHex ? *l.tintHex : "") << ';';
                        }
                        if (!previewTex || previewKey != keySs.str()) {
                            clearPreview();
                            previewKey = keySs.str();
                            const auto composed = render::PaperdollComposer::resolveCharacterLayers(
                                portraitLayers, {}, protocol::Direction::DOWN
                            );
                            const auto frame = render::PaperdollComposer::composeCell(
                                composed, protocol::Direction::DOWN, game.sprites.cellWidth, game.sprites.cellHeight, 0, 0,
                                [this, lp](int id) { return assets->getPaperdollSheet(id, lp ? lp->spriteId : 0); },
                                lp ? assets->getSpriteSheet(lp->spriteId) : nullptr
                            );
                            previewTex = assets->createNearestTexture(frame);
                        }
                        if (previewTex) {
                            const SDL_FRect src{8.0f, 0.0f, 48.0f, 48.0f};
                            const SDL_FRect dst{pPort.x + 2.0f, pPort.y + 2.0f, pPort.w - 4.0f, pPort.h - 4.0f};
                            SDL_RenderTexture(renderer, previewTex, &src, &dst);
                        }
                    } else if (lp && lp->spriteId > 0 && assets) {
                        const std::string key = "sprite:" + std::to_string(lp->spriteId);
                        if (!previewTex || previewKey != key) {
                            clearPreview();
                            previewKey = key;
                            if (const auto* sheet = assets->getSpriteSheet(lp->spriteId)) {
                                const int cw = std::clamp(game.sprites.cellWidth, 16, sheet->width);
                                const int ch = std::clamp(game.sprites.cellHeight, 16, sheet->height);
                                render::RgbaBuffer cell(cw, ch);
                                for (int y = 0; y < ch; ++y) {
                                    for (int x = 0; x < cw; ++x) {
                                        cell.pixels[static_cast<std::size_t>(y * cw + x)] =
                                            sheet->pixels[static_cast<std::size_t>(y * sheet->width + x)];
                                    }
                                }
                                previewTex = assets->createNearestTexture(cell);
                            }
                        }
                        if (previewTex) {
                            const float cw = static_cast<float>(std::max(16, game.sprites.cellWidth));
                            const float ch = static_cast<float>(std::max(16, game.sprites.cellHeight));
                            const SDL_FRect src{cw * 0.16f, ch * 0.04f, cw * 0.68f, ch * 0.56f};
                            const SDL_FRect dst{pPort.x + 2.0f, pPort.y + 2.0f, pPort.w - 4.0f, pPort.h - 4.0f};
                            SDL_RenderTexture(renderer, previewTex, &src, &dst);
                        }
                    }
                    contentX = pPort.x + pPort.w + 8.0f;
                }
                const float barAreaW = stripR.x + stripR.w - 8.0f - contentX;
                std::string head = heroName + (worldState.localIsGhost ? tr(" [GHOST]") : "");
                const std::string lvTxt = trf("Lv {lvl}", {{"lvl", std::to_string(lvl)}});
                const float lvW = measureUiText(lvTxt);
                const float ptsW = worldState.unspentStatPoints > 0 ? measureUiText("+" + std::to_string(worldState.unspentStatPoints)) + 6.0f : 0.0f;
                while (head.size() > 3 && measureUiText(head) > barAreaW - lvW - ptsW - 6.0f) i18n::utf8::popBack(head);
                SDL_SetRenderDrawColor(renderer, worldState.localIsGhost ? 175 : (isTermSkin ? 103 : 236), worldState.localIsGhost ? 200 : (isTermSkin ? 232 : 244), isTermSkin ? 249 : 255, 255);
                drawScaledDebugText(renderer, contentX, stripR.y + 6.0f, 1.0f, head);
                SDL_SetRenderDrawColor(renderer, 255, 226, 140, 255);
                drawScaledDebugText(renderer, stripR.x + stripR.w - lvW - 8.0f, stripR.y + 6.0f, 1.0f, lvTxt);
                if (worldState.unspentStatPoints > 0) {
                    const std::string pts = "+" + std::to_string(worldState.unspentStatPoints);
                    SDL_SetRenderDrawColor(renderer, 120, 245, 150, 255);
                    drawScaledDebugText(renderer, stripR.x + stripR.w - lvW - measureUiText(pts) - 14.0f, stripR.y + 6.0f, 1.0f, pts);
                }
                for (std::size_t i = 0; i < std::min<std::size_t>(2, vitalViews.size()); ++i) {
                    const auto& v = vitalViews[i];
                    const SDL_FRect r{contentX, stripR.y + 21.0f + static_cast<float>(i) * 15.0f, barAreaW, 13.0f};
                    const Uint8 vr = isTermSkin ? (i == 0 ? 64 : 56) : v.r;
                    const Uint8 vg = isTermSkin ? (i == 0 ? 212 : 178) : v.g;
                    const Uint8 vb = isTermSkin ? (i == 0 ? 126 : 248) : v.b;
                    render::ui::drawStyledBar(renderer, r, vitalRatio(v), v.trail, vr, vg, vb, 240);
                    SDL_SetRenderDrawColor(renderer, 245, 248, 255, 255);
                    drawScaledDebugText(renderer, r.x + 4.0f, r.y + 1.0f, 1.0f, v.shortName + " " + std::to_string(v.cur) + "/" + std::to_string(v.max));
                }
                // Labeled third vital (e.g. STM) at the bottom of the phone strip
                if (vitalViews.size() > 2) {
                    const auto& v = vitalViews[2];
                    const SDL_FRect r{contentX, stripR.y + 51.0f, barAreaW, 11.0f};
                    render::ui::drawStyledBar(renderer, r, vitalRatio(v), v.trail, v.r, v.g, v.b, 235);
                    SDL_SetRenderDrawColor(renderer, 245, 248, 255, 255);
                    drawScaledDebugText(renderer, r.x + 4.0f, r.y + 1.0f, 0.85f, v.shortName + " " + std::to_string(v.cur) + "/" + std::to_string(v.max));
                }
            } else {
            // HP and MP: full-width bars with "HP 120/120" inside
            for (std::size_t i = 0; i < std::min<std::size_t>(2, vitalViews.size()); ++i) {
                const auto& v = vitalViews[i];
                const float y = 30.0f + static_cast<float>(i) * 16.0f;
                render::ui::drawStyledBar(renderer, SDL_FRect{barX, y, barW, 14.0f}, vitalRatio(v), v.trail, v.r, v.g, v.b, 240);
                SDL_SetRenderDrawColor(renderer, 245, 248, 255, 255);
                drawScaledDebugText(renderer, barX + 5.0f, y + 3.0f, 1.0f, v.shortName + " " + std::to_string(v.cur) + "/" + std::to_string(v.max));
            }
            // Further vitals (stamina, gauges): half-width bars labelled by their full name where it fits
            if (vitalViews.size() > 2) {
                const std::size_t extra = std::min<std::size_t>(2, vitalViews.size() - 2);
                const float halfW = (barW - 4.0f * static_cast<float>(extra - 1)) / static_cast<float>(extra);
                const std::size_t fitChars = static_cast<std::size_t>((halfW - 6.0f) / 8.0f);
                for (std::size_t k = 0; k < extra; ++k) {
                    const auto& v = vitalViews[2 + k];
                    const SDL_FRect r{barX + static_cast<float>(k) * (halfW + 4.0f), 62.0f, halfW, 13.0f};
                    const bool full = v.cur >= v.max;
                    render::ui::drawStyledBar(renderer, r, vitalRatio(v), 0.0f, v.r, v.g, v.b, 235);
                    std::string lbl = v.name + " " + std::to_string(v.cur);
                    if (lbl.size() > fitChars) lbl = (v.name.size() <= fitChars) ? v.name : v.shortName + " " + std::to_string(v.cur);
                    if (full) {
                        SDL_SetRenderDrawColor(renderer, 255, 245, 200, 200);
                        SDL_RenderRect(renderer, &r);
                    }
                    SDL_SetRenderDrawColor(renderer, 245, 248, 255, 255);
                    drawScaledDebugText(renderer, r.x + 4.0f, r.y + 2.0f, 1.0f, lbl);
                }
            }
            // EXP bar: progress through the current level (or paragon tier), from the server's xpToNext
            {
                const SDL_FRect xr{16.0f, 79.0f, frameW - 12.0f, 12.0f};
                const long long need = worldState.localXpToNext;
                const float xpRatio = (online && need > 0) ? std::clamp(static_cast<float>(static_cast<double>(xp) / static_cast<double>(need)), 0.0f, 1.0f) : (online ? 1.0f : 0.0f);
                render::ui::drawStyledBar(renderer, xr, xpRatio, 0.0f, 150, 92, 220, 235);
                std::string xpLbl;
                if (!online) xpLbl = tr("EXP --");
                else if (need <= 0) xpLbl = tr("EXP MAX");
                else {
                    const int tenths = static_cast<int>(std::floor(static_cast<double>(xp) * 1000.0 / static_cast<double>(need)));
                    xpLbl = trf("EXP {tenths}.{tenths2}%", {{"tenths", std::to_string(tenths / 10)}, {"tenths2", std::to_string(tenths % 10)}});
                    if (!compactFrame) xpLbl += "  " + std::to_string(xp) + "/" + std::to_string(need);
                }
                SDL_SetRenderDrawColor(renderer, 245, 240, 255, 255);
                drawScaledDebugText(renderer, xr.x + (xr.w - measureUiText(xpLbl)) * 0.5f, xr.y + 2.0f, 1.0f, xpLbl);
            }
            if (showFooter) {
                if (worldState.unspentStatPoints > 0) {
                    SDL_SetRenderDrawColor(renderer, 120, 245, 150, 255);
                    drawScaledDebugText(renderer, 16.0f, 96.0f, 1.0f, trf("+{unspentStatPoints} Stat Pts{compactFrame}", {{"unspentStatPoints", std::to_string(worldState.unspentStatPoints)}, {"compactFrame", (compactFrame ? "" : " [P]")}}));
                } else {
                    SDL_SetRenderDrawColor(renderer, 145, 168, 202, 255);
                    drawScaledDebugText(renderer, 16.0f, 96.0f, 1.0f, tr("[P] Character  [I] Bag"));
                }
            }
            } // phoneStrip else
            if (phoneStrip && online && worldState.party.has_value() && !isTermSkin) {
                // The party rows sit under the strip on phones; what follows (momentum, status pills) goes below them.
                int others = 0;
                for (const auto& cid : worldState.party->memberCharacterIds) {
                    if (cid != worldState.localCharacterId && others < 4) ++others;
                }
                unitFrameH += static_cast<float>(others) * 29.0f;
            }
            if (online && (worldState.momentum > 0 || worldState.empoweredTicks > 0)) {
                const float momX = phoneStrip ? hudLeft : 10.0f;
                const float momW = phoneStrip ? kPhoneStripW : frameW;
                const float momY = phoneStrip ? (mobileLeftBottomY + 6.0f) : (14.0f + unitFrameH);
                drawPanel(renderer, SDL_FRect{momX, momY, momW, 20.0f}, 8, 18, 34, 205);
                const float mRatio = worldState.empoweredTicks > 0 ? 1.0f : std::clamp(static_cast<float>(worldState.momentum) / 100.0f, 0.0f, 1.0f);
                SDL_SetRenderDrawColor(renderer, worldState.empoweredTicks > 0 ? 255 : 235, worldState.empoweredTicks > 0 ? 215 : 145, 40, 235);
                SDL_FRect mFg{momX + 6.0f, momY + 4.0f, (momW - 12.0f) * mRatio, 12.0f};
                SDL_RenderFillRect(renderer, &mFg);
                SDL_SetRenderDrawColor(renderer, 255, 250, 235, 255);
                const std::string mLabel = worldState.empoweredTicks > 0 ? tr("EMPOWERED!") : (trf("MOMENTUM {momentum}%", {{"momentum", std::to_string(worldState.momentum)}}));
                drawScaledDebugText(renderer, momX + 12.0f, momY + 6.0f, 1.0f, mLabel);
                if (phoneStrip) mobileLeftBottomY = momY + 20.0f;
            }

            // Player Status / Buff Pills below Unit Frame
            if (online) {
                struct StatusPill { std::string text; Uint8 r; Uint8 g; Uint8 b; };
                std::vector<StatusPill> pills;
                if (worldState.empoweredTicks > 0) {
                    const int sec = std::max(1, (worldState.empoweredTicks + 19) / 20);
                    pills.push_back({trf("EMP {sec}s", {{"sec", std::to_string(sec)}}), 250, 205, 80});
                }
                if (worldState.localCastingSpellId > 0) {
                    pills.push_back({"CASTING", 165, 130, 255});
                }
                if (worldState.localAfkTraining) {
                    pills.push_back({"AFK", 115, 225, 165});
                }
                if (worldState.localIsGhost) {
                    pills.push_back({"GHOST", 170, 205, 245});
                }
                if (!pills.empty()) {
                    const float pillY = phoneStrip ? (mobileLeftBottomY + 6.0f) : (14.0f + unitFrameH + ((worldState.momentum > 0 || worldState.empoweredTicks > 0) ? 24.0f : 0.0f));
                    float px = phoneStrip ? hudLeft : 10.0f;
                    for (const auto& sp : pills) {
                        const float pw = (gUiFont && gUiFont->isLoaded() ? gUiFont->measureWidth(sp.text, 1.0f) : static_cast<float>(sp.text.size()) * 8.0f) + 14.0f;
                        render::ui::drawToastPill(renderer, SDL_FRect{px, pillY, pw, 18.0f}, sp.r, sp.g, sp.b, 0.92f);
                        SDL_SetRenderDrawColor(renderer, sp.r, sp.g, sp.b, 255);
                        drawScaledDebugText(renderer, px + 8.0f, pillY + 4.0f, 1.0f, sp.text);
                        px += pw + 5.0f;
                    }
                    if (phoneStrip) mobileLeftBottomY = pillY + 18.0f;
                }
            }

            // Octopath-style Fading Zone Entry Banner
            if (nowMs < zoneBannerUntilMs && !zoneBannerName.empty()) {
                const std::uint64_t elapsed = (nowMs >= zoneBannerStartMs) ? (nowMs - zoneBannerStartMs) : 0ULL;
                const std::uint64_t rem = zoneBannerUntilMs - nowMs;
                float bAlpha = 1.0f;
                if (elapsed < 340ULL) bAlpha = static_cast<float>(elapsed) / 340.0f;
                else if (rem < 700ULL) bAlpha = static_cast<float>(rem) / 700.0f;
                bAlpha = std::clamp(bAlpha, 0.0f, 1.0f);
                // Calendar date/time when the game has a clock; otherwise neutral combat/safe zone wording.
                std::string sub;
                if (game.clock.present && serverTickEstimate.known) {
                    const auto when = game.clock.at(serverTickEstimate.at(nowMs));
                    sub = when.seasonName + " " + std::to_string(when.dayOfSeason) + "  " + when.clockText();
                } else if (render::ui::skinMode() == render::ui::SkinMode::Terminal) {
                    sub = onCombatMap() ? tr("COMBAT SECTOR") : tr("SAFE ZONE");
                } else {
                    sub = onCombatMap() ? tr("Wilds") : tr("Town");
                }
                const float textW = (gUiFont && gUiFont->isLoaded())
                    ? gUiFont->measureWidth(zoneBannerName, 1.25f)
                    : (static_cast<float>(zoneBannerName.size()) * 10.0f);
                const float subW = (gUiFont && gUiFont->isLoaded())
                    ? gUiFont->measureWidth(sub, 0.85f)
                    : (static_cast<float>(sub.size()) * 6.8f);
                const float bw = touchControlsVisible
                    ? std::min(280.0f, std::max(200.0f, static_cast<float>(sw) - 24.0f))
                    : std::clamp(std::max(textW, subW) + 96.0f, 240.0f, std::max(260.0f, static_cast<float>(sw) - 240.0f));
                const float bx = touchControlsVisible
                    ? ((static_cast<float>(sw) - bw) * 0.5f)
                    : std::max(286.0f, (static_cast<float>(sw) - bw) * 0.5f);
                const float by = touchControlsVisible
                    ? (portraitTouchLayout(sw, sh) ? (hudTop + std::max(unitFrameH, minimapBoxRect(sw, sh).h) + 52.0f) : (hudTop + 4.0f))
                    : 14.0f;
                const float bh = 48.0f;
                render::ui::drawFantasyPanel(renderer, SDL_FRect{bx, by, bw, bh}, 10, 15, 26, static_cast<Uint8>(222.0f * bAlpha), true);
                // Flanking gold + cyan rule lines & diamond centerpiece
                const float ruleY = by + 17.0f;
                const float cx = bx + bw * 0.5f;
                const float textHalf = textW * 0.5f + 12.0f;
                SDL_SetRenderDrawColor(renderer, 212, 174, 96, static_cast<Uint8>(205.0f * bAlpha));
                if (cx - textHalf > bx + 16.0f) {
                    SDL_RenderLine(renderer, bx + 14.0f, ruleY, cx - textHalf, ruleY);
                    SDL_RenderLine(renderer, cx + textHalf, ruleY, bx + bw - 14.0f, ruleY);
                }
                SDL_SetRenderDrawColor(renderer, 88, 236, 255, static_cast<Uint8>(205.0f * bAlpha));
                SDL_RenderLine(renderer, bx + 28.0f, by + 31.0f, bx + bw - 28.0f, by + 31.0f);
                SDL_FRect pip{cx - 2.0f, by + 29.5f, 4.0f, 4.0f};
                SDL_SetRenderDrawColor(renderer, 250, 224, 148, static_cast<Uint8>(240.0f * bAlpha));
                SDL_RenderFillRect(renderer, &pip);
                SDL_SetRenderDrawColor(renderer, 250, 224, 148, static_cast<Uint8>(255.0f * bAlpha));
                drawScaledDebugText(renderer, cx - textW * 0.5f, by + 8.0f, 1.25f, zoneBannerName);
                SDL_SetRenderDrawColor(renderer, 165, 232, 248, static_cast<Uint8>(225.0f * bAlpha));
                drawScaledDebugText(renderer, cx - subW * 0.5f, by + 34.0f, 0.85f, sub);
            }

            // Target Unit Frame (aligned at top next to Player Unit Frame)
            if (online && !selectedTargetId.empty()) {
                std::string tName;
                int tHp = 0, tMaxHp = 0, tLevel = 0;
                Uint8 tnR = 255, tnG = 225, tnB = 145; // name colour: the same as over the target's head
                if (auto nit = worldState.npcs.find(selectedTargetId); nit != worldState.npcs.end() && nit->second.alive) {
                    tName = resolveNpcName(nit->second.name, nit->second.npcId);
                    tHp = nit->second.hp;
                    tMaxHp = std::max(1, nit->second.maxHp);
                    switch (npcNameKind(nit->second)) {
                        case render::NameKind::HOSTILE:
                            tLevel = npcLevel(nit->second);
                            tnR = 255; tnG = 150; tnB = 138;
                            break;
                        case render::NameKind::PARTY: tnR = 103; tnG = 232; tnB = 249; break;
                        default: tnR = 176; tnG = 240; tnB = 164; break;
                    }
                } else if (auto pit = worldState.players.find(selectedTargetId); pit != worldState.players.end()) {
                    tName = pit->second.name;
                    tHp = pit->second.hp;
                    tMaxHp = std::max(1, pit->second.maxHp);
                    tLevel = pit->second.level;
                    tnR = 246; tnG = 248; tnB = 255;
                } else {
                    selectedTargetId.clear();
                }
                if (!selectedTargetId.empty()) {
                    const float mmLeft = minimapVisible ? minimapBoxRect(sw, sh).x : static_cast<float>(sw);
                    const bool stackTargetBelow = phoneStrip && (portraitTouchLayout(sw, sh) || (hudLeft + kPhoneStripW + 8.0f + 184.0f > mmLeft - 8.0f));
                    const float tfW = stackTargetBelow ? kPhoneStripW : (phoneStrip ? 184.0f : 196.0f);
                    const float tfH = phoneStrip ? 40.0f : 42.0f;
                    const float tfX = phoneStrip ? (stackTargetBelow ? hudLeft : (hudLeft + kPhoneStripW + 8.0f)) : 286.0f;
                    const float tfY = phoneStrip ? (stackTargetBelow ? (mobileLeftBottomY + 6.0f) : hudTop) : 10.0f;
                    if (stackTargetBelow) mobileLeftBottomY = tfY + tfH;
                    const SDL_FRect tfR{tfX, tfY, tfW, tfH};
                    targetFrameRect = tfR;
                    drawPanel(renderer, tfR, 8, 18, 34, isTermSkin ? 205 : 220);
                    const std::string tLv = tLevel > 0 ? (trf("Lv {tLevel}", {{"tLevel", std::to_string(tLevel)}})) : "";
                    const float tLvW = tLv.empty() ? 0.0f : measureUiText(tLv);
                    if (!tLv.empty()) {
                        // Red when it is well above you, as a warning; amber a little above; grey below.
                        const int diff = tLevel - worldState.localLevel;
                        if (diff >= 3) SDL_SetRenderDrawColor(renderer, 255, 110, 100, 255);
                        else if (diff >= 1) SDL_SetRenderDrawColor(renderer, 255, 200, 110, 255);
                        else SDL_SetRenderDrawColor(renderer, 190, 200, 215, 255);
                        drawScaledDebugText(renderer, tfX + tfW - tLvW - 8.0f, tfY + 6.0f, 1.0f, tLv);
                    }
                    std::string tShown = tName;
                    while (tShown.size() > 3 && measureUiText(tShown) > tfW - tLvW - 22.0f) i18n::utf8::popBack(tShown);
                    SDL_SetRenderDrawColor(renderer, tnR, tnG, tnB, 255);
                    drawScaledDebugText(renderer, tfX + 8.0f, tfY + 6.0f, 1.0f, tShown);
                    const float barW = tfW - 16.0f;
                    const float tRatio = std::clamp(static_cast<float>(tHp) / static_cast<float>(tMaxHp), 0.0f, 1.0f);
                    render::ui::drawStyledBar(
                        renderer,
                        SDL_FRect{tfX + 8.0f, tfY + 21.0f, barW, 13.0f},
                        tRatio,
                        targetHpTrail,
                        colorblindPalette ? 235 : 210,
                        colorblindPalette ? 138 : 52,
                        colorblindPalette ? 32 : 60,
                        240
                    );
                    SDL_SetRenderDrawColor(renderer, 245, 248, 255, 255);
                    const std::string hpLabel = (tMaxHp >= 9000) ? tr("HP INF") : (trf("HP {tHp}/{tMaxHp}", {{"tHp", std::to_string(tHp)}, {"tMaxHp", std::to_string(tMaxHp)}}));
                    drawScaledDebugText(renderer, tfX + 12.0f, tfY + 23.0f, 1.0f, hpLabel);
                }
            }

            // Top-center RPG Toasts & New-Player Tips (with loot toasts anchored below top-left unit frame)
            if (!worldState.toasts.empty()) {
                float ty = !worldState.partyRows().empty() ? std::max(72.0f, 18.0f + unitFrameH + 8.0f) : (touchControlsVisible ? 12.0f : 18.0f);
                float lootY = std::max(96.0f, 18.0f + unitFrameH + 8.0f);
                // Only push toasts down below panels that actually overlap the horizontal band where the toast draws.
                for (const auto& pl : customHudLayout) {
                    if (pl.y < 80.0f && pl.y + pl.h < static_cast<float>(sh) * 0.4f) {
                        if (pl.x + pl.w > static_cast<float>(sw) * 0.28f && pl.x < static_cast<float>(sw) * 0.72f) {
                            ty = std::max(ty, pl.y + pl.h + 8.0f);
                        }
                        if (pl.x < 260.0f) {
                            lootY = std::max(lootY, pl.y + pl.h + 8.0f);
                        }
                    }
                }
                for (const auto& t : worldState.toasts) {
                    const std::string body = t.kind == "TIP" ? ui::fillTipText(t.text, touchControlsVisible) : t.text;
                    const std::string msg = t.title.empty() ? body : (t.title + ": " + body);
                    const float textW = (gUiFont && gUiFont->isLoaded())
                        ? gUiFont->measureWidth(msg, 1.0f)
                        : (measureUiText(msg));
                    const float tw = std::clamp(textW + 26.0f, 120.0f, std::max(140.0f, static_cast<float>(sw) - 40.0f));
                    const float remSec = std::max(0.0f, t.durationSec - t.ageSec);
                    const float tAlpha = (remSec < 0.6f) ? std::clamp(remSec / 0.6f, 0.0f, 1.0f) : 1.0f;
                    if (t.kind == "loot") {
                        const float lx = 12.0f;
                        render::ui::drawToastPill(renderer, SDL_FRect{lx, lootY, tw, 22.0f}, 251, 191, 36, tAlpha);
                        SDL_SetRenderDrawColor(renderer, 253, 224, 71, static_cast<Uint8>(255.0f * tAlpha));
                        drawScaledDebugText(renderer, lx + 13.0f, lootY + 6.0f, 1.0f, msg);
                        lootY += 25.0f;
                    } else {
                        const float tx = (static_cast<float>(sw) - tw) * 0.5f;
                        Uint8 ar = 145, ag = 215, ab = 255;
                        if (t.kind == "WARNING") { ar = 255; ag = 115; ab = 115; }
                        else if (t.kind == "GOOD" || t.kind == "LEVEL") { ar = 248; ag = 212; ab = 92; }
                        // A message wider than the screen (a tip on a phone) wraps onto more lines instead of running off it.
                        std::vector<std::string> lines{msg};
                        if (textW + 26.0f > tw) {
                            lines = ui::wrapText(msg, tw - 26.0f, measureUiText);
                            if (lines.size() > 6) lines.resize(6);
                        }
                        const float lineH = 16.0f;
                        const float th = 24.0f + lineH * static_cast<float>(lines.size() - 1);
                        render::ui::drawToastPill(renderer, SDL_FRect{tx, ty, tw, th}, ar, ag, ab, tAlpha);
                        SDL_SetRenderDrawColor(renderer, ar, ag, ab, static_cast<Uint8>(255.0f * tAlpha));
                        for (std::size_t li = 0; li < lines.size(); ++li) {
                            drawScaledDebugText(renderer, tx + 13.0f, ty + 7.0f + lineH * static_cast<float>(li), 1.0f, lines[li]);
                        }
                        ty += th + 3.0f;
                    }
                }
            }

            // Bottom-left chat log & input bar
            lastChatBoxRect = {0.0f, 0.0f, 0.0f, 0.0f};
            chatSayBtnRect = {0.0f, 0.0f, 0.0f, 0.0f};
            chatUpBtnRect = {0.0f, 0.0f, 0.0f, 0.0f};
            chatDownBtnRect = {0.0f, 0.0f, 0.0f, 0.0f};
            chatCloseBtnRect = {0.0f, 0.0f, 0.0f, 0.0f};
            chatExpandBtnRect = {0.0f, 0.0f, 0.0f, 0.0f};
            const bool chatAllowed = !onCombatMap();
            if (!chatAllowed) {
                chatOpen = false;
                chatExpanded = false;
                chatScrollOffset = 0;
            }
            const int maxChatLines = chatExpanded ? (touchControlsVisible ? 8 : 12) : (touchControlsVisible ? 3 : 6);
            std::vector<std::size_t> visibleChatIdx;
            if (!worldState.chatLog.empty()) {
                const std::size_t n = worldState.chatLog.size();
                if (chatExpanded || chatOpen) {
                    const int maxOff = std::max(0, static_cast<int>(n) - maxChatLines);
                    chatScrollOffset = std::clamp(chatScrollOffset, 0, maxOff);
                    const std::size_t end = n - static_cast<std::size_t>(chatScrollOffset);
                    const std::size_t begin = (end > static_cast<std::size_t>(maxChatLines)) ? (end - static_cast<std::size_t>(maxChatLines)) : 0;
                    for (std::size_t i = begin; i < end; ++i) visibleChatIdx.push_back(i);
                } else {
                    const std::size_t begin = (n > static_cast<std::size_t>(maxChatLines)) ? (n - static_cast<std::size_t>(maxChatLines)) : 0;
                    for (std::size_t i = begin; i < n; ++i) {
                        if (!ephemeralChat || (nowMs >= worldState.chatLog[i].receivedMs && (nowMs - worldState.chatLog[i].receivedMs) < 8000ULL)) {
                            visibleChatIdx.push_back(i);
                        }
                    }
                }
            }
            const int chatLines = static_cast<int>(visibleChatIdx.size());
            const float chatSafeX = tvSafeArea ? static_cast<float>(sw) * 0.045f : 0.0f;
            const float chatSafeY = tvSafeArea ? static_cast<float>(sh) * 0.045f : 0.0f;
            const float chatPadLeft = std::max(10.0f, lastSafeLeft + 4.0f) + chatSafeX;
            const float chatPadBottom = std::max(10.0f, lastSafeBottom + 8.0f) + chatSafeY;
            const bool gamepadPromptShown = gamepadActive && !modalOpen && !controllerMenuOpen &&
                (gamepadCheatSheetOpen || isCoreButtonHeld(gamepad, gamepadMapping.buttonFor(core::GamepadAction::SKILL_MOD), gamepadMapping.triggerThreshold));
            const float chatBottomInset = std::max(chatPadBottom, (touchControlsVisible && gamepadPromptShown) ? (tvSafeArea ? 64.0f : 46.0f) : 0.0f);
            const float chatBoxW = chatExpanded
                ? (touchControlsVisible ? std::min(380.0f, static_cast<float>(sw) * 0.56f) : std::min(460.0f, std::max(160.0f, static_cast<float>(sw) - chatPadLeft * 2.0f)))
                : (touchControlsVisible ? std::min(300.0f, static_cast<float>(sw) * 0.42f) : std::min(420.0f, std::max(160.0f, static_cast<float>(sw) - chatPadLeft * 2.0f)));
            const float chatHdrH = chatExpanded ? (touchControlsVisible ? 42.0f : 32.0f) : 0.0f;
            const float chatFooterH = chatOpen ? 30.0f : ((!touchControlsVisible && !chatExpanded && !gamepadActive) ? 22.0f : 10.0f);
            const float chatBoxH = std::max(chatExpanded ? 96.0f : (touchControlsVisible ? 40.0f : 26.0f),
                                            chatHdrH + static_cast<float>(chatLines) * 16.0f + chatFooterH);
            const float chatX = touchControlsVisible ? ((static_cast<float>(sw) - chatBoxW) * 0.5f) : chatPadLeft;
            const float chatY = std::max(84.0f, static_cast<float>(sh) - chatBoxH - chatBottomInset);
            const bool showChatPanel = chatAllowed && !modalOpen && (chatLines > 0 || chatOpen || chatExpanded) && !(characterOpen && touchControlsVisible && !chatOpen && !chatExpanded);
            if (showChatPanel) {
                float boxAlphaF = 1.0f;
                if (ephemeralChat && !chatOpen && !chatExpanded && !visibleChatIdx.empty()) {
                    const auto& newest = worldState.chatLog[visibleChatIdx.back()];
                    const std::uint64_t age = (nowMs >= newest.receivedMs) ? (nowMs - newest.receivedMs) : 0ULL;
                    if (age > 6000ULL) boxAlphaF = std::clamp(static_cast<float>(8000ULL - age) / 2000.0f, 0.0f, 1.0f);
                }
                lastChatBoxRect = SDL_FRect{chatX, chatY, chatBoxW, chatBoxH};
                drawPanel(renderer, lastChatBoxRect, 8, 18, 34, static_cast<Uint8>((chatExpanded ? 230.0f : 195.0f) * boxAlphaF));
                if (chatExpanded) {
                    const float btnH = touchControlsVisible ? 34.0f : 24.0f;
                    const float btnW = touchControlsVisible ? 42.0f : 30.0f;
                    const float by = chatY + 4.0f;
                    chatCloseBtnRect = SDL_FRect{chatX + chatBoxW - btnW - 6.0f, by, btnW, btnH};
                    chatDownBtnRect = SDL_FRect{chatCloseBtnRect.x - btnW - 4.0f, by, btnW, btnH};
                    chatUpBtnRect = SDL_FRect{chatDownBtnRect.x - btnW - 4.0f, by, btnW, btnH};
                    const float sayW = touchControlsVisible ? 64.0f : 50.0f;
                    chatSayBtnRect = SDL_FRect{chatUpBtnRect.x - sayW - 6.0f, by, sayW, btnH};
                    SDL_SetRenderDrawColor(renderer, 103, 232, 249, 255);
                    drawScaledDebugText(renderer, chatX + 8.0f, by + (btnH - 8.0f) * 0.5f, 1.0f, tr("Chat"));
                    auto drawChatHdrBtn = [&](const SDL_FRect& r, const std::string& lbl, Uint8 br, Uint8 bg, Uint8 bb) {
                        drawPanel(renderer, r, br, bg, bb, 240);
                        SDL_SetRenderDrawColor(renderer, 238, 248, 255, 255);
                        const float tw = measureUiText(lbl);
                        drawScaledDebugText(renderer, r.x + (r.w - tw) * 0.5f, r.y + (r.h - 8.0f) * 0.5f, 1.0f, lbl);
                    };
                    drawChatHdrBtn(chatSayBtnRect, tr("Say"), 20, 92, 118);
                    drawChatHdrBtn(chatUpBtnRect, "^", 28, 44, 70);
                    drawChatHdrBtn(chatDownBtnRect, "v", 28, 44, 70);
                    drawChatHdrBtn(chatCloseBtnRect, "X", 92, 34, 44);
                } else {
                    const float eBtnW = touchControlsVisible ? 30.0f : 22.0f;
                    const float eBtnH = touchControlsVisible ? 24.0f : 18.0f;
                    chatExpandBtnRect = SDL_FRect{
                        lastChatBoxRect.x + lastChatBoxRect.w - eBtnW - 4.0f,
                        lastChatBoxRect.y + 4.0f,
                        eBtnW,
                        eBtnH
                    };
                    drawPanel(renderer, chatExpandBtnRect, 28, 52, 82, static_cast<Uint8>(225.0f * boxAlphaF));
                    SDL_SetRenderDrawColor(renderer, 224, 244, 255, static_cast<Uint8>(255.0f * boxAlphaF));
                    const float tw = 8.0f;
                    drawScaledDebugText(renderer,
                        chatExpandBtnRect.x + (chatExpandBtnRect.w - tw) * 0.5f,
                        chatExpandBtnRect.y + (chatExpandBtnRect.h - 8.0f) * 0.5f,
                        1.0f, "+");
                }
                int rowIdx = 0;
                const std::size_t maxChars = std::max<std::size_t>(24, static_cast<std::size_t>((chatBoxW - 18.0f) / 7.5f));
                for (const std::size_t idx : visibleChatIdx) {
                    const auto& entry = worldState.chatLog[idx];
                    float lineAlphaF = 1.0f;
                    if (ephemeralChat && !chatOpen && !chatExpanded) {
                        const std::uint64_t age = (nowMs >= entry.receivedMs) ? (nowMs - entry.receivedMs) : 0ULL;
                        if (age > 6000ULL) lineAlphaF = std::clamp(static_cast<float>(8000ULL - age) / 2000.0f, 0.0f, 1.0f);
                    }
                    std::string line = entry.sender.empty() ? entry.message : (entry.sender + ": " + entry.message);
                    if (line.size() > maxChars) line = line.substr(0, maxChars - 3) + "...";
                    Uint8 cr = 225, cg = 235, cb = 250;
                    parseHexColor(entry.colorHex, cr, cg, cb);
                    SDL_SetRenderDrawColor(renderer, cr, cg, cb, static_cast<Uint8>(255.0f * lineAlphaF));
                    drawScaledDebugText(renderer, chatX + 8.0f, chatY + chatHdrH + 8.0f + static_cast<float>(rowIdx) * 16.0f, 1.0f, line);
                    ++rowIdx;
                }
                if (chatOpen) {
                    SDL_SetRenderDrawColor(renderer, 255, 242, 170, 255);
                    drawScaledDebugText(
                        renderer,
                        chatX + 8.0f,
                        chatY + chatHdrH + 8.0f + static_cast<float>(chatLines) * 16.0f,
                        1.0f,
                        "[" + std::string(kChatChannels[chatChannelIdx % 4]) + "] > " + chatDraft + "_"
                    );
                } else if (!touchControlsVisible && !chatExpanded && !gamepadActive) {
                    SDL_SetRenderDrawColor(renderer, 140, 158, 188, static_cast<Uint8>(255.0f * boxAlphaF));
                    drawScaledDebugText(renderer, chatX + 8.0f, chatY + chatHdrH + 6.0f + static_cast<float>(chatLines) * 16.0f, 1.0f, tr("[Enter: Chat | E: Use | I: Bag | Ctrl: Atk]"));
                }
            } else if (chatAllowed && !modalOpen && touchControlsVisible && !characterOpen) {
                if (portraitTouchLayout(sw, sh)) {
                    const SDL_FRect mmBox = minimapBoxRect(sw, sh);
                    const float padR = std::max(kHudMargin, lastSafeRight + 4.0f);
                    lastChatBoxRect = SDL_FRect{static_cast<float>(sw) - padR - 70.0f - 6.0f - 58.0f, mmBox.y + mmBox.h + 6.0f, 58.0f, 28.0f};
                    drawPanel(renderer, lastChatBoxRect, 8, 18, 34, 205);
                    SDL_SetRenderDrawColor(renderer, 103, 232, 249, 235);
                    const float cw = measureUiText(tr("Chat"));
                    drawScaledDebugText(renderer, lastChatBoxRect.x + (lastChatBoxRect.w - cw) * 0.5f, lastChatBoxRect.y + 9.0f, 1.0f, tr("Chat"));
                } else {
                    lastChatBoxRect = SDL_FRect{(static_cast<float>(sw) - 76.0f) * 0.5f, static_cast<float>(sh) - 34.0f - chatBottomInset, 76.0f, 34.0f};
                    drawPanel(renderer, lastChatBoxRect, 8, 18, 34, 205);
                    SDL_SetRenderDrawColor(renderer, 103, 232, 249, 235);
                    drawScaledDebugText(renderer, lastChatBoxRect.x + 22.0f, lastChatBoxRect.y + 12.0f, 1.0f, tr("Chat"));
                }
            }

            struct HoverTipLine { std::string text; Uint8 r; Uint8 g; Uint8 b; };
            struct DeferredHoverTip {
                bool active = false;
                std::string title;
                std::string subtitle;
                std::vector<HoverTipLine> lines;
            } hoverTip;
            auto wrapTipLines = [](const std::string& text, std::vector<HoverTipLine>& out, Uint8 r, Uint8 g, Uint8 b, std::size_t maxChars = 34, int maxLines = 4) {
                std::size_t pos = 0;
                int count = 0;
                while (pos < text.size() && count < maxLines) {
                    std::size_t end = std::min(text.size(), pos + maxChars);
                    if (end < text.size()) {
                        const std::size_t sp = text.rfind(' ', end);
                        if (sp != std::string::npos && sp > pos) end = sp;
                    }
                    out.push_back({text.substr(pos, end - pos), r, g, b});
                    pos = (end < text.size() && text[end] == ' ') ? (end + 1) : end;
                    ++count;
                }
            };
            auto populateItemTip = [&](const world::ItemSummary& def, const protocol::InventorySlot* inst, int priceOverride = 0, bool compareEquipped = false) {
                hoverTip.active = true;
                hoverTip.lines.clear();
                hoverTip.title = def.name + (inst && inst->plus > 0 ? (" +" + std::to_string(inst->plus)) : "");
                const int showPrice = (priceOverride > 0) ? priceOverride : def.price;
                hoverTip.subtitle = (def.type.empty() ? tr("Item") : def.type) + "  |  " + std::to_string(showPrice) + " " + currencyName;
                if (inst && !inst->rarity.empty() && inst->rarity != "normal" && inst->rarity != "common") {
                    std::string rLabel = inst->rarity;
                    rLabel[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(rLabel[0])));
                    Uint8 rr = 229, rg = 231, rb = 235;
                    if (inst->rarity == "refined" || inst->rarity == "magic") { rr = 96; rg = 165; rb = 250; }
                    else if (inst->rarity == "rare" || inst->rarity == "super" || inst->rarity == "legendary") { rr = 250; rg = 204; rb = 21; }
                    else if (inst->rarity == "relic") { rr = 251; rg = 146; rb = 60; }
                    hoverTip.lines.push_back({trf("Quality: {rLabel}", {{"rLabel", rLabel}}), rr, rg, rb});
                }
                if (inst && !inst->sockets.empty()) {
                    std::string sNames;
                    for (std::size_t si = 0; si < inst->sockets.size(); ++si) {
                        if (si > 0) sNames += ", ";
                        const int gid = inst->sockets[si];
                        if (gid > 0) {
                            auto git = itemCatalog.find(gid);
                            sNames += (git != itemCatalog.end()) ? git->second.name : (trf("Mod #{gid}", {{"gid", std::to_string(gid)}}));
                        } else {
                            sNames += tr("Empty");
                        }
                    }
                    hoverTip.lines.push_back({trf("Sockets: {sNames}", {{"sNames", sNames}}), 192, 132, 252});
                }
                int atk = def.attackDamage;
                int arm = def.armorDefense;
                for (const auto& fa : def.fixedAffixes) {
                    if (fa.stat == "ATTACK_DAMAGE") atk += fa.value;
                    else if (fa.stat == "ARMOR_DEFENSE") arm += fa.value;
                }
                if (inst) {
                    for (const auto& ra : inst->affixes) {
                        if (ra.stat == "ATTACK_DAMAGE") atk += ra.value;
                        else if (ra.stat == "ARMOR_DEFENSE") arm += ra.value;
                    }
                }
                int eqAtk = 0, eqArm = 0;
                bool hasEqMatch = false;
                bool slotIsEquip = false;
                if (compareEquipped) {
                    std::string cmpSlot = def.equipSlot;
                    if (cmpSlot.empty() && def.type == "WEAPON") cmpSlot = "WEAPON";
                    if (!cmpSlot.empty()) {
                        slotIsEquip = true;
                        auto eqIt = worldState.equipped.find(cmpSlot);
                        if (eqIt == worldState.equipped.end() && cmpSlot == "MAIN_HAND") {
                            eqIt = worldState.equipped.find("WEAPON");
                        }
                        if (eqIt != worldState.equipped.end() && eqIt->second.itemId > 0) {
                            if (auto eqDefIt = itemCatalog.find(eqIt->second.itemId); eqDefIt != itemCatalog.end()) {
                                hasEqMatch = true;
                                eqAtk = eqDefIt->second.attackDamage;
                                eqArm = eqDefIt->second.armorDefense;
                                for (const auto& fa : eqDefIt->second.fixedAffixes) {
                                    if (fa.stat == "ATTACK_DAMAGE") eqAtk += fa.value;
                                    else if (fa.stat == "ARMOR_DEFENSE") eqArm += fa.value;
                                }
                                for (const auto& ra : eqIt->second.affixes) {
                                    if (ra.stat == "ATTACK_DAMAGE") eqAtk += ra.value;
                                    else if (ra.stat == "ARMOR_DEFENSE") eqArm += ra.value;
                                }
                            }
                        }
                    }
                    if (slotIsEquip) {
                        if (!hasEqMatch) {
                            hoverTip.lines.push_back({tr("EMPTY SLOT (Upgrade)"), 103, 232, 249});
                        } else {
                            const int scoreDiff = (atk - eqAtk) + (arm - eqArm);
                            if (scoreDiff > 0) hoverTip.lines.push_back({tr("UPGRADE vs equipped"), 120, 245, 145});
                            else if (scoreDiff < 0) hoverTip.lines.push_back({tr("DOWNGRADE vs equipped"), 255, 120, 120});
                            else hoverTip.lines.push_back({tr("EVEN vs equipped"), 200, 215, 238});
                        }
                    }
                }
                if (atk > 0 || (hasEqMatch && eqAtk > 0)) {
                    std::string s = trf("ATK {atk}", {{"atk", std::to_string(atk)}});
                    Uint8 sr = 235, sg = 240, sb = 250;
                    if (hasEqMatch && atk != eqAtk) {
                        const int d = atk - eqAtk;
                        s += (d > 0 ? " (+" : " (") + std::to_string(d) + ")";
                        sr = (d > 0) ? 120 : 255;
                        sg = (d > 0) ? 245 : 120;
                        sb = (d > 0) ? 145 : 120;
                    }
                    hoverTip.lines.push_back({s, sr, sg, sb});
                }
                if (arm > 0 || (hasEqMatch && eqArm > 0)) {
                    std::string s = trf("DEF {arm}", {{"arm", std::to_string(arm)}});
                    Uint8 sr = 235, sg = 240, sb = 250;
                    if (hasEqMatch && arm != eqArm) {
                        const int d = arm - eqArm;
                        s += (d > 0 ? " (+" : " (") + std::to_string(d) + ")";
                        sr = (d > 0) ? 120 : 255;
                        sg = (d > 0) ? 245 : 120;
                        sb = (d > 0) ? 145 : 120;
                    }
                    hoverTip.lines.push_back({s, sr, sg, sb});
                }
                auto upStr = [](std::string s) {
                    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                    return s;
                };
                for (const auto& [ak, av] : def.attributeBonuses) {
                    if (av != 0) hoverTip.lines.push_back({(av > 0 ? "+" : "") + std::to_string(av) + " " + upStr(ak), 150, 220, 255});
                }
                for (const auto& [vk, vv] : def.vitalMaxBonuses) {
                    if (vv != 0) hoverTip.lines.push_back({trf("{vv}{vv2} Max {vk}", {{"vv", (vv > 0 ? "+" : "")}, {"vv2", std::to_string(vv)}, {"vk", upStr(vk)}}), 150, 240, 195});
                }
                auto fmtAffix = [&](const std::string& stat, const std::string& statId, int value) -> std::string {
                    const std::string sign = value > 0 ? "+" : "";
                    auto pctBp = [](int bp) { const int whole = bp / 100, frac = std::abs(bp % 100) / 10; return std::to_string(whole) + (frac ? "." + std::to_string(frac) : ""); };
                    if (stat == "CRIT_CHANCE_BP") return sign + pctBp(value) + "% Crit";
                    if (stat == "DODGE_CHANCE_BP") return sign + pctBp(value) + "% Dodge";
                    if (stat == "LIFE_LEECH_PERCENT") return sign + std::to_string(value) + "% Life Leech";
                    if (stat == "MAGIC_FIND_PERCENT") return sign + std::to_string(value) + "% Magic Find";
                    if (stat == "ATTRIBUTE") return sign + std::to_string(value) + " " + upStr(statId);
                    if (stat == "VITAL_MAX") return trf("{sign}{value} Max {statId}", {{"sign", sign}, {"value", std::to_string(value)}, {"statId", upStr(statId)}});
                    return "";
                };
                for (const auto& fa : def.fixedAffixes) {
                    const std::string ln = fmtAffix(fa.stat, fa.statId, fa.value);
                    if (!ln.empty()) hoverTip.lines.push_back({ln, 253, 186, 116});
                }
                if (inst) {
                    for (const auto& ra : inst->affixes) {
                        const std::string ln = fmtAffix(ra.stat, ra.statId, ra.value);
                        if (!ln.empty()) hoverTip.lines.push_back({ln, 125, 211, 252});
                    }
                }
                if (!def.description.empty()) wrapTipLines(def.description, hoverTip.lines, 200, 215, 238);
            };

            const bool longPressTipReady = touchControlsVisible && touchHoldActive && (nowMs >= touchHoldStartMs + 350ULL);
            const float tipAnchorX = touchControlsVisible ? touchHoldX : lastMouseX;
            const float tipAnchorY = touchControlsVisible ? touchHoldY : lastMouseY;
            // The game's own HUD (`hud` in game.json): its panels, readouts and buttons, over the built-in HUD.
            customHudLayout.clear();
            hudUnitFrameExtra = 0.0f;
            if (!game.hud.empty()) {
                const auto hudState = customHudState();
                const auto dpadHudBtns = (gamepadActive && !touchControlsVisible) ? visibleKeyboundHudButtons() : std::vector<int>{};
                // `unit_frame` panels hang under the status frame; the party frames and quest tracker move down for them.
                const ui::HudUnitFrameSpot frameSpot{
                    touchControlsVisible ? hudLeft : 10.0f,
                    (touchControlsVisible ? hudTop : 10.0f) + unitFrameH + (touchControlsVisible ? 3.0f : 4.0f)
                };
                customHudLayout = ui::layoutHud(game.hud, hudState, static_cast<float>(sw), static_cast<float>(sh), touchControlsVisible, frameSpot);
                hudUnitFrameExtra = ui::unitFramePanelsHeight(game.hud, customHudLayout, frameSpot);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                for (const auto& pl : customHudLayout) {
                    const auto& panelDef = game.hud.panels[static_cast<std::size_t>(pl.panelIndex)];
                    if (panelDef.background) {
                        drawPanel(renderer, SDL_FRect{pl.x, pl.y, pl.w, pl.h}, 12, 16, 26, 200);
                    }
                    for (const auto& w : pl.widgets) {
                        unsigned char cr = 0, cg = 0, cb = 0, ca = 255;
                        if (w.kind == ui::HudWidgetKind::READOUT) {
                            const auto& r = game.hud.readouts[static_cast<std::size_t>(w.index)];
                            const bool tinted = ui::parseColor(r.color, cr, cg, cb, ca);
                            if (!tinted) { cr = 120; cg = 180; cb = 255; }
                            if (r.style == "text") {
                                SDL_SetRenderDrawColor(renderer, tinted ? cr : 235, tinted ? cg : 240, tinted ? cb : 255, 255);
                                const std::string text = (r.label.empty() ? "" : r.label + " ") + ui::sourceText(r.source, hudState);
                                drawScaledDebugText(renderer, w.x, w.y + std::max(0.0f, (w.h - 12.0f) * 0.5f), 1.0f, text);
                                if ((!touchControlsVisible || longPressTipReady) && !r.tooltip.empty() && pointInRect(tipAnchorX, tipAnchorY, SDL_FRect{w.x, w.y, w.w, w.h})) {
                                    hoverTip.active = true;
                                    hoverTip.title = r.label.empty() ? r.id : r.label;
                                    hoverTip.subtitle = ui::sourceText(r.source, hudState);
                                    hoverTip.lines.clear();
                                    wrapTipLines(r.tooltip, hoverTip.lines, 210, 224, 245);
                                }
                                continue;
                            }
                            const long long value = ui::sourceValue(r.source, hudState);
                            const long long maxV = ui::readoutMax(r, hudState);
                            if ((!touchControlsVisible || longPressTipReady) && !r.tooltip.empty() && pointInRect(tipAnchorX, tipAnchorY, SDL_FRect{w.x, w.y, w.w, w.h})) {
                                hoverTip.active = true;
                                hoverTip.title = r.label.empty() ? r.id : r.label;
                                hoverTip.subtitle = std::to_string(value) + (maxV > 0 ? "/" + std::to_string(maxV) : "");
                                hoverTip.lines.clear();
                                wrapTipLines(r.tooltip, hoverTip.lines, 210, 224, 245);
                            }
                            if (r.style == "gauge") {
                                // A slim bar with "Label value/max" written inside it, like the HP and MP bars.
                                const float ratio = maxV > 0 ? std::clamp(static_cast<float>(value) / static_cast<float>(maxV), 0.0f, 1.0f) : 0.0f;
                                const SDL_FRect gr{w.x, w.y, w.w, w.h};
                                render::ui::drawStyledBar(renderer, gr, ratio, 0.0f, cr, cg, cb, 235);
                                if (maxV > 0 && value >= maxV) {
                                    // Full: a bright rim, so a ready gauge catches the eye.
                                    const Uint8 pulseA = static_cast<Uint8>(170.0f + 85.0f * std::sin(static_cast<float>(nowMs) * 0.008f));
                                    SDL_SetRenderDrawColor(renderer, 255, 245, 200, pulseA);
                                    SDL_RenderRect(renderer, &gr);
                                }
                                const std::string caption = (r.label.empty() ? "" : r.label + " ") + std::to_string(value) + (maxV > 0 ? "/" + std::to_string(maxV) : "");
                                const float textScale = w.h < 13.0f ? 0.82f : 1.0f;
                                SDL_SetRenderDrawColor(renderer, 245, 248, 255, 255);
                                drawScaledDebugText(renderer, gr.x + 4.0f, gr.y + std::max(0.0f, (gr.h - 12.0f * textScale) * 0.5f), textScale, caption);
                                continue;
                            }
                            float top = w.y;
                            if (!r.label.empty()) {
                                SDL_SetRenderDrawColor(renderer, 225, 232, 245, 255);
                                const std::string caption = r.label + " " + std::to_string(value) + (maxV > 0 ? "/" + std::to_string(maxV) : "");
                                drawScaledDebugText(renderer, w.x, w.y, 1.0f, caption);
                                top += ui::kHudLabelLine;
                            }
                            const float barH = w.h - (top - w.y);
                            if (r.style == "pips") {
                                const int pips = static_cast<int>(std::clamp<long long>(maxV, 0, 60));
                                if (pips > 0) {
                                    const float gap = 2.0f;
                                    const float pipW = std::max(2.0f, (w.w - gap * static_cast<float>(pips - 1)) / static_cast<float>(pips));
                                    for (int p = 0; p < pips; ++p) {
                                        const SDL_FRect pr{w.x + static_cast<float>(p) * (pipW + gap), top, pipW, barH};
                                        if (p < value) SDL_SetRenderDrawColor(renderer, cr, cg, cb, 240);
                                        else SDL_SetRenderDrawColor(renderer, 30, 36, 50, 220);
                                        SDL_RenderFillRect(renderer, &pr);
                                    }
                                }
                            } else {
                                const float ratio = maxV > 0 ? std::clamp(static_cast<float>(value) / static_cast<float>(maxV), 0.0f, 1.0f) : 0.0f;
                                render::ui::drawStyledBar(renderer, SDL_FRect{w.x, top, w.w, barH}, ratio, 0.0f, cr, cg, cb, 240);
                            }
                        } else {
                            const auto& b = game.hud.buttons[static_cast<std::size_t>(w.index)];
                            if (!ui::parseColor(b.color, cr, cg, cb, ca)) { cr = 46; cg = 58; cb = 92; }
                            const float dim = w.enabled ? 1.0f : 0.45f;
                            const SDL_FRect br{w.x, w.y, w.w, w.h};
                            if (b.shape == "round") {
                                // A disc like the page's touch buttons; one that has just become usable glows.
                                const float rad = std::min(br.w, br.h) * 0.5f;
                                const float cxB = br.x + br.w * 0.5f, cyB = br.y + br.h * 0.5f;
                                render::ui::drawDisc(renderer, cxB, cyB, rad, static_cast<Uint8>(cr * dim), static_cast<Uint8>(cg * dim), static_cast<Uint8>(cb * dim), w.enabled ? 235 : 190);
                                render::ui::drawRing(renderer, cxB, cyB, rad, 2.0f, w.enabled ? 212 : 110, w.enabled ? 170 : 104, w.enabled ? 96 : 92, 240);
                                if (w.enabled && !b.enableWhen.empty()) {
                                    const float pulse = reducedMotion ? 0.85f : (0.5f + 0.5f * std::sin(static_cast<float>(nowMs) * 0.008f));
                                    render::ui::drawRing(renderer, cxB, cyB, rad + 3.0f + pulse * 2.0f, 2.0f, 255, 236, 160, static_cast<Uint8>(120.0f + 120.0f * pulse));
                                }
                                const float lw = (gUiFont && gUiFont->isLoaded()) ? gUiFont->measureWidth(b.label, 0.82f) : static_cast<float>(b.label.size()) * 8.0f * 0.82f;
                                SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(245 * dim), static_cast<Uint8>(248 * dim), static_cast<Uint8>(255 * dim), 255);
                                drawScaledDebugText(renderer, cxB - lw * 0.5f, cyB - 5.0f, 0.82f, b.label);
                                if (!b.badge.empty()) {
                                    const std::string badge = ui::sourceText(b.badge, hudState);
                                    SDL_SetRenderDrawColor(renderer, 255, 226, 140, 255);
                                    drawScaledDebugText(renderer, cxB - static_cast<float>(badge.size()) * 3.0f, br.y + br.h - 12.0f, 0.8f, badge);
                                }
                                continue;
                            }
                            drawPanel(renderer, br, static_cast<Uint8>(cr * dim), static_cast<Uint8>(cg * dim), static_cast<Uint8>(cb * dim), 230);
                            const bool highlightReady = w.enabled && !b.enableWhen.empty();
                            if (highlightReady) {
                                const float pulse = reducedMotion ? 0.85f : (0.5f + 0.5f * std::sin(static_cast<float>(nowMs) * 0.009f));
                                SDL_SetRenderDrawColor(renderer, 250, 214, 108, static_cast<Uint8>(165.0f + 90.0f * pulse));
                                const SDL_FRect hr{br.x - 1.0f, br.y - 1.0f, br.w + 2.0f, br.h + 2.0f};
                                SDL_RenderRect(renderer, &hr);
                            }
                            float labelY = br.y + (br.h - 12.0f) * 0.5f;
                            if (b.icon > 0) {
                                if (SDL_Texture* ico = assets->getIcon(b.icon)) {
                                    const float isz = std::min(24.0f, br.h - 18.0f);
                                    if (isz >= 12.0f) {
                                        const SDL_FRect icoR{br.x + (br.w - isz) * 0.5f, br.y + 3.0f, isz, isz};
                                        SDL_RenderTexture(renderer, ico, nullptr, &icoR);
                                        labelY = icoR.y + isz + 1.0f;
                                    }
                                }
                            }
                            const float lw = (gUiFont && gUiFont->isLoaded()) ? gUiFont->measureWidth(b.label) : static_cast<float>(b.label.size()) * 8.0f;
                            SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(245 * dim), static_cast<Uint8>(248 * dim), static_cast<Uint8>(255 * dim), 255);
                            drawScaledDebugText(renderer, br.x + std::max(2.0f, (br.w - lw) * 0.5f), labelY, 1.0f, b.label);
                            if (!b.badge.empty()) {
                                const std::string badge = ui::sourceText(b.badge, hudState);
                                SDL_SetRenderDrawColor(renderer, 255, 226, 140, 255);
                                drawScaledDebugText(renderer, br.x + br.w - 4.0f - static_cast<float>(badge.size()) * 7.0f, br.y + 2.0f, 0.85f, badge);
                            }
                            if (!b.key.empty() && !touchControlsVisible) {
                                std::string keyLbl = b.key;
                                bool isDpadReady = false;
                                if (gamepadActive) {
                                    static constexpr const char* kDpadTags[4] = {"D-U", "D-R", "D-D", "D-L"};
                                    for (std::size_t di = 0; di < dpadHudBtns.size() && di < 4; ++di) {
                                        if (dpadHudBtns[di] == w.index) {
                                            keyLbl = kDpadTags[di];
                                            isDpadReady = w.enabled && !b.enableWhen.empty();
                                            break;
                                        }
                                    }
                                }
                                if (isDpadReady) SDL_SetRenderDrawColor(renderer, 255, 232, 128, 255);
                                else SDL_SetRenderDrawColor(renderer, 170, 185, 210, 255);
                                drawScaledDebugText(renderer, br.x + 3.0f, br.y + 2.0f, 0.75f, keyLbl);
                            }
                            if ((!touchControlsVisible || longPressTipReady) && pointInRect(tipAnchorX, tipAnchorY, br)) {
                                hoverTip.active = true;
                                hoverTip.title = b.label + (b.key.empty() ? "" : (" [" + b.key + "]"));
                                hoverTip.subtitle = w.enabled ? tr("Ready") : (b.enableWhen.empty() ? tr("Locked") : (trf("Requires {enableWhen}", {{"enableWhen", b.enableWhen}})));
                                hoverTip.lines.clear();
                                wrapTipLines(b.tooltip.empty() ? b.action : b.tooltip, hoverTip.lines, 210, 224, 245);
                            }
                        }
                    }
                }
            }

            // Center modal backdrop dimming
            const bool centerModal = settingsOpen || questsOpen || skillsOpen || worldMapOpen || socialOpen || marketOpen || appearanceOpen || craftOpen;
            if (centerModal && modalEase > 0.01f) {
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawColor(renderer, 4, 6, 12, static_cast<Uint8>(88.0f * modalEase));
                SDL_FRect dimRect{0.0f, 0.0f, static_cast<float>(sw), static_cast<float>(sh)};
                SDL_RenderFillRect(renderer, &dimRect);
            }

            // Native SDL3 Top-Right Desktop/Console Menu Bar
            if (!touchControlsVisible) {
                const float safePadX = tvSafeArea ? static_cast<float>(sw) * 0.045f : 0.0f;
                const float safePadY = tvSafeArea ? static_cast<float>(sh) * 0.045f : 0.0f;
                constexpr float btnW = 54.0f;
                constexpr float btnH = 26.0f;
                constexpr float btnGap = 5.0f;
                const float barStartX = static_cast<float>(sw) - 12.0f - safePadX - (7.0f * btnW + 6.0f * btnGap);
                const float barY = 10.0f + safePadY;
                const std::string labels[7] = {tr("Bag"), tr("Char"), tr("Quests"), tr("Skills"), tr("Map"), tr("Social"), tr("Opts")};
                const bool activeFlags[7] = {inventoryOpen, characterOpen, questsOpen, skillsOpen, worldMapOpen, socialOpen, settingsOpen};
                for (int bi = 0; bi < 7; ++bi) {
                    if (bi == 4 && worldState.worldMapOverview.empty()) continue;
                    const SDL_FRect bRect{barStartX + static_cast<float>(bi) * (btnW + btnGap), barY, btnW, btnH};
                    const bool isAct = activeFlags[bi];
                    render::ui::drawFantasyPanel(
                        renderer, bRect,
                        isAct ? 44 : 18, isAct ? 72 : 24, isAct ? 118 : 38,
                        isAct ? 240 : 215, false
                    );
                    SDL_SetRenderDrawColor(renderer, isAct ? 255 : 226, isAct ? 228 : 236, isAct ? 140 : 250, 255);
                    const float lblW = (gUiFont && gUiFont->isLoaded())
                        ? gUiFont->measureWidth(labels[bi], 1.0f)
                        : static_cast<float>(std::string(labels[bi]).size()) * 8.0f;
                    drawScaledDebugText(renderer, bRect.x + (btnW - lblW) * 0.5f, bRect.y + 7.0f, 1.0f, labels[bi]);
                    if (bi == 1 && worldState.unspentStatPoints > 0) {
                        SDL_SetRenderDrawColor(renderer, 110, 245, 145, 255);
                        SDL_FRect pip{bRect.x + btnW - 7.0f, bRect.y + 3.0f, 4.0f, 4.0f};
                        SDL_RenderFillRect(renderer, &pip);
                    }
                    if (pointInRect(lastMouseX, lastMouseY, bRect)) {
                        static const char* kMenuTitles[7] = {N_("Bag [I]"), N_("Character [C]"), N_("Quests [J]"), N_("Skills [K]"), N_("World Map [M]"), N_("Social [O]"), N_("Settings [Esc]")};
                        static const char* kMenuTips[7] = {
                            N_("View items, consumables, mods, and equipment."),
                            N_("Inspect attributes, allocate stat points, and view equipped gear."),
                            N_("Track active contracts and objectives."),
                            N_("Inspect class skills and weapon arts."),
                            N_("View the world map overview."),
                            N_("View party roster, friends, and guild."),
                            N_("Camera, CRT scanlines, audio, and display options.")
                        };
                        hoverTip.active = true;
                        hoverTip.title = tr(kMenuTitles[bi]);
                        hoverTip.subtitle = isAct ? tr("Open") : tr("Click to open");
                        hoverTip.lines.clear();
                        wrapTipLines(tr(kMenuTips[bi]), hoverTip.lines, 210, 224, 245);
                    }
                }
            }

            // Right-side Inventory Panel
            if (inventoryOpen) {
                drawWindowPanel(renderer, invRect, 248);
                drawModalHeader(renderer, invRect, tr("Inventory"), invCloseRect);
                if (totalInvPages > 1) {
                    drawPanel(renderer, invPrevPageRect, 28, 40, 62, 235);
                    SDL_SetRenderDrawColor(renderer, 200, 230, 255, 255);
                    drawScaledDebugText(renderer, invPrevPageRect.x + 6.0f, invPrevPageRect.y + 8.0f, 1.0f, "<");
                    const std::string pgTxt = std::to_string(invPage + 1) + "/" + std::to_string(totalInvPages);
                    SDL_SetRenderDrawColor(renderer, 175, 215, 240, 255);
                    drawScaledDebugText(renderer, invPrevPageRect.x + 22.0f, invRect.y + 15.0f, 0.9f, pgTxt);
                    drawPanel(renderer, invNextPageRect, 28, 40, 62, 235);
                    SDL_SetRenderDrawColor(renderer, 200, 230, 255, 255);
                    drawScaledDebugText(renderer, invNextPageRect.x + 6.0f, invNextPageRect.y + 8.0f, 1.0f, ">");
                }
                drawPanel(renderer, invSortRect, 34, 52, 82, 235);
                SDL_SetRenderDrawColor(renderer, 220, 235, 255, 255);
                if (gamepadActive) {
                    const auto gl = core::glyphLabelsFor(effectiveGlyphFamily());
                    drawScaledDebugText(renderer, invSortRect.x + 5.0f, invSortRect.y + 8.0f, 0.85f, trf("{north}:Srt", {{"north", std::string(gl.north)}}));
                } else {
                    drawScaledDebugText(renderer, invSortRect.x + 9.0f, invSortRect.y + 8.0f, 1.0f, tr("Sort"));
                }

                const float gridX = invRect.x + 16.0f;
                const float gridY = invRect.y + 40.0f;
                auto equipScoreDelta = [&](const world::ItemSummary& def, const protocol::InventorySlot& slot, bool& outComparable) -> int {
                    outComparable = false;
                    std::string cmpSlot = def.equipSlot;
                    if (cmpSlot.empty() && def.type == "WEAPON") cmpSlot = "WEAPON";
                    if (cmpSlot.empty()) return 0;
                    outComparable = true;
                    int score = def.attackDamage + def.armorDefense;
                    for (const auto& fa : def.fixedAffixes) {
                        if (fa.stat == "ATTACK_DAMAGE" || fa.stat == "ARMOR_DEFENSE") score += fa.value;
                    }
                    for (const auto& ra : slot.affixes) {
                        if (ra.stat == "ATTACK_DAMAGE" || ra.stat == "ARMOR_DEFENSE") score += ra.value;
                    }
                    auto eqIt = worldState.equipped.find(cmpSlot);
                    if (eqIt == worldState.equipped.end() && cmpSlot == "MAIN_HAND") eqIt = worldState.equipped.find("WEAPON");
                    if (eqIt == worldState.equipped.end() || eqIt->second.itemId <= 0) return std::max(1, score);
                    if (auto eqDefIt = itemCatalog.find(eqIt->second.itemId); eqDefIt != itemCatalog.end()) {
                        int eqScore = eqDefIt->second.attackDamage + eqDefIt->second.armorDefense;
                        for (const auto& fa : eqDefIt->second.fixedAffixes) {
                            if (fa.stat == "ATTACK_DAMAGE" || fa.stat == "ARMOR_DEFENSE") eqScore += fa.value;
                        }
                        for (const auto& ra : eqIt->second.affixes) {
                            if (ra.stat == "ATTACK_DAMAGE" || ra.stat == "ARMOR_DEFENSE") eqScore += ra.value;
                        }
                        return score - eqScore;
                    }
                    return 0;
                };
                for (int i = 0; i < 20; ++i) {
                    const int slotIdx = invPage * 20 + i;
                    const int col = i % 5;
                    const int row = i / 5;
                    const SDL_FRect slotRect{gridX + col * 52.0f, gridY + row * 52.0f, 46.0f, 46.0f};
                    const bool sel = (slotIdx == selectedInvSlot);
                    drawPanel(renderer, slotRect, sel ? 48 : 20, sel ? 68 : 26, sel ? 102 : 42, 240);
                    if (gamepadActive && sel) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &slotRect);
                    }
                    if (slotIdx < static_cast<int>(worldState.inventorySlots.size()) &&
                        worldState.inventorySlots[static_cast<std::size_t>(slotIdx)].has_value()) {
                        const auto& slot = *worldState.inventorySlots[static_cast<std::size_t>(slotIdx)];
                        auto it = itemCatalog.find(slot.itemId);
                        const bool equippable = (it != itemCatalog.end()) && isEquippableItem(it->second);
                        const bool locked = equippable && !canLocalEquip(it->second);
                        if (locked) {
                            SDL_SetRenderDrawColor(renderer, 195, 58, 64, 220);
                            const SDL_FRect rb{slotRect.x + 2.0f, slotRect.y + 2.0f, slotRect.w - 4.0f, slotRect.h - 4.0f};
                            SDL_RenderRect(renderer, &rb);
                        } else if (!slot.rarity.empty() && slot.rarity != "common" && slot.rarity != "normal") {
                            Uint8 rr = 209, rg = 213, rb = 219;
                            if (slot.rarity == "magic" || slot.rarity == "refined") { rr = 96; rg = 165; rb = 250; }
                            else if (slot.rarity == "rare" || slot.rarity == "super") { rr = 250; rg = 204; rb = 21; }
                            else if (slot.rarity == "relic" || slot.rarity == "legendary") { rr = 251; rg = 146; rb = 60; }
                            else if (slot.rarity == "unique" || slot.rarity == "epic") { rr = 192; rg = 132; rb = 252; }
                            else if (slot.rarity == "elite") { rr = 239; rg = 68; rb = 68; }
                            SDL_SetRenderDrawColor(renderer, rr, rg, rb, 210);
                            const SDL_FRect rRect{slotRect.x + 2.0f, slotRect.y + 2.0f, slotRect.w - 4.0f, slotRect.h - 4.0f};
                            SDL_RenderRect(renderer, &rRect);
                        }
                        if (it != itemCatalog.end()) {
                            if (SDL_Texture* iconTex = assets->getIcon(it->second.iconId)) {
                                if (locked) {
                                    SDL_SetTextureColorMod(iconTex, 255, 130, 130);
                                    SDL_SetTextureAlphaMod(iconTex, 135);
                                }
                                SDL_FRect dst{slotRect.x + 5.0f, slotRect.y + 5.0f, 36.0f, 36.0f};
                                SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                                if (locked) {
                                    SDL_SetTextureColorMod(iconTex, 255, 255, 255);
                                    SDL_SetTextureAlphaMod(iconTex, 255);
                                }
                            }
                        }
                        if (locked) {
                            SDL_SetRenderDrawColor(renderer, 255, 95, 95, 255);
                            drawScaledDebugText(renderer, slotRect.x + slotRect.w - 11.0f, slotRect.y + 3.0f, 0.9f, "X");
                        }
                        if (slot.amount > 1) {
                            SDL_SetRenderDrawColor(renderer, 255, 240, 170, 255);
                            drawScaledDebugText(renderer, slotRect.x + 4.0f, slotRect.y + 34.0f, 1.0f, "x" + std::to_string(slot.amount));
                        }
                        if (slot.plus > 0) {
                            SDL_SetRenderDrawColor(renderer, 140, 235, 255, 255);
                            drawScaledDebugText(renderer, slotRect.x + 4.0f, slotRect.y + 4.0f, 1.0f, "+" + std::to_string(slot.plus));
                        }
                        if (!locked && equippable && it != itemCatalog.end()) {
                            bool cmpOk = false;
                            const int dScore = equipScoreDelta(it->second, slot, cmpOk);
                            if (cmpOk && dScore > 0) {
                                SDL_SetRenderDrawColor(renderer, 120, 245, 145, 255);
                                drawScaledDebugText(renderer, slotRect.x + slotRect.w - 11.0f, slotRect.y + 3.0f, 0.95f, "^");
                            }
                        }
                    }
                }

                if (selectedInvSlot >= 0 && selectedInvSlot < static_cast<int>(worldState.inventorySlots.size()) &&
                    worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)].has_value()) {
                    const auto& slot = *worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)];
                    auto it = itemCatalog.find(slot.itemId);
                    const std::string itemName = (it != itemCatalog.end()) ? it->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(slot.itemId)}}));
                    const int price = (it != itemCatalog.end()) ? it->second.price : 0;
                    const bool lockedSel = (it != itemCatalog.end()) && isEquippableItem(it->second) && !canLocalEquip(it->second);
                    if (lockedSel) {
                        SDL_SetRenderDrawColor(renderer, 255, 130, 130, 255);
                        const std::string why = !classReqSatisfied(it->second) ? tr(" [Wrong Class]") : (trf(" [Req Lv {levelReq}]", {{"levelReq", std::to_string(it->second.levelReq)}}));
                        drawScaledDebugText(renderer, invRect.x + 14.0f, invRect.y + invRect.h - 66.0f, 1.0f, clipChars(itemName + why, 32));
                    } else {
                        SDL_SetRenderDrawColor(renderer, 235, 242, 255, 255);
                        drawScaledDebugText(renderer, invRect.x + 14.0f, invRect.y + invRect.h - 66.0f, 1.0f, itemName + " (" + std::to_string(price) + "g)");
                        if (it != itemCatalog.end() && isEquippableItem(it->second)) {
                            bool cmpOk = false;
                            const int dScore = equipScoreDelta(it->second, slot, cmpOk);
                            if (cmpOk) {
                                std::string cmpTag;
                                if (dScore > 0) {
                                    cmpTag = trf("[UPGRADE +{dScore}]", {{"dScore", std::to_string(dScore)}});
                                    SDL_SetRenderDrawColor(renderer, 120, 245, 145, 255);
                                } else if (dScore < 0) {
                                    cmpTag = trf("[DOWN {dScore}]", {{"dScore", std::to_string(dScore)}});
                                    SDL_SetRenderDrawColor(renderer, 255, 120, 120, 255);
                                } else {
                                    cmpTag = tr("[EVEN]");
                                    SDL_SetRenderDrawColor(renderer, 185, 200, 222, 255);
                                }
                                drawScaledDebugText(renderer, invRect.x + invRect.w - 14.0f - measureUiText(cmpTag), invRect.y + invRect.h - 66.0f, 1.0f, cmpTag);
                            }
                        }
                    }
                    drawPanel(renderer, invUseRect, 40, 108, 72, 245);
                    SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                    if (gamepadActive) {
                        const auto gl = core::glyphLabelsFor(effectiveGlyphFamily());
                        drawScaledDebugText(renderer, invUseRect.x + 6.0f, invUseRect.y + 12.0f, 0.88f, trf("{south}:Use", {{"south", std::string(gl.south)}}));
                    } else {
                        drawScaledDebugText(renderer, invUseRect.x + 12.0f, invUseRect.y + 12.0f, 1.0f, "Use/Eq");
                    }
                    if (shopOpen || bankOpen || guildBankOpen) {
                        const bool dep = (bankOpen || guildBankOpen);
                        drawPanel(renderer, invSellRect, dep ? 46 : 138, dep ? 92 : 102, dep ? 148 : 34, 245);
                        SDL_SetRenderDrawColor(renderer, 255, 248, 220, 255);
                        if (gamepadActive) {
                            const auto gl = core::glyphLabelsFor(effectiveGlyphFamily());
                            drawScaledDebugText(renderer, invSellRect.x + 6.0f, invSellRect.y + 12.0f, 0.86f, std::string(gl.west) + (dep ? tr(":Dep") : tr(":Sell")));
                        } else {
                            drawScaledDebugText(renderer, invSellRect.x + (dep ? 10.0f : 20.0f), invSellRect.y + 12.0f, 1.0f, dep ? tr("Deposit") : tr("Sell"));
                        }
                    } else {
                        const bool picking = (composeTargetSlot == selectedInvSlot);
                        drawPanel(renderer, invComposeRect, picking ? 148 : 56, picking ? 106 : 78, picking ? 34 : 134, 245);
                        SDL_SetRenderDrawColor(renderer, 255, 248, 220, 255);
                        drawScaledDebugText(renderer, invComposeRect.x + 12.0f, invComposeRect.y + 12.0f, 1.0f, picking ? tr("Pick +1") : tr("Compose"));
                    }
                    drawPanel(renderer, invDropRect, 118, 46, 52, 245);
                    SDL_SetRenderDrawColor(renderer, 255, 235, 235, 255);
                    if (gamepadActive && !invActionSplit) {
                        const auto gl = core::glyphLabelsFor(effectiveGlyphFamily());
                        drawScaledDebugText(renderer, invDropRect.x + 6.0f, invDropRect.y + 12.0f, 0.86f, trf("{west}:Drop", {{"west", std::string(gl.west)}}));
                    } else {
                        drawScaledDebugText(renderer, invDropRect.x + 18.0f, invDropRect.y + 12.0f, 1.0f, tr("Drop"));
                    }
                }
                if (gamepadActive) {
                    const auto fam = effectiveGlyphFamily();
                    const auto gl = core::glyphLabelsFor(fam);
                    const char* itModLbl = core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(core::GamepadAction::ITEM_MOD), fam);
                    const std::string westTag = shopOpen ? tr(":Sell ") : ((bankOpen || guildBankOpen) ? tr(":Dep ") : tr(":Drop "));
                    const std::string hint = trf("{south}:Use {west}{westTag}{north}:Sort {itModLbl}+{lb}/{rb}:Pg", {{"south", std::string(gl.south)}, {"west", gl.west}, {"westTag", westTag}, {"north", gl.north}, {"itModLbl", itModLbl}, {"lb", gl.lb}, {"rb", gl.rb}});
                    SDL_SetRenderDrawColor(renderer, 175, 205, 235, 240);
                    drawScaledDebugText(renderer, invRect.x + 14.0f, invRect.y + invRect.h - 14.0f, 0.78f, hint);
                }
            }

            // Left-side Character & Equipment Sheet
            if (characterOpen) {
                drawWindowPanel(renderer, charRect, 248);
                drawModalHeader(renderer, charRect, tr("Character & Gear"), charCloseRect);

                int charAllocIdx = 0;
                const int attrCount = std::min(6, static_cast<int>(game.attributes.size()));
                for (int i = 0; i < attrCount; ++i) {
                    const auto& ad = game.attributes[static_cast<std::size_t>(i)];
                    const float ry = charRect.y + 44.0f + static_cast<float>(i) * 24.0f;
                    const int val = worldState.attributes.contains(ad.id) ? worldState.attributes.at(ad.id) : ad.base;
                    SDL_SetRenderDrawColor(renderer, 215, 228, 248, 255);
                    drawScaledDebugText(renderer, charRect.x + 14.0f, ry + 4.0f, 1.0f, ad.shortName + ": " + std::to_string(val));
                    if (ad.allocatable && worldState.unspentStatPoints > 0) {
                        const SDL_FRect plusBtn{charRect.x + 122.0f, ry - 2.0f, 28.0f, 20.0f};
                        drawPanel(renderer, plusBtn, 40, 108, 72, 245);
                        if (gamepadActive && focusedCharIdx == charAllocIdx) {
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                            SDL_RenderRect(renderer, &plusBtn);
                        }
                        SDL_SetRenderDrawColor(renderer, 240, 255, 240, 255);
                        drawScaledDebugText(renderer, plusBtn.x + 10.0f, plusBtn.y + 6.0f, 1.0f, "+");
                        ++charAllocIdx;
                    }
                    if (!touchControlsVisible && pointInRect(lastMouseX, lastMouseY, SDL_FRect{charRect.x + 12.0f, ry - 2.0f, 138.0f, 22.0f})) {
                        hoverTip.active = true;
                        hoverTip.title = ad.name + " (" + ad.shortName + ")";
                        hoverTip.subtitle = trf("Current: {val} (Base {base})", {{"val", std::to_string(val)}, {"base", std::to_string(ad.base)}});
                        hoverTip.lines.clear();
                        std::string attrTip = tr("Character attribute.");
                        if (ad.id == "str") attrTip = tr("Increases melee Attack Power and Max HP.");
                        else if (ad.id == "agi") attrTip = tr("Increases Crit Chance, Dodge Chance, and Max Stamina.");
                        else if (ad.id == "int") attrTip = tr("Increases Spell Power, Max MP, and MP Regen.");
                        else if (ad.id == "vit") attrTip = tr("Increases Defense, Max HP, and HP Regen.");
                        wrapTipLines(attrTip, hoverTip.lines, 210, 224, 245);
                    }
                }
                const float ptsY = charRect.y + 48.0f + static_cast<float>(attrCount) * 24.0f;
                SDL_SetRenderDrawColor(renderer, 150, 225, 175, 255);
                drawScaledDebugText(renderer, charRect.x + 14.0f, ptsY, 1.0f, trf("Pts: {unspentStatPoints}", {{"unspentStatPoints", std::to_string(worldState.unspentStatPoints)}}));
                {
                    const long long xpCur = worldState.localXp;
                    const long long xpNext = std::max(1LL, worldState.localXpToNext);
                    const float xpRatio = std::clamp(static_cast<float>(xpCur) / static_cast<float>(xpNext), 0.0f, 1.0f);
                    SDL_SetRenderDrawColor(renderer, 250, 215, 115, 255);
                    drawScaledDebugText(renderer, charRect.x + 14.0f, ptsY + 22.0f, 0.9f, trf("EXP {xpCur}/{xpNext}", {{"xpCur", std::to_string(xpCur)}, {"xpNext", std::to_string(xpNext)}}));
                    render::ui::drawStyledBar(renderer, SDL_FRect{charRect.x + 14.0f, ptsY + 37.0f, 134.0f, 8.0f}, xpRatio, 0.0f, 232, 178, 42, 240);
                }

                const float eqX = charRect.x + 162.0f;
                const float eqY = charRect.y + 42.0f;
                const auto eqSlots = activeEquipSlots();
                const int eqCount = std::min(12, static_cast<int>(eqSlots.size()));
                for (int i = 0; i < eqCount; ++i) {
                    const auto& es = eqSlots[static_cast<std::size_t>(i)];
                    const int col = i % 3;
                    const int row = i / 3;
                    const SDL_FRect slotRect{eqX + static_cast<float>(col) * 48.0f, eqY + static_cast<float>(row) * 48.0f, 44.0f, 44.0f};
                    const bool sel = (selectedEquipSlot == es.id);
                    drawPanel(renderer, slotRect, sel ? 48 : 20, sel ? 68 : 26, sel ? 102 : 42, 240);
                    if (gamepadActive && focusedCharIdx == charAllocIdx + i) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &slotRect);
                    }
                    auto eqIt = worldState.equipped.find(es.id);
                    if (eqIt != worldState.equipped.end()) {
                        if (auto itemIt = itemCatalog.find(eqIt->second.itemId); itemIt != itemCatalog.end()) {
                            if (SDL_Texture* iconTex = assets->getIcon(itemIt->second.iconId)) {
                                SDL_FRect dst{slotRect.x + 4.0f, slotRect.y + 4.0f, 36.0f, 36.0f};
                                SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                            }
                            if (!touchControlsVisible && pointInRect(lastMouseX, lastMouseY, slotRect)) {
                                populateItemTip(itemIt->second, &eqIt->second);
                            }
                        }
                    } else {
                        SDL_SetRenderDrawColor(renderer, 115, 130, 158, 255);
                        drawScaledDebugText(renderer, slotRect.x + 9.0f, slotRect.y + 18.0f, 1.0f, clipChars(es.label, 3));
                        if (!touchControlsVisible && pointInRect(lastMouseX, lastMouseY, slotRect)) {
                            hoverTip.active = true;
                            hoverTip.title = trf("{es} Slot", {{"es", es.label}});
                            hoverTip.subtitle = tr("Empty");
                            hoverTip.lines.clear();
                            wrapTipLines(tr("Equip gear for this slot from your Bag [I]."), hoverTip.lines, 200, 215, 238);
                        }
                    }
                }

                if (!selectedEquipSlot.empty()) {
                    auto eqIt = worldState.equipped.find(selectedEquipSlot);
                    if (eqIt != worldState.equipped.end()) {
                        auto itemIt = itemCatalog.find(eqIt->second.itemId);
                        const std::string ename = (itemIt != itemCatalog.end()) ? itemIt->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(eqIt->second.itemId)}}));
                        SDL_SetRenderDrawColor(renderer, 238, 244, 255, 255);
                        drawScaledDebugText(renderer, charRect.x + 14.0f, charRect.y + charRect.h - 32.0f, 1.0f, ename);
                        drawPanel(renderer, charUnequipRect, 118, 52, 56, 245);
                        SDL_SetRenderDrawColor(renderer, 255, 235, 235, 255);
                        drawScaledDebugText(renderer, charUnequipRect.x + 16.0f, charUnequipRect.y + 10.0f, 1.0f, tr("Unequip"));
                    } else {
                        SDL_SetRenderDrawColor(renderer, 150, 168, 196, 255);
                        drawScaledDebugText(renderer, charRect.x + 14.0f, charRect.y + charRect.h - 32.0f, 1.0f, trf("{selectedEquipSlot}: (empty)", {{"selectedEquipSlot", selectedEquipSlot}}));
                    }
                }
                if (worldState.offlineTrainingReport.has_value() || worldState.localAfkTraining) {
                    const SDL_FRect afkBtn{charRect.x + 14.0f, charRect.y + charRect.h - 72.0f, 128.0f, 26.0f};
                    drawPanel(renderer, afkBtn, worldState.localAfkTraining ? 44 : 32, worldState.localAfkTraining ? 112 : 44, worldState.localAfkTraining ? 74 : 68, 240);
                    if (gamepadActive && focusedCharIdx == charAllocIdx + eqCount) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &afkBtn);
                    }
                    SDL_SetRenderDrawColor(renderer, 235, 245, 255, 255);
                    drawScaledDebugText(renderer, afkBtn.x + 12.0f, afkBtn.y + 7.0f, 1.0f, worldState.localAfkTraining ? tr("AFK Train: ON") : tr("AFK Train: OFF"));
                }
            }

            // NPC Shop Panel
            if (shopOpen) {
                drawWindowPanel(renderer, shopRect, 248);
                const auto sit = shopCatalog.find(worldState.activeShopId);
                const std::string shopTitle = (sit != shopCatalog.end() && !sit->second.name.empty())
                    ? sit->second.name
                    : (trf("Shop #{activeShopId}", {{"activeShopId", std::to_string(worldState.activeShopId)}}));
                drawModalHeader(renderer, shopRect, shopTitle, shopCloseRect);
                drawPanel(renderer, shopBagRect, 45, 64, 96, 235);
                SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                drawScaledDebugText(renderer, shopBagRect.x + 12.0f, shopBagRect.y + 8.0f, 1.0f, tr("Bag"));

                const bool hasBuyback = (worldState.buybackShopId == worldState.activeShopId && !worldState.shopBuybacks.empty());
                if (!hasBuyback && shopTab == 2) shopTab = 0;

                auto drawShopTab = [&](const SDL_FRect& r, const std::string& lbl, bool active, Uint8 ar, Uint8 ag, Uint8 ab) {
                    drawPanel(renderer, r, active ? ar : 22, active ? ag : 32, active ? ab : 50, 240);
                    if (active) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &r);
                    }
                    SDL_SetRenderDrawColor(renderer, active ? 255 : 190, active ? 250 : 206, active ? 235 : 228, 255);
                    const float tw = measureUiText(lbl) * 0.92f;
                    drawScaledDebugText(renderer, r.x + (r.w - tw) * 0.5f, r.y + 7.0f, 0.92f, lbl);
                };
                drawShopTab(shopBuyTabRect, tr("Buy"), shopTab == 0, 32, 92, 66);
                drawShopTab(shopSellTabRect, tr("Sell"), shopTab == 1, 128, 88, 28);
                if (hasBuyback) drawShopTab(shopBuybackTabRect, tr("Buyback"), shopTab == 2, 54, 82, 128);

                const int shopCurrencyId = (sit != shopCatalog.end() && sit->second.currencyItemId > 0)
                    ? sit->second.currencyItemId
                    : currencyItemId;
                const int sellRatePct = (sit != shopCatalog.end()) ? sit->second.sellRatePercent : 50;
                const auto curIt = itemCatalog.find(shopCurrencyId);
                const std::string shopCurName = (curIt != itemCatalog.end() && !curIt->second.name.empty()) ? curIt->second.name : currencyName;
                const std::string balText = shopCurName + ": " + std::to_string(shopCurrencyId > 0 ? worldState.countItem(shopCurrencyId) : 0);
                SDL_SetRenderDrawColor(renderer, 240, 200, 82, 255);
                drawScaledDebugText(renderer, shopRect.x + shopRect.w - 14.0f - measureUiText(balText) * 0.9f, shopRect.y + 42.0f, 0.9f, balText);

                auto compactStats = [](const world::ItemSummary* def) -> std::string {
                    if (!def) return "";
                    std::string s;
                    if (def->attackDamage > 0) s += trf("ATK +{attackDamage}", {{"attackDamage", std::to_string(def->attackDamage)}});
                    if (def->armorDefense > 0) {
                        if (!s.empty()) s += " ";
                        s += trf("DEF +{armorDefense}", {{"armorDefense", std::to_string(def->armorDefense)}});
                    }
                    if (s.empty() && !def->type.empty()) s = def->type;
                    return s;
                };

                int total = 0;
                std::string summaryLine;
                if (shopTab == 1) {
                    const auto sellables = buildSellableEntries(shopCurrencyId, sellRatePct);
                    total = static_cast<int>(sellables.size());
                    if (total > 0) focusedShopRow = std::clamp(focusedShopRow, 0, total - 1);
                    else focusedShopRow = 0;
                    if (total == 0) {
                        SDL_SetRenderDrawColor(renderer, 165, 185, 212, 235);
                        drawScaledDebugText(renderer, shopRect.x + 20.0f, shopRect.y + 92.0f, 0.95f, tr("No sellable items in your bag."));
                    } else {
                        const auto& fse = sellables[static_cast<std::size_t>(focusedShopRow)];
                        const std::string fname = fse.def ? fse.def->name : (trf("Item #{itemId}", {{"itemId", std::to_string(fse.slot.itemId)}}));
                        summaryLine = fname + (fse.slot.plus > 0 ? (" +" + std::to_string(fse.slot.plus)) : "") +
                            " x" + std::to_string(fse.slot.amount) +
                            (fse.bound ? tr("  [BOUND]") : (trf("  |  Sell: +{unitPayout} {shopCurName}", {{"unitPayout", std::to_string(fse.unitPayout)}, {"shopCurName", shopCurName}})));
                        for (int row = 0; row < shopPageSize; ++row) {
                            const int entryIdx = shopScrollOffset + row;
                            if (entryIdx >= total) break;
                            const auto& se = sellables[static_cast<std::size_t>(entryIdx)];
                            const float ry = shopRect.y + 66.0f + static_cast<float>(row) * 40.0f;
                            const SDL_FRect shopRowR{shopRect.x + 12.0f, ry, shopRect.w - 24.0f, 36.0f};
                            const bool sFocused = (entryIdx == focusedShopRow);
                            drawPanel(renderer, shopRowR, sFocused ? 46 : 22, sFocused ? 48 : 28, sFocused ? 72 : 44, 235);
                            if (sFocused) {
                                SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                                SDL_RenderRect(renderer, &shopRowR);
                            }
                            if (se.def) {
                                if (SDL_Texture* iconTex = assets->getIcon(se.def->iconId)) {
                                    SDL_FRect dst{shopRect.x + 18.0f, ry + 4.0f, 28.0f, 28.0f};
                                    SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                                }
                            }
                            Uint8 nr = 236, ng = 242, nb = 255;
                            if (se.slot.rarity == "magic" || se.slot.rarity == "uncommon") { nr = 96; ng = 185; nb = 255; }
                            else if (se.slot.rarity == "rare") { nr = 250; ng = 212; nb = 102; }
                            else if (se.slot.rarity == "relic" || se.slot.rarity == "epic" || se.slot.rarity == "legendary") { nr = 245; ng = 158; nb = 11; }
                            std::string label = (se.def ? se.def->name : (trf("Item #{itemId}", {{"itemId", std::to_string(se.slot.itemId)}})));
                            if (se.slot.plus > 0) label += " +" + std::to_string(se.slot.plus);
                            if (se.slot.amount > 1) label += " (x" + std::to_string(se.slot.amount) + ")";
                            SDL_SetRenderDrawColor(renderer, nr, ng, nb, 255);
                            drawScaledDebugText(renderer, shopRect.x + 52.0f, ry + 6.0f, 0.92f, label);

                            if (se.bound) {
                                SDL_SetRenderDrawColor(renderer, 248, 128, 128, 255);
                                drawScaledDebugText(renderer, shopRect.x + 52.0f, ry + 21.0f, 0.84f, tr("Bound - cannot sell"));
                            } else {
                                std::string sub = trf("Sell: +{unitPayout} {shopCurName}", {{"unitPayout", std::to_string(se.unitPayout)}, {"shopCurName", shopCurName}});
                                const std::string st = compactStats(se.def);
                                if (!st.empty()) sub += "  |  " + st;
                                SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                                drawScaledDebugText(renderer, shopRect.x + 52.0f, ry + 21.0f, 0.84f, sub);
                            }

                            const SDL_FRect sellBtn{shopRect.x + shopRect.w - 76.0f, ry + 4.0f, 60.0f, 28.0f};
                            drawPanel(renderer, sellBtn, se.bound ? 48 : 138, se.bound ? 52 : 98, se.bound ? 62 : 30, 245);
                            SDL_SetRenderDrawColor(renderer, se.bound ? 145 : 255, se.bound ? 155 : 246, se.bound ? 170 : 215, 255);
                            drawScaledDebugText(renderer, sellBtn.x + 14.0f, sellBtn.y + 10.0f, 1.0f, tr("Sell"));
                            if (!touchControlsVisible && se.def && pointInRect(lastMouseX, lastMouseY, shopRowR)) {
                                populateItemTip(*se.def, &se.slot, se.unitPayout, true);
                            }
                        }
                    }
                } else if (shopTab == 2 && hasBuyback) {
                    total = static_cast<int>(worldState.shopBuybacks.size());
                    if (total > 0) focusedShopRow = std::clamp(focusedShopRow, 0, total - 1);
                    else focusedShopRow = 0;
                    if (total > 0) {
                        const auto& fbe = worldState.shopBuybacks[static_cast<std::size_t>(focusedShopRow)];
                        auto fiit = itemCatalog.find(fbe.stack.itemId);
                        const std::string fname = (fiit != itemCatalog.end()) ? fiit->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(fbe.stack.itemId)}}));
                        summaryLine = trf("{fname}{fbe}  |  Buy back: {price} {shopCurName}", {{"fname", fname}, {"fbe", (fbe.stack.amount > 1 ? (" x" + std::to_string(fbe.stack.amount)) : "")}, {"price", std::to_string(fbe.price)}, {"shopCurName", shopCurName}});
                    }
                    for (int row = 0; row < shopPageSize; ++row) {
                        const int entryIdx = shopScrollOffset + row;
                        if (entryIdx >= total) break;
                        const auto& be = worldState.shopBuybacks[static_cast<std::size_t>(entryIdx)];
                        const float ry = shopRect.y + 66.0f + static_cast<float>(row) * 40.0f;
                        const SDL_FRect shopRowR{shopRect.x + 12.0f, ry, shopRect.w - 24.0f, 36.0f};
                        const bool sFocused = (entryIdx == focusedShopRow);
                        drawPanel(renderer, shopRowR, sFocused ? 38 : 22, sFocused ? 54 : 28, sFocused ? 86 : 44, 235);
                        if (sFocused) {
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                            SDL_RenderRect(renderer, &shopRowR);
                        }
                        auto iit = itemCatalog.find(be.stack.itemId);
                        const std::string iname = (iit != itemCatalog.end()) ? iit->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(be.stack.itemId)}}));
                        if (iit != itemCatalog.end()) {
                            if (SDL_Texture* iconTex = assets->getIcon(iit->second.iconId)) {
                                SDL_FRect dst{shopRect.x + 18.0f, ry + 4.0f, 28.0f, 28.0f};
                                SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                            }
                        }
                        SDL_SetRenderDrawColor(renderer, 236, 242, 255, 255);
                        drawScaledDebugText(renderer, shopRect.x + 52.0f, ry + 6.0f, 0.92f, iname + (be.stack.amount > 1 ? (" x" + std::to_string(be.stack.amount)) : ""));
                        SDL_SetRenderDrawColor(renderer, 240, 200, 82, 255);
                        drawScaledDebugText(renderer, shopRect.x + 52.0f, ry + 21.0f, 0.84f, trf("Price: {price} {shopCurName}", {{"price", std::to_string(be.price)}, {"shopCurName", shopCurName}}));

                        const SDL_FRect buyBtn{shopRect.x + shopRect.w - 76.0f, ry + 4.0f, 60.0f, 28.0f};
                        drawPanel(renderer, buyBtn, 40, 108, 72, 245);
                        SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                        drawScaledDebugText(renderer, buyBtn.x + 18.0f, buyBtn.y + 10.0f, 1.0f, tr("Buy"));
                        if (!touchControlsVisible && iit != itemCatalog.end() && pointInRect(lastMouseX, lastMouseY, shopRowR)) {
                            populateItemTip(iit->second, &be.stack, be.price, true);
                        }
                    }
                } else if (sit != shopCatalog.end()) {
                    const auto& shop = sit->second;
                    total = static_cast<int>(shop.entries.size());
                    if (total > 0) focusedShopRow = std::clamp(focusedShopRow, 0, total - 1);
                    else focusedShopRow = 0;
                    if (total > 0) {
                        const auto& fe = shop.entries[static_cast<std::size_t>(focusedShopRow)];
                        auto fiit = itemCatalog.find(fe.itemId);
                        const std::string fname = (fiit != itemCatalog.end()) ? fiit->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(fe.itemId)}}));
                        const int fBase = (fiit != itemCatalog.end()) ? fiit->second.price : 1;
                        const int fCost = (fe.priceOverride > 0) ? fe.priceOverride : std::max(1, fBase * shop.buyRatePercent / 100);
                        summaryLine = fname + "  |  " + std::to_string(fCost) + " " + shopCurName;
                        const std::string fst = (fiit != itemCatalog.end()) ? compactStats(&fiit->second) : "";
                        if (!fst.empty()) summaryLine += "  (" + fst + ")";
                    }
                    for (int row = 0; row < shopPageSize; ++row) {
                        const int entryIdx = shopScrollOffset + row;
                        if (entryIdx >= total) break;
                        const auto& entry = shop.entries[static_cast<std::size_t>(entryIdx)];
                        const float ry = shopRect.y + 66.0f + static_cast<float>(row) * 40.0f;
                        const SDL_FRect shopRowR{shopRect.x + 12.0f, ry, shopRect.w - 24.0f, 36.0f};
                        const bool sFocused = (entryIdx == focusedShopRow);
                        drawPanel(renderer, shopRowR, sFocused ? 38 : 22, sFocused ? 54 : 28, sFocused ? 86 : 44, 235);
                        if (sFocused) {
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                            SDL_RenderRect(renderer, &shopRowR);
                        }
                        auto iit = itemCatalog.find(entry.itemId);
                        const std::string iname = (iit != itemCatalog.end()) ? iit->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(entry.itemId)}}));
                        const int basePrice = (iit != itemCatalog.end()) ? iit->second.price : 1;
                        const int cost = (entry.priceOverride > 0) ? entry.priceOverride : std::max(1, basePrice * shop.buyRatePercent / 100);
                        if (iit != itemCatalog.end()) {
                            if (SDL_Texture* iconTex = assets->getIcon(iit->second.iconId)) {
                                SDL_FRect dst{shopRect.x + 18.0f, ry + 4.0f, 28.0f, 28.0f};
                                SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                            }
                        }
                        SDL_SetRenderDrawColor(renderer, 236, 242, 255, 255);
                        drawScaledDebugText(renderer, shopRect.x + 52.0f, ry + 6.0f, 0.92f, iname);
                        std::string priceStr = std::to_string(cost) + " " + shopCurName;
                        bool isUpgrade = false;
                        if (iit != itemCatalog.end()) {
                            std::string cmpSlot = iit->second.equipSlot;
                            if (cmpSlot.empty() && iit->second.type == "WEAPON") cmpSlot = "WEAPON";
                            if (!cmpSlot.empty()) {
                                int vScore = iit->second.attackDamage + iit->second.armorDefense;
                                for (const auto& fa : iit->second.fixedAffixes) {
                                    if (fa.stat == "ATTACK_DAMAGE" || fa.stat == "ARMOR_DEFENSE") vScore += fa.value;
                                }
                                auto eqIt = worldState.equipped.find(cmpSlot);
                                if (eqIt == worldState.equipped.end() && cmpSlot == "MAIN_HAND") eqIt = worldState.equipped.find("WEAPON");
                                if (eqIt == worldState.equipped.end() || eqIt->second.itemId <= 0) {
                                    isUpgrade = true;
                                } else if (auto eqDefIt = itemCatalog.find(eqIt->second.itemId); eqDefIt != itemCatalog.end()) {
                                    int eqScore = eqDefIt->second.attackDamage + eqDefIt->second.armorDefense;
                                    for (const auto& fa : eqDefIt->second.fixedAffixes) {
                                        if (fa.stat == "ATTACK_DAMAGE" || fa.stat == "ARMOR_DEFENSE") eqScore += fa.value;
                                    }
                                    for (const auto& ra : eqIt->second.affixes) {
                                        if (ra.stat == "ATTACK_DAMAGE" || ra.stat == "ARMOR_DEFENSE") eqScore += ra.value;
                                    }
                                    if (vScore > eqScore) isUpgrade = true;
                                }
                            }
                        }
                        SDL_SetRenderDrawColor(renderer, 240, 200, 82, 255);
                        drawScaledDebugText(renderer, shopRect.x + 52.0f, ry + 21.0f, 0.84f, priceStr);
                        if (isUpgrade) {
                            SDL_SetRenderDrawColor(renderer, 120, 245, 145, 255);
                            drawScaledDebugText(renderer, shopRect.x + 52.0f + measureUiText(priceStr) * 0.84f + 8.0f, ry + 21.0f, 0.84f, tr("[UP]"));
                        }

                        const SDL_FRect buyBtn{shopRect.x + shopRect.w - 76.0f, ry + 4.0f, 60.0f, 28.0f};
                        drawPanel(renderer, buyBtn, 40, 108, 72, 245);
                        SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                        drawScaledDebugText(renderer, buyBtn.x + 18.0f, buyBtn.y + 10.0f, 1.0f, tr("Buy"));
                        if (!touchControlsVisible && iit != itemCatalog.end() && pointInRect(lastMouseX, lastMouseY, shopRowR)) {
                            populateItemTip(iit->second, nullptr, cost, true);
                        }
                    }
                }

                // Focused item summary bar so players always know exactly what they're buying or selling.
                if (!summaryLine.empty()) {
                    const SDL_FRect sumBar{shopRect.x + 12.0f, shopRect.y + shopRect.h - 72.0f, shopRect.w - 24.0f, 22.0f};
                    drawPanel(renderer, sumBar, 10, 22, 42, 240);
                    SDL_SetRenderDrawColor(renderer, shopTab == 1 ? 253 : 165, shopTab == 1 ? 224 : 235, shopTab == 1 ? 115 : 255, 255);
                    std::string trimmedSum = summaryLine;
                    while (trimmedSum.size() > 6 && measureUiText(trimmedSum) * 0.82f > sumBar.w - 14.0f) i18n::utf8::popBack(trimmedSum);
                    drawScaledDebugText(renderer, sumBar.x + 8.0f, sumBar.y + 6.0f, 0.82f, trimmedSum);
                }

                if (shopScrollOffset > 0) {
                    drawPanel(renderer, shopPrevRect, 34, 48, 74, 235);
                    SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                    drawScaledDebugText(renderer, shopPrevRect.x + 16.0f, shopPrevRect.y + 8.0f, 0.9f, tr("Prev"));
                }
                if (shopScrollOffset + shopPageSize < total) {
                    drawPanel(renderer, shopNextRect, 34, 48, 74, 235);
                    SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                    drawScaledDebugText(renderer, shopNextRect.x + 16.0f, shopNextRect.y + 8.0f, 0.9f, tr("Next"));
                }
                if (gamepadActive) {
                    const auto gl = core::glyphLabelsFor(effectiveGlyphFamily());
                    std::string hint;
                    if (shopTab == 0) {
                        hint = trf("{south}:Buy  {west}:Sell Tab  {lb}/{rb}:Tabs  {east}:Close", {{"south", std::string(gl.south)}, {"west", gl.west}, {"lb", gl.lb}, {"rb", gl.rb}, {"east", gl.east}});
                    } else if (shopTab == 1) {
                        hint = trf("{south}:Sell 1  {west}:Sell All  {lb}/{rb}:Tabs  {east}:Close", {{"south", std::string(gl.south)}, {"west", gl.west}, {"lb", gl.lb}, {"rb", gl.rb}, {"east", gl.east}});
                    } else {
                        hint = trf("{south}:Buy Back  {lb}/{rb}:Tabs  {east}:Close", {{"south", std::string(gl.south)}, {"lb", gl.lb}, {"rb", gl.rb}, {"east", gl.east}});
                    }
                    SDL_SetRenderDrawColor(renderer, 175, 205, 235, 240);
                    drawScaledDebugText(renderer, shopRect.x + 14.0f, shopRect.y + shopRect.h - 15.0f, 0.78f, hint);
                }
            }

            if (inventoryOpen) {
                int touchInvHoldSlot = -1;
                if (longPressTipReady) {
                    const float gridX = invRect.x + 16.0f;
                    const float gridY = invRect.y + 40.0f;
                    for (int i = 0; i < 20; ++i) {
                        const int col = i % 5;
                        const int row = i / 5;
                        const SDL_FRect slotRect{gridX + col * 52.0f, gridY + row * 52.0f, 46.0f, 46.0f};
                        if (pointInRect(touchHoldX, touchHoldY, slotRect)) {
                            touchInvHoldSlot = invPage * 20 + i;
                            break;
                        }
                    }
                }
                const int tipSlotIdx = (hoveredInvSlot >= 0) ? hoveredInvSlot : ((touchInvHoldSlot >= 0) ? touchInvHoldSlot : selectedInvSlot);
                if (tipSlotIdx >= 0 && tipSlotIdx < static_cast<int>(worldState.inventorySlots.size()) &&
                    worldState.inventorySlots[static_cast<std::size_t>(tipSlotIdx)].has_value()) {
                    const auto& tipSlot = *worldState.inventorySlots[static_cast<std::size_t>(tipSlotIdx)];
                    const auto tipIt = itemCatalog.find(tipSlot.itemId);
                    if (tipIt != itemCatalog.end()) {
                        const auto& def = tipIt->second;
                        std::string tipTitle = def.name;
                        if (tipSlot.plus > 0) tipTitle += " +" + std::to_string(tipSlot.plus);

                        // Resolve comparison item currently equipped in matching slot
                        int eqAtk = 0, eqDef = 0;
                        bool hasEquippedMatch = false;
                        std::string cmpSlot = def.equipSlot;
                        if (cmpSlot.empty() && def.type == "WEAPON") cmpSlot = "WEAPON";
                        if (!cmpSlot.empty()) {
                            auto eqIt = worldState.equipped.find(cmpSlot);
                            if (eqIt == worldState.equipped.end() && cmpSlot == "MAIN_HAND") {
                                eqIt = worldState.equipped.find("WEAPON");
                            }
                            auto totalAtk = [](const world::ItemSummary& d, const protocol::InventorySlot& sl) {
                                int v = d.attackDamage;
                                for (const auto& fa : d.fixedAffixes) if (fa.stat == "ATTACK_DAMAGE") v += fa.value;
                                for (const auto& ra : sl.affixes) if (ra.stat == "ATTACK_DAMAGE") v += ra.value;
                                return v;
                            };
                            auto totalDef = [](const world::ItemSummary& d, const protocol::InventorySlot& sl) {
                                int v = d.armorDefense;
                                for (const auto& fa : d.fixedAffixes) if (fa.stat == "ARMOR_DEFENSE") v += fa.value;
                                for (const auto& ra : sl.affixes) if (ra.stat == "ARMOR_DEFENSE") v += ra.value;
                                return v;
                            };
                            if (eqIt != worldState.equipped.end() && eqIt->second.itemId > 0) {
                                if (auto eqDefIt = itemCatalog.find(eqIt->second.itemId); eqDefIt != itemCatalog.end()) {
                                    eqAtk = totalAtk(eqDefIt->second, eqIt->second);
                                    eqDef = totalDef(eqDefIt->second, eqIt->second);
                                    hasEquippedMatch = true;
                                }
                            }
                        }

                        struct StatLine { std::string text; Uint8 r; Uint8 g; Uint8 b; };
                        std::vector<StatLine> statLines;
                        if (!tipSlot.rarity.empty() && tipSlot.rarity != "normal" && tipSlot.rarity != "common") {
                            std::string rLabel = tipSlot.rarity;
                            rLabel[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(rLabel[0])));
                            Uint8 rr = 229, rg = 231, rb = 235;
                            if (tipSlot.rarity == "refined" || tipSlot.rarity == "magic") { rr = 96; rg = 165; rb = 250; }
                            else if (tipSlot.rarity == "rare" || tipSlot.rarity == "super" || tipSlot.rarity == "legendary") { rr = 250; rg = 204; rb = 21; }
                            else if (tipSlot.rarity == "relic") { rr = 251; rg = 146; rb = 60; }
                            else if (tipSlot.rarity == "unique" || tipSlot.rarity == "epic") { rr = 192; rg = 132; rb = 252; }
                            else if (tipSlot.rarity == "elite") { rr = 239; rg = 68; rb = 68; }
                            statLines.push_back({trf("Quality: {rLabel}", {{"rLabel", rLabel}}), rr, rg, rb});
                        }
                        if (tipSlot.compositionPoints > 0) {
                            statLines.push_back({trf("Comp: {compositionPoints} pts", {{"compositionPoints", std::to_string(tipSlot.compositionPoints)}}), 140, 235, 255});
                        }
                        if (!tipSlot.sockets.empty()) {
                            int filled = 0;
                            std::string sockNames;
                            for (std::size_t si = 0; si < tipSlot.sockets.size(); ++si) {
                                if (si > 0) sockNames += ", ";
                                const int gid = tipSlot.sockets[si];
                                if (gid > 0) {
                                    ++filled;
                                    auto git = itemCatalog.find(gid);
                                    sockNames += (git != itemCatalog.end()) ? git->second.name : (trf("Gem #{gid}", {{"gid", std::to_string(gid)}}));
                                } else {
                                    sockNames += tr("Empty");
                                }
                            }
                            statLines.push_back({trf("Sockets {filled}/{sockets}: {sockNames}", {{"filled", std::to_string(filled)}, {"sockets", std::to_string(tipSlot.sockets.size())}, {"sockNames", sockNames}}), 250, 215, 130});
                        }
                        if (def.levelReq > 1) {
                            const bool ok = worldState.localLevel >= def.levelReq;
                            statLines.push_back({trf("Req Lv.{levelReq}", {{"levelReq", std::to_string(def.levelReq)}}), ok ? Uint8(165) : Uint8(255), ok ? Uint8(220) : Uint8(115), ok ? Uint8(175) : Uint8(115)});
                        }
                        if (isEquippableItem(def) && !classReqSatisfied(def)) {
                            statLines.push_back({tr("Cannot equip (Class)"), 255, 115, 115});
                        }
                        int itemAtk = def.attackDamage;
                        int itemDef = def.armorDefense;
                        for (const auto& fa : def.fixedAffixes) {
                            if (fa.stat == "ATTACK_DAMAGE") itemAtk += fa.value;
                            else if (fa.stat == "ARMOR_DEFENSE") itemDef += fa.value;
                        }
                        for (const auto& ra : tipSlot.affixes) {
                            if (ra.stat == "ATTACK_DAMAGE") itemAtk += ra.value;
                            else if (ra.stat == "ARMOR_DEFENSE") itemDef += ra.value;
                        }
                        if (itemAtk > 0 || (hasEquippedMatch && eqAtk > 0)) {
                            std::string s = trf("ATK {itemAtk}", {{"itemAtk", std::to_string(itemAtk)}});
                            Uint8 sr = 235, sg = 240, sb = 250;
                            if (hasEquippedMatch && itemAtk != eqAtk) {
                                const int d = itemAtk - eqAtk;
                                s += (d > 0 ? " (+" : " (") + std::to_string(d) + ")";
                                sr = (d > 0) ? (colorblindPalette ? 96 : 120) : (colorblindPalette ? 245 : 255);
                                sg = (d > 0) ? (colorblindPalette ? 205 : 245) : (colorblindPalette ? 140 : 120);
                                sb = (d > 0) ? (colorblindPalette ? 255 : 145) : (colorblindPalette ? 40 : 120);
                            }
                            statLines.push_back({s, sr, sg, sb});
                        }
                        if (itemDef > 0 || (hasEquippedMatch && eqDef > 0)) {
                            std::string s = trf("DEF {itemDef}", {{"itemDef", std::to_string(itemDef)}});
                            Uint8 sr = 235, sg = 240, sb = 250;
                            if (hasEquippedMatch && itemDef != eqDef) {
                                const int d = itemDef - eqDef;
                                s += (d > 0 ? " (+" : " (") + std::to_string(d) + ")";
                                sr = (d > 0) ? (colorblindPalette ? 96 : 120) : (colorblindPalette ? 245 : 255);
                                sg = (d > 0) ? (colorblindPalette ? 205 : 245) : (colorblindPalette ? 140 : 120);
                                sb = (d > 0) ? (colorblindPalette ? 255 : 145) : (colorblindPalette ? 40 : 120);
                            }
                            statLines.push_back({s, sr, sg, sb});
                        }
                        auto upperId = [](std::string s) {
                            for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                            return s;
                        };
                        for (const auto& [ak, av] : def.attributeBonuses) {
                            if (av == 0) continue;
                            statLines.push_back({(av > 0 ? "+" : "") + std::to_string(av) + " " + upperId(ak), 150, 220, 255});
                        }
                        for (const auto& [vk, vv] : def.vitalMaxBonuses) {
                            if (vv == 0) continue;
                            statLines.push_back({trf("{vv}{vv2} Max {vk}", {{"vv", (vv > 0 ? "+" : "")}, {"vv2", std::to_string(vv)}, {"vk", upperId(vk)}}), 150, 240, 195});
                        }
                        if (def.unique) statLines.push_back({tr("Boss Unique (no sockets)"), 251, 146, 60});
                        auto formatAffix = [&](const std::string& stat, const std::string& statId, int value) -> std::string {
                            const std::string sign = value > 0 ? "+" : "";
                            auto pctBp = [](int bp) { const int whole = bp / 100, frac = std::abs(bp % 100) / 10; return std::to_string(whole) + (frac ? "." + std::to_string(frac) : ""); };
                            if (stat == "CRIT_CHANCE_BP") return sign + pctBp(value) + "% Crit";
                            if (stat == "DODGE_CHANCE_BP") return sign + pctBp(value) + "% Dodge";
                            if (stat == "LIFE_LEECH_PERCENT") return sign + std::to_string(value) + "% Life Leech";
                            if (stat == "MAGIC_FIND_PERCENT") return sign + std::to_string(value) + "% Magic Find";
                            if (stat == "ATTRIBUTE") return sign + std::to_string(value) + " " + upperId(statId);
                            if (stat == "VITAL_MAX") return trf("{sign}{value} Max {statId}", {{"sign", sign}, {"value", std::to_string(value)}, {"statId", upperId(statId)}});
                            if (stat == "ATTACK_DAMAGE") return trf("{sign}{value} ATK", {{"sign", sign}, {"value", std::to_string(value)}});
                            if (stat == "ARMOR_DEFENSE") return trf("{sign}{value} DEF", {{"sign", sign}, {"value", std::to_string(value)}});
                            return "";
                        };
                        for (const auto& fa : def.fixedAffixes) {
                            const std::string line = formatAffix(fa.stat, fa.statId, fa.value);
                            if (!line.empty()) statLines.push_back({line, 253, 186, 116});
                        }
                        for (const auto& ra : tipSlot.affixes) {
                            const std::string line = formatAffix(ra.stat, ra.statId, ra.value);
                            if (!line.empty()) statLines.push_back({line, 125, 211, 252});
                        }

                        std::vector<std::string> descLines;
                        if (!def.description.empty()) {
                            std::size_t pos = 0;
                            while (pos < def.description.size() && descLines.size() < 3) {
                                std::size_t end = std::min(def.description.size(), pos + 32);
                                if (end < def.description.size()) {
                                    const std::size_t sp = def.description.rfind(' ', end);
                                    if (sp != std::string::npos && sp > pos) end = sp;
                                }
                                descLines.push_back(def.description.substr(pos, end - pos));
                                pos = (end < def.description.size() && def.description[end] == ' ') ? (end + 1) : end;
                            }
                        }
                        const float tipW = 236.0f;
                        const float tipH = 54.0f + static_cast<float>(statLines.size() + descLines.size()) * 14.0f;
                        const float tipX = std::max(10.0f, invRect.x - tipW - 8.0f);
                        const float tipY = std::clamp(invRect.y + 34.0f, 10.0f, static_cast<float>(sh) - tipH - 10.0f);
                        drawPanel(renderer, SDL_FRect{tipX, tipY, tipW, tipH}, 12, 16, 26, 244);
                        SDL_SetRenderDrawColor(renderer, 250, 218, 120, 255);
                        drawScaledDebugText(renderer, tipX + 10.0f, tipY + 10.0f, 1.0f, tipTitle);
                        SDL_SetRenderDrawColor(renderer, 155, 185, 225, 255);
                        drawScaledDebugText(renderer, tipX + 10.0f, tipY + 26.0f, 1.0f,
                                            (def.type.empty() ? tr("Item") : def.type) + "  |  " + std::to_string(def.price) + " " + currencyName);
                        float dy = tipY + 42.0f;
                        for (const auto& sl : statLines) {
                            SDL_SetRenderDrawColor(renderer, sl.r, sl.g, sl.b, 255);
                            drawScaledDebugText(renderer, tipX + 10.0f, dy, 1.0f, sl.text);
                            dy += 14.0f;
                        }
                        SDL_SetRenderDrawColor(renderer, 214, 224, 240, 255);
                        for (const auto& dl : descLines) {
                            drawScaledDebugText(renderer, tipX + 10.0f, dy, 1.0f, dl);
                            dy += 14.0f;
                        }
                    }
                }
            }

            // Top-right Seamless Player-Centered Minimap
            if (minimapVisible && !inventoryOpen && map.width > 0 && map.height > 0) {
                if (SDL_Texture* activeMm = ensureMinimapFor(map)) {
                    const SDL_FRect mmBox = minimapBoxRect(sw, sh);
                    const float mmSize = mmBox.w - 8.0f;
                    drawPanel(renderer, mmBox, 8, 18, 34, isTermSkin ? 205 : 200);
                    const SDL_FRect mmDst{mmBox.x + 4.0f, mmBox.y + 4.0f, mmSize, mmSize};
                    const SDL_Rect mmClip{
                        static_cast<int>(std::floor(mmDst.x)),
                        static_cast<int>(std::floor(mmDst.y)),
                        static_cast<int>(std::ceil(mmDst.w)),
                        static_cast<int>(std::ceil(mmDst.h))
                    };
                    SDL_SetRenderClipRect(renderer, &mmClip);
                    // Up to 26 tiles each way around you. A map that stands alone (no seamless neighbours) is fitted
                    // instead: a small one fills the box, and a large one stops scrolling at its edges, so the box never
                    // shows empty space beyond the map.
                    float radarRadius = 26.0f;
                    float viewCx = localTileX + 0.5f, viewCy = localTileY + 0.5f;
                    if (nbDraws.empty()) {
                        const float w = static_cast<float>(map.width), h = static_cast<float>(map.height);
                        radarRadius = std::clamp(std::max(w, h) * 0.5f, 6.0f, 26.0f);
                        auto fitAxis = [&](float c, float size) {
                            return size <= radarRadius * 2.0f ? size * 0.5f : std::clamp(c, radarRadius, size - radarRadius);
                        };
                        viewCx = fitAxis(viewCx, w);
                        viewCy = fitAxis(viewCy, h);
                    }
                    const float pxPerTile = mmSize / (radarRadius * 2.0f);
                    const float boxCx = mmDst.x + mmSize * 0.5f;
                    const float boxCy = mmDst.y + mmSize * 0.5f;
                    auto toMm = [&](float tx, float ty) -> std::pair<float, float> {
                        return {boxCx + (tx - viewCx) * pxPerTile, boxCy + (ty - viewCy) * pxPerTile};
                    };
                    const auto [meCx, meCy] = toMm(localTileX + 0.5f, localTileY + 0.5f);

                    // Draw cached neighbor maps first, then current map
                    for (const auto& nb : nbDraws) {
                        if (!nb.map || nb.map->width <= 0 || nb.map->height <= 0) continue;
                        if (SDL_Texture* nbTex = ensureMinimapFor(*nb.map)) {
                            auto [nx, ny] = toMm(static_cast<float>(nb.dx), static_cast<float>(nb.dy));
                            SDL_FRect nbRect{nx, ny, static_cast<float>(nb.map->width) * pxPerTile, static_cast<float>(nb.map->height) * pxPerTile};
                            SDL_RenderTexture(renderer, nbTex, nullptr, &nbRect);
                        }
                    }
                    auto [mx0, my0] = toMm(0.0f, 0.0f);
                    SDL_FRect curRect{mx0, my0, static_cast<float>(map.width) * pxPerTile, static_cast<float>(map.height) * pxPerTile};
                    SDL_RenderTexture(renderer, activeMm, nullptr, &curRect);
                    if (render::ui::skinMode() == render::ui::SkinMode::Terminal) {
                        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                        SDL_SetRenderDrawColor(renderer, 56, 189, 248, 34);
                        for (float gx = mmDst.x + 28.0f; gx < mmDst.x + mmDst.w - 4.0f; gx += 28.0f) {
                            SDL_RenderLine(renderer, gx, mmDst.y, gx, mmDst.y + mmDst.h);
                        }
                        for (float gy = mmDst.y + 28.0f; gy < mmDst.y + mmDst.h - 4.0f; gy += 28.0f) {
                            SDL_RenderLine(renderer, mmDst.x, gy, mmDst.x + mmDst.w, gy);
                        }
                    }

                    const bool hideDistant = (!map.moral.empty() && map.moral != "SAFE_ZONE") && onCombatMap();
                    auto rvit = worldState.variables.find("radar_map_id");
                    const bool mapRevealed = (rvit != worldState.variables.end() && rvit->second == map.id);
                    constexpr float kDetectRadius = 9.0f;

                    // Discovered stairs / warps on combat maps stay marked on the minimap once seen or revealed by Radar Pulse
                    if (hideDistant) {
                        auto& seen = discoveredWarps[map.id];
                        for (int wy = 0; wy < map.height; ++wy) {
                            for (int wx = 0; wx < map.width; ++wx) {
                                const auto* cell = map.cellAt(wx, wy);
                                if (!cell || !cell->isWarp) continue;
                                if (mapRevealed || std::hypot(static_cast<float>(wx) - localTileX, static_cast<float>(wy) - localTileY) <= kDetectRadius) {
                                    seen.insert(wy * map.width + wx);
                                }
                            }
                        }
                        for (int idx : seen) {
                            const int wx = idx % map.width;
                            const int wy = idx / map.width;
                            const auto* wcell = map.cellAt(wx, wy);
                            const bool isExit = (wcell != nullptr) && world::isReturnExitWarp(*wcell, map.id, &safeZoneMapIds);
                            auto [sx, sy] = toMm(static_cast<float>(wx) + 0.5f, static_cast<float>(wy) + 0.5f);
                            if (isExit) {
                                SDL_SetRenderDrawColor(renderer, 56, 189, 248, 255);
                                SDL_FRect outer{sx - 3.0f, sy - 3.0f, 6.0f, 6.0f};
                                SDL_RenderFillRect(renderer, &outer);
                                SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
                                SDL_FRect inner{sx - 1.5f, sy - 1.5f, 3.0f, 3.0f};
                                SDL_RenderFillRect(renderer, &inner);
                            } else {
                                SDL_SetRenderDrawColor(renderer, 251, 191, 36, 255);
                                SDL_FRect outer{sx - 3.5f, sy - 3.5f, 7.0f, 7.0f};
                                SDL_RenderFillRect(renderer, &outer);
                                SDL_SetRenderDrawColor(renderer, 254, 249, 195, 255);
                                SDL_FRect inner{sx - 1.5f, sy - 1.5f, 3.0f, 3.0f};
                                SDL_RenderFillRect(renderer, &inner);
                            }
                        }
                    }

                    // Resource nodes (on-map + seamless neighbors)
                    for (const auto& [_, res] : renderResources) {
                        if (res.depleted) continue;
                        if (hideDistant && !mapRevealed &&
                            std::hypot(static_cast<float>(res.tileX) - localTileX, static_cast<float>(res.tileY) - localTileY) > kDetectRadius) {
                            continue;
                        }
                        auto [rx, ry] = toMm(static_cast<float>(res.tileX) + 0.5f, static_cast<float>(res.tileY) + 0.5f);
                        SDL_SetRenderDrawColor(renderer, 90, 210, 125, 220);
                        SDL_FRect rDot{rx - 1.0f, ry - 1.0f, 2.0f, 2.0f};
                        SDL_RenderFillRect(renderer, &rDot);
                    }

                    // NPCs on current map + seamless neighbors
                    auto drawNpcDot = [&](float vx, float vy, const state::NpcEntity& ne) {
                        auto qit = worldState.npcQuestMarkers.find(ne.npcId);
                        const bool hasQuestDot = (qit != worldState.npcQuestMarkers.end() &&
                            (qit->second == "AVAILABLE" || qit->second == "TURN_IN"));
                        auto [nx, ny] = toMm(vx + 0.5f, vy + 0.5f);
                        bool isPortalPoi = false;
                        bool isBankPoi = false;
                        bool isShopPoi = false;
                        if (!hasQuestDot && !isHostileNpc(ne)) {
                            if (auto nit = npcCatalog.find(ne.npcId); nit != npcCatalog.end()) {
                                const std::string& beh = nit->second.behavior;
                                if (beh == "BANKER") isBankPoi = true;
                                else if (beh == "SHOPKEEPER" || beh == "SHOP" || beh == "VENDOR") isShopPoi = true;
                                std::string lname = nit->second.name;
                                for (char& ch : lname) {
                                    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
                                }
                                if (lname.find("gate") != std::string::npos ||
                                    lname.find("portal") != std::string::npos || lname.find("shrine") != std::string::npos) {
                                    isPortalPoi = true;
                                }
                            }
                        }
                        if (hasQuestDot) {
                            SDL_SetRenderDrawColor(renderer, 14, 18, 26, 235);
                            SDL_FRect qBg{nx - 4.0f, ny - 4.0f, 8.0f, 8.0f};
                            SDL_RenderFillRect(renderer, &qBg);
                            SDL_SetRenderDrawColor(renderer, 255, 224, 72, 255);
                            SDL_FRect dot{nx - 2.75f, ny - 2.75f, 5.5f, 5.5f};
                            SDL_RenderFillRect(renderer, &dot);
                        } else if (isPortalPoi) {
                            SDL_SetRenderDrawColor(renderer, 56, 189, 248, 255);
                            SDL_FRect dot{nx - 2.5f, ny - 2.5f, 5.0f, 5.0f};
                            SDL_RenderFillRect(renderer, &dot);
                            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
                            SDL_FRect core{nx - 1.0f, ny - 1.0f, 2.0f, 2.0f};
                            SDL_RenderFillRect(renderer, &core);
                        } else if (isBankPoi) {
                            SDL_SetRenderDrawColor(renderer, 251, 191, 36, 255);
                            SDL_FRect dot{nx - 2.25f, ny - 2.25f, 4.5f, 4.5f};
                            SDL_RenderFillRect(renderer, &dot);
                        } else if (isShopPoi) {
                            SDL_SetRenderDrawColor(renderer, 52, 211, 153, 255);
                            SDL_FRect dot{nx - 2.0f, ny - 2.0f, 4.0f, 4.0f};
                            SDL_RenderFillRect(renderer, &dot);
                        } else if (isHostileNpc(ne)) {
                            SDL_SetRenderDrawColor(renderer, colorblindPalette ? 245 : 235, colorblindPalette ? 132 : 78, colorblindPalette ? 32 : 78, 255);
                            SDL_FRect dot{nx - 1.5f, ny - 1.5f, 3.0f, 3.0f};
                            SDL_RenderFillRect(renderer, &dot);
                        } else {
                            SDL_SetRenderDrawColor(renderer, colorblindPalette ? 96 : 250, colorblindPalette ? 200 : 205, colorblindPalette ? 255 : 85, 255);
                            SDL_FRect dot{nx - 1.5f, ny - 1.5f, 3.0f, 3.0f};
                            SDL_RenderFillRect(renderer, &dot);
                        }
                    };
                    for (const auto& [_, ne] : worldState.npcs) {
                        if (!ne.alive) continue;
                        const bool isCompanion = ne.instanceId.rfind("companion-", 0) == 0;
                        if (hideDistant && !mapRevealed && !isCompanion &&
                            std::hypot(ne.visX - localTileX, ne.visY - localTileY) > kDetectRadius) {
                            continue;
                        }
                        drawNpcDot(ne.visX, ne.visY, ne);
                    }
                    for (const auto& sm : worldState.seamMaps) {
                        auto oit = worldState.neighborOffsets.find(sm.mapId);
                        if (oit == worldState.neighborOffsets.end()) continue;
                        const float odx = static_cast<float>(oit->second.dx);
                        const float ody = static_cast<float>(oit->second.dy);
                        for (const auto& sn : sm.npcs) {
                            if (!sn.alive) continue;
                            const auto mit = worldState.seamMotion.find("n:" + sn.instanceId);
                            const float vx = (mit != worldState.seamMotion.end() ? mit->second.visX : (sn.subPixel ? sn.pixelX / 32.0f : static_cast<float>(sn.tileX))) + odx;
                            const float vy = (mit != worldState.seamMotion.end() ? mit->second.visY : (sn.subPixel ? sn.pixelY / 32.0f : static_cast<float>(sn.tileY))) + ody;
                            state::NpcEntity tmp;
                            tmp.npcId = sn.npcId;
                            tmp.name = sn.name;
                            tmp.alive = sn.alive;
                            tmp.maxHp = std::max(1, sn.maxHp);
                            drawNpcDot(vx, vy, tmp);
                        }
                        for (const auto& sp : sm.players) {
                            const auto mit = worldState.seamMotion.find("p:" + sp.characterId);
                            const float px = (mit != worldState.seamMotion.end() ? mit->second.visX : (sp.position.subPixel ? sp.position.pixelX / 32.0f : static_cast<float>(sp.position.tileX))) + odx;
                            const float py = (mit != worldState.seamMotion.end() ? mit->second.visY : (sp.position.subPixel ? sp.position.pixelY / 32.0f : static_cast<float>(sp.position.tileY))) + ody;
                            auto [dx, dy] = toMm(px + 0.5f, py + 0.5f);
                            SDL_SetRenderDrawColor(renderer, 110, 240, 140, 255);
                            SDL_FRect dot{dx - 2.0f, dy - 2.0f, 4.0f, 4.0f};
                            SDL_RenderFillRect(renderer, &dot);
                        }
                    }

                    const Uint8 qPulse = static_cast<Uint8>(185.0f + 70.0f * std::sin(static_cast<float>(nowMs) * 0.008f));
                    for (const auto& qg : worldState.questGuides) {
                        float qx = static_cast<float>(qg.tileX);
                        float qy = static_cast<float>(qg.tileY);
                        if (qg.mapId != 0 && qg.mapId != map.id) {
                            auto oit = worldState.neighborOffsets.find(qg.mapId);
                            if (oit == worldState.neighborOffsets.end()) continue;
                            qx += static_cast<float>(oit->second.dx);
                            qy += static_cast<float>(oit->second.dy);
                        }
                        auto [gx, gy] = toMm(qx + 0.5f, qy + 0.5f);
                        SDL_SetRenderDrawColor(renderer, 255, 224, 92, qPulse);
                        SDL_FRect qDot{gx - 2.5f, gy - 2.5f, 5.0f, 5.0f};
                        SDL_RenderFillRect(renderer, &qDot);
                    }
                    for (const auto& [pid, pe] : worldState.players) {
                        if (pid == worldState.localCharacterId) continue;
                        auto [px, py] = toMm(pe.visX + 0.5f, pe.visY + 0.5f);
                        SDL_SetRenderDrawColor(renderer, 110, 240, 140, 255);
                        SDL_FRect dot{px - 2.0f, py - 2.0f, 4.0f, 4.0f};
                        SDL_RenderFillRect(renderer, &dot);
                    }

                    // Camera FOV cone + North indicator on the minimap
                    if (cameraTilt != 0) {
                        auto [meCx, meCy] = toMm(localTileX + 0.5f, localTileY + 0.5f);
                        const float fovHalf = 0.52f;
                        const float coneR = 24.0f;
                        const SDL_FColor cApex{0.22f, 0.91f, 1.0f, 0.34f};
                        const SDL_FColor cEdge{0.22f, 0.91f, 1.0f, 0.02f};
                        SDL_Vertex cv[5]{};
                        cv[0] = {{meCx, meCy}, cApex, {0.0f, 0.0f}};
                        for (int s = 0; s < 4; ++s) {
                            const float ang = cameraYawRad - fovHalf + (2.0f * fovHalf) * (static_cast<float>(s) / 3.0f);
                            cv[s + 1] = {{meCx + std::sin(ang) * coneR, meCy - std::cos(ang) * coneR}, cEdge, {0.0f, 0.0f}};
                        }
                        const int cIdx[9] = {0, 1, 2, 0, 2, 3, 0, 3, 4};
                        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                        SDL_RenderGeometry(renderer, nullptr, cv, 5, cIdx, 9);
                        SDL_SetRenderDrawColor(renderer, 180, 238, 255, 195);
                        drawScaledDebugText(renderer, mmDst.x + mmSize * 0.5f - 3.0f, mmDst.y + 3.0f, 0.85f, "N");
                    }

                    // Directional facing triangle arrow for the local player on the minimap
                    {
                        float dirX = 0.0f, dirY = 1.0f;
                        switch (protocol::primaryCardinal(localDir)) {
                            case protocol::Direction::LEFT: dirX = -1.0f; dirY = 0.0f; break;
                            case protocol::Direction::RIGHT: dirX = 1.0f; dirY = 0.0f; break;
                            case protocol::Direction::UP: dirX = 0.0f; dirY = -1.0f; break;
                            case protocol::Direction::DOWN: dirX = 0.0f; dirY = 1.0f; break;
                            default: break;
                        }
                        const float perpX = -dirY, perpY = dirX;
                        const float tip = 6.0f, back = 4.0f, wing = 4.5f;
                        const SDL_FColor arrowCol{0.31f, 0.92f, 1.0f, 1.0f};
                        const SDL_FColor outCol{0.05f, 0.08f, 0.14f, 0.95f};
                        SDL_Vertex av[6] = {
                            {{meCx + dirX * (tip + 1.5f), meCy + dirY * (tip + 1.5f)}, outCol, {0, 0}},
                            {{meCx - dirX * (back + 1.0f) + perpX * (wing + 1.5f), meCy - dirY * (back + 1.0f) + perpY * (wing + 1.5f)}, outCol, {0, 0}},
                            {{meCx - dirX * (back + 1.0f) - perpX * (wing + 1.5f), meCy - dirY * (back + 1.0f) - perpY * (wing + 1.5f)}, outCol, {0, 0}},
                            {{meCx + dirX * tip, meCy + dirY * tip}, arrowCol, {0, 0}},
                            {{meCx - dirX * back + perpX * wing, meCy - dirY * back + perpY * wing}, arrowCol, {0, 0}},
                            {{meCx - dirX * back - perpX * wing, meCy - dirY * back - perpY * wing}, arrowCol, {0, 0}}
                        };
                        const int aIdx[6] = {0, 1, 2, 3, 4, 5};
                        SDL_RenderGeometry(renderer, nullptr, av, 6, aIdx, 6);
                    }
                    SDL_SetRenderClipRect(renderer, nullptr);

                    // Compact zone + coordinate badge tucked beneath minimap
                    const std::string zoneName = map.name.empty() ? (trf("Map {map}", {{"map", std::to_string(map.id)}})) : map.name;
                    const std::string coordText = zoneName + " (" +
                        std::to_string(static_cast<int>(std::floor(localTileX + 0.5f))) + "," +
                        std::to_string(static_cast<int>(std::floor(localTileY + 0.5f))) + ")";
                    // Badge width follows its text (8 px a glyph), so long zone names are not cut. With touch
                    // controls the badges sit left of the minimap: the column under it belongs to the action cluster.
                    // Measured with the real font: a long name drops the coordinates first, then is shortened to fit.
                    const float maxBadgeTextW = touchControlsVisible ? 230.0f : 280.0f;
                    std::string clippedCoord = coordText;
                    if (measureUiText(clippedCoord) > maxBadgeTextW) clippedCoord = zoneName;
                    if (measureUiText(clippedCoord) > maxBadgeTextW) {
                        while (clippedCoord.size() > 4 && measureUiText(clippedCoord + "...") > maxBadgeTextW) i18n::utf8::popBack(clippedCoord);
                        clippedCoord += "...";
                    }
                    float badgeW = std::max(mmBox.w, measureUiText(clippedCoord) + 14.0f);
                    const bool portraitHud = portraitTouchLayout(sw, sh);
                    float badgeX = mmBox.x + mmBox.w - badgeW;
                    float badgeY = mmBox.y + mmBox.h + 4.0f;
                    if (touchControlsVisible) {
                        // Phones: the place name sits in a band inside the minimap (top-left in Terminal skin, bottom otherwise).
                        constexpr float kBandScale = 0.78f;
                        std::string inName = zoneName;
                        const float bandW = mmBox.w - 8.0f;
                        const auto bandTextW = [&](const std::string& t) { return measureUiText(t) * kBandScale; };
                        if (bandTextW(inName) > bandW - 6.0f) {
                            while (inName.size() > 3 && bandTextW(inName + "..") > bandW - 6.0f) i18n::utf8::popBack(inName);
                            inName += "..";
                        }
                        const float bandY = isTermSkin ? (mmBox.y + 4.0f) : (mmBox.y + mmBox.h - 18.0f);
                        const SDL_FRect band{mmBox.x + 4.0f, bandY, bandW, 14.0f};
                        SDL_SetRenderDrawColor(renderer, 8, 18, 34, isTermSkin ? 195 : 200);
                        SDL_RenderFillRect(renderer, &band);
                        SDL_SetRenderDrawColor(renderer, 103, 232, 249, 255);
                        drawScaledDebugText(renderer, isTermSkin ? (band.x + 4.0f) : (band.x + (band.w - bandTextW(inName)) * 0.5f), band.y + 2.0f, kBandScale, inName);
                        badgeW = mmBox.w;
                        badgeX = mmBox.x;
                        badgeY = portraitHud ? (mmBox.y + mmBox.h + 48.0f) : (mmBox.y + mmBox.h - 20.0f);
                    } else {
                        render::ui::drawFantasyPanel(renderer, SDL_FRect{badgeX, badgeY, badgeW, 20.0f}, 10, 14, 22, 205, false);
                        SDL_SetRenderDrawColor(renderer, 220, 230, 248, 255);
                        drawScaledDebugText(renderer, badgeX + 6.0f, badgeY + 6.0f, 1.0f, clippedCoord);
                    }

                    if (!online || !ws.isActive()) {
                        const float offY = badgeY + 24.0f;
                        const float offW = 120.0f;
                        const float offX = badgeX + badgeW - offW;
                        render::ui::drawFantasyPanel(renderer, SDL_FRect{offX, offY, offW, 18.0f}, 48, 16, 20, 225, false);
                        SDL_SetRenderDrawColor(renderer, 255, 145, 145, 255);
                        drawScaledDebugText(renderer, offX + 12.0f, offY + 5.0f, 1.0f, online ? tr("Reconnecting...") : tr("Offline Mode"));
                    questCardInfoBtnRect = SDL_FRect{0.0f, 0.0f, 0.0f, 0.0f};
                    } else if (!modalOpen && !inventoryOpen && !characterOpen && !questsOpen && sh >= 300 && !worldState.quests.empty()) {
                        // Compact Pinned Quest Card directly under the minimap (with Info button for full Quest Log)
                        questCardInfoBtnRect = SDL_FRect{0.0f, 0.0f, 0.0f, 0.0f};
                        std::vector<const protocol::PlayerQuestState*> activeQs;
                        for (const auto& [_, qs] : worldState.quests) {
                            if (qs.status != "COMPLETED") activeQs.push_back(&qs);
                        }
                        if (!activeQs.empty()) {
                            std::sort(activeQs.begin(), activeQs.end(), [](const auto* a, const auto* b) {
                                return a->questId < b->questId;
                            });
                            const SDL_FRect mmBox = minimapBoxRect(sw, sh);
                            const bool mmShown = minimapVisible && !inventoryOpen && map.width > 0 && map.height > 0;
                            float qtW = std::max(badgeW, 196.0f);
                            float qtX = mmBox.x + mmBox.w - qtW;
                            float qtY = mmShown ? (mmBox.y + mmBox.h + 6.0f) : (badgeY + 26.0f);
                            int showCount = std::min(2, static_cast<int>(activeQs.size()));
                            if (touchControlsVisible) {
                                if (portraitHud) {
                                    qtW = std::min(184.0f, mmBox.w + 72.0f);
                                    qtX = mmBox.x + mmBox.w - qtW;
                                    qtY = mmShown ? (mmBox.y + mmBox.h + 46.0f) : (hudTop + 46.0f);
                                } else {
                                    qtW = 152.0f;
                                    qtX = std::max(hudLeft, mmBox.x + mmBox.w - qtW);
                                    qtY = mmShown ? (mmBox.y + mmBox.h + 6.0f) : (hudTop + 36.0f);
                                }
                                showCount = 1;
                            }
                            // Objectives wrap onto a second line rather than being cut off; the title is shortened instead.
                            const float lineMaxW = qtW - 24.0f;
                            auto wrapObjective = [&](const std::string& text) {
                                std::vector<std::string> lines;
                                std::string rest = text;
                                while (!rest.empty() && lines.size() < 2) {
                                    if (measureUiText(rest) <= lineMaxW) { lines.push_back(rest); break; }
                                    std::size_t cut = rest.size();
                                    while (cut > 1 && measureUiText(rest.substr(0, cut)) > lineMaxW) --cut;
                                    const std::size_t space = rest.rfind(' ', cut);
                                    if (space != std::string::npos && space > 2) cut = space;
                                    if (lines.size() == 1) {
                                        std::string last = rest;
                                        while (last.size() > 3 && measureUiText(last + "..") > lineMaxW) i18n::utf8::popBack(last);
                                        lines.push_back(last.size() < rest.size() ? last + ".." : last);
                                        break;
                                    }
                                    lines.push_back(rest.substr(0, cut));
                                    rest = rest.substr(cut);
                                    while (!rest.empty() && rest.front() == ' ') rest.erase(rest.begin());
                                    rest = "  " + rest;
                                }
                                return lines;
                            };
                            struct ObjLine { std::string text; bool done; };
                            std::vector<std::vector<ObjLine>> objLines(static_cast<std::size_t>(showCount));
                            int totalRows = 0;
                            for (int qi = 0; qi < showCount; ++qi) {
                                ++totalRows;
                                const auto* qs = activeQs[static_cast<std::size_t>(qi)];
                                const auto qit = questCatalog.find(qs->questId);
                                if (qit == questCatalog.end()) continue;
                                const int objCount = std::min(2, static_cast<int>(qit->second.objectives.size()));
                                for (int oi = 0; oi < objCount; ++oi) {
                                    const int cur = (static_cast<std::size_t>(oi) < qs->objectiveCounts.size()) ? qs->objectiveCounts[static_cast<std::size_t>(oi)] : 0;
                                    const int req = qit->second.objectives[static_cast<std::size_t>(oi)].requiredCount;
                                    const std::string line = "- " + qit->second.objectives[static_cast<std::size_t>(oi)].description +
                                        " (" + std::to_string(cur) + "/" + std::to_string(req) + ")";
                                    for (auto& l : wrapObjective(line)) {
                                        objLines[static_cast<std::size_t>(qi)].push_back(ObjLine{std::move(l), cur >= req});
                                        ++totalRows;
                                    }
                                }
                            }
                            if (touchControlsVisible && render::ui::skinMode() == render::ui::SkinMode::Terminal && !activeQs.empty()) {
                                const auto* qs = activeQs[0];
                                const auto qit = questCatalog.find(qs->questId);
                                std::string label = (qit != questCatalog.end()) ? qit->second.name : (trf("Quest #{questId}", {{"questId", std::to_string(qs->questId)}}));
                                std::string objLine;
                                if (qit != questCatalog.end() && !qit->second.objectives.empty()) {
                                    std::size_t pickOi = 0;
                                    for (std::size_t oi = 0; oi < qit->second.objectives.size(); ++oi) {
                                        const int c = (oi < qs->objectiveCounts.size()) ? qs->objectiveCounts[oi] : 0;
                                        if (c < qit->second.objectives[oi].requiredCount) { pickOi = oi; break; }
                                    }
                                    const int cur = (pickOi < qs->objectiveCounts.size()) ? qs->objectiveCounts[pickOi] : 0;
                                    const int req = qit->second.objectives[pickOi].requiredCount;
                                    objLine = "- " + qit->second.objectives[pickOi].description + " (" + std::to_string(cur) + "/" + std::to_string(req) + ")";
                                }
                                while (label.size() > 4 && measureUiText("> " + label) > qtW - 36.0f) {
                                    i18n::utf8::popBack(label);
                                }
                                std::vector<std::string> wrappedObj;
                                if (!objLine.empty()) wrappedObj = wrapObjective(objLine);
                                const float boxH = wrappedObj.empty() ? 24.0f : (24.0f + static_cast<float>(wrappedObj.size()) * 13.0f);
                                const SDL_FRect qcR{qtX, qtY, qtW, boxH};
                                questCardRect = qcR;
                                drawPanel(renderer, qcR, 8, 18, 34, 205);
                                SDL_SetRenderDrawColor(renderer, 103, 232, 249, 255);
                                drawScaledDebugText(renderer, qtX + 8.0f, qtY + 6.0f, 1.0f, "> " + label);
                                questCardInfoBtnRect = SDL_FRect{qtX + qtW - 23.0f, qtY + 4.0f, 17.0f, 16.0f};
                                render::ui::drawFantasyPanel(renderer, questCardInfoBtnRect, 14, 48, 72, 235, false);
                                SDL_SetRenderDrawColor(renderer, 103, 232, 249, 255);
                                drawScaledDebugText(renderer, questCardInfoBtnRect.x + 5.0f, questCardInfoBtnRect.y + 3.0f, 1.0f, "i");
                                for (std::size_t wi = 0; wi < wrappedObj.size(); ++wi) {
                                    SDL_SetRenderDrawColor(renderer, 203, 213, 225, 255);
                                    drawScaledDebugText(renderer, qtX + 8.0f, qtY + 22.0f + static_cast<float>(wi) * 13.0f, 0.85f, wrappedObj[wi]);
                                }
                            } else {
                            const float qtH = 26.0f + static_cast<float>(totalRows) * 15.0f;
                            const SDL_FRect qcR{qtX, qtY, qtW, qtH};
                            questCardRect = qcR;
                            drawWindowPanel(renderer, qcR, 205);
                            SDL_SetRenderDrawColor(renderer, 250, 218, 120, 255);
                            drawScaledDebugText(renderer, qtX + 10.0f, qtY + 7.0f, 1.0f, touchControlsVisible ? tr("Quest") : tr("Active Quests"));
                            questCardInfoBtnRect = SDL_FRect{qtX + qtW - 25.0f, qtY + 4.0f, 20.0f, 16.0f};
                            drawPanel(renderer, questCardInfoBtnRect, 24, 52, 86, 235);
                            SDL_SetRenderDrawColor(renderer, 165, 243, 252, 255);
                            SDL_RenderRect(renderer, &questCardInfoBtnRect);
                            drawScaledDebugText(renderer, questCardInfoBtnRect.x + 6.5f, questCardInfoBtnRect.y + 3.0f, 1.0f, "i");
                            float rowY = qtY + 24.0f;
                            for (int qi = 0; qi < showCount; ++qi) {
                                const auto* qs = activeQs[static_cast<std::size_t>(qi)];
                                const auto qit = questCatalog.find(qs->questId);
                                std::string qTitle = (qit != questCatalog.end()) ? qit->second.name : (trf("Quest #{questId}", {{"questId", std::to_string(qs->questId)}}));
                                bool allDone = false;
                                if (qit != questCatalog.end() && !qit->second.objectives.empty()) {
                                    allDone = true;
                                    for (std::size_t oi = 0; oi < qit->second.objectives.size(); ++oi) {
                                        const int c = (oi < qs->objectiveCounts.size()) ? qs->objectiveCounts[oi] : 0;
                                        if (c < qit->second.objectives[oi].requiredCount) { allDone = false; break; }
                                    }
                                }
                                if (measureUiText(qTitle) > qtW - 20.0f) {
                                    while (qTitle.size() > 3 && measureUiText(qTitle + "..") > qtW - 20.0f) i18n::utf8::popBack(qTitle);
                                    qTitle += "..";
                                }
                                SDL_SetRenderDrawColor(renderer, allDone ? 120 : 238, allDone ? 245 : 244, allDone ? 165 : 255, 255);
                                drawScaledDebugText(renderer, qtX + 10.0f, rowY, 1.0f, qTitle);
                                rowY += 15.0f;
                                for (const auto& ol : objLines[static_cast<std::size_t>(qi)]) {
                                    SDL_SetRenderDrawColor(renderer, ol.done ? 120 : 175, ol.done ? 240 : 198, ol.done ? 155 : 230, 255);
                                    drawScaledDebugText(renderer, qtX + 14.0f, rowY, 1.0f, ol.text);
                                    rowY += 15.0f;
                                }
                            }
                            }
                        }
                    }
                }
            }

            // Quest Log Panel
            if (questsOpen) {
                drawWindowPanel(renderer, questRect, 248);
                drawModalHeader(renderer, questRect, tr("Quest Log"), questCloseRect);

                if (worldState.quests.empty()) {
                    SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                    drawScaledDebugText(renderer, questRect.x + 14.0f, questRect.y + 46.0f, 1.0f, tr("No active or completed quests."));
                } else {
                    std::vector<const protocol::PlayerQuestState*> qList;
                    for (const auto& [_, qs] : worldState.quests) qList.push_back(&qs);
                    std::sort(qList.begin(), qList.end(), [](const auto* a, const auto* b) {
                        const bool aDone = (a->status == "COMPLETED");
                        const bool bDone = (b->status == "COMPLETED");
                        if (aDone != bDone) return !aDone;
                        return a->questId < b->questId;
                    });
                    const int qTotal = static_cast<int>(qList.size());
                    const int qFocus = std::clamp(focusedQuestIdx, 0, qTotal - 1);
                    int qStart = 0;
                    if (qTotal > 0) {
                        auto estQuestH = [&](int qi) {
                            const auto* qPtr = qList[static_cast<std::size_t>(qi)];
                            float h = 20.0f;
                            if (qPtr->status != "COMPLETED") {
                                auto qit2 = questCatalog.find(qPtr->questId);
                                if (qit2 != questCatalog.end()) h += static_cast<float>(qit2->second.objectives.size()) * 14.0f;
                            }
                            return h;
                        };
                        const float maxQuestH = std::max(40.0f, questRect.h - 68.0f);
                        float used = 0.0f;
                        qStart = qFocus;
                        while (qStart > 0 && used + estQuestH(qStart - 1) <= maxQuestH) {
                            used += estQuestH(qStart);
                            --qStart;
                        }
                        if (qStart > 0 && used + estQuestH(qStart) > maxQuestH) qStart = qFocus;
                    }
                    float qy = questRect.y + 44.0f;
                    for (int qIdx = qStart; qIdx < qTotal; ++qIdx) {
                        const auto* qs = qList[static_cast<std::size_t>(qIdx)];
                        if (qy > questRect.y + questRect.h - 24.0f) break;
                        const bool qFocused = gamepadActive && (qIdx == qFocus);
                        if (qFocused) {
                            const SDL_FRect qfR{questRect.x + 10.0f, qy - 2.0f, questRect.w - 20.0f, 16.0f};
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 240);
                            SDL_RenderRect(renderer, &qfR);
                        }
                        const auto qit = questCatalog.find(qs->questId);
                        const std::string qname = (qit != questCatalog.end()) ? qit->second.name : (trf("Quest #{questId}", {{"questId", std::to_string(qs->questId)}}));
                        const bool done = (qs->status == "COMPLETED");
                        bool ready = false;
                        if (!done && qit != questCatalog.end() && !qit->second.objectives.empty()) {
                            ready = true;
                            for (std::size_t oi = 0; oi < qit->second.objectives.size(); ++oi) {
                                const int c = (oi < qs->objectiveCounts.size()) ? qs->objectiveCounts[oi] : 0;
                                if (c < qit->second.objectives[oi].requiredCount) { ready = false; break; }
                            }
                        }
                        SDL_SetRenderDrawColor(renderer, (done || ready) ? 120 : 250, (done || ready) ? 235 : 215, (done || ready) ? 150 : 105, 255);
                        const std::string tag = done ? tr("[Done] ") : (ready ? tr("[Ready] ") : tr("[Active] "));
                        drawScaledDebugText(renderer, questRect.x + 14.0f, qy, 1.0f, tag + qname);
                        qy += 16.0f;
                        if (!done && qit != questCatalog.end()) {
                            for (std::size_t oi = 0; oi < qit->second.objectives.size(); ++oi) {
                                if (qy > questRect.y + questRect.h - 18.0f) break;
                                const int cur = (oi < qs->objectiveCounts.size()) ? qs->objectiveCounts[oi] : 0;
                                const int req = qit->second.objectives[oi].requiredCount;
                                SDL_SetRenderDrawColor(renderer, 200, 216, 240, 255);
                                drawScaledDebugText(
                                    renderer,
                                    questRect.x + 24.0f,
                                    qy,
                                    1.0f,
                                    "- " + qit->second.objectives[oi].description + " (" + std::to_string(cur) + "/" + std::to_string(req) + ")"
                                );
                                qy += 14.0f;
                            }
                        }
                        qy += 4.0f;
                    }
                }
            }

            // Crafting Panel
            if (craftOpen) {
                drawWindowPanel(renderer, craftRect, 248);
                drawModalHeader(renderer, craftRect, trf("Crafting: {activeCraftingStation}", {{"activeCraftingStation", worldState.activeCraftingStation}}), craftCloseRect);

                const auto recipes = filteredRecipes();
                const int total = static_cast<int>(recipes.size());
                const int pageSize = 5;
                for (int row = 0; row < pageSize; ++row) {
                    const int idx = craftScrollOffset + row;
                    if (idx >= total) break;
                    const auto* rec = recipes[static_cast<std::size_t>(idx)];
                    const float ry = craftRect.y + 46.0f + static_cast<float>(row) * 48.0f;
                    const SDL_FRect craftRowR{craftRect.x + 12.0f, ry, craftRect.w - 24.0f, 44.0f};
                    const bool cFocused = gamepadActive && (idx == focusedCraftRow);
                    drawPanel(renderer, craftRowR, cFocused ? 38 : 22, cFocused ? 54 : 28, cFocused ? 86 : 44, 235);
                    if (cFocused) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &craftRowR);
                    }
                    if (auto iit = itemCatalog.find(rec->outputItemId); iit != itemCatalog.end()) {
                        if (SDL_Texture* iconTex = assets->getIcon(iit->second.iconId)) {
                            SDL_FRect dst{craftRect.x + 18.0f, ry + 6.0f, 32.0f, 32.0f};
                            SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                        }
                    }
                    SDL_SetRenderDrawColor(renderer, 236, 242, 255, 255);
                    drawScaledDebugText(renderer, craftRect.x + 56.0f, ry + 8.0f, 1.0f, rec->name);
                    std::ostringstream ingSs;
                    for (std::size_t k = 0; k < rec->ingredients.size() && k < 2; ++k) {
                        if (k > 0) ingSs << ", ";
                        const auto& ing = rec->ingredients[k];
                        const int have = worldState.countItem(ing.itemId);
                        const auto iit = itemCatalog.find(ing.itemId);
                        const std::string iname = (iit != itemCatalog.end()) ? iit->second.name : ("#" + std::to_string(ing.itemId));
                        ingSs << iname << " " << have << "/" << ing.amount;
                    }
                    SDL_SetRenderDrawColor(renderer, 175, 196, 226, 255);
                    drawScaledDebugText(renderer, craftRect.x + 56.0f, ry + 24.0f, 1.0f, ingSs.str());

                    const SDL_FRect craftBtn{craftRect.x + craftRect.w - 76.0f, ry + 8.0f, 62.0f, 28.0f};
                    drawPanel(renderer, craftBtn, 40, 108, 72, 245);
                    SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                    drawScaledDebugText(renderer, craftBtn.x + 12.0f, craftBtn.y + 10.0f, 1.0f, tr("Craft"));
                }
                if (craftScrollOffset > 0) {
                    drawPanel(renderer, craftPrevRect, 34, 48, 74, 235);
                    SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                    drawScaledDebugText(renderer, craftPrevRect.x + 18.0f, craftPrevRect.y + 9.0f, 1.0f, tr("Prev"));
                }
                if (craftScrollOffset + pageSize < total) {
                    drawPanel(renderer, craftNextRect, 34, 48, 74, 235);
                    SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                    drawScaledDebugText(renderer, craftNextRect.x + 18.0f, craftNextRect.y + 9.0f, 1.0f, tr("Next"));
                }
            }

            // Bank Storage Panel
            if (bankOpen) {
                drawWindowPanel(renderer, bankRect, 248);
                drawModalHeader(renderer, bankRect, tr("Bank Vault"), bankCloseRect);
                drawPanel(renderer, bankBagRect, 45, 64, 96, 235);
                SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                drawScaledDebugText(renderer, bankBagRect.x + 12.0f, bankBagRect.y + 8.0f, 1.0f, tr("Bag"));

                const float bGridX = bankRect.x + 16.0f;
                const float bGridY = bankRect.y + 40.0f;
                for (int i = 0; i < 20; ++i) {
                    const int col = i % 5;
                    const int row = i / 5;
                    const SDL_FRect slotRect{bGridX + col * 52.0f, bGridY + row * 52.0f, 46.0f, 46.0f};
                    const bool sel = (i == selectedBankSlot);
                    drawPanel(renderer, slotRect, sel ? 48 : 20, sel ? 68 : 26, sel ? 102 : 42, 240);
                    if (gamepadActive && sel) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &slotRect);
                    }
                    if (i < static_cast<int>(worldState.bankSlots.size()) &&
                        worldState.bankSlots[static_cast<std::size_t>(i)].has_value()) {
                        const auto& slot = *worldState.bankSlots[static_cast<std::size_t>(i)];
                        auto it = itemCatalog.find(slot.itemId);
                        if (it != itemCatalog.end()) {
                            if (SDL_Texture* iconTex = assets->getIcon(it->second.iconId)) {
                                SDL_FRect dst{slotRect.x + 5.0f, slotRect.y + 5.0f, 36.0f, 36.0f};
                                SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                            }
                        }
                        if (slot.amount > 1) {
                            SDL_SetRenderDrawColor(renderer, 255, 240, 170, 255);
                            drawScaledDebugText(renderer, slotRect.x + 4.0f, slotRect.y + 34.0f, 1.0f, "x" + std::to_string(slot.amount));
                        }
                    }
                }
                if (selectedBankSlot >= 0 && selectedBankSlot < static_cast<int>(worldState.bankSlots.size()) &&
                    worldState.bankSlots[static_cast<std::size_t>(selectedBankSlot)].has_value()) {
                    const auto& slot = *worldState.bankSlots[static_cast<std::size_t>(selectedBankSlot)];
                    auto it = itemCatalog.find(slot.itemId);
                    const std::string itemName = (it != itemCatalog.end()) ? it->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(slot.itemId)}}));
                    SDL_SetRenderDrawColor(renderer, 235, 242, 255, 255);
                    drawScaledDebugText(renderer, bankRect.x + 14.0f, bankRect.y + bankRect.h - 66.0f, 1.0f, itemName);
                    drawPanel(renderer, bankWithdrawRect, 40, 108, 72, 245);
                    SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                    drawScaledDebugText(renderer, bankWithdrawRect.x + 28.0f, bankWithdrawRect.y + 12.0f, 1.0f, tr("Withdraw"));
                }
            }

            // Settings & Volume Panel
            if (settingsOpen) {
                drawWindowPanel(renderer, setRect, 248);
                drawModalHeader(renderer, setRect, std::string(tr("Settings [O]  v")) + MORGANA_CLIENT_VERSION + "-" + MORGANA_BUILD_SHA, setCloseRect);

                const int bgmPct = audioEngine ? static_cast<int>(std::round(audioEngine->bgmVolume() * 100.0f)) : 0;
                const int sfxPct = audioEngine ? static_cast<int>(std::round(audioEngine->sfxVolume() * 100.0f)) : 0;
                auto drawVolRow = [&](float y, const std::string& lbl, int pct) {
                    SDL_SetRenderDrawColor(renderer, 215, 228, 248, 255);
                    drawScaledDebugText(renderer, setRect.x + 16.0f, y + 4.0f, 1.0f, lbl);
                    drawPanel(renderer, SDL_FRect{setRect.x + 170.0f, y, 28.0f, 24.0f}, 34, 48, 74, 235);
                    SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                    drawScaledDebugText(renderer, setRect.x + 180.0f, y + 6.0f, 1.0f, "-");
                    SDL_SetRenderDrawColor(renderer, 240, 215, 115, 255);
                    drawScaledDebugText(renderer, setRect.x + 216.0f, y + 5.0f, 1.0f, std::to_string(pct) + "%");
                    drawPanel(renderer, SDL_FRect{setRect.x + 280.0f, y, 28.0f, 24.0f}, 34, 48, 74, 235);
                    SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                    drawScaledDebugText(renderer, setRect.x + 289.0f, y + 6.0f, 1.0f, "+");
                };
                drawVolRow(setRect.y + 52.0f, tr("Music Volume"), bgmPct);
                drawVolRow(setRect.y + 88.0f, tr("SFX Volume"), sfxPct);

                const SDL_FRect muteBtnR{setRect.x + 16.0f, setRect.y + 124.0f, 146.0f, 28.0f};
                const SDL_FRect mmBtnR{setRect.x + 176.0f, setRect.y + 124.0f, 146.0f, 28.0f};
                const SDL_FRect nightBtnR{setRect.x + 16.0f, setRect.y + 158.0f, 146.0f, 28.0f};
                const SDL_FRect zoomBtnR{setRect.x + 176.0f, setRect.y + 158.0f, 146.0f, 28.0f};
                const SDL_FRect chatFadeBtnR{setRect.x + 16.0f, setRect.y + 192.0f, 146.0f, 28.0f};
                const SDL_FRect autoLootBtnR{setRect.x + 176.0f, setRect.y + 192.0f, 146.0f, 28.0f};
                const SDL_FRect shakeBtnR{setRect.x + 16.0f, setRect.y + 226.0f, 146.0f, 28.0f};
                const SDL_FRect rumbleBtnR{setRect.x + 176.0f, setRect.y + 226.0f, 146.0f, 28.0f};
                const SDL_FRect safeBtnR{setRect.x + 16.0f, setRect.y + 260.0f, 146.0f, 28.0f};
                auto drawToggleBtn = [&](const SDL_FRect& r, const std::string& txt, int focusIdx) {
                    drawPanel(renderer, r, 34, 48, 74, 235);
                    if (gamepadActive && focusedSettingIdx == focusIdx) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &r);
                    }
                    SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                    drawScaledDebugText(renderer, r.x + 12.0f, r.y + 8.0f, 1.0f, txt);
                };
                if (gamepadActive && (focusedSettingIdx == 0 || focusedSettingIdx == 1)) {
                    const float fy = (focusedSettingIdx == 0) ? (setRect.y + 50.0f) : (setRect.y + 86.0f);
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    const SDL_FRect rowFocus{setRect.x + 10.0f, fy, setRect.w - 20.0f, 28.0f};
                    SDL_RenderRect(renderer, &rowFocus);
                }
                drawToggleBtn(muteBtnR, (audioEngine && audioEngine->isMuted()) ? tr("Audio: Muted") : tr("Audio: On"), 2);
                drawToggleBtn(mmBtnR, minimapVisible ? tr("Minimap: On") : tr("Minimap: Off"), 3);
                drawToggleBtn(nightBtnR, nightMode ? tr("Time: Night") : tr("Time: Day"), 4);
                drawToggleBtn(zoomBtnR, trf("Zoom: {core}", {{"core", core::WorldZoom::label(zoomSetting == 0 ? core::WorldZoom::resolve(zoomSetting, sw, sh, density) : zoomSetting)}}), 5);
                drawToggleBtn(chatFadeBtnR, ephemeralChat ? tr("Chat: Fade") : tr("Chat: Always"), 6);
                drawToggleBtn(autoLootBtnR, autoLootEnabled ? tr("AutoLoot: On") : tr("AutoLoot: Off"), 7);
                drawToggleBtn(shakeBtnR, screenShakeEnabled ? tr("Shake: On") : tr("Shake: Off"), 8);
                drawToggleBtn(rumbleBtnR, rumbleEnabled ? tr("Rumble: On") : tr("Rumble: Off"), 9);
                drawToggleBtn(safeBtnR, tvSafeArea ? tr("SafeArea: On") : tr("SafeArea: Off"), 10);

                if (appearanceCatalog.has_value()) {
                    const SDL_FRect appBtnR{setRect.x + 176.0f, setRect.y + 260.0f, 146.0f, 28.0f};
                    drawPanel(renderer, appBtnR, 40, 108, 72, 245);
                    if (gamepadActive && focusedSettingIdx == 11) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &appBtnR);
                    }
                    SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                    drawScaledDebugText(renderer, appBtnR.x + 14.0f, appBtnR.y + 8.0f, 1.0f, tr("Appearance [G]"));
                }
                const SDL_FRect autoPotBtnR{setRect.x + 16.0f, setRect.y + 298.0f, 146.0f, 28.0f};
                const std::string autoPotTxt = (autoPotionThresholdPercent > 0)
                    ? (trf("AutoPot: {autoPotionThresholdPercent}%", {{"autoPotionThresholdPercent", std::to_string(autoPotionThresholdPercent)}}))
                    : tr("AutoPot: Off");
                drawToggleBtn(autoPotBtnR, autoPotTxt, 12);
                const SDL_FRect cbBtnR{setRect.x + 176.0f, setRect.y + 298.0f, 146.0f, 28.0f};
                drawToggleBtn(cbBtnR, colorblindPalette ? tr("CB Mode: On") : tr("CB Mode: Off"), 13);
                const SDL_FRect camBtnR{setRect.x + 16.0f, setRect.y + 336.0f, 146.0f, 28.0f};
                drawToggleBtn(camBtnR, cameraTilt == 0 ? tr("Camera: Flat") : (cameraTilt == 1 ? tr("Camera: Tilted") : tr("Camera: Steep")), 14);
                const SDL_FRect crtBtnR{setRect.x + 176.0f, setRect.y + 336.0f, 146.0f, 28.0f};
                drawToggleBtn(crtBtnR, crtOverlay ? tr("CRT: On") : tr("CRT: Off"), 15);
                const SDL_FRect redMotionBtnR{setRect.x + 16.0f, setRect.y + 374.0f, 146.0f, 28.0f};
                drawToggleBtn(redMotionBtnR, reducedMotion ? tr("RedMotion: On") : tr("RedMotion: Off"), 16);
                const SDL_FRect hcBtnR{setRect.x + 176.0f, setRect.y + 374.0f, 146.0f, 28.0f};
                drawToggleBtn(hcBtnR, highContrast ? tr("Contrast: High") : tr("Contrast: Std"), 17);
                const SDL_FRect captionsBtnR{setRect.x + 16.0f, setRect.y + 412.0f, 146.0f, 28.0f};
                drawToggleBtn(captionsBtnR, soundCaptions ? tr("Captions: On") : tr("Captions: Off"), 18);
                const SDL_FRect controlsBtnR{setRect.x + 176.0f, setRect.y + 412.0f, 146.0f, 28.0f};
                drawToggleBtn(controlsBtnR, tr("Controls..."), 19);
                const SDL_FRect languageBtnR{setRect.x + 16.0f, setRect.y + 450.0f, 306.0f, 28.0f};
                drawToggleBtn(languageBtnR, trf("Language: {language}", {{"language", currentLanguageName()}}), 20);
                const SDL_FRect logoutBtnR{setRect.x + 16.0f, setRect.y + 488.0f, 306.0f, 30.0f};
                drawPanel(renderer, logoutBtnR, 128, 38, 46, 245);
                if (gamepadActive && focusedSettingIdx == 21) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &logoutBtnR);
                }
                SDL_SetRenderDrawColor(renderer, 255, 232, 232, 255);
                drawScaledDebugText(renderer, logoutBtnR.x + 124.0f, logoutBtnR.y + 9.0f, 1.0f, tr("Log Out"));
            }

            // Controller Mapping Panel
            if (controlsOpen) {
                drawWindowPanel(renderer, controlsRect, 248);
                drawModalHeader(renderer, controlsRect, tr("Controller Mapping"), controlsCloseRect);
                const auto fam = effectiveGlyphFamily();
                const char* padName = gamepad ? SDL_GetGamepadName(gamepad) : nullptr;
                const std::string statusLine = padName
                    ? (std::string(tr("Controller: ")) + padName)
                    : tr("No controller connected (bindings still saved)");
                SDL_SetRenderDrawColor(renderer, 175, 200, 230, 255);
                drawScaledDebugText(renderer, controlsRect.x + 16.0f, controlsRect.y + 46.0f, 1.0f, clipChars(statusLine, 62));

                const std::string glyphLabel = gamepadMapping.glyphOverride == 1 ? tr("Glyphs: Xbox")
                    : gamepadMapping.glyphOverride == 2 ? tr("Glyphs: PS")
                    : gamepadMapping.glyphOverride == 3 ? tr("Glyphs: Nintendo") : tr("Glyphs: Auto");
                const SDL_FRect glyphBtnR{controlsRect.x + 16.0f, controlsRect.y + 72.0f, 166.0f, 28.0f};
                drawPanel(renderer, glyphBtnR, 34, 48, 74, 235);
                if (gamepadActive && focusedControlRow == -3) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &glyphBtnR);
                }
                SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                drawScaledDebugText(renderer, glyphBtnR.x + 10.0f, glyphBtnR.y + 8.0f, 1.0f, glyphLabel);

                SDL_SetRenderDrawColor(renderer, 215, 228, 248, 255);
                drawScaledDebugText(renderer, controlsRect.x + 196.0f, controlsRect.y + 80.0f, 1.0f, tr("Deadzone"));
                const SDL_FRect dzMinusR{controlsRect.x + 286.0f, controlsRect.y + 72.0f, 28.0f, 28.0f};
                const SDL_FRect dzPlusR{controlsRect.x + 368.0f, controlsRect.y + 72.0f, 28.0f, 28.0f};
                drawPanel(renderer, dzMinusR, 34, 48, 74, 235);
                drawPanel(renderer, dzPlusR, 34, 48, 74, 235);
                if (gamepadActive && focusedControlRow == -2) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &dzMinusR);
                    SDL_RenderRect(renderer, &dzPlusR);
                }
                SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                drawScaledDebugText(renderer, dzMinusR.x + 10.0f, dzMinusR.y + 8.0f, 1.0f, "-");
                drawScaledDebugText(renderer, dzPlusR.x + 9.0f, dzPlusR.y + 8.0f, 1.0f, "+");
                const int dzPct = static_cast<int>(std::round(gamepadMapping.stickDeadzone * 100.0f));
                SDL_SetRenderDrawColor(renderer, 240, 215, 115, 255);
                drawScaledDebugText(renderer, controlsRect.x + 324.0f, controlsRect.y + 80.0f, 1.0f, std::to_string(dzPct) + "%");

                const SDL_FRect resetBtnR{controlsRect.x + 410.0f, controlsRect.y + 72.0f, 134.0f, 28.0f};
                drawPanel(renderer, resetBtnR, 88, 42, 48, 235);
                if (gamepadActive && focusedControlRow == -1) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &resetBtnR);
                }
                SDL_SetRenderDrawColor(renderer, 255, 232, 232, 255);
                drawScaledDebugText(renderer, resetBtnR.x + 14.0f, resetBtnR.y + 8.0f, 1.0f, tr("Reset Defaults"));

                const float colW = (controlsRect.w - 44.0f) * 0.5f;
                for (std::size_t i = 0; i < core::GamepadMapping::kActionCount; ++i) {
                    const auto act = static_cast<core::GamepadAction>(i);
                    const int col = static_cast<int>(i / 6);
                    const int row = static_cast<int>(i % 6);
                    const float rx = controlsRect.x + 16.0f + static_cast<float>(col) * (colW + 12.0f);
                    const float ry = controlsRect.y + 114.0f + static_cast<float>(row) * 44.0f;
                    SDL_SetRenderDrawColor(renderer, 215, 228, 248, 255);
                    drawScaledDebugText(renderer, rx, ry + 12.0f, 1.0f, core::GamepadMapping::actionLabel(act));

                    const bool isListening = listeningAction.has_value() && *listeningAction == act;
                    const SDL_FRect bindBtnR{rx + colW - 110.0f, ry + 4.0f, 108.0f, 30.0f};
                    drawPanel(renderer, bindBtnR, isListening ? 110 : 34, isListening ? 88 : 48, isListening ? 30 : 74, 240);
                    if (isListening || (gamepadActive && focusedControlRow == static_cast<int>(i))) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &bindBtnR);
                    }
                    const std::string btnText = isListening
                        ? tr("Press btn...")
                        : core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(act), fam);
                    SDL_SetRenderDrawColor(renderer, isListening ? 255 : 235, isListening ? 235 : 244, isListening ? 140 : 255, 255);
                    drawScaledDebugText(renderer, bindBtnR.x + 10.0f, bindBtnR.y + 9.0f, 1.0f, btnText);
                }

                SDL_SetRenderDrawColor(renderer, 165, 185, 215, 255);
                drawScaledDebugText(
                    renderer,
                    controlsRect.x + 16.0f,
                    controlsRect.y + controlsRect.h - 24.0f,
                    1.0f,
                    listeningAction.has_value() ? tr("Press any controller button/trigger (Esc to cancel)") : tr("Click an action or press South to rebind")
                );
            }

            // Appearance Customizer Panel
            if (appearanceOpen && appearanceCatalog.has_value()) {
                drawWindowPanel(renderer, appRect, 248);
                drawModalHeader(renderer, appRect, tr("Appearance [G]"), appCloseRect);

                static const char* kAppLabels[8] = {N_("Skin"), N_("Hair"), N_("Hair Col"), N_("Shirt"), N_("Shirt Col"), N_("Pants"), N_("Pants Col"), N_("Eyes")};
                for (int row = 0; row < 8; ++row) {
                    const float ry = appRect.y + 46.0f + static_cast<float>(row) * 32.0f;
                    const bool appFoc = gamepadActive && (focusedAppearanceRow == row);
                    SDL_SetRenderDrawColor(renderer, appFoc ? 250 : 215, appFoc ? 215 : 228, appFoc ? 110 : 248, 255);
                    drawScaledDebugText(renderer, appRect.x + 16.0f, ry + 6.0f, 1.0f, tr(kAppLabels[row]));
                    drawPanel(renderer, SDL_FRect{appRect.x + 132.0f, ry, 28.0f, 24.0f}, appFoc ? 52 : 34, appFoc ? 68 : 48, appFoc ? 104 : 74, 235);
                    SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                    drawScaledDebugText(renderer, appRect.x + 142.0f, ry + 6.0f, 1.0f, "<");
                    drawPanel(renderer, SDL_FRect{appRect.x + 168.0f, ry, 28.0f, 24.0f}, appFoc ? 52 : 34, appFoc ? 68 : 48, appFoc ? 104 : 74, 235);
                    SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                    drawScaledDebugText(renderer, appRect.x + 178.0f, ry + 6.0f, 1.0f, ">");
                    if (appFoc) {
                        const SDL_FRect rowR{appRect.x + 12.0f, ry - 2.0f, 188.0f, 28.0f};
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &rowR);
                    }
                }
                if (previewTex) {
                    const float pw = static_cast<float>(game.sprites.cellWidth) * 2.0f;
                    const float ph = static_cast<float>(game.sprites.cellHeight) * 2.0f;
                    SDL_FRect dst{appRect.x + 250.0f, appRect.y + 82.0f, pw, ph};
                    SDL_RenderTexture(renderer, previewTex, nullptr, &dst);
                }
                const SDL_FRect randB{appRect.x + 16.0f, appRect.y + appRect.h - 42.0f, 130.0f, 30.0f};
                const SDL_FRect saveB{appRect.x + appRect.w - 146.0f, appRect.y + appRect.h - 42.0f, 130.0f, 30.0f};
                drawPanel(renderer, randB, 45, 64, 96, 245);
                if (gamepadActive && focusedAppearanceRow == 8) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &randB);
                }
                SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                drawScaledDebugText(renderer, randB.x + 28.0f, randB.y + 9.0f, 1.0f, tr("Randomize"));
                drawPanel(renderer, saveB, 40, 108, 72, 245);
                if (gamepadActive && focusedAppearanceRow == 9) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &saveB);
                }
                SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                drawScaledDebugText(renderer, saveB.x + 48.0f, saveB.y + 9.0f, 1.0f, tr("Done"));
            }

            // World Map Window
            if (worldMapOpen) {
                drawWindowPanel(renderer, wMapRect, 248);
                drawModalHeader(renderer, wMapRect, tr("World Map [M]"), wMapCloseRect);

                if (worldState.worldMapOverview.empty()) {
                    SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                    drawScaledDebugText(renderer, wMapRect.x + 16.0f, wMapRect.y + 48.0f, 1.0f, tr("No world map layout available."));
                } else {
                    int minX = worldState.worldMapOverview[0].gridX, maxX = minX;
                    int minY = worldState.worldMapOverview[0].gridY, maxY = minY;
                    for (const auto& oe : worldState.worldMapOverview) {
                        minX = std::min(minX, oe.gridX); maxX = std::max(maxX, oe.gridX);
                        minY = std::min(minY, oe.gridY); maxY = std::max(maxY, oe.gridY);
                    }
                    const int cols = std::max(1, maxX - minX + 1);
                    const int rows = std::max(1, maxY - minY + 1);
                    const float areaW = wMapRect.w - 32.0f;
                    const float areaH = wMapRect.h - 104.0f;
                    const float cellW = std::min(130.0f, areaW / static_cast<float>(cols));
                    const float cellH = std::min(68.0f, areaH / static_cast<float>(rows));
                    const float startX = wMapRect.x + 16.0f + (areaW - cellW * static_cast<float>(cols)) * 0.5f;
                    const float startY = wMapRect.y + 44.0f;

                    for (const auto& oe : worldState.worldMapOverview) {
                        const float cx = startX + static_cast<float>(oe.gridX - minX) * cellW + 3.0f;
                        const float cy = startY + static_cast<float>(oe.gridY - minY) * cellH + 3.0f;
                        const SDL_FRect cellR{cx, cy, cellW - 6.0f, cellH - 6.0f};
                        const bool isCur = (oe.mapId == worldState.activeMapId || oe.mapId == map.id);
                        const bool isExp = isCur || worldState.exploredMapIds.contains(oe.mapId);
                        drawPanel(renderer, cellR, isCur ? 38 : (isExp ? 28 : 18), isCur ? 96 : (isExp ? 62 : 22), isCur ? 132 : (isExp ? 86 : 32), 240);
                        SDL_SetRenderDrawColor(renderer, isCur ? 255 : (isExp ? 220 : 120), isCur ? 245 : (isExp ? 235 : 135), isCur ? 150 : 245, 255);
                        drawScaledDebugText(renderer, cx + 6.0f, cy + 6.0f, 1.0f, clipChars(oe.name, 14));
                        if (oe.minLevel > 0 || oe.maxLevel > 0) {
                            SDL_SetRenderDrawColor(renderer, 175, 200, 230, 255);
                            drawScaledDebugText(renderer, cx + 6.0f, cy + 24.0f, 1.0f, trf("Lv.{minLevel}-{maxLevel}", {{"minLevel", std::to_string(oe.minLevel)}, {"maxLevel", std::to_string(oe.maxLevel)}}));
                        }
                    }
                }
                if (!worldState.questGuides.empty()) {
                    const auto& qg = worldState.questGuides.front();
                    SDL_SetRenderDrawColor(renderer, 250, 220, 110, 255);
                    drawScaledDebugText(renderer, wMapRect.x + 16.0f, wMapRect.y + wMapRect.h - 32.0f, 1.0f,
                                        trf("Quest Guide: {targetMapName}{qg}", {{"targetMapName", qg.targetMapName}, {"qg", (qg.viaMapName.empty() ? "" : (tr(" (via ") + qg.viaMapName + ")"))}}));
                }
            }

            // Party frames (left, under the status frame): the other members, then the companions and pets with you.
            auto partyRowsNow = online ? worldState.partyRows(touchControlsVisible ? 4 : 5) : std::vector<state::PartyRow>{};
            // The server leaves a companion's name/sprite out when it matches the NPC definition: resolve from catalog.
            for (auto& row : partyRowsNow) {
                if (row.companion) {
                    row.name = resolveNpcName(row.name, row.npcId);
                    row.spriteId = resolveNpcSprite(row.spriteId, row.npcId);
                }
            }
            if (!partyRowsNow.empty() && !questsOpen && !characterOpen) {
                auto hpColor = [&](float ratio) {
                    if (ratio <= 0.25f) SDL_SetRenderDrawColor(renderer, 230, 70, 70, 245);
                    else if (ratio <= 0.5f) SDL_SetRenderDrawColor(renderer, 236, 186, 70, 245);
                    else SDL_SetRenderDrawColor(renderer, 64, 198, 96, 240);
                };
                auto getPartyPortraitTex = [&](int spriteId) -> SDL_Texture* {
                    if (spriteId <= 0 || !assets) return nullptr;
                    if (auto it = partyPortraitTextures.find(spriteId); it != partyPortraitTextures.end()) {
                        return it->second;
                    }
                    const auto* sheet = assets->getSpriteSheet(spriteId);
                    if (!sheet) return nullptr;
                    const int cw = std::clamp(game.sprites.cellWidth, 16, sheet->width);
                    const int ch = std::clamp(game.sprites.cellHeight, 16, sheet->height);
                    render::RgbaBuffer cell(cw, ch);
                    for (int y = 0; y < ch; ++y) {
                        for (int x = 0; x < cw; ++x) {
                            cell.pixels[static_cast<std::size_t>(y * cw + x)] =
                                sheet->pixels[static_cast<std::size_t>(y * sheet->width + x)];
                        }
                    }
                    SDL_Texture* tex = assets->createNearestTexture(cell);
                    if (tex) partyPortraitTextures[spriteId] = tex;
                    return tex;
                };
                auto drawPartyHeadPortrait = [&](const SDL_FRect& box, int spriteId) {
                    render::ui::drawPortraitFrame(renderer, box);
                    if (SDL_Texture* spTex = getPartyPortraitTex(spriteId)) {
                        const float cw = static_cast<float>(std::max(16, game.sprites.cellWidth));
                        const float ch = static_cast<float>(std::max(16, game.sprites.cellHeight));
                        const SDL_FRect src{cw * 0.16f, ch * 0.08f, cw * 0.68f, ch * 0.44f};
                        const SDL_FRect dst{box.x + 2.0f, box.y + 2.0f, box.w - 4.0f, box.h - 4.0f};
                        SDL_RenderTexture(renderer, spTex, &src, &dst);
                    }
                };
                if (isTermSkin) {
                    // Terminal skin: horizontal party cards beside the Player unit frame (or stacked left on portrait phones).
                    const bool portraitParty = phoneStrip && portraitTouchLayout(sw, sh);
                    const float cardW = portraitParty ? 168.0f : (phoneStrip ? 148.0f : 164.0f);
                    const float cardH = portraitParty ? 42.0f : (phoneStrip ? 48.0f : 48.0f);
                    const float startX = portraitParty ? hudLeft : (phoneStrip ? (hudLeft + kPhoneStripW + 8.0f) : 286.0f);
                    const float baseY = portraitParty
                        ? (mobileLeftBottomY + 6.0f)
                        : (!selectedTargetId.empty() ? ((phoneStrip ? hudTop : 10.0f) + 46.0f) : (phoneStrip ? hudTop : 10.0f));
                    const float maxRight = minimapVisible ? (minimapBoxRect(sw, sh).x - 8.0f) : (static_cast<float>(sw) - 16.0f);
                    float cx = startX;
                    float cy = baseY;
                    for (const auto& row : partyRowsNow) {
                        if (portraitParty) {
                            // Stack vertically on portrait phones so cards stay cleanly in the left column.
                        } else if (cx + cardW > maxRight && cx > startX) {
                            cx = startX;
                            cy += cardH + 6.0f;
                        }
                        const SDL_FRect cardR{cx, cy, cardW, cardH};
                        partyCardHits.push_back({cardR, row.id});
                        drawPanel(renderer, cardR, 8, 18, 34, 205);
                        const float pSz = cardH - 12.0f;
                        const SDL_FRect pBox{cardR.x + 6.0f, cardR.y + 6.0f, pSz, pSz};
                        drawPartyHeadPortrait(pBox, row.spriteId);
                        const float textX = pBox.x + pBox.w + 6.0f;
                        const float innerW = cardR.x + cardR.w - 8.0f - textX;
                        std::string mName = (row.leader ? "* " : "") + row.name;
                        while (mName.size() > 3 && measureUiText(mName) > innerW) i18n::utf8::popBack(mName);
                        if (!row.here) SDL_SetRenderDrawColor(renderer, 150, 160, 180, 255);
                        else SDL_SetRenderDrawColor(renderer, 103, 232, 249, 255);
                        drawScaledDebugText(renderer, textX, cardR.y + 6.0f, 1.0f, mName);
                        const float ratio = row.maxHp > 0 ? std::clamp(static_cast<float>(row.hp) / static_cast<float>(row.maxHp), 0.0f, 1.0f) : 1.0f;
                        const SDL_FRect barR{textX, cardR.y + (portraitParty ? 21.0f : 22.0f), innerW, 11.0f};
                        render::ui::drawStyledBar(renderer, barR, row.here ? ratio : 0.0f, 0.0f, 64, 212, 126, 235);
                        if (row.maxHp > 0 && row.here) {
                            const std::string hpTxt = std::to_string(row.hp) + "/" + std::to_string(row.maxHp);
                            SDL_SetRenderDrawColor(renderer, 236, 248, 255, 255);
                            drawScaledDebugText(renderer, barR.x + 3.0f, barR.y + 1.0f, 0.82f, hpTxt);
                        }
                        if (portraitParty) {
                            cy += cardH + 6.0f;
                        } else {
                            cx += cardW + 6.0f;
                        }
                    }
                } else if (touchControlsVisible) {
                    // Phones: thin rows under the status strip (and the game's gauges there), portrait + name over an HP bar.
                    float ry = 10.0f + kPhoneStripH + 4.0f + hudUnitFrameExtra;
                    for (const auto& row : partyRowsNow) {
                        const SDL_FRect rowR{10.0f, ry, kPhoneStripW * 0.78f, 28.0f};
                        partyCardHits.push_back({rowR, row.id});
                        drawPanel(renderer, rowR, 10, 16, 26, 170);
                        const SDL_FRect pBox{rowR.x + 4.0f, rowR.y + 3.0f, 22.0f, 22.0f};
                        drawPartyHeadPortrait(pBox, row.spriteId);
                        const float textX = pBox.x + pBox.w + 5.0f;
                        std::string mName = (row.leader ? "* " : "") + row.name;
                        while (mName.size() > 3 && measureUiText(mName) > (rowR.x + rowR.w - 6.0f - textX)) i18n::utf8::popBack(mName);
                        if (!row.here) SDL_SetRenderDrawColor(renderer, 150, 160, 180, 255);
                        else SDL_SetRenderDrawColor(renderer, 103, 232, 249, 255); // the party colour of names over heads
                        drawScaledDebugText(renderer, textX, rowR.y + 3.0f, 1.0f, mName);
                        const float ratio = row.maxHp > 0 ? std::clamp(static_cast<float>(row.hp) / static_cast<float>(row.maxHp), 0.0f, 1.0f) : 1.0f;
                        const SDL_FRect bg{textX, rowR.y + 19.0f, rowR.x + rowR.w - 6.0f - textX, 4.0f};
                        SDL_SetRenderDrawColor(renderer, 30, 36, 50, 230);
                        SDL_RenderFillRect(renderer, &bg);
                        hpColor(ratio);
                        const SDL_FRect fg{bg.x, bg.y, bg.w * (row.here ? ratio : 0.0f), bg.h};
                        SDL_RenderFillRect(renderer, &fg);
                        ry += 31.0f;
                    }
                } else {
                    const int mCount = static_cast<int>(partyRowsNow.size());
                    const float pHudH = 28.0f + static_cast<float>(mCount) * 26.0f;
                    const SDL_FRect pHudR{12.0f, 132.0f + hudUnitFrameExtra, 230.0f, pHudH};
                    drawPanel(renderer, pHudR, 12, 16, 26, 200);
                    SDL_SetRenderDrawColor(renderer, 160, 215, 255, 255);
                    const bool shareXp = worldState.party.has_value() ? worldState.party->shareXp : true;
                    drawScaledDebugText(renderer, pHudR.x + 10.0f, pHudR.y + 7.0f, 1.0f,
                                        std::string(tr("Party ")) + (worldState.party.has_value() ? (shareXp ? tr("(XP Share)") : tr("(Solo XP)")) : ""));
                    for (int i = 0; i < mCount; ++i) {
                        const auto& row = partyRowsNow[static_cast<std::size_t>(i)];
                        const float ry = pHudR.y + 24.0f + static_cast<float>(i) * 26.0f;
                        const SDL_FRect pBox{pHudR.x + 8.0f, ry, 20.0f, 20.0f};
                        drawPartyHeadPortrait(pBox, row.spriteId);
                        std::string mName = clipChars(row.name, 11);
                        if (row.leader) mName = "(L) " + mName;
                        SDL_SetRenderDrawColor(renderer, row.here ? 103 : 150, row.here ? 232 : 160, row.here ? 249 : 180, 255);
                        drawScaledDebugText(renderer, pBox.x + pBox.w + 6.0f, ry + 4.0f, 1.0f, mName);
                        const float ratio = row.maxHp > 0 ? std::clamp(static_cast<float>(row.hp) / static_cast<float>(row.maxHp), 0.0f, 1.0f) : 1.0f;
                        SDL_SetRenderDrawColor(renderer, 34, 42, 60, 230);
                        SDL_FRect barBg{pHudR.x + 148.0f, ry + 6.0f, 70.0f, 8.0f};
                        SDL_RenderFillRect(renderer, &barBg);
                        hpColor(ratio);
                        SDL_FRect barFg{pHudR.x + 148.0f, ry + 6.0f, 70.0f * (row.here ? ratio : 0.0f), 8.0f};
                        SDL_RenderFillRect(renderer, &barFg);
                    }
                }
            }
            // Social & Mail Window [L]
            if (socialOpen) {
                drawWindowPanel(renderer, socialRect, 248);
                int liveComps = 0;
                for (const auto& [nid, ne] : worldState.npcs) {
                    if (ne.alive && nid.rfind("companion-", 0) == 0) ++liveComps;
                }
                const int liveHumans = worldState.party.has_value() ? std::max(1, static_cast<int>(worldState.party->memberCharacterIds.size())) : 1;
                const int totalSlots = std::min(3, liveHumans + liveComps);
                std::string socTitle = tr("Party & Social [L]");
                if (liveHumans > 1 || liveComps > 0) socTitle += trf("  (Slots {totalSlots}/3)", {{"totalSlots", std::to_string(totalSlots)}});
                drawModalHeader(renderer, socialRect, socTitle, socialCloseRect);

                int unreadMail = 0;
                for (const auto& mm : worldState.mailInbox) {
                    if (!mm.read) ++unreadMail;
                }
                const std::string mailTabLabel = unreadMail > 0 ? (trf("Mail ({unreadMail})", {{"unreadMail", std::to_string(unreadMail)}})) : tr("Mail");
                const std::string tabLabels[4] = {tr("Party"), tr("Guild"), tr("Friends"), mailTabLabel};
                const float tabW = (socialRect.w - 32.0f - 18.0f) / 4.0f;
                for (int t = 0; t < 4; ++t) {
                    const SDL_FRect tabR{socialRect.x + 16.0f + static_cast<float>(t) * (tabW + 6.0f), socialRect.y + 40.0f, tabW, 26.0f};
                    const bool active = (socialTab == t);
                    drawPanel(renderer, tabR, active ? 46 : 24, active ? 76 : 32, active ? 124 : 50, 240);
                    SDL_SetRenderDrawColor(renderer, active ? 255 : 190, active ? 255 : 205, 235, 255);
                    drawScaledDebugText(renderer, tabR.x + 12.0f, tabR.y + 7.0f, 1.0f, tabLabels[t]);
                }

                const float btnY = socialRect.y + socialRect.h - 40.0f;
                const std::string targetName = selectedTargetPlayerName();

                if (socialTab == 0) {
                    if (!worldState.party.has_value()) {
                        SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                        drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 84.0f, 1.0f, tr("Not in a party."));
                        if (!targetName.empty()) {
                            SDL_SetRenderDrawColor(renderer, 150, 225, 180, 255);
                            drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 108.0f, 1.0f, trf("Selected target: {targetName}", {{"targetName", targetName}}));
                        }
                    } else {
                        const auto& pty = *worldState.party;
                        SDL_SetRenderDrawColor(renderer, 215, 232, 255, 255);
                        drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 80.0f, 1.0f,
                                            trf("Members ({memberCharacterIds}) | XP Share: {pty}", {{"memberCharacterIds", std::to_string(pty.memberCharacterIds.size())}, {"pty", (pty.shareXp ? "ON" : "OFF")}}));
                        const int mCount = std::min(6, static_cast<int>(pty.memberCharacterIds.size()));
                        for (int i = 0; i < mCount; ++i) {
                            const std::string& cid = pty.memberCharacterIds[static_cast<std::size_t>(i)];
                            std::string mLine = cid;
                            if (auto pit = worldState.players.find(cid); pit != worldState.players.end()) {
                                mLine = trf("{second} (Lv.{second2} HP {hp}/{maxHp})", {{"second", pit->second.name}, {"second2", std::to_string(pit->second.level)}, {"hp", std::to_string(pit->second.hp)}, {"maxHp", std::to_string(pit->second.maxHp)}});
                            }
                            if (cid == pty.leaderCharacterId) mLine += tr(" [Leader]");
                            SDL_SetRenderDrawColor(renderer, 228, 240, 255, 255);
                            drawScaledDebugText(renderer, socialRect.x + 20.0f, socialRect.y + 106.0f + static_cast<float>(i) * 24.0f, 1.0f, mLine);
                        }
                    }
                    const SDL_FRect xpBtn{socialRect.x + 16.0f, btnY, 102.0f, 28.0f};
                    const SDL_FRect invBtn{socialRect.x + 124.0f, btnY, 114.0f, 28.0f};
                    const SDL_FRect accBtn{socialRect.x + 244.0f, btnY, 96.0f, 28.0f};
                    const SDL_FRect lveBtn{socialRect.x + socialRect.w - 102.0f, btnY, 86.0f, 28.0f};
                    drawPanel(renderer, xpBtn, 36, 56, 86, 240);
                    drawPanel(renderer, invBtn, !targetName.empty() ? 40 : 28, !targetName.empty() ? 92 : 36, !targetName.empty() ? 66 : 48, 240);
                    drawPanel(renderer, accBtn, 38, 86, 128, 240);
                    drawPanel(renderer, lveBtn, 112, 46, 52, 240);
                    if (gamepadActive) {
                        const SDL_FRect* pBtns[4] = {&xpBtn, &invBtn, &accBtn, &lveBtn};
                        const int pf = std::clamp(focusedSocialItem, 0, 3);
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, pBtns[pf]);
                    }
                    SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                    drawScaledDebugText(renderer, xpBtn.x + 14.0f, xpBtn.y + 8.0f, 1.0f, tr("XP Share"));
                    drawScaledDebugText(renderer, invBtn.x + 12.0f, invBtn.y + 8.0f, 1.0f, tr("Invite Tgt"));
                    drawScaledDebugText(renderer, accBtn.x + 20.0f, accBtn.y + 8.0f, 1.0f, tr("Accept"));
                    drawScaledDebugText(renderer, lveBtn.x + 18.0f, lveBtn.y + 8.0f, 1.0f, tr("Leave"));
                } else if (socialTab == 1) {
                    if (!worldState.guild.has_value()) {
                        SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                        drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 84.0f, 1.0f, tr("Not in a guild."));
                    } else {
                        const auto& g = *worldState.guild;
                        SDL_SetRenderDrawColor(renderer, 250, 220, 115, 255);
                        drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 80.0f, 1.0f,
                                            g.name + (g.tag.empty() ? "" : (" [" + g.tag + "]")));
                        if (!g.motd.empty()) {
                            SDL_SetRenderDrawColor(renderer, 185, 205, 232, 255);
                            drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 102.0f, 1.0f, trf("MOTD: {motd}", {{"motd", clipChars(g.motd, 48)}}));
                        }
                        const int rCount = std::min(6, static_cast<int>(worldState.guildRoster.size()));
                        for (int i = 0; i < rCount; ++i) {
                            const auto& gm = worldState.guildRoster[static_cast<std::size_t>(i)];
                            SDL_SetRenderDrawColor(renderer, gm.online ? 155 : 135, gm.online ? 235 : 145, gm.online ? 175 : 165, 255);
                            drawScaledDebugText(renderer, socialRect.x + 20.0f, socialRect.y + 128.0f + static_cast<float>(i) * 22.0f, 1.0f,
                                                trf("{gm} [{rank}] Lv.{gm2}{gm3}", {{"gm", gm.name}, {"rank", gm.rank}, {"gm2", std::to_string(gm.level)}, {"gm3", (gm.online ? tr(" (On)") : "")}}));
                        }
                    }
                    const SDL_FRect refBtn{socialRect.x + 16.0f, btnY, 102.0f, 28.0f};
                    const SDL_FRect accBtn{socialRect.x + 124.0f, btnY, 108.0f, 28.0f};
                    const SDL_FRect lveBtn{socialRect.x + socialRect.w - 108.0f, btnY, 92.0f, 28.0f};
                    drawPanel(renderer, refBtn, 36, 56, 86, 240);
                    drawPanel(renderer, accBtn, 38, 86, 128, 240);
                    drawPanel(renderer, lveBtn, 112, 46, 52, 240);
                    if (gamepadActive) {
                        const SDL_FRect* gBtns[3] = {&refBtn, &accBtn, &lveBtn};
                        const int gf = std::clamp(focusedSocialItem, 0, 2);
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, gBtns[gf]);
                    }
                    SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                    drawScaledDebugText(renderer, refBtn.x + 20.0f, refBtn.y + 8.0f, 1.0f, tr("Refresh"));
                    drawScaledDebugText(renderer, accBtn.x + 24.0f, accBtn.y + 8.0f, 1.0f, tr("Accept"));
                    drawScaledDebugText(renderer, lveBtn.x + 20.0f, lveBtn.y + 8.0f, 1.0f, tr("Leave"));
                } else if (socialTab == 2) {
                    if (worldState.friends.empty()) {
                        SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                        drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 84.0f, 1.0f, tr("Friends list is empty."));
                    } else {
                        const int fCount = std::min(6, static_cast<int>(worldState.friends.size()));
                        for (int i = 0; i < fCount; ++i) {
                            const auto& fe = worldState.friends[static_cast<std::size_t>(i)];
                            const float ry = socialRect.y + 78.0f + static_cast<float>(i) * 26.0f;
                            SDL_SetRenderDrawColor(renderer, fe.online ? 155 : 145, fe.online ? 235 : 155, fe.online ? 175 : 175, 255);
                            drawScaledDebugText(renderer, socialRect.x + 18.0f, ry + 4.0f, 1.0f,
                                                fe.name + (fe.online ? (trf(" Lv.{fe} (Online)", {{"fe", std::to_string(fe.level)}})) : tr(" (Offline)")));
                            const SDL_FRect remBtn{socialRect.x + socialRect.w - 46.0f, ry, 28.0f, 22.0f};
                            drawPanel(renderer, remBtn, 108, 44, 52, 235);
                            if (gamepadActive && focusedSocialItem == i) {
                                SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                                SDL_RenderRect(renderer, &remBtn);
                            }
                            SDL_SetRenderDrawColor(renderer, 255, 225, 225, 255);
                            drawScaledDebugText(renderer, remBtn.x + 9.0f, remBtn.y + 5.0f, 1.0f, "X");
                        }
                    }
                    SDL_SetRenderDrawColor(renderer, 145, 165, 198, 255);
                    drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + socialRect.h - 68.0f, 1.0f,
                                        trf("Ignored players: {ignoredNames}", {{"ignoredNames", std::to_string(worldState.ignoredNames.size())}}));
                    const SDL_FRect addBtn{socialRect.x + 16.0f, btnY, 120.0f, 28.0f};
                    const SDL_FRect ignBtn{socialRect.x + 142.0f, btnY, 128.0f, 28.0f};
                    const SDL_FRect refBtn{socialRect.x + socialRect.w - 102.0f, btnY, 86.0f, 28.0f};
                    drawPanel(renderer, addBtn, !targetName.empty() ? 40 : 28, !targetName.empty() ? 92 : 36, !targetName.empty() ? 66 : 48, 240);
                    drawPanel(renderer, ignBtn, !targetName.empty() ? 98 : 28, !targetName.empty() ? 62 : 36, !targetName.empty() ? 42 : 48, 240);
                    drawPanel(renderer, refBtn, 36, 56, 86, 240);
                    if (gamepadActive) {
                        const int fCnt = std::min(6, static_cast<int>(worldState.friends.size()));
                        if (focusedSocialItem >= fCnt && focusedSocialItem < fCnt + 3) {
                            const SDL_FRect* fBtns[3] = {&addBtn, &ignBtn, &refBtn};
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                            SDL_RenderRect(renderer, fBtns[focusedSocialItem - fCnt]);
                        }
                    }
                    SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                    drawScaledDebugText(renderer, addBtn.x + 14.0f, addBtn.y + 8.0f, 1.0f, tr("Add Target"));
                    drawScaledDebugText(renderer, ignBtn.x + 10.0f, ignBtn.y + 8.0f, 1.0f, tr("Ignore Tgt"));
                    drawScaledDebugText(renderer, refBtn.x + 14.0f, refBtn.y + 8.0f, 1.0f, tr("Refresh"));
                } else if (socialTab == 3) {
                    if (worldState.mailInbox.empty()) {
                        SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                        drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 84.0f, 1.0f, tr("Mailbox is empty."));
                    } else {
                        const int mCount = std::min(5, static_cast<int>(worldState.mailInbox.size()));
                        for (int i = 0; i < mCount; ++i) {
                            const auto& mm = worldState.mailInbox[static_cast<std::size_t>(i)];
                            const SDL_FRect rowR{socialRect.x + 16.0f, socialRect.y + 76.0f + static_cast<float>(i) * 28.0f, socialRect.w - 32.0f, 24.0f};
                            const bool sel = (selectedMailIdx == i);
                            drawPanel(renderer, rowR, sel ? 42 : 22, sel ? 62 : 28, sel ? 96 : 44, 235);
                            if (gamepadActive && focusedSocialItem == i) {
                                SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                                SDL_RenderRect(renderer, &rowR);
                            }
                            SDL_SetRenderDrawColor(renderer, mm.read ? 185 : 255, mm.read ? 200 : 230, mm.read ? 225 : 140, 255);
                            const std::string tag = mm.attachedItem.has_value() && !mm.claimed ? tr(" [Item]") : "";
                            drawScaledDebugText(renderer, rowR.x + 8.0f, rowR.y + 6.0f, 1.0f,
                                                (mm.read ? "" : "* ") + mm.senderName + ": " + clipChars(mm.subject, 24) + tag);
                        }
                        if (selectedMailIdx >= 0 && selectedMailIdx < static_cast<int>(worldState.mailInbox.size())) {
                            const auto& mm = worldState.mailInbox[static_cast<std::size_t>(selectedMailIdx)];
                            const auto bodyLines = ui::wrapText(mm.body, socialRect.w - 32.0f, measureUiText);
                            SDL_SetRenderDrawColor(renderer, 218, 230, 248, 255);
                            for (int bi = 0; bi < std::min(3, static_cast<int>(bodyLines.size())); ++bi) {
                                drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 222.0f + static_cast<float>(bi) * 14.0f, 1.0f, bodyLines[static_cast<std::size_t>(bi)]);
                            }
                            if (mm.attachedItem.has_value()) {
                                auto iit = itemCatalog.find(mm.attachedItem->itemId);
                                const std::string iname = (iit != itemCatalog.end()) ? iit->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(mm.attachedItem->itemId)}}));
                                SDL_SetRenderDrawColor(renderer, 250, 220, 120, 255);
                                drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 266.0f, 1.0f,
                                                    trf("Attachment: {iname} x{attachedItem}{mm}", {{"iname", iname}, {"attachedItem", std::to_string(mm.attachedItem->amount)}, {"mm", (mm.claimed ? tr(" (Claimed)") : "")}}));
                            }
                        }
                    }
                    const SDL_FRect refBtn{socialRect.x + 16.0f, btnY, 96.0f, 28.0f};
                    const SDL_FRect clmBtn{socialRect.x + 120.0f, btnY, 108.0f, 28.0f};
                    const SDL_FRect delBtn{socialRect.x + socialRect.w - 108.0f, btnY, 92.0f, 28.0f};
                    drawPanel(renderer, refBtn, 36, 56, 86, 240);
                    drawPanel(renderer, clmBtn, 40, 102, 68, 240);
                    drawPanel(renderer, delBtn, 112, 46, 52, 240);
                    if (gamepadActive) {
                        const int mCnt = std::min(5, static_cast<int>(worldState.mailInbox.size()));
                        if (focusedSocialItem >= mCnt && focusedSocialItem < mCnt + 3) {
                            const SDL_FRect* mBtns[3] = {&refBtn, &clmBtn, &delBtn};
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                            SDL_RenderRect(renderer, mBtns[focusedSocialItem - mCnt]);
                        }
                    }
                    SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                    drawScaledDebugText(renderer, refBtn.x + 14.0f, refBtn.y + 8.0f, 1.0f, tr("Refresh"));
                    drawScaledDebugText(renderer, clmBtn.x + 28.0f, clmBtn.y + 8.0f, 1.0f, tr("Claim"));
                    drawScaledDebugText(renderer, delBtn.x + 18.0f, delBtn.y + 8.0f, 1.0f, tr("Delete"));
                }
            }

            // Player-to-Player Trade Window [T]
            if (worldState.tradeSession.has_value()) {
                const auto& ts = *worldState.tradeSession;
                const bool amInitiator = (ts.initiatorId == worldState.localCharacterId);
                const auto& myOffer = amInitiator ? ts.initiatorOffer : ts.partnerOffer;
                const auto& theirOffer = amInitiator ? ts.partnerOffer : ts.initiatorOffer;
                const bool myLocked = amInitiator ? ts.initiatorLocked : ts.partnerLocked;
                const bool theirLocked = amInitiator ? ts.partnerLocked : ts.initiatorLocked;
                const bool myConf = amInitiator ? ts.initiatorConfirmed : ts.partnerConfirmed;
                const bool theirConf = amInitiator ? ts.partnerConfirmed : ts.initiatorConfirmed;

                drawPanel(renderer, tradeRect, 14, 18, 30, 245);
                SDL_SetRenderDrawColor(renderer, 240, 225, 140, 255);
                drawScaledDebugText(renderer, tradeRect.x + 16.0f, tradeRect.y + 14.0f, 1.0f, tr("Player Trade"));

                const float halfW = (tradeRect.w - 44.0f) * 0.5f;
                const SDL_FRect myBox{tradeRect.x + 16.0f, tradeRect.y + 42.0f, halfW, 214.0f};
                const SDL_FRect thBox{tradeRect.x + 28.0f + halfW, tradeRect.y + 42.0f, halfW, 214.0f};
                drawPanel(renderer, myBox, 20, 26, 42, 235);
                drawPanel(renderer, thBox, 20, 26, 42, 235);
                SDL_SetRenderDrawColor(renderer, 165, 235, 185, 255);
                drawScaledDebugText(renderer, myBox.x + 8.0f, myBox.y + 8.0f, 1.0f, std::string(tr("Your Offer")) + (myConf ? tr(" [OK]") : (myLocked ? tr(" [Lock]") : "")));
                SDL_SetRenderDrawColor(renderer, 175, 215, 250, 255);
                drawScaledDebugText(renderer, thBox.x + 8.0f, thBox.y + 8.0f, 1.0f, std::string(tr("Partner")) + (theirConf ? tr(" [OK]") : (theirLocked ? tr(" [Lock]") : "")));

                auto drawOfferList = [&](const SDL_FRect& box, const std::vector<protocol::InventorySlot>& items) {
                    const int cnt = std::min(6, static_cast<int>(items.size()));
                    for (int i = 0; i < cnt; ++i) {
                        const auto& st = items[static_cast<std::size_t>(i)];
                        auto iit = itemCatalog.find(st.itemId);
                        const std::string iname = (iit != itemCatalog.end()) ? iit->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(st.itemId)}}));
                        SDL_SetRenderDrawColor(renderer, 232, 240, 255, 255);
                        drawScaledDebugText(renderer, box.x + 10.0f, box.y + 32.0f + static_cast<float>(i) * 28.0f, 1.0f,
                                            clipChars(iname, 16) + " x" + std::to_string(st.amount));
                    }
                };
                drawOfferList(myBox, myOffer);
                drawOfferList(thBox, theirOffer);

                const float btnY = tradeRect.y + tradeRect.h - 40.0f;
                const SDL_FRect addBtn{tradeRect.x + 16.0f, btnY, 100.0f, 28.0f};
                const SDL_FRect lockBtn{tradeRect.x + 122.0f, btnY, 94.0f, 28.0f};
                const SDL_FRect confBtn{tradeRect.x + 222.0f, btnY, 100.0f, 28.0f};
                const SDL_FRect cancBtn{tradeRect.x + tradeRect.w - 102.0f, btnY, 86.0f, 28.0f};
                drawPanel(renderer, addBtn, 38, 76, 122, 240);
                drawPanel(renderer, lockBtn, myLocked ? 86 : 42, myLocked ? 98 : 68, 48, 240);
                drawPanel(renderer, confBtn, 40, 108, 72, 240);
                drawPanel(renderer, cancBtn, 118, 46, 52, 240);
                if (gamepadActive) {
                    const SDL_FRect* tBtns[4] = {&addBtn, &lockBtn, &confBtn, &cancBtn};
                    const int tf = std::clamp(focusedTradeBtn, 0, 3);
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, tBtns[tf]);
                }
                SDL_SetRenderDrawColor(renderer, 240, 248, 255, 255);
                drawScaledDebugText(renderer, addBtn.x + 14.0f, addBtn.y + 8.0f, 1.0f, tr("Add Slot"));
                drawScaledDebugText(renderer, lockBtn.x + 24.0f, lockBtn.y + 8.0f, 1.0f, tr("Lock"));
                drawScaledDebugText(renderer, confBtn.x + 18.0f, confBtn.y + 8.0f, 1.0f, tr("Confirm"));
                drawScaledDebugText(renderer, cancBtn.x + 14.0f, cancBtn.y + 8.0f, 1.0f, tr("Cancel"));
            }

            // Player Stall Window
            if (worldState.activeStall.has_value()) {
                const auto& st = *worldState.activeStall;
                drawWindowPanel(renderer, stallRect, 248);
                drawModalHeader(renderer, stallRect, (st.title.empty() ? (trf("{ownerName}'s Stall", {{"ownerName", st.ownerName}})) : st.title) + (st.open ? "" : tr(" (Closed)")), stallCloseRect);

                const int gCount = std::min(6, static_cast<int>(st.goods.size()));
                if (gCount == 0) {
                    SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                    drawScaledDebugText(renderer, stallRect.x + 16.0f, stallRect.y + 56.0f, 1.0f, tr("No goods listed."));
                } else {
                    for (int i = 0; i < gCount; ++i) {
                        const auto& g = st.goods[static_cast<std::size_t>(i)];
                        const float ry = stallRect.y + 48.0f + static_cast<float>(i) * 36.0f;
                        auto iit = itemCatalog.find(g.itemId);
                        const std::string iname = (iit != itemCatalog.end()) ? iit->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(g.itemId)}}));
                        if (iit != itemCatalog.end()) {
                            if (SDL_Texture* iconTex = assets->getIcon(iit->second.iconId)) {
                                SDL_FRect dst{stallRect.x + 16.0f, ry + 2.0f, 28.0f, 28.0f};
                                SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                            }
                        }
                        SDL_SetRenderDrawColor(renderer, 235, 242, 255, 255);
                        drawScaledDebugText(renderer, stallRect.x + 50.0f, ry + 4.0f, 1.0f, iname + " x" + std::to_string(g.amount));
                        SDL_SetRenderDrawColor(renderer, 245, 210, 100, 255);
                        drawScaledDebugText(renderer, stallRect.x + 50.0f, ry + 19.0f, 1.0f, std::to_string(g.unitPrice) + " " + currencyName);

                        const SDL_FRect actBtn{stallRect.x + stallRect.w - 76.0f, ry + 4.0f, 60.0f, 26.0f};
                        drawPanel(renderer, actBtn, st.own ? 112 : 40, st.own ? 46 : 108, st.own ? 52 : 72, 245);
                        if (gamepadActive && focusedStallItem == i) {
                            const SDL_FRect sr{stallRect.x + 12.0f, ry, stallRect.w - 24.0f, 34.0f};
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                            SDL_RenderRect(renderer, &sr);
                        }
                        SDL_SetRenderDrawColor(renderer, 245, 255, 245, 255);
                        drawScaledDebugText(renderer, actBtn.x + 16.0f, actBtn.y + 8.0f, 1.0f, st.own ? tr("Rem") : tr("Buy"));
                    }
                }
                if (st.own) {
                    const SDL_FRect toggleBtn{stallRect.x + 16.0f, stallRect.y + stallRect.h - 40.0f, 130.0f, 28.0f};
                    drawPanel(renderer, toggleBtn, 38, 76, 122, 240);
                    if (gamepadActive && focusedStallItem == gCount) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &toggleBtn);
                    }
                    SDL_SetRenderDrawColor(renderer, 240, 248, 255, 255);
                    drawScaledDebugText(renderer, toggleBtn.x + 14.0f, toggleBtn.y + 8.0f, 1.0f, st.open ? tr("Close Stall") : tr("Open Stall"));
                }
            }

            // Player Market Window [B]
            if (marketOpen) {
                drawWindowPanel(renderer, marketRect, 248);
                drawModalHeader(renderer, marketRect, tr("Player Market [B]"), marketCloseRect);
                drawPanel(renderer, marketRefreshRect, 36, 56, 86, 235);
                if (gamepadActive && focusedMarketRow < 0) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &marketRefreshRect);
                }
                SDL_SetRenderDrawColor(renderer, 225, 240, 255, 255);
                drawScaledDebugText(renderer, marketRefreshRect.x + 10.0f, marketRefreshRect.y + 8.0f, 1.0f, tr("Refresh"));

                const int total = static_cast<int>(worldState.marketListings.size());
                const int pageSize = 6;
                if (total == 0) {
                    SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                    drawScaledDebugText(renderer, marketRect.x + 16.0f, marketRect.y + 56.0f, 1.0f, tr("No active market listings."));
                } else {
                    for (int row = 0; row < pageSize; ++row) {
                        const int idx = marketScrollOffset + row;
                        if (idx >= total) break;
                        const auto& ml = worldState.marketListings[static_cast<std::size_t>(idx)];
                        const float ry = marketRect.y + 46.0f + static_cast<float>(row) * 42.0f;
                        if (gamepadActive && focusedMarketRow == idx) {
                            const SDL_FRect mr{marketRect.x + 12.0f, ry, marketRect.w - 24.0f, 38.0f};
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                            SDL_RenderRect(renderer, &mr);
                        }
                        auto iit = itemCatalog.find(ml.item.itemId);
                        const std::string iname = (iit != itemCatalog.end()) ? iit->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(ml.item.itemId)}}));
                        if (iit != itemCatalog.end()) {
                            if (SDL_Texture* iconTex = assets->getIcon(iit->second.iconId)) {
                                SDL_FRect dst{marketRect.x + 16.0f, ry + 4.0f, 30.0f, 30.0f};
                                SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                            }
                        }
                        SDL_SetRenderDrawColor(renderer, 235, 242, 255, 255);
                        drawScaledDebugText(renderer, marketRect.x + 54.0f, ry + 5.0f, 1.0f,
                                            iname + " x" + std::to_string(ml.item.amount) + " (" + ml.sellerName + ")");
                        SDL_SetRenderDrawColor(renderer, 245, 210, 100, 255);
                        drawScaledDebugText(renderer, marketRect.x + 54.0f, ry + 22.0f, 1.0f,
                                            std::to_string(ml.priceCurrencyAmount) + " " + currencyName);

                        const bool isMine = (ml.sellerCharacterId == worldState.localCharacterId);
                        const SDL_FRect actBtn{marketRect.x + marketRect.w - 82.0f, ry + 6.0f, 66.0f, 28.0f};
                        drawPanel(renderer, actBtn, isMine ? 112 : 40, isMine ? 46 : 108, isMine ? 52 : 72, 245);
                        SDL_SetRenderDrawColor(renderer, 245, 255, 245, 255);
                        drawScaledDebugText(renderer, actBtn.x + 14.0f, actBtn.y + 8.0f, 1.0f, isMine ? tr("Cancel") : tr("Buy"));
                    }
                    if (marketScrollOffset > 0) {
                        drawPanel(renderer, marketPrevRect, 34, 48, 74, 235);
                        SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                        drawScaledDebugText(renderer, marketPrevRect.x + 18.0f, marketPrevRect.y + 9.0f, 1.0f, tr("Prev"));
                    }
                    if (marketScrollOffset + pageSize < total) {
                        drawPanel(renderer, marketNextRect, 34, 48, 74, 235);
                        SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                        drawScaledDebugText(renderer, marketNextRect.x + 18.0f, marketNextRect.y + 9.0f, 1.0f, tr("Next"));
                    }
                }
            }

            // Guild Bank Vault Window
            if (guildBankOpen) {
                drawWindowPanel(renderer, bankRect, 248);
                drawModalHeader(renderer, bankRect, tr("Guild Vault"), bankCloseRect);
                drawPanel(renderer, bankBagRect, 36, 56, 86, 235);
                SDL_SetRenderDrawColor(renderer, 225, 240, 255, 255);
                drawScaledDebugText(renderer, bankBagRect.x + 12.0f, bankBagRect.y + 8.0f, 1.0f, tr("Bag"));

                const float gridX = bankRect.x + 16.0f;
                const float gridY = bankRect.y + 40.0f;
                for (int i = 0; i < 20; ++i) {
                    const int col = i % 5;
                    const int row = i / 5;
                    const SDL_FRect slotRect{gridX + col * 52.0f, gridY + row * 52.0f, 46.0f, 46.0f};
                    const bool sel = (selectedGuildBankSlot == i);
                    drawPanel(renderer, slotRect, sel ? 48 : 20, sel ? 68 : 26, sel ? 102 : 42, 240);
                    if (gamepadActive && sel) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &slotRect);
                    }
                    if (worldState.guild.has_value() && i < static_cast<int>(worldState.guild->bankSlots.size()) &&
                        worldState.guild->bankSlots[static_cast<std::size_t>(i)].has_value()) {
                        const auto& slot = *worldState.guild->bankSlots[static_cast<std::size_t>(i)];
                        if (auto it = itemCatalog.find(slot.itemId); it != itemCatalog.end()) {
                            if (SDL_Texture* iconTex = assets->getIcon(it->second.iconId)) {
                                SDL_FRect dst{slotRect.x + 5.0f, slotRect.y + 5.0f, 36.0f, 36.0f};
                                SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                            }
                        }
                        if (slot.amount > 1) {
                            SDL_SetRenderDrawColor(renderer, 255, 240, 170, 255);
                            drawScaledDebugText(renderer, slotRect.x + 4.0f, slotRect.y + 34.0f, 1.0f, "x" + std::to_string(slot.amount));
                        }
                    }
                }
                if (worldState.guild.has_value() && selectedGuildBankSlot >= 0 &&
                    selectedGuildBankSlot < static_cast<int>(worldState.guild->bankSlots.size()) &&
                    worldState.guild->bankSlots[static_cast<std::size_t>(selectedGuildBankSlot)].has_value()) {
                    drawPanel(renderer, bankWithdrawRect, 40, 108, 72, 245);
                    SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                    drawScaledDebugText(renderer, bankWithdrawRect.x + 24.0f, bankWithdrawRect.y + 12.0f, 1.0f, tr("Withdraw"));
                }
                const SDL_FRect upgBtn{bankRect.x + bankRect.w - 118.0f, bankRect.y + bankRect.h - 42.0f, 104.0f, 32.0f};
                drawPanel(renderer, upgBtn, 48, 66, 112, 245);
                SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                drawScaledDebugText(renderer, upgBtn.x + 18.0f, upgBtn.y + 12.0f, 1.0f, tr("Upgrade"));
            }

            // Picture Overlay (s_show_picture)
            if (worldState.activePicture.has_value()) {
                const auto& ap = *worldState.activePicture;
                if (SDL_Texture* picTex = assets->getPicture(ap.pictureId)) {
                    float pw = 0.0f, ph = 0.0f;
                    SDL_GetTextureSize(picTex, &pw, &ph);
                    if (pw > 0.0f && ph > 0.0f) {
                        const float maxW = static_cast<float>(sw) * 0.72f;
                        const float maxH = static_cast<float>(sh) * 0.68f;
                        const float s = std::min(1.0f, std::min(maxW / pw, maxH / ph));
                        const float dw = pw * s;
                        const float dh = ph * s;
                        const SDL_FRect picBox{(static_cast<float>(sw) - dw) * 0.5f - 8.0f, (static_cast<float>(sh) - dh) * 0.5f - 28.0f, dw + 16.0f, dh + 36.0f};
                        drawPanel(renderer, picBox, 10, 14, 22, 235);
                        if (!ap.title.empty()) {
                            SDL_SetRenderDrawColor(renderer, 250, 225, 140, 255);
                            drawScaledDebugText(renderer, picBox.x + 12.0f, picBox.y + 8.0f, 1.0f, ap.title);
                        }
                        const SDL_FRect dst{picBox.x + 8.0f, picBox.y + 28.0f, dw, dh};
                        SDL_RenderTexture(renderer, picTex, nullptr, &dst);
                    }
                } else {
                    const SDL_FRect picBox{(static_cast<float>(sw) - 280.0f) * 0.5f, 80.0f, 280.0f, 52.0f};
                    drawPanel(renderer, picBox, 12, 16, 26, 220);
                    SDL_SetRenderDrawColor(renderer, 240, 235, 200, 255);
                    drawScaledDebugText(renderer, picBox.x + 14.0f, picBox.y + 18.0f, 1.0f, ap.title.empty() ? ap.pictureId : ap.title);
                }
            }

            // Offline Training Report Modal
            if (worldState.offlineTrainingReport.has_value()) {
                const auto& rep = *worldState.offlineTrainingReport;
                drawPanel(renderer, trainRepRect, 14, 18, 30, 245);
                SDL_SetRenderDrawColor(renderer, 150, 235, 175, 255);
                drawScaledDebugText(renderer, trainRepRect.x + 16.0f, trainRepRect.y + 16.0f, 1.0f, tr("Offline Training Report"));
                SDL_SetRenderDrawColor(renderer, 235, 242, 255, 255);
                drawScaledDebugText(renderer, trainRepRect.x + 16.0f, trainRepRect.y + 48.0f, 1.0f,
                                    rep.focusName + " (" + rep.focusKind + ")");
                drawScaledDebugText(renderer, trainRepRect.x + 16.0f, trainRepRect.y + 72.0f, 1.0f,
                                    trf("Level: {startLevel} -> {endLevel}", {{"startLevel", std::to_string(rep.startLevel)}, {"endLevel", std::to_string(rep.endLevel)}}));
                drawScaledDebugText(renderer, trainRepRect.x + 16.0f, trainRepRect.y + 96.0f, 1.0f,
                                    trf("Trained: {minutesTrained}m | Hits: {hitsAwarded}", {{"minutesTrained", std::to_string(rep.minutesTrained)}, {"hitsAwarded", std::to_string(rep.hitsAwarded)}}));
                drawScaledDebugText(renderer, trainRepRect.x + 16.0f, trainRepRect.y + 120.0f, 1.0f,
                                    trf("Fuel Left: {remainingFuelSeconds}m", {{"remainingFuelSeconds", std::to_string(rep.remainingFuelSeconds / 60)}}));
                const SDL_FRect okBtn{trainRepRect.x + trainRepRect.w - 116.0f, trainRepRect.y + trainRepRect.h - 42.0f, 100.0f, 28.0f};
                drawPanel(renderer, okBtn, 40, 108, 72, 245);
                SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                drawScaledDebugText(renderer, okBtn.x + 38.0f, okBtn.y + 8.0f, 1.0f, "OK");
            }

            // 3-Part Gate Selector (pw.id == "gate") or generic Plugin UI Window
            if (worldState.activePluginWindow.has_value() && isGateUi) {
                const auto& pw = *worldState.activePluginWindow;
                const auto& G = gateLayout;
                drawPanel(renderer, G.win, 6, 18, 36, 242);
                SDL_SetRenderDrawColor(renderer, 56, 214, 248, 255);
                drawScaledDebugText(renderer, G.win.x + 16.0f, G.win.y + 14.0f, 1.05f, trf("CHAOS GATE // {pw}", {{"pw", pw.title}}));
                drawPanel(renderer, G.close, 56, 28, 38, 240);
                SDL_SetRenderDrawColor(renderer, 255, 215, 215, 255);
                drawScaledDebugText(renderer, G.close.x + 16.0f, G.close.y + 11.0f, 1.0f, tr("Close"));

                // Top 3 Part A / Part B / Part C keyword slot tabs
                const std::string partTitles[3] = {tr("Part A"), tr("Part B"), tr("Part C")};
                for (int p = 0; p < 3; ++p) {
                    const bool active = (gateActivePart == p);
                    const SDL_FRect& tab = G.partTabs[p];
                    drawPanel(renderer, tab, active ? 16 : 8, active ? 56 : 24, active ? 94 : 44, 240);
                    if (active) {
                        SDL_SetRenderDrawColor(renderer, 34, 211, 238, 60);
                        const SDL_FRect innerGlow{tab.x + 2.0f, tab.y + 2.0f, tab.w - 4.0f, tab.h - 4.0f};
                        SDL_RenderFillRect(renderer, &innerGlow);
                        SDL_SetRenderDrawColor(renderer, 165, 243, 252, 255);
                        SDL_RenderRect(renderer, &innerGlow);
                    }
                    SDL_SetRenderDrawColor(renderer, active ? 103 : 72, active ? 232 : 165, active ? 249 : 210, 255);
                    SDL_RenderRect(renderer, &tab);
                    drawScaledDebugText(renderer, tab.x + 8.0f, tab.y + 5.0f, 0.85f, partTitles[p]);
                    std::string w = G.partWords[p].empty() ? "---" : G.partWords[p];
                    if (!G.partWords[p].empty() && w[0] >= 'a' && w[0] <= 'z') {
                        w[0] = static_cast<char>(w[0] - 'a' + 'A');
                    }
                    SDL_SetRenderDrawColor(renderer, G.partWords[p].empty() ? 130 : 240, G.partWords[p].empty() ? 155 : 250, G.partWords[p].empty() ? 185 : 255, 255);
                    drawScaledDebugText(renderer, tab.x + 8.0f, tab.y + 23.0f, 1.0f, (active ? "> " : "  ") + w);
                }

                // Left Panel: WORD list
                int gateFocusIdx = 0;
                drawPanel(renderer, G.wordPanel, 8, 20, 38, 232);
                drawPanel(renderer, SDL_FRect{G.wordPanel.x + 6.0f, G.wordPanel.y + 4.0f, 74.0f, 18.0f}, 18, 72, 108, 245);
                SDL_SetRenderDrawColor(renderer, 165, 245, 255, 255);
                drawScaledDebugText(renderer, G.wordPanel.x + 14.0f, G.wordPanel.y + 7.0f, 0.9f, "WORD");
                const SDL_Rect wordClipI{static_cast<int>(G.wordClip.x), static_cast<int>(G.wordClip.y), static_cast<int>(G.wordClip.w), static_cast<int>(G.wordClip.h)};
                SDL_SetRenderClipRect(renderer, &wordClipI);
                for (std::size_t wi = 0; wi < G.wordRects.size(); ++wi) {
                    const auto& rr = G.wordRects[wi];
                    const int rowIdx = G.wordIndices[wi];
                    const auto& row = pw.rows[static_cast<std::size_t>(rowIdx)];
                    const bool picked = (row.label.rfind("> ", 0) == 0);
                    const bool gpFocused = gamepadActive && (gateFocusIdx == focusedPluginButton);
                    ++gateFocusIdx;
                    drawPanel(renderer, rr, picked ? 22 : (gpFocused ? 18 : 12), picked ? 86 : (gpFocused ? 52 : 30), picked ? 128 : (gpFocused ? 78 : 54), 238);
                    if (gpFocused) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        SDL_RenderRect(renderer, &rr);
                    } else if (picked) {
                        SDL_SetRenderDrawColor(renderer, 103, 232, 249, 255);
                        SDL_RenderRect(renderer, &rr);
                    }
                    std::string txt = (picked ? "> " : "") + row.value;
                    while (txt.size() > 3 && measureUiText(txt) > rr.w - 14.0f) i18n::utf8::popBack(txt);
                    SDL_SetRenderDrawColor(renderer, picked ? 255 : 215, picked ? 255 : 235, 255, 255);
                    drawScaledDebugText(renderer, rr.x + 8.0f, rr.y + 13.0f, 1.0f, txt);
                }
                SDL_SetRenderClipRect(renderer, nullptr);
                if (G.scrollable) {
                    const bool canUp = gateWordScroll > 0.5f;
                    const bool canDn = gateWordScroll < G.maxScroll - 0.5f;
                    drawPanel(renderer, G.wordScrollUp, canUp ? 24 : 14, canUp ? 78 : 26, canUp ? 112 : 42, 240);
                    drawPanel(renderer, G.wordScrollDn, canDn ? 24 : 14, canDn ? 78 : 26, canDn ? 112 : 42, 240);
                    SDL_SetRenderDrawColor(renderer, 225, 248, 255, 255);
                    drawScaledDebugText(renderer, G.wordScrollUp.x + 11.0f, G.wordScrollUp.y + 13.0f, 1.0f, tr("Up"));
                    drawScaledDebugText(renderer, G.wordScrollDn.x + 11.0f, G.wordScrollDn.y + 13.0f, 1.0f, tr("Dn"));
                    const float trackTop = G.wordScrollUp.y + G.wordScrollUp.h + 4.0f;
                    const float trackH = std::max(8.0f, G.wordScrollDn.y - 4.0f - trackTop);
                    const float thumbH = std::max(14.0f, trackH * 0.35f);
                    const float thumbY = trackTop + (trackH - thumbH) * (G.maxScroll > 0.0f ? gateWordScroll / G.maxScroll : 0.0f);
                    drawPanel(renderer, SDL_FRect{G.wordScrollUp.x + 15.0f, trackTop, 8.0f, trackH}, 14, 24, 40, 220);
                    drawPanel(renderer, SDL_FRect{G.wordScrollUp.x + 15.0f, thumbY, 8.0f, thumbH}, 56, 214, 248, 240);
                }

                // Right Panel: STATUS
                drawPanel(renderer, G.statusPanel, 8, 20, 38, 232);
                drawPanel(renderer, SDL_FRect{G.statusPanel.x + 6.0f, G.statusPanel.y + 4.0f, 82.0f, 18.0f}, 18, 72, 108, 245);
                SDL_SetRenderDrawColor(renderer, 165, 245, 255, 255);
                drawScaledDebugText(renderer, G.statusPanel.x + 14.0f, G.statusPanel.y + 7.0f, 0.9f, "STATUS");
                if (G.text.cleared) {
                    drawPanel(renderer, SDL_FRect{G.statusPanel.x + 94.0f, G.statusPanel.y + 4.0f, 76.0f, 18.0f}, 20, 88, 56, 245);
                    SDL_SetRenderDrawColor(renderer, 134, 239, 172, 255);
                    drawScaledDebugText(renderer, G.statusPanel.x + 100.0f, G.statusPanel.y + 7.0f, 0.85f, "CLEARED");
                }
                if (!G.text.element.empty()) {
                    const bool narrowPill = G.statusPanel.w < 330.0f;
                    const float colReserve = (narrowPill ? 18.0f : 30.0f) * 3.0f + 16.0f;
                    const float pillX = G.statusPanel.x + (G.text.cleared ? 176.0f : 94.0f);
                    const float maxPillW = G.statusPanel.x + G.statusPanel.w - colReserve - pillX - 6.0f;
                    const float pillW = std::min(maxPillW, measureUiText(G.text.element) * 0.85f + 14.0f);
                    if (pillW >= 36.0f) {
                        std::string low;
                        for (unsigned char ch : G.text.element) {
                            low.push_back((ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : static_cast<char>(ch));
                        }
                        Uint8 er = 203, eg = 213, eb = 225;
                        if (low.rfind("ember", 0) == 0 || low.rfind("fire", 0) == 0) { er = 249; eg = 115; eb = 22; }
                        else if (low.rfind("tide", 0) == 0 || low.rfind("water", 0) == 0) { er = 56; eg = 189; eb = 248; }
                        else if (low.rfind("void", 0) == 0 || low.rfind("dark", 0) == 0) { er = 168; eg = 85; eb = 247; }
                        else if (low.rfind("solar", 0) == 0 || low.rfind("light", 0) == 0) { er = 250; eg = 204; eb = 21; }
                        else if (low.rfind("volt", 0) == 0 || low.rfind("thunder", 0) == 0 || low.rfind("lightning", 0) == 0) { er = 34; eg = 211; eb = 238; }
                        else if (low.rfind("gale", 0) == 0 || low.rfind("wind", 0) == 0 || low.rfind("earth", 0) == 0) { er = 74; eg = 222; eb = 128; }
                        else if (low.rfind("frost", 0) == 0 || low.rfind("ice", 0) == 0) { er = 147; eg = 197; eb = 253; }
                        const SDL_FRect epill{pillX, G.statusPanel.y + 4.0f, pillW, 18.0f};
                        drawPanel(renderer, epill, er / 5, eg / 5, eb / 5, 242);
                        SDL_SetRenderDrawColor(renderer, er, eg, eb, 235);
                        SDL_RenderRect(renderer, &epill);
                        std::string etxt = G.text.element;
                        while (etxt.size() > 2 && measureUiText(etxt) * 0.85f > pillW - 10.0f) i18n::utf8::popBack(etxt);
                        SDL_SetRenderDrawColor(renderer, er, eg, eb, 255);
                        drawScaledDebugText(renderer, epill.x + 6.0f, epill.y + 3.0f, 0.85f, etxt);
                    }
                }

                // The A|B|C matrix: one row per area property, its value as the script describes it, and a dot in the
                // column of each part (A theme, B shape, C danger) that feeds it once that part is picked. On a narrow
                // (phone) panel the dot columns shrink and the labels shorten so the values keep room.
                {
                    constexpr float kScale = 0.86f;
                    const float matX = G.statusPanel.x + 10.0f;
                    const float matY = G.statusPanel.y + 28.0f;
                    const bool narrow = G.statusPanel.w < 330.0f;
                    const float colW = narrow ? 18.0f : 30.0f;
                    const float colGap = 4.0f;
                    const float colAreaW = 3.0f * colW + 2.0f * colGap;
                    const float colX0 = G.statusPanel.x + G.statusPanel.w - colAreaW - 8.0f;
                    constexpr float kRowH = 18.0f;
                    const auto rows = ui::gateMatrixRows(G.text, G.partWords);
                    const float colH = static_cast<float>(rows.size()) * kRowH + 4.0f;
                    static const char* kColLetters[3] = {"A", "B", "C"};
                    for (int c = 0; c < 3; ++c) {
                        const float railX = colX0 + static_cast<float>(c) * (colW + colGap);
                        const float hdrW = measureUiText(kColLetters[c]) * 0.85f;
                        if (c == gateActivePart) SDL_SetRenderDrawColor(renderer, 165, 245, 255, 255);
                        else SDL_SetRenderDrawColor(renderer, 110, 165, 195, 210);
                        drawScaledDebugText(renderer, railX + (colW - hdrW) * 0.5f, G.statusPanel.y + 7.0f, 0.85f, kColLetters[c]);

                        const SDL_FRect rail{railX, matY, colW, colH};
                        drawPanel(renderer, rail, c == gateActivePart ? 18 : 10, c == gateActivePart ? 58 : 28, c == gateActivePart ? 92 : 48, 220);
                        SDL_SetRenderDrawColor(renderer, 56, 214, 248, c == gateActivePart ? 235 : 140);
                        SDL_RenderRect(renderer, &rail);
                    }
                    float labelW = 0.0f;
                    for (const auto& r : rows) labelW = std::max(labelW, measureUiText(narrow ? r.shortLabel : r.label) * kScale);
                    const float valueX = matX + labelW + 8.0f;
                    const float valueW = std::max(0.0f, colX0 - 6.0f - valueX);
                    for (std::size_t si = 0; si < rows.size(); ++si) {
                        const auto& r = rows[si];
                        const float sy = matY + 4.0f + static_cast<float>(si) * kRowH;
                        SDL_SetRenderDrawColor(renderer, 150, 190, 215, 255);
                        drawScaledDebugText(renderer, matX, sy, kScale, narrow ? r.shortLabel : r.label);
                        std::string v = r.value.empty() ? "---" : r.value;
                        if (measureUiText(v) * kScale > valueW) {
                            while (v.size() > 1 && measureUiText(v + "..") * kScale > valueW) i18n::utf8::popBack(v);
                            v += "..";
                        }
                        SDL_SetRenderDrawColor(renderer, r.value.empty() ? 110 : 235, r.value.empty() ? 130 : 248, r.value.empty() ? 155 : 255, 255);
                        drawScaledDebugText(renderer, valueX, sy, kScale, v);
                        for (int c = 0; c < 3; ++c) {
                            const ui::GatePipTone tone = r.tones[c];
                            if (tone == ui::GatePipTone::None || G.partWords[c].empty()) continue;
                            const float cx = colX0 + static_cast<float>(c) * (colW + colGap) + colW * 0.5f;
                            const float cy = sy + 5.0f;
                            Uint8 gr = 56, gg = 214, gb = 248, ga = 70;
                            Uint8 br = 56, bg = 214, bb = 248;
                            Uint8 hr = 215, hg = 250, hb = 255;
                            if (tone == ui::GatePipTone::Positive) {
                                gr = 74; gg = 222; gb = 128; ga = 75;
                                br = 74; bg = 222; bb = 128;
                                hr = 220; hg = 255; hb = 232;
                            } else if (tone == ui::GatePipTone::Hazard) {
                                gr = 244; gg = 114; gb = 182; ga = 75;
                                br = 255; bg = 105; bb = 160;
                                hr = 255; hg = 224; hb = 238;
                            }
                            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                            SDL_SetRenderDrawColor(renderer, gr, gg, gb, ga);
                            const SDL_FRect glow{cx - 6.0f, cy - 6.0f, 12.0f, 12.0f};
                            SDL_RenderFillRect(renderer, &glow);
                            SDL_SetRenderDrawColor(renderer, br, bg, bb, 255);
                            const SDL_FRect pip{cx - 4.0f, cy - 4.0f, 8.0f, 8.0f};
                            SDL_RenderFillRect(renderer, &pip);
                            SDL_SetRenderDrawColor(renderer, hr, hg, hb, 255);
                            const SDL_FRect core{cx - 2.0f, cy - 2.0f, 4.0f, 4.0f};
                            SDL_RenderFillRect(renderer, &core);
                        }
                    }
                    // The party line under the matrix, when the quick rows leave room for it.
                    float limitY = G.statusPanel.y + G.statusPanel.h - 6.0f;
                    for (const SDL_FRect* q : {&G.questRow, &G.bookmarkRow, &G.eventRow, &G.recentRow}) {
                        if (q->h > 0.0f) limitY = std::min(limitY, q->y - 4.0f);
                    }
                    const float partyY = matY + colH + 6.0f;
                    if (!G.text.party.empty() && partyY + 14.0f <= limitY) {
                        std::string party = G.text.party;
                        const float maxPartyW = G.statusPanel.w - 20.0f;
                        if (measureUiText(party) * 0.85f > maxPartyW) {
                            while (party.size() > 3 && measureUiText(party + "..") * 0.85f > maxPartyW) i18n::utf8::popBack(party);
                            party += "..";
                        }
                        SDL_SetRenderDrawColor(renderer, 160, 220, 245, 255);
                        drawScaledDebugText(renderer, matX, partyY, 0.85f, party);
                    }
                }

                if (G.questRowIdx >= 0) {
                    const auto& qr = pw.rows[static_cast<std::size_t>(G.questRowIdx)];
                    drawPanel(renderer, G.questRow, 74, 34, 96, 242);
                    if (gamepadActive && gateFocusIdx == focusedPluginButton) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        SDL_RenderRect(renderer, &G.questRow);
                    }
                    ++gateFocusIdx;
                    SDL_SetRenderDrawColor(renderer, 253, 224, 71, 255);
                    std::string qt = trf("Quest: {qr}", {{"qr", qr.value}});
                    while (qt.size() > 3 && measureUiText(qt) > G.questRow.w - 14.0f) i18n::utf8::popBack(qt);
                    drawScaledDebugText(renderer, G.questRow.x + 8.0f, G.questRow.y + 6.0f, 0.88f, qt);
                }
                if (G.bookmarkRowIdx >= 0) {
                    const auto& br = pw.rows[static_cast<std::size_t>(G.bookmarkRowIdx)];
                    drawPanel(renderer, G.bookmarkRow, 56, 46, 16, 238);
                    if (gamepadActive && gateFocusIdx == focusedPluginButton) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        SDL_RenderRect(renderer, &G.bookmarkRow);
                    }
                    ++gateFocusIdx;
                    SDL_SetRenderDrawColor(renderer, 253, 224, 71, 255);
                    std::string bt = "* " + br.value;
                    while (bt.size() > 3 && measureUiText(bt) > G.bookmarkRow.w - 14.0f) i18n::utf8::popBack(bt);
                    drawScaledDebugText(renderer, G.bookmarkRow.x + 8.0f, G.bookmarkRow.y + 6.0f, 0.88f, bt);
                }
                if (G.eventRowIdx >= 0) {
                    const auto& er = pw.rows[static_cast<std::size_t>(G.eventRowIdx)];
                    drawPanel(renderer, G.eventRow, 22, 54, 88, 235);
                    if (gamepadActive && gateFocusIdx == focusedPluginButton) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        SDL_RenderRect(renderer, &G.eventRow);
                    }
                    ++gateFocusIdx;
                    SDL_SetRenderDrawColor(renderer, 130, 245, 255, 255);
                    std::string et = trf("Event: {er}", {{"er", er.value}});
                    while (et.size() > 3 && measureUiText(et) > G.eventRow.w - 14.0f) i18n::utf8::popBack(et);
                    drawScaledDebugText(renderer, G.eventRow.x + 8.0f, G.eventRow.y + 6.0f, 0.88f, et);
                }
                if (G.recentRowIdx >= 0) {
                    const auto& rr = pw.rows[static_cast<std::size_t>(G.recentRowIdx)];
                    drawPanel(renderer, G.recentRow, 16, 36, 62, 235);
                    if (gamepadActive && gateFocusIdx == focusedPluginButton) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        SDL_RenderRect(renderer, &G.recentRow);
                    }
                    ++gateFocusIdx;
                    SDL_SetRenderDrawColor(renderer, 210, 230, 250, 255);
                    std::string rt = trf("Recent: {rr}", {{"rr", rr.value}});
                    while (rt.size() > 3 && measureUiText(rt) > G.recentRow.w - 14.0f) i18n::utf8::popBack(rt);
                    drawScaledDebugText(renderer, G.recentRow.x + 8.0f, G.recentRow.y + 6.0f, 0.88f, rt);
                }

                // Bottom helper text & footer action buttons
                const float helpY = G.wordPanel.y + G.wordPanel.h + 8.0f;
                std::string help = G.helperText;
                while (help.size() > 3 && measureUiText(help) > G.win.w - 32.0f) i18n::utf8::popBack(help);
                SDL_SetRenderDrawColor(renderer, 195, 232, 250, 255);
                drawScaledDebugText(renderer, G.win.x + 16.0f, helpY, 0.92f, help);

                for (std::size_t bi = 0; bi < G.footerBtns.size(); ++bi) {
                    const auto& btn = pw.buttons[bi];
                    const SDL_FRect& bR = G.footerBtns[bi];
                    const bool isOpen = (btn.id == "open");
                    drawPanel(renderer, bR, btn.enabled ? (isOpen ? 16 : 26) : 14, btn.enabled ? (isOpen ? 102 : 58) : 20, btn.enabled ? (isOpen ? 138 : 88) : 34, 242);
                    if (btn.enabled && isOpen) {
                        SDL_SetRenderDrawColor(renderer, 103, 232, 249, 255);
                        SDL_RenderRect(renderer, &bR);
                    }
                    std::string label = isOpen ? tr("Gate In") : btn.label;
                    if (gamepadActive && gateFocusIdx == focusedPluginButton) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        SDL_RenderRect(renderer, &bR);
                    }
                    ++gateFocusIdx;
                    const float lw = measureUiText(label);
                    SDL_SetRenderDrawColor(renderer, btn.enabled ? 245 : 130, btn.enabled ? 250 : 145, 255, 255);
                    drawScaledDebugText(renderer, bR.x + std::max(6.0f, (bR.w - lw) * 0.5f), bR.y + 12.0f, 1.0f, label);
                }
            } else if (worldState.activePluginWindow.has_value() && isForgeUi) {
                const auto& pw = *worldState.activePluginWindow;
                const auto& F = forgeLayout;
                drawPanel(renderer, F.win, 6, 18, 36, 242);
                SDL_SetRenderDrawColor(renderer, 56, 214, 248, 255);
                drawScaledDebugText(renderer, F.win.x + 16.0f, F.win.y + 14.0f, 1.05f, trf("FORGE // {pw}", {{"pw", pw.title}}));
                drawPanel(renderer, F.close, 56, 28, 38, 240);
                SDL_SetRenderDrawColor(renderer, 255, 215, 215, 255);
                drawScaledDebugText(renderer, F.close.x + 16.0f, F.close.y + 11.0f, 1.0f, tr("Close"));

                const SDL_FRect banner{F.win.x + 14.0f, F.win.y + 46.0f, F.win.w - 28.0f, 42.0f};
                drawPanel(renderer, banner, 10, 28, 52, 236);
                if (!pw.lines.empty()) {
                    SDL_SetRenderDrawColor(renderer, 224, 244, 255, 255);
                    drawScaledDebugText(renderer, banner.x + 10.0f, banner.y + 6.0f, 0.95f, pw.lines[0]);
                }
                if (pw.lines.size() >= 2) {
                    SDL_SetRenderDrawColor(renderer, 125, 211, 252, 255);
                    drawScaledDebugText(renderer, banner.x + 10.0f, banner.y + 24.0f, 0.9f, pw.lines[1]);
                }

                // Panel 1: HELD EQUIPMENT
                int forgeGearNavIdx = 0;
                drawPanel(renderer, F.gearPanel, 8, 20, 38, 232);
                if (gamepadActive && forgeStep == 0) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &F.gearPanel);
                }
                drawPanel(renderer, SDL_FRect{F.gearPanel.x + 6.0f, F.gearPanel.y + 4.0f, 134.0f, 18.0f},
                          (gamepadActive && forgeStep == 0) ? 102 : 18, (gamepadActive && forgeStep == 0) ? 78 : 72, (gamepadActive && forgeStep == 0) ? 24 : 108, 245);
                SDL_SetRenderDrawColor(renderer, (gamepadActive && forgeStep == 0) ? 254 : 165, (gamepadActive && forgeStep == 0) ? 240 : 245, (gamepadActive && forgeStep == 0) ? 138 : 255, 255);
                drawScaledDebugText(renderer, F.gearPanel.x + 12.0f, F.gearPanel.y + 7.0f, 0.85f, tr("1. EQUIPMENT"));
                const SDL_Rect gearClipI{static_cast<int>(F.gearClip.x), static_cast<int>(F.gearClip.y), static_cast<int>(F.gearClip.w), static_cast<int>(F.gearClip.h)};
                SDL_SetRenderClipRect(renderer, &gearClipI);
                for (std::size_t gi = 0; gi < F.gearRects.size(); ++gi) {
                    const auto& rr = F.gearRects[gi];
                    const auto& row = pw.rows[static_cast<std::size_t>(F.gearIndices[gi])];
                    const bool picked = (row.label.rfind("> ", 0) == 0);
                    const bool isNav = (!row.action.empty() && row.action != "g:NONE");
                    const bool gpFocused = isNav && gamepadActive && (forgeStep == 0) && (forgeGearNavIdx == forgeGearIdx);
                    if (isNav) ++forgeGearNavIdx;
                    drawPanel(renderer, rr, picked ? 22 : (gpFocused ? 18 : 12), picked ? 86 : (gpFocused ? 52 : 30), picked ? 128 : (gpFocused ? 78 : 54), 238);
                    SDL_SetRenderDrawColor(renderer, gpFocused ? 250 : (picked ? 103 : 42), gpFocused ? 212 : (picked ? 232 : 84), gpFocused ? 102 : (picked ? 249 : 132), 255);
                    SDL_RenderRect(renderer, &rr);
                    SDL_SetRenderDrawColor(renderer, picked ? 255 : 210, picked ? 255 : 230, 255, 255);
                    drawScaledDebugText(renderer, rr.x + 8.0f, rr.y + 5.0f, 0.85f, row.label);
                    SDL_SetRenderDrawColor(renderer, 148, 210, 245, 255);
                    drawScaledDebugText(renderer, rr.x + 8.0f, rr.y + 20.0f, 0.9f, row.value);
                }
                SDL_SetRenderClipRect(renderer, nullptr);
                if (F.scrollable) {
                    drawPanel(renderer, F.gearScrollUp, 18, 46, 78, 235);
                    drawScaledDebugText(renderer, F.gearScrollUp.x + 12.0f, F.gearScrollUp.y + 11.0f, 1.0f, "^");
                    drawPanel(renderer, F.gearScrollDn, 18, 46, 78, 235);
                    drawScaledDebugText(renderer, F.gearScrollDn.x + 12.0f, F.gearScrollDn.y + 11.0f, 1.0f, "v");
                }

                // Panel 2: UPGRADE TYPE
                drawPanel(renderer, F.typePanel, 8, 20, 38, 232);
                if (gamepadActive && forgeStep == 1) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &F.typePanel);
                }
                drawPanel(renderer, SDL_FRect{F.typePanel.x + 6.0f, F.typePanel.y + 4.0f, 134.0f, 18.0f},
                          (gamepadActive && forgeStep == 1) ? 102 : 18, (gamepadActive && forgeStep == 1) ? 78 : 72, (gamepadActive && forgeStep == 1) ? 24 : 108, 245);
                SDL_SetRenderDrawColor(renderer, (gamepadActive && forgeStep == 1) ? 254 : 165, (gamepadActive && forgeStep == 1) ? 240 : 245, (gamepadActive && forgeStep == 1) ? 138 : 255, 255);
                drawScaledDebugText(renderer, F.typePanel.x + 12.0f, F.typePanel.y + 7.0f, 0.85f, tr("2. UPGRADE TYPE"));
                for (std::size_t ti = 0; ti < F.typeRects.size(); ++ti) {
                    const auto& rr = F.typeRects[ti];
                    const auto& row = pw.rows[static_cast<std::size_t>(F.typeIndices[ti])];
                    const bool picked = (row.label.rfind("> ", 0) == 0);
                    const bool gpFocused = gamepadActive && (forgeStep == 1) && (static_cast<int>(ti) == forgeTypeIdx);
                    drawPanel(renderer, rr, picked ? 22 : (gpFocused ? 18 : 12), picked ? 86 : (gpFocused ? 52 : 30), picked ? 128 : (gpFocused ? 78 : 54), 238);
                    SDL_SetRenderDrawColor(renderer, gpFocused ? 250 : (picked ? 103 : 42), gpFocused ? 212 : (picked ? 232 : 84), gpFocused ? 102 : (picked ? 249 : 132), 255);
                    SDL_RenderRect(renderer, &rr);
                    SDL_SetRenderDrawColor(renderer, picked ? 255 : 215, picked ? 255 : 235, 255, 255);
                    drawScaledDebugText(renderer, rr.x + 8.0f, rr.y + 5.0f, 0.88f, row.label);
                    SDL_SetRenderDrawColor(renderer, 148, 210, 245, 255);
                    drawScaledDebugText(renderer, rr.x + 8.0f, rr.y + 20.0f, 0.85f, row.value);
                }

                // Panel 3: MATERIALS (Required vs Available)
                drawPanel(renderer, F.matPanel, 8, 20, 38, 232);
                drawPanel(renderer, SDL_FRect{F.matPanel.x + 6.0f, F.matPanel.y + 4.0f, 108.0f, 18.0f}, 18, 72, 108, 245);
                SDL_SetRenderDrawColor(renderer, 165, 245, 255, 255);
                drawScaledDebugText(renderer, F.matPanel.x + 12.0f, F.matPanel.y + 7.0f, 0.85f, tr("3. MATERIALS"));
                for (std::size_t mi = 0; mi < F.matRects.size(); ++mi) {
                    const auto& rr = F.matRects[mi];
                    const auto& row = pw.rows[static_cast<std::size_t>(F.matIndices[mi])];
                    const bool isOk = (row.action == "m:ok");
                    const bool isShort = (row.action == "m:short");
                    drawPanel(renderer, rr, isShort ? 56 : (isOk ? 14 : 12), isOk ? 56 : 26, isOk ? 34 : 48, 236);
                    SDL_SetRenderDrawColor(renderer, isShort ? 248 : (isOk ? 74 : 72), isShort ? 113 : (isOk ? 222 : 165), isShort ? 113 : (isOk ? 128 : 210), 255);
                    SDL_RenderRect(renderer, &rr);
                    SDL_SetRenderDrawColor(renderer, 232, 244, 255, 255);
                    drawScaledDebugText(renderer, rr.x + 8.0f, rr.y + 5.0f, 0.88f, row.label);
                    SDL_SetRenderDrawColor(renderer, isShort ? 252 : (isOk ? 134 : 165), isShort ? 165 : (isOk ? 239 : 215), isShort ? 165 : (isOk ? 172 : 245), 255);
                    drawScaledDebugText(renderer, rr.x + 8.0f, rr.y + 20.0f, 0.9f, row.value);
                }

                // Footer buttons
                for (std::size_t bi = 0; bi < F.footerBtns.size(); ++bi) {
                    const auto& btn = pw.buttons[bi];
                    const auto& br = F.footerBtns[bi];
                    const bool primary = (bi == 0);
                    if (btn.enabled) {
                        drawPanel(renderer, br, primary ? 18 : 20, primary ? 96 : 44, primary ? 138 : 76, 242);
                        SDL_SetRenderDrawColor(renderer, 103, 232, 249, 255);
                    } else {
                        drawPanel(renderer, br, 16, 22, 34, 210);
                        SDL_SetRenderDrawColor(renderer, 75, 90, 115, 200);
                    }
                    SDL_RenderRect(renderer, &br);
                    if (gamepadActive && forgeStep == 2 && static_cast<int>(bi) == forgeBtnIdx) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        SDL_RenderRect(renderer, &br);
                    }
                    SDL_SetRenderDrawColor(renderer, btn.enabled ? 240 : 120, btn.enabled ? 252 : 135, btn.enabled ? 255 : 155, 255);
                    const float tw = measureUiText(btn.label);
                    drawScaledDebugText(renderer, br.x + (br.w - tw) * 0.5f, br.y + 13.0f, 1.0f, btn.label);
                }
                if (gamepadActive) {
                    const auto gl = core::glyphLabelsFor(effectiveGlyphFamily());
                    std::string stepHint;
                    if (forgeStep == 0) {
                        stepHint = trf("Step 1/3  {south}: Select Gear  {east}: Close", {{"south", gl.south}, {"east", gl.east}});
                    } else if (forgeStep == 1) {
                        stepHint = trf("Step 2/3  {south}: Select Upgrade  {east}: Back to Gear", {{"south", gl.south}, {"east", gl.east}});
                    } else {
                        stepHint = trf("Step 3/3  {south}: Enhance  {east}: Back to Upgrade", {{"south", gl.south}, {"east", gl.east}});
                    }
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 240);
                    drawScaledDebugText(renderer, F.win.x + 16.0f, F.win.y + F.win.h - 12.0f, 0.78f, stepHint);
                }
            } else if (worldState.activePluginWindow.has_value()) {
                const auto& pw = *worldState.activePluginWindow;
                const auto& L = plugLayout;
                const bool isTerm = (render::ui::skinMode() == render::ui::SkinMode::Terminal);
                auto fr = [](const ui::PwRect& r) { return SDL_FRect{r.x, r.y, r.w, r.h}; };
                if (isTerm) {
                    drawWindowPanel(renderer, plugRect, 246);
                    drawModalHeader(renderer, plugRect, pw.title, fr(L.close));

                    const std::string rank = ui::extractRankBadge(pw.title);
                    if (!rank.empty()) {
                        Uint8 br = 148, bg = 163, bb = 184;
                        if (rank == "S") { br = 253; bg = 224; bb = 71; }
                        else if (rank == "A") { br = 56; bg = 214; bb = 248; }
                        else if (rank == "B") { br = 74; bg = 222; bb = 128; }
                        const SDL_FRect badge{L.close.x - 84.0f, L.close.y + 2.0f, 76.0f, 26.0f};
                        drawPanel(renderer, badge, br / 5, bg / 5, bb / 5, 242);
                        SDL_SetRenderDrawColor(renderer, br, bg, bb, 255);
                        SDL_RenderRect(renderer, &badge);
                        const std::string btxt = trf("RANK {rank}", {{"rank", rank}});
                        const float bw = measureUiText(btxt) * 0.9f;
                        drawScaledDebugText(renderer, badge.x + (badge.w - bw) * 0.5f, badge.y + 6.0f, 0.9f, btxt);
                    }
                } else {
                    drawPanel(renderer, plugRect, 14, 18, 30, 246);
                    drawModalHeader(renderer, plugRect, pw.title, fr(L.close));
                }

                for (std::size_t ti = 0; ti < L.tapRows.size(); ++ti) {
                    const auto& tr = L.tapRows[ti];
                    const SDL_FRect trR = fr(tr.rect);
                    const bool gpFocused = gamepadActive && (static_cast<int>(ti) == focusedPluginButton);
                    if (isTerm) {
                        drawPanel(renderer, trR, gpFocused ? 22 : 14, gpFocused ? 54 : 34, gpFocused ? 86 : 60, 238);
                        SDL_SetRenderDrawColor(renderer, gpFocused ? 250 : 56, gpFocused ? 212 : 214, gpFocused ? 102 : 248, 255);
                        const SDL_FRect stripe{trR.x, trR.y, 4.0f, trR.h};
                        SDL_RenderFillRect(renderer, &stripe);
                    } else {
                        drawPanel(renderer, trR, gpFocused ? 38 : 26, gpFocused ? 54 : 38, gpFocused ? 88 : 64, 238);
                    }
                    if (gpFocused) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        SDL_RenderRect(renderer, &trR);
                    }
                }
                for (const auto& t : L.texts) {
                    if (isTerm) {
                        switch (t.kind) {
                            case ui::PwTextKind::LINE:
                                if (!t.text.empty() && t.text[0] == '[') SDL_SetRenderDrawColor(renderer, 140, 232, 255, 255);
                                else SDL_SetRenderDrawColor(renderer, 225, 238, 252, 255);
                                break;
                            case ui::PwTextKind::ROW_LABEL: SDL_SetRenderDrawColor(renderer, 145, 205, 235, 255); break;
                            case ui::PwTextKind::ROW_VALUE: SDL_SetRenderDrawColor(renderer, 240, 248, 255, 255); break;
                            case ui::PwTextKind::ACTION_LABEL: SDL_SetRenderDrawColor(renderer, 235, 248, 255, 255); break;
                            case ui::PwTextKind::ACTION_VALUE: SDL_SetRenderDrawColor(renderer, 135, 195, 225, 255); break;
                        }
                    } else {
                        switch (t.kind) {
                            case ui::PwTextKind::LINE: SDL_SetRenderDrawColor(renderer, 225, 236, 252, 255); break;
                            case ui::PwTextKind::ROW_LABEL: SDL_SetRenderDrawColor(renderer, 175, 200, 232, 255); break;
                            case ui::PwTextKind::ROW_VALUE: SDL_SetRenderDrawColor(renderer, 240, 248, 255, 255); break;
                            case ui::PwTextKind::ACTION_LABEL: SDL_SetRenderDrawColor(renderer, 245, 250, 255, 255); break;
                            case ui::PwTextKind::ACTION_VALUE: SDL_SetRenderDrawColor(renderer, 150, 170, 205, 255); break;
                        }
                    }
                    drawScaledDebugText(renderer, t.x, t.y, 1.0f, t.text);
                }
                if (L.scrollable) {
                    const bool canUp = L.scroll > 0.5f;
                    const bool canDown = L.scroll < L.maxScroll - 0.5f;
                    if (isTerm) {
                        drawPanel(renderer, fr(L.scrollUp), canUp ? 20 : 12, canUp ? 74 : 24, canUp ? 108 : 40, 240);
                        drawPanel(renderer, fr(L.scrollDown), canDown ? 20 : 12, canDown ? 74 : 24, canDown ? 108 : 40, 240);
                    } else {
                        drawPanel(renderer, fr(L.scrollUp), canUp ? 40 : 24, canUp ? 92 : 30, canUp ? 132 : 42, 240);
                        drawPanel(renderer, fr(L.scrollDown), canDown ? 40 : 24, canDown ? 92 : 30, canDown ? 132 : 42, 240);
                    }
                    SDL_SetRenderDrawColor(renderer, 240, 248, 255, 255);
                    drawScaledDebugText(renderer, L.scrollUp.x + 7.0f, L.scrollUp.y + 7.0f, 1.0f, tr("Up"));
                    drawScaledDebugText(renderer, L.scrollDown.x + 3.0f, L.scrollDown.y + 7.0f, 1.0f, tr("Dn"));
                    // The scroll bar between the arrows.
                    const float trackTop = L.scrollUp.y + L.scrollUp.h + 4.0f;
                    const float trackH = std::max(8.0f, L.scrollDown.y - 4.0f - trackTop);
                    const float thumbH = std::max(12.0f, trackH * L.content.h / std::max(L.content.h, L.contentHeight));
                    const float thumbY = trackTop + (trackH - thumbH) * (L.maxScroll > 0.0f ? L.scroll / L.maxScroll : 0.0f);
                    drawPanel(renderer, SDL_FRect{L.scrollUp.x + 10.0f, trackTop, 8.0f, trackH}, isTerm ? 14 : 22, isTerm ? 24 : 28, isTerm ? 40 : 44, 220);
                    drawPanel(renderer, SDL_FRect{L.scrollUp.x + 10.0f, thumbY, 8.0f, thumbH}, isTerm ? 56 : 90, isTerm ? 214 : 120, isTerm ? 248 : 170, 240);
                }
                for (std::size_t i = 0; i < L.inputs.size(); ++i) {
                    const auto& inp = pw.inputs[i];
                    const SDL_FRect inpR = fr(L.inputs[i]);
                    const bool focused = (activePluginInputIdx == static_cast<int>(i));
                    drawPanel(renderer, inpR, focused ? 28 : 18, focused ? 42 : 24, focused ? 68 : 38, 240);
                    if (isTerm) {
                        SDL_SetRenderDrawColor(renderer, 56, 214, 248, focused ? 240 : 120);
                        SDL_RenderRect(renderer, &inpR);
                    }
                    auto vit = worldState.pluginInputValues.find(inp.id);
                    const std::string& val = (vit != worldState.pluginInputValues.end()) ? vit->second : inp.initial;
                    std::string showTxt = (inp.label.empty() ? "" : (inp.label + ": ")) + (val.empty() ? inp.hint : val) + (focused ? "_" : "");
                    // Show the end of a long entry, which is where the typing happens.
                    while (showTxt.size() > 1 && measureUiText(showTxt) > inpR.w - 16.0f) showTxt.erase(0, 1);
                    SDL_SetRenderDrawColor(renderer, val.empty() ? 130 : 240, val.empty() ? 145 : 248, val.empty() ? 170 : 255, 255);
                    drawScaledDebugText(renderer, inpR.x + 8.0f, inpR.y + 7.0f, 1.0f, showTxt);
                }
                for (std::size_t i = 0; i < L.buttons.size(); ++i) {
                    const auto& btn = pw.buttons[i];
                    const SDL_FRect bR = fr(L.buttons[i]);
                    if (isTerm) {
                        drawPanel(renderer, bR, btn.enabled ? 18 : 14, btn.enabled ? 74 : 24, btn.enabled ? 108 : 40, btn.enabled ? 242 : 220);
                        if (btn.enabled) {
                            SDL_SetRenderDrawColor(renderer, 86, 218, 248, 220);
                            SDL_RenderRect(renderer, &bR);
                        }
                    } else {
                        drawPanel(renderer, bR, btn.enabled ? 40 : 26, btn.enabled ? 92 : 30, btn.enabled ? 132 : 42, 240);
                    }
                    if (gamepadActive && static_cast<int>(L.tapRows.size() + i) == focusedPluginButton) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        SDL_RenderRect(renderer, &bR);
                    }
                    std::string label = btn.label;
                    while (label.size() > 1 && measureUiText(label) > bR.w - 12.0f) i18n::utf8::popBack(label);
                    const float lw = measureUiText(label);
                    SDL_SetRenderDrawColor(renderer, btn.enabled ? 245 : 140, btn.enabled ? 250 : 150, 255, 255);
                    drawScaledDebugText(renderer, bR.x + std::max(6.0f, (bR.w - lw) * 0.5f), bR.y + 9.0f, 1.0f, label);
                }
            }

            // Skill Assignment Window [U]
            if (skillsOpen) {
                drawWindowPanel(renderer, skillsRect, 248);
                std::string skTitle = (hasUltimates || hasPassives) ? tr("Skills, Ultimates & Passives") : tr("Skills");
                if (!touchControlsVisible) skTitle += " [U]";
                drawModalHeader(renderer, skillsRect, skTitle, skillsCloseRect);

                const auto* wset = activeWeaponSet();
                const std::string eqWt = equippedWeaponType();
                const int eqProfLv = weaponProficiencyLevel(eqWt);
                std::string kitTitle = wset ? (trf("Weapon Kit: {wset}", {{"wset", wset->name}})) : tr("Weapon Kit: Unarmed");
                if (!eqWt.empty()) kitTitle += trf(" (Prof Lv {eqProfLv})", {{"eqProfLv", std::to_string(eqProfLv)}});
                SDL_SetRenderDrawColor(renderer, 185, 215, 255, 255);
                drawScaledDebugText(renderer, skillsRect.x + 16.0f, skillsRect.y + 42.0f, 1.0f, kitTitle);

                if (!wset || wset->entries.empty()) {
                    SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                    drawScaledDebugText(renderer, skillsRect.x + 16.0f, skillsRect.y + 66.0f, 1.0f, tr("No weapon skills available."));
                } else {
                    const int nEntries = std::min(6, static_cast<int>(wset->entries.size()));
                    const float bw = (skillsRect.w - 40.0f) * 0.5f;
                    for (int i = 0; i < nEntries; ++i) {
                        const int col = i % 2;
                        const int row = i / 2;
                        const SDL_FRect eR{skillsRect.x + 16.0f + static_cast<float>(col) * (bw + 8.0f), skillsRect.y + 60.0f + static_cast<float>(row) * 44.0f, bw, 38.0f};
                        const auto& entry = wset->entries[static_cast<std::size_t>(i)];
                        const bool unlocked = isActionSkillUnlocked(entry.skillId);
                        drawPanel(renderer, eR, unlocked ? 26 : 18, unlocked ? 36 : 22, unlocked ? 56 : 32, 238);
                        int reqLv = 1;
                        int reqProf = 0;
                        std::string sName = trf("Skill #{skillId}", {{"skillId", std::to_string(entry.skillId)}});
                        if (auto sit = actionSkillCatalog.find(entry.skillId); sit != actionSkillCatalog.end()) {
                            reqLv = sit->second.levelReq;
                            reqProf = sit->second.weaponProficiencyLevelReq;
                            if (!sit->second.name.empty()) sName = sit->second.name;
                            if (SDL_Texture* iconTex = assets->getIcon(sit->second.iconId)) {
                                if (!unlocked) SDL_SetTextureAlphaMod(iconTex, 100);
                                SDL_FRect dst{eR.x + 5.0f, eR.y + 5.0f, 28.0f, 28.0f};
                                SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                                if (!unlocked) SDL_SetTextureAlphaMod(iconTex, 255);
                            }
                        }
                        SDL_SetRenderDrawColor(renderer, unlocked ? 236 : 145, unlocked ? 244 : 155, unlocked ? 255 : 175, 255);
                        drawScaledDebugText(renderer, eR.x + 38.0f, eR.y + 6.0f, 1.0f, clipChars(sName, 18));
                        if (unlocked) {
                            SDL_SetRenderDrawColor(renderer, 165, 190, 225, 255);
                            const std::string bindTxt = touchControlsVisible
                                ? (trf("Touch: {input}", {{"input", displayTouchActionLabel(entry.input)}}))
                                : (trf("Key: {input}", {{"input", displayActionKey(entry.input, false)}}));
                            drawScaledDebugText(renderer, eR.x + 38.0f, eR.y + 21.0f, 1.0f, bindTxt);
                        } else {
                            SDL_SetRenderDrawColor(renderer, 245, 190, 95, 255);
                            const std::string lockMsg = reqProf > 0
                                ? (trf("Locked (Prof Lv {reqProf})", {{"reqProf", std::to_string(reqProf)}}))
                                : (trf("Locked (Lv {reqLv})", {{"reqLv", std::to_string(reqLv)}}));
                            drawScaledDebugText(renderer, eR.x + 38.0f, eR.y + 21.0f, 1.0f, lockMsg);
                        }
                    }
                }

                // Learned Ultimates (Slot F)
                if (hasUltimates) {
                    SDL_SetRenderDrawColor(renderer, 250, 215, 120, 255);
                    drawScaledDebugText(renderer, skillsRect.x + 16.0f, skillsRect.y + 198.0f, 1.0f, touchControlsVisible ? tr("Ultimates (tap to equip 1):") : tr("Ultimates [4] (click to equip 1):"));
                    if (worldState.learnedUltimateSkillIds.empty()) {
                        SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                        drawScaledDebugText(renderer, skillsRect.x + 16.0f, skillsRect.y + 218.0f, 1.0f, tr("None learned yet."));
                    } else {
                        const int nUlts = std::min(6, static_cast<int>(worldState.learnedUltimateSkillIds.size()));
                        const float uw = (skillsRect.w - 40.0f) * 0.5f;
                        for (int i = 0; i < nUlts; ++i) {
                            const int col = i % 2;
                            const int row = i / 2;
                            const SDL_FRect uR{skillsRect.x + 16.0f + static_cast<float>(col) * (uw + 8.0f), skillsRect.y + 216.0f + static_cast<float>(row) * 44.0f, uw, 38.0f};
                            const int sid = worldState.learnedUltimateSkillIds[static_cast<std::size_t>(i)];
                            const bool eq = (worldState.equippedUltimateSkillId == sid);
                            drawPanel(renderer, uR, eq ? 46 : 24, eq ? 76 : 34, eq ? 118 : 52, 242);
                            if (gamepadActive && i == std::clamp(focusedSkillIdx, 0, nUlts - 1)) {
                                SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                                SDL_RenderRect(renderer, &uR);
                            }
                            std::string uName = trf("Ultimate #{sid}", {{"sid", std::to_string(sid)}});
                            std::string uStyle;
                            if (auto sit = actionSkillCatalog.find(sid); sit != actionSkillCatalog.end()) {
                                if (!sit->second.name.empty()) uName = sit->second.name;
                                uStyle = sit->second.ultimateStyle;
                                if (SDL_Texture* iconTex = assets->getIcon(sit->second.iconId)) {
                                    SDL_FRect dst{uR.x + 5.0f, uR.y + 5.0f, 28.0f, 28.0f};
                                    SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                                }
                            }
                            SDL_SetRenderDrawColor(renderer, eq ? 255 : 230, eq ? 245 : 240, eq ? 170 : 252, 255);
                            drawScaledDebugText(renderer, uR.x + 38.0f, uR.y + 6.0f, 1.0f, clipChars(uName, 18));
                            SDL_SetRenderDrawColor(renderer, eq ? 150 : 165, eq ? 245 : 190, eq ? 175 : 225, 255);
                            std::string sub = eq ? "EQUIPPED" : (uStyle.empty() ? tr("Click to equip") : (trf("{uStyle} - Click to equip", {{"uStyle", uStyle}})));
                            drawScaledDebugText(renderer, uR.x + 38.0f, uR.y + 21.0f, 1.0f, sub);
                        }
                    }
                }

                // Equipment Passives (Helm, Armor, Boots)
                if (hasPassives) {
                    const float passStartY = skillsRect.y + (hasUltimates ? 312.0f : 198.0f);
                    SDL_SetRenderDrawColor(renderer, 160, 235, 200, 255);
                    drawScaledDebugText(renderer, skillsRect.x + 16.0f, passStartY, 1.0f, tr("Equipment Passives (Helm / Armor / Boots):"));
                    const int nPass = std::min(3, static_cast<int>(game.equipmentPassives.size()));
                    for (int i = 0; i < nPass; ++i) {
                        const auto& cat = game.equipmentPassives[static_cast<std::size_t>(i)];
                        const int pLv = equipmentProficiencyLevel(cat.id);
                        const bool unlocked = (pLv >= cat.unlockProficiencyLevel);
                        const float py = passStartY + 20.0f + static_cast<float>(i) * 34.0f;
                        const SDL_FRect pR{skillsRect.x + 16.0f, py, skillsRect.w - 32.0f, 30.0f};
                        drawPanel(renderer, pR, unlocked ? 22 : 18, unlocked ? 44 : 22, unlocked ? 36 : 32, 235);
                        SDL_SetRenderDrawColor(renderer, unlocked ? 175 : 160, unlocked ? 250 : 170, unlocked ? 195 : 185, 255);
                        std::string line = trf("{cat} (Lv {pLv}): {passiveName}", {{"cat", cat.name}, {"pLv", std::to_string(pLv)}, {"passiveName", cat.passiveName}});
                        if (!unlocked) {
                            line += trf(" [Unlocks Lv {unlockProficiencyLevel}]", {{"unlockProficiencyLevel", std::to_string(cat.unlockProficiencyLevel)}});
                        } else if (!cat.passiveDescription.empty()) {
                            line += " - " + cat.passiveDescription;
                        }
                        drawScaledDebugText(renderer, pR.x + 8.0f, pR.y + 9.0f, 1.0f, clipChars(line, 56));
                    }
                }
            }

            // Text Input Prompt Modal (s_text_input)
            if (worldState.activeTextInput.has_value()) {
                const auto& ti = *worldState.activeTextInput;
                drawPanel(renderer, textInRect, 14, 18, 30, 248);
                SDL_SetRenderDrawColor(renderer, 250, 225, 130, 255);
                drawScaledDebugText(renderer, textInRect.x + 16.0f, textInRect.y + 16.0f, 1.0f, clipChars(ti.prompt, 48));
                const SDL_FRect boxR{textInRect.x + 16.0f, textInRect.y + 54.0f, textInRect.w - 32.0f, 34.0f};
                drawPanel(renderer, boxR, 22, 30, 48, 245);
                SDL_SetRenderDrawColor(renderer, 240, 248, 255, 255);
                drawScaledDebugText(renderer, boxR.x + 10.0f, boxR.y + 10.0f, 1.0f, worldState.textInputDraft + "_");
                const SDL_FRect okBtn{textInRect.x + 16.0f, textInRect.y + textInRect.h - 42.0f, 120.0f, 28.0f};
                const SDL_FRect cancelBtn{textInRect.x + textInRect.w - 136.0f, textInRect.y + textInRect.h - 42.0f, 120.0f, 28.0f};
                drawPanel(renderer, okBtn, 40, 108, 72, 245);
                drawPanel(renderer, cancelBtn, 118, 46, 52, 245);
                SDL_SetRenderDrawColor(renderer, 245, 255, 245, 255);
                drawScaledDebugText(renderer, okBtn.x + 34.0f, okBtn.y + 8.0f, 1.0f, tr("Submit"));
                drawScaledDebugText(renderer, cancelBtn.x + 34.0f, cancelBtn.y + 8.0f, 1.0f, tr("Cancel"));
            }

            // Desktop combat dock: mirrors the touch cluster (see dockSlotRect)
            if (showActionBar) {
                drawPanel(renderer, SDL_FRect{dockX, dockY, dockW, dockH}, 12, 16, 26, 215);
                struct DockStyle { Uint8 r, g, b; const char* name; const char* key; };
                static const DockStyle kDockStyles[9] = {
                    {212, 72, 76, "ATK", "LMB"}, {150, 104, 220, "S1", "1"}, {150, 104, 220, "S2", "2"}, {150, 104, 220, "S3", "3"},
                    {236, 186, 70, "ULT", "4"}, {88, 200, 222, N_("Dash"), "SPC"}, {226, 120, 120, N_("Pot"), "R"},
                    {110, 214, 150, N_("Use"), "E"}, {240, 182, 82, N_("Target"), "Tab"},
                };
                for (int i = 0; i < 9; ++i) {
                    const SDL_FRect sr = dockSlotRect(i);
                    const auto& st = kDockStyles[i];
                    drawPanel(renderer, sr, static_cast<Uint8>(st.r / 7), static_cast<Uint8>(st.g / 7), static_cast<Uint8>(st.b / 7), 245);
                    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                    bool active = false;
                    if (i == 8) active = !selectedTargetId.empty();
                    SDL_SetRenderDrawColor(renderer, st.r, st.g, st.b, active ? 255 : 170);
                    SDL_RenderRect(renderer, &sr);
                    const SDL_FRect inner{sr.x + 1.0f, sr.y + 1.0f, sr.w - 2.0f, sr.h - 2.0f};
                    if (active) SDL_RenderRect(renderer, &inner);

                    int iconId = 0;
                    int skillId = 0;
                    bool locked = false;
                    bool lowCost = false;
                    int reqLv = 0;
                    std::uint64_t cdUntil = 0;
                    std::string cdKey;
                    int count = -1;
                    if (i <= 5) {
                        skillId = dockSkill(i).second;
                        if (auto sit = actionSkillCatalog.find(skillId); skillId > 0 && sit != actionSkillCatalog.end()) {
                            iconId = sit->second.iconId;
                            if (!isActionSkillUnlocked(skillId)) {
                                locked = true;
                                reqLv = sit->second.weaponProficiencyLevelReq > 0 ? sit->second.weaponProficiencyLevelReq : sit->second.levelReq;
                            } else {
                                for (const auto& [vital, amount] : sit->second.costs) {
                                    if (localVitalCur(vital) < amount) lowCost = true;
                                }
                            }
                        }
                        if (auto cdIt = worldState.skillCooldownUntilMs.find(skillId); skillId > 0 && cdIt != worldState.skillCooldownUntilMs.end()) {
                            cdUntil = cdIt->second;
                        }
                    } else if (i == 6 && !worldState.hotbar.empty()) {
                        const auto& hs = worldState.hotbar[0];
                        if (hs.type == "ITEM" && hs.targetId > 0) {
                            if (auto iit = itemCatalog.find(hs.targetId); iit != itemCatalog.end()) iconId = iit->second.iconId;
                            count = worldState.countItem(hs.targetId);
                        } else if (hs.type == "SPELL" && hs.targetId > 0) {
                            if (auto sit = spellCatalog.find(hs.targetId); sit != spellCatalog.end()) iconId = sit->second.iconId;
                            if (auto cdIt = worldState.spellCooldownUntilMs.find(hs.targetId); cdIt != worldState.spellCooldownUntilMs.end()) cdUntil = cdIt->second;
                        }
                    }
                    const float pad = (i == 0) ? 8.0f : 6.0f;
                    if (SDL_Texture* iconTex = iconId > 0 ? assets->getIcon(iconId) : nullptr) {
                        if (locked || lowCost) SDL_SetTextureAlphaMod(iconTex, 110);
                        SDL_FRect dst{sr.x + pad, sr.y + pad, sr.w - 2.0f * pad, sr.h - 2.0f * pad};
                        SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                        if (locked || lowCost) SDL_SetTextureAlphaMod(iconTex, 255);
                    } else if (i >= 7) {
                        // Use / Target: drawn glyphs, as on the touch buttons
                        const float cx = sr.x + sr.w * 0.5f, cy = sr.y + sr.h * 0.5f - 2.0f;
                        SDL_SetRenderDrawColor(renderer, 255, 236, 190, 235);
                        if (i == 8) {
                            const SDL_FRect ring{cx - 7.0f, cy - 7.0f, 14.0f, 14.0f};
                            SDL_RenderRect(renderer, &ring);
                            SDL_RenderLine(renderer, cx - 11.0f, cy, cx + 11.0f, cy);
                            SDL_RenderLine(renderer, cx, cy - 11.0f, cx, cy + 11.0f);
                        } else {
                            const SDL_FRect hand{cx - 6.0f, cy - 6.0f, 12.0f, 12.0f};
                            SDL_RenderFillRect(renderer, &hand);
                            SDL_SetRenderDrawColor(renderer, 20, 40, 28, 255);
                            drawScaledDebugText(renderer, cx - 3.0f, cy - 3.0f, 1.0f, "!");
                        }
                    }
                    if (locked) {
                        SDL_SetRenderDrawColor(renderer, 8, 12, 20, 150);
                        SDL_RenderFillRect(renderer, &inner);
                        SDL_SetRenderDrawColor(renderer, 245, 190, 95, 255);
                        const std::string lv = trf("Lv{reqLv}", {{"reqLv", std::to_string(reqLv)}});
                        drawScaledDebugText(renderer, sr.x + (sr.w - measureUiText(lv)) * 0.5f, sr.y + sr.h * 0.5f - 4.0f, 1.0f, lv);
                    } else if (cdUntil > nowMs) {
                        const std::uint64_t remMs = cdUntil - nowMs;
                        const int cdTrack = (i == 6) ? -1 - worldState.hotbar[0].targetId : skillId;
                        std::uint64_t& totMs = skillCooldownTotalMs[cdTrack];
                        if (remMs > totMs) totMs = remMs;
                        const float frac = (totMs > 0) ? std::clamp(static_cast<float>(remMs) / static_cast<float>(totMs), 0.0f, 1.0f) : 1.0f;
                        const float fillH = inner.h * frac;
                        SDL_SetRenderDrawColor(renderer, 8, 12, 20, 190);
                        SDL_FRect sweepR{inner.x, inner.y + inner.h - fillH, inner.w, fillH};
                        SDL_RenderFillRect(renderer, &sweepR);
                        const std::string sec = std::to_string(static_cast<int>((remMs + 999) / 1000)) + "s";
                        SDL_SetRenderDrawColor(renderer, 255, 215, 130, 255);
                        drawScaledDebugText(renderer, sr.x + (sr.w - measureUiText(sec)) * 0.5f, sr.y + sr.h * 0.5f - 4.0f, 1.0f, sec);
                    } else if (i <= 5 && skillId > 0) {
                        skillCooldownTotalMs.erase(skillId);
                    }
                    // key (top-left) and name (bottom, only without an icon so the art stays clear)
                    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 170);
                    const SDL_FRect keyBg{sr.x + 1.0f, sr.y + 1.0f, static_cast<float>(std::strlen(st.key)) * 8.0f + 4.0f, 10.0f};
                    SDL_RenderFillRect(renderer, &keyBg);
                    SDL_SetRenderDrawColor(renderer, 255, 236, 190, 255);
                    drawScaledDebugText(renderer, sr.x + 3.0f, sr.y + 2.0f, 1.0f, st.key);
                    if (count >= 0) {
                        const std::string c = "x" + std::to_string(count);
                        SDL_SetRenderDrawColor(renderer, 255, 240, 170, 255);
                        drawScaledDebugText(renderer, sr.x + sr.w - measureUiText(c) - 3.0f, sr.y + sr.h - 10.0f, 1.0f, c);
                    } else if (iconId == 0 && !locked) {
                        const std::string nm = (i >= 1 && i <= 5 && skillId == 0) ? std::string("-") : tr(st.name);
                        SDL_SetRenderDrawColor(renderer, st.r, st.g, st.b, 255);
                        drawScaledDebugText(renderer, sr.x + (sr.w - measureUiText(nm)) * 0.5f, sr.y + sr.h - 11.0f, 1.0f, nm);
                    }
                    if (!touchControlsVisible && pointInRect(lastMouseX, lastMouseY, sr)) {
                        if (i <= 5 && skillId > 0) {
                            if (auto sit = actionSkillCatalog.find(skillId); sit != actionSkillCatalog.end()) {
                                hoverTip.active = true;
                                hoverTip.title = sit->second.name + " [" + st.key + "]";
                                std::string sub;
                                for (const auto& [vId, amt] : sit->second.costs) {
                                    if (amt > 0) {
                                        if (!sub.empty()) sub += " | ";
                                        sub += std::to_string(amt) + " " + vId;
                                    }
                                }
                                if (locked) sub = trf("Locked (Lv {reqLv})", {{"reqLv", std::to_string(reqLv)}});
                                else if (cdUntil > nowMs) sub = trf("Cooldown {nowMs}s", {{"nowMs", std::to_string((cdUntil - nowMs + 999) / 1000)}});
                                else if (sub.empty()) sub = tr("Ready");
                                hoverTip.subtitle = sub;
                                hoverTip.lines.clear();
                                if (i == 0) hoverTip.lines.push_back({tr("Primary attack chain."), 210, 224, 245});
                                else if (i == 5) hoverTip.lines.push_back({tr("Evade dash with invulnerability frames."), 210, 224, 245});
                                else if (sit->second.groundTarget) hoverTip.lines.push_back({trf("Ground-targeted skill (radius {radiusPixels}px).", {{"radiusPixels", std::to_string(static_cast<int>(sit->second.radiusPixels))}}), 210, 224, 245});
                                else hoverTip.lines.push_back({trf("Action Skill ({st}).", {{"st", tr(st.name)}}), 210, 224, 245});
                            }
                        } else if (i == 6) {
                            if (!worldState.hotbar.empty() && worldState.hotbar[0].type == "ITEM" && worldState.hotbar[0].targetId > 0) {
                                if (auto iit = itemCatalog.find(worldState.hotbar[0].targetId); iit != itemCatalog.end()) {
                                    populateItemTip(iit->second, nullptr);
                                }
                            } else {
                                hoverTip.active = true;
                                hoverTip.title = tr("Quick Consumable [R]");
                                hoverTip.subtitle = tr("Empty");
                                hoverTip.lines.clear();
                                wrapTipLines(tr("Bind a consumable to Hotbar 1 from your Bag [I]."), hoverTip.lines, 200, 215, 238);
                            }
                        } else if (i == 7) {
                            hoverTip.active = true;
                            hoverTip.title = tr("Interact [E]");
                            hoverTip.subtitle = tr("Action");
                            hoverTip.lines.clear();
                            wrapTipLines(tr("Talk to NPCs or activate Data Altars, Portals, and Caches."), hoverTip.lines, 210, 224, 245);
                        } else if (i == 8) {
                            hoverTip.active = true;
                            hoverTip.title = tr("Target Lock [Tab]");
                            hoverTip.subtitle = selectedTargetId.empty() ? tr("No Target") : tr("Locked");
                            hoverTip.lines.clear();
                            wrapTipLines(tr("Cycle target lock onto nearby monsters."), hoverTip.lines, 210, 224, 245);
                        }
                    }
                }
            }

            // Bottom-Center 10-slot Hotbar
            if (showHotbar) {
                drawPanel(renderer, SDL_FRect{hotbarX, hotbarY, hotbarW, hotbarSlotSize + 12.0f}, 12, 16, 26, 210);
                const float hbIcon = hotbarSlotSize - 10.0f;
                for (int i = hotbarFirst; i < 10; ++i) {
                    const SDL_FRect sr = hotbarSlotRect(i);
                    drawPanel(renderer, sr, 22, 28, 44, 240);
                    if (i < static_cast<int>(worldState.hotbar.size())) {
                        const auto& hs = worldState.hotbar[static_cast<std::size_t>(i)];
                        if (hs.type == "ITEM" && hs.targetId > 0) {
                            if (auto iit = itemCatalog.find(hs.targetId); iit != itemCatalog.end()) {
                                if (SDL_Texture* iconTex = assets->getIcon(iit->second.iconId)) {
                                    SDL_FRect dst{sr.x + 5.0f, sr.y + 5.0f, hbIcon, hbIcon};
                                    SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                                }
                            }
                            const int count = worldState.countItem(hs.targetId);
                            if (count > 0) {
                                SDL_SetRenderDrawColor(renderer, 255, 240, 170, 255);
                                drawScaledDebugText(renderer, sr.x + 4.0f, sr.y + sr.h - 11.0f, 1.0f, "x" + std::to_string(count));
                            }
                        } else if (hs.type == "SPELL" && hs.targetId > 0) {
                            if (auto sit = spellCatalog.find(hs.targetId); sit != spellCatalog.end()) {
                                if (SDL_Texture* iconTex = assets->getIcon(sit->second.iconId)) {
                                    SDL_FRect dst{sr.x + 5.0f, sr.y + 5.0f, hbIcon, hbIcon};
                                    SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                                }
                            }
                            if (auto cdIt = worldState.spellCooldownUntilMs.find(hs.targetId);
                                cdIt != worldState.spellCooldownUntilMs.end() && cdIt->second > nowMs) {
                                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                                SDL_SetRenderDrawColor(renderer, 8, 12, 20, 185);
                                SDL_RenderFillRect(renderer, &sr);
                                const int remSec = static_cast<int>((cdIt->second - nowMs + 999) / 1000);
                                SDL_SetRenderDrawColor(renderer, 255, 215, 130, 255);
                                drawScaledDebugText(renderer, sr.x + sr.w * 0.5f - 8.0f, sr.y + sr.h * 0.5f - 4.0f, 1.0f, std::to_string(remSec) + "s");
                            }
                        }
                    }
                    // In action combat keys 1-4 fire skills, so slots 2-4 are click-only.
                    const std::string keyLbl = (showActionBar && i < 4) ? "" : (i == 9) ? "0" : std::to_string(i + 1);
                    SDL_SetRenderDrawColor(renderer, 165, 185, 215, 255);
                    drawScaledDebugText(renderer, sr.x + 4.0f, sr.y + 3.0f, 1.0f, keyLbl);
                    if (!touchControlsVisible && pointInRect(lastMouseX, lastMouseY, sr) && i < static_cast<int>(worldState.hotbar.size())) {
                        const auto& hs = worldState.hotbar[static_cast<std::size_t>(i)];
                        if (hs.type == "ITEM" && hs.targetId > 0) {
                            if (auto iit = itemCatalog.find(hs.targetId); iit != itemCatalog.end()) {
                                populateItemTip(iit->second, nullptr);
                            }
                        } else if (hs.type == "SPELL" && hs.targetId > 0) {
                            if (auto sit = spellCatalog.find(hs.targetId); sit != spellCatalog.end()) {
                                hoverTip.active = true;
                                hoverTip.title = sit->second.name + (keyLbl.empty() ? "" : (" [" + keyLbl + "]"));
                                hoverTip.subtitle = sit->second.mpCost > 0 ? (trf("{mpCost} MP", {{"mpCost", std::to_string(sit->second.mpCost)}})) : tr("Spell");
                                hoverTip.lines.clear();
                                hoverTip.lines.push_back({tr("Hotbar spell."), 210, 224, 245});
                            }
                        }
                    }
                }
            }

            // Sleek Bottom XP Progress Strip (touch only; desktop shows EXP in the unit frame)
            if (online && !modalOpen && touchControlsVisible) {
                const long long xpNeeded = worldState.localXpToNext;
                const float xpRatio = xpNeeded > 0 ? std::clamp(static_cast<float>(static_cast<double>(xp) / static_cast<double>(xpNeeded)), 0.0f, 1.0f) : 1.0f;
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                const float xpW = std::max(20.0f, static_cast<float>(sw) - 16.0f);
                const float xpY = static_cast<float>(sh) - 1.5f;
                SDL_SetRenderDrawColor(renderer, 10, 14, 24, 100);
                SDL_FRect xpBg{8.0f, xpY, xpW, 1.5f};
                SDL_RenderFillRect(renderer, &xpBg);
                // The EXP bar's violet (as in the desktop unit frame), so it is not taken for the stamina bar's yellow.
                SDL_SetRenderDrawColor(renderer, 142, 92, 224, 135);
                SDL_FRect xpFg{8.0f, xpY, xpW * xpRatio, 1.5f};
                SDL_RenderFillRect(renderer, &xpFg);
            }

            // Bottom-center NPC Dialogue Window
            if (worldState.activeDialogue.has_value()) {
                const auto& dlg = *worldState.activeDialogue;
                drawPanel(renderer, dlgRect, 14, 18, 30, 242);
                SDL_SetRenderDrawColor(renderer, 250, 210, 105, 255);
                drawScaledDebugText(renderer, dlgRect.x + 16.0f, dlgRect.y + 14.0f, 1.0f, dlg.speakerName.empty() ? "NPC" : dlg.speakerName);

                // Simple word-wrap up to 3 lines
                const int maxChars = std::max(28, static_cast<int>((dlgRect.w - 32.0f) / 8.0f));
                std::size_t pos = 0;
                for (int lineIdx = 0; lineIdx < 3 && pos < dlg.dialogueText.size(); ++lineIdx) {
                    std::size_t end = std::min(dlg.dialogueText.size(), pos + static_cast<std::size_t>(maxChars));
                    if (end < dlg.dialogueText.size()) {
                        const std::size_t sp = dlg.dialogueText.rfind(' ', end);
                        if (sp != std::string::npos && sp > pos) end = sp;
                    }
                    SDL_SetRenderDrawColor(renderer, 236, 242, 255, 255);
                    drawScaledDebugText(
                        renderer,
                        dlgRect.x + 16.0f,
                        dlgRect.y + 36.0f + static_cast<float>(lineIdx) * 16.0f,
                        1.0f,
                        dlg.dialogueText.substr(pos, end - pos)
                    );
                    pos = (end < dlg.dialogueText.size() && dlg.dialogueText[end] == ' ') ? (end + 1) : end;
                }

                if (dlg.choiceLabels.empty()) {
                    const SDL_FRect contRect{dlgRect.x + dlgRect.w - 172.0f, dlgRect.y + dlgRect.h - 50.0f, 156.0f, 42.0f};
                    drawPanel(renderer, contRect, 42, 82, 138, 245);
                    SDL_SetRenderDrawColor(renderer, 245, 250, 255, 255);
                    drawScaledDebugText(renderer, contRect.x + 14.0f, contRect.y + 17.0f, 1.0f, tr("Continue (Enter)"));
                } else {
                    for (int i = 0; i < dlgChoiceCount; ++i) {
                        const SDL_FRect chRect = dlgChoiceRect(i);
                        const bool focused = (gamepadActive && focusedDialogueChoice == i);
                        drawPanel(renderer, chRect, focused ? 48 : 26, focused ? 66 : 36, focused ? 102 : 56, 235);
                        if (focused) {
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                            SDL_RenderRect(renderer, &chRect);
                        }
                        SDL_SetRenderDrawColor(renderer, 220, 238, 255, 255);
                        std::string chLabel = std::to_string(i + 1) + ". " + dlg.choiceLabels[static_cast<std::size_t>(i)];
                        const std::size_t chMax = static_cast<std::size_t>(std::max(8.0f, (chRect.w - 20.0f) / 8.0f));
                        if (chLabel.size() > chMax) chLabel = chLabel.substr(0, chMax - 2) + "..";
                        drawScaledDebugText(renderer, chRect.x + 10.0f, chRect.y + (chRect.h - 10.0f) * 0.5f, 1.0f, chLabel);
                    }
                }
            }

            // Console Action Prompt strip when gamepad is active (Standard Action RPG layout)
            // Hidden by default to keep the HUD clean; appears while holding the skill modifier trigger
            // or when the player toggles Control Hints on (Back/View or Start -> Control Hints).
            if (gamepadActive && !modalOpen && !controllerMenuOpen) {
                const bool rtHeld = isCoreButtonHeld(gamepad, gamepadMapping.buttonFor(core::GamepadAction::SKILL_MOD), gamepadMapping.triggerThreshold);
                if (rtHeld || gamepadCheatSheetOpen) {
                    const auto fam = effectiveGlyphFamily();
                    const auto gl = core::glyphLabelsFor(fam);
                    const char* atkLbl = core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(core::GamepadAction::ATTACK), fam);
                    const char* useLbl = core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(core::GamepadAction::INTERACT), fam);
                    const char* dgLbl = core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(core::GamepadAction::DODGE_OR_SKILL5), fam);
                    const char* potLbl = core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(core::GamepadAction::HOTBAR_1), fam);
                    const char* tgtLbl = core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(core::GamepadAction::CYCLE_TARGET), fam);
                    const char* bagLbl = core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(core::GamepadAction::INVENTORY), fam);
                    const char* skModLbl = core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(core::GamepadAction::SKILL_MOD), fam);
                    const char* startLbl = core::GamepadMapping::buttonLabel(core::GamepadButton::START, fam);
                    const char* backLbl = core::GamepadMapping::buttonLabel(core::GamepadButton::BACK, fam);
                    const char* zmLbl = core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(core::GamepadAction::ZOOM), fam);
                    std::string promptStr;
                    bool hasReadyDpadAction = false;
                    if (rtHeld) {
                        const auto* wset = activeWeaponSet();
                        auto skName = [&](int slotIdx) -> std::string {
                            if (wset && slotIdx >= 0 && slotIdx < 5) {
                                const int entryIdx = assignedSkillSlots[static_cast<std::size_t>(slotIdx)];
                                if (entryIdx >= 0 && entryIdx < static_cast<int>(wset->entries.size())) {
                                    const int sid = wset->entries[static_cast<std::size_t>(entryIdx)].skillId;
                                    if (auto sit = actionSkillCatalog.find(sid); sit != actionSkillCatalog.end()) {
                                        return sit->second.name;
                                    }
                                }
                            }
                            return trf("Skill {slotIdx}", {{"slotIdx", std::to_string(slotIdx + 1)}});
                        };
                        promptStr = std::string("[") + skModLbl + "]  " +
                            gl.west + ": " + skName(0) + "   " +
                            gl.north + ": " + skName(1) + "   " +
                            gl.east + ": " + skName(2) + "   " +
                            gl.south + ": " + skName(3);
                    } else {
                        const auto hudBtns = visibleKeyboundHudButtons();
                        if (!hudBtns.empty()) {
                            const auto stNow = customHudState();
                            static constexpr const char* kDpadNames[4] = {"D-Up", "D-Rt", "D-Dn", "D-Lt"};
                            std::string readyPrefix;
                            for (std::size_t hi = 0; hi < hudBtns.size() && hi < 4; ++hi) {
                                const auto& hb = game.hud.buttons[static_cast<std::size_t>(hudBtns[hi])];
                                if (!hb.enableWhen.empty() && ui::conditionHolds(hb.enableWhen, stNow)) {
                                    readyPrefix += std::string("[") + kDpadNames[hi] + ": " + hb.label + "!]  ";
                                    hasReadyDpadAction = true;
                                }
                            }
                            if (hasReadyDpadAction) {
                                promptStr = readyPrefix;
                            }
                        }
                        promptStr += trf("{atkLbl}: Atk   {useLbl}: Use   {dgLbl}: Dodge   {potLbl}: Pot   {skModLbl}: Skills   {tgtLbl}: Target   {startLbl}: Menu   {backLbl}: Hide", {{"atkLbl", std::string(atkLbl)}, {"useLbl", useLbl}, {"dgLbl", dgLbl}, {"potLbl", potLbl}, {"skModLbl", skModLbl}, {"tgtLbl", tgtLbl}, {"startLbl", startLbl}, {"backLbl", backLbl}});
                    }
                    const float pw = std::min(static_cast<float>(sw) - 32.0f,
                        (gUiFont && gUiFont->isLoaded() ? gUiFont->measureWidth(promptStr, 1.0f) : measureUiText(promptStr)) + 28.0f);
                    const float px = (static_cast<float>(sw) - pw) * 0.5f;
                    const float py = static_cast<float>(sh) - (tvSafeArea ? 56.0f : 38.0f);
                    render::ui::drawFantasyPanel(renderer, SDL_FRect{px, py, pw, 24.0f}, hasReadyDpadAction ? 42 : 12, hasReadyDpadAction ? 34 : 16, hasReadyDpadAction ? 14 : 26, 228, false);
                    SDL_SetRenderDrawColor(renderer, (rtHeld || hasReadyDpadAction) ? 255 : 220, (rtHeld || hasReadyDpadAction) ? 225 : 235, (rtHeld || hasReadyDpadAction) ? 135 : 250, 255);
                    drawScaledDebugText(renderer, px + 14.0f, py + 7.0f, 1.0f, promptStr);

                    // Simplified Standard Action RPG Controls Guide (toggle with Back / View or Start -> Control Hints)
                    if (gamepadCheatSheetOpen && !worldState.activePluginWindow.has_value()) {
                        const auto hudBtns = visibleKeyboundHudButtons();
                        std::vector<std::pair<std::string, std::string>> rows = {
                            {tr("L-Stick"), tr("Move / Menus")},
                            {trf("R-Stick / {zmLbl}", {{"zmLbl", std::string(zmLbl)}}), tr("Camera / Lock-On")},
                            {std::string(atkLbl) + " / " + useLbl + " / " + dgLbl + " / " + potLbl, tr("Atk / Use / Dodge / Pot")},
                            {trf("{skModLbl} + Face", {{"skModLbl", std::string(skModLbl)}}), tr("Skills 1-4")},
                            {std::string(tgtLbl) + " / " + bagLbl, tr("Target / Bag")}
                        };
                        if (!hudBtns.empty()) {
                            std::string dpadHudSummary;
                            for (std::size_t hi = 0; hi < hudBtns.size(); ++hi) {
                                if (hi > 0) dpadHudSummary += "/";
                                dpadHudSummary += game.hud.buttons[static_cast<std::size_t>(hudBtns[hi])].label;
                            }
                            rows.push_back({tr("D-Pad"), dpadHudSummary});
                        }
                        rows.push_back({std::string(startLbl) + " / " + backLbl, tr("Game Menu / Guide")});
                        const float csW = 316.0f;
                        const float csH = 32.0f + static_cast<float>(rows.size()) * 19.0f;
                        const float csX = tvSafeArea ? 28.0f : 12.0f;
                        const float csY = py - csH - 8.0f;
                        const SDL_FRect csRect{csX, csY, csW, csH};
                        drawWindowPanel(renderer, csRect, 224);
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        drawScaledDebugText(renderer, csRect.x + 12.0f, csRect.y + 8.0f, 0.92f,
                                            trf("Controls  [{backLbl}: Hide]", {{"backLbl", backLbl}}));
                        for (std::size_t ri = 0; ri < rows.size(); ++ri) {
                            const float ry = csRect.y + 28.0f + static_cast<float>(ri) * 19.0f;
                            SDL_SetRenderDrawColor(renderer, 125, 211, 252, 255);
                            drawScaledDebugText(renderer, csRect.x + 12.0f, ry, 0.84f, rows[ri].first);
                            std::string desc = rows[ri].second;
                            while (desc.size() > 3 && measureUiText(desc) * 0.84f > csW - 148.0f) i18n::utf8::popBack(desc);
                            SDL_SetRenderDrawColor(renderer, 232, 244, 255, 255);
                            drawScaledDebugText(renderer, csRect.x + 136.0f, ry, 0.84f, desc);
                        }
                    }
                }
            }

            // Unified Controller Mobile Menu Drawer (Start)
            if (controllerMenuOpen) {
                const auto rows = buildControllerMenuRows();
                const int totalRows = static_cast<int>(rows.size());
                float rowH = 26.0f;
                float gap = 4.0f;
                const float availH = std::max(120.0f, static_cast<float>(sh) - 96.0f);
                const bool twoCols = (totalRows * (rowH + gap) > availH && totalRows > 6);
                const int half = twoCols ? (totalRows + 1) / 2 : totalRows;
                while (half > 0 && static_cast<float>(half) * (rowH + gap) > availH && rowH > 18.0f) {
                    rowH -= 2.0f;
                    if (gap > 2.0f) gap -= 1.0f;
                }
                const float colW = 196.0f;
                const int cols = twoCols ? 2 : 1;
                const float panelW = static_cast<float>(cols) * colW + static_cast<float>(cols - 1) * 10.0f + 24.0f;
                const float panelH = std::min(static_cast<float>(sh) - 24.0f, 34.0f + static_cast<float>(half) * (rowH + gap) + 26.0f);
                const float panelX = std::max(12.0f, static_cast<float>(sw) - panelW - 14.0f);
                const float panelY = std::max(12.0f, (static_cast<float>(sh) - panelH) * 0.5f);
                const SDL_FRect dp{panelX, panelY, panelW, panelH};
                drawWindowPanel(renderer, dp, 244);
                SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                drawScaledDebugText(renderer, dp.x + 12.0f, dp.y + 10.0f, 1.0f, tr("GAME MENU"));
                for (int i = 0; i < totalRows; ++i) {
                    const auto& row = rows[static_cast<std::size_t>(i)];
                    const int col = twoCols ? (i / half) : 0;
                    const int rInCol = twoCols ? (i % half) : i;
                    const float rx = dp.x + 12.0f + static_cast<float>(col) * (colW + 10.0f);
                    const float ry = dp.y + 32.0f + static_cast<float>(rInCol) * (rowH + gap);
                    if (row.isHeader) {
                        SDL_SetRenderDrawColor(renderer, 103, 232, 249, 210);
                        drawScaledDebugText(renderer, rx + 4.0f, ry + (rowH - 10.0f) * 0.5f, 0.85f, row.label);
                    } else {
                        const SDL_FRect rRect{rx, ry, colW, rowH};
                        const bool focused = (i == focusedMenuRow);
                        if (row.isDanger) {
                            render::ui::drawFantasyPanel(renderer, rRect, focused ? 145 : 110, focused ? 38 : 26, focused ? 48 : 36, 236, false);
                        } else {
                            render::ui::drawFantasyPanel(renderer, rRect, focused ? 36 : 12, focused ? 62 : 26, focused ? 102 : 46, row.enabled ? 232 : 135, false);
                        }
                        if (focused) {
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 248);
                            SDL_RenderRect(renderer, &rRect);
                        }
                        SDL_SetRenderDrawColor(renderer, row.enabled ? 235 : 125, row.enabled ? 248 : 140, row.enabled ? 255 : 165, 255);
                        drawScaledDebugText(renderer, rx + 10.0f, ry + (rowH - 10.0f) * 0.5f, 0.90f, row.label);
                    }
                }
                const auto fam = effectiveGlyphFamily();
                const auto gl = core::glyphLabelsFor(fam);
                SDL_SetRenderDrawColor(renderer, 175, 200, 230, 240);
                drawScaledDebugText(renderer, dp.x + 12.0f, dp.y + dp.h - 18.0f, 0.82f,
                                    trf("{south}: Select   {east}: Close", {{"south", std::string(gl.south)}, {"east", gl.east}}));
            }

            // Party Commands & Quick-Chat Panel (L3 or V)
            if (quickChatOpen) {
                const float qcW = 264.0f;
                const float qcH = 248.0f;
                const SDL_FRect qcRect{(static_cast<float>(sw) - qcW) * 0.5f, (static_cast<float>(sh) - qcH) * 0.5f, qcW, qcH};
                drawPanel(renderer, qcRect, 14, 18, 30, 244);
                const std::string tab0 = (quickChatTab == 0) ? tr("[Party Cmds]") : tr(" Party Cmds ");
                const std::string tab1 = (quickChatTab == 1) ? tr("[Quick Chat]") : tr(" Quick Chat ");
                SDL_SetRenderDrawColor(renderer, quickChatTab == 0 ? 250 : 160, quickChatTab == 0 ? 218 : 180, quickChatTab == 0 ? 120 : 210, 255);
                drawScaledDebugText(renderer, qcRect.x + 14.0f, qcRect.y + 12.0f, 0.92f, tab0);
                SDL_SetRenderDrawColor(renderer, quickChatTab == 1 ? 250 : 160, quickChatTab == 1 ? 218 : 180, quickChatTab == 1 ? 120 : 210, 255);
                drawScaledDebugText(renderer, qcRect.x + 132.0f, qcRect.y + 12.0f, 0.92f, tab1);
                for (int qi = 0; qi < 6; ++qi) {
                    const SDL_FRect rowR{qcRect.x + 12.0f, qcRect.y + 38.0f + static_cast<float>(qi) * 28.0f, qcW - 24.0f, 24.0f};
                    const bool sel = (qi == quickChatIdx);
                    drawPanel(renderer, rowR, sel ? 46 : 24, sel ? 68 : 34, sel ? 108 : 52, 235);
                    if (sel) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &rowR);
                    }
                    SDL_SetRenderDrawColor(renderer, 236, 244, 255, 255);
                    const std::string lbl = tr((quickChatTab == 0) ? kPartyCmdLabels[qi] : kQuickChatPresets[qi]);
                    drawScaledDebugText(renderer, rowR.x + 10.0f, rowR.y + 6.0f, 1.0f,
                                        std::to_string(qi + 1) + ". " + lbl);
                }
                {
                    const auto gl = core::glyphLabelsFor(effectiveGlyphFamily());
                    SDL_SetRenderDrawColor(renderer, 165, 195, 225, 235);
                    drawScaledDebugText(renderer, qcRect.x + 14.0f, qcRect.y + qcH - 22.0f, 0.8f, trf("{lb}/{rb} or L/R: Switch Tab", {{"lb", std::string(gl.lb)}, {"rb", gl.rb}}));
                }
            }

            // Controller Disconnected notice banner
            if (nowMs < gamepadDisconnectUntilMs && !gamepad) {
                const std::string discMsg = tr("Controller Disconnected - Reconnect or press any key");
                const float dw = std::min(static_cast<float>(sw) - 32.0f, 430.0f);
                const float dx = (static_cast<float>(sw) - dw) * 0.5f;
                const float dy = static_cast<float>(sh) * 0.25f;
                render::ui::drawToastPill(renderer, SDL_FRect{dx, dy, dw, 28.0f}, 245, 110, 95, 1.0f);
                SDL_SetRenderDrawColor(renderer, 255, 220, 215, 255);
                drawScaledDebugText(renderer, dx + 16.0f, dy + 9.0f, 1.0f, discMsg);
            }

#ifndef __EMSCRIPTEN__
            if (touchControlsVisible && !anyTouchModalOpen) {
                const bool isTerm = (render::ui::skinMode() == render::ui::SkinMode::Terminal);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

                // Virtual analog joystick (appears where the left thumb touches)
                if (touchState.joyActive) {
                    if (isTerm) {
                        render::ui::drawDisc(renderer, touchState.joyOriginX, touchState.joyOriginY, ui::TouchLayout::kJoyBaseRadius, 8, 22, 42, 125);
                        render::ui::drawRing(renderer, touchState.joyOriginX, touchState.joyOriginY, ui::TouchLayout::kJoyBaseRadius, 2.0f, 56, 232, 255, 170);
                        render::ui::drawDisc(renderer, touchState.joyOriginX + touchState.knobOffsetX, touchState.joyOriginY + touchState.knobOffsetY, ui::TouchLayout::kJoyKnobRadius, 56, 232, 255, 185);
                        render::ui::drawRing(renderer, touchState.joyOriginX + touchState.knobOffsetX, touchState.joyOriginY + touchState.knobOffsetY, ui::TouchLayout::kJoyKnobRadius, 2.0f, 224, 247, 255, 230);
                    } else {
                        render::ui::drawDisc(renderer, touchState.joyOriginX, touchState.joyOriginY, ui::TouchLayout::kJoyBaseRadius, 18, 26, 42, 115);
                        render::ui::drawRing(renderer, touchState.joyOriginX, touchState.joyOriginY, ui::TouchLayout::kJoyBaseRadius, 2.0f, 147, 164, 196, 140);
                        render::ui::drawDisc(renderer, touchState.joyOriginX + touchState.knobOffsetX, touchState.joyOriginY + touchState.knobOffsetY, ui::TouchLayout::kJoyKnobRadius, 90, 160, 255, 185);
                        render::ui::drawRing(renderer, touchState.joyOriginX + touchState.knobOffsetX, touchState.joyOriginY + touchState.knobOffsetY, ui::TouchLayout::kJoyKnobRadius, 2.0f, 232, 238, 252, 210);
                    }
                }

                const bool idleCombatButtons = (map.moral == "SAFE_ZONE") && !touchState.atkHeld && selectedTargetId.empty() &&
                    (nowMs > lastCombatInputMs + 4000ULL);
                const float combatOpacity = idleCombatButtons ? 0.38f : 1.0f;
                const float combatRadius = idleCombatButtons ? 0.88f : 1.0f;

                auto drawTouchCircleBtn = [&](const ui::TouchCircle& c, Uint8 fr, Uint8 fg, Uint8 fb, Uint8 rr, Uint8 rg, Uint8 rb,
                                              int iconId, const std::string& label, int cdSec, int reqLv, bool lowCost,
                                              int count, bool targetCrosshair, bool activeGlow,
                                              float opacityScale = 1.0f, float radiusScale = 1.0f,
                                              const std::string& costLabel = "", float cdFrac = 0.0f) {
                    if (!c.visible) return;
                    const float cr = c.r * radiusScale;
                    const float scale = (reqLv > 0) ? 0.55f : (lowCost ? 0.42f : 1.0f);
                    const Uint8 discA = static_cast<Uint8>(std::clamp(((reqLv > 0 || lowCost) ? 150.0f : 230.0f) * opacityScale, 0.0f, 255.0f));
                    const Uint8 ringA = static_cast<Uint8>(std::clamp((lowCost ? 140.0f : 240.0f) * opacityScale, 0.0f, 255.0f));
                    const Uint8 fgA = static_cast<Uint8>(std::clamp((lowCost ? 150.0f : 255.0f) * opacityScale, 0.0f, 255.0f));
                    render::ui::drawDisc(renderer, c.cx, c.cy, cr,
                        static_cast<Uint8>(fr * scale), static_cast<Uint8>(fg * scale), static_cast<Uint8>(fb * scale),
                        discA);
                    render::ui::drawRing(renderer, c.cx, c.cy, cr, activeGlow ? 2.5f : 2.0f,
                        lowCost ? 120 : rr, lowCost ? 130 : rg, lowCost ? 145 : rb, ringA);
                    if (activeGlow) {
                        render::ui::drawRing(renderer, c.cx, c.cy, cr + 3.0f, 1.5f, rr, rg, rb,
                            static_cast<Uint8>(std::clamp(165.0f * opacityScale, 0.0f, 255.0f)));
                    }
                    bool drewArt = false;
                    if (iconId > 0) {
                        if (SDL_Texture* tex = assets->getIcon(iconId)) {
                            const float isz = cr * 1.15f;
                            const Uint8 texA = static_cast<Uint8>(std::clamp(((reqLv > 0 || lowCost) ? 110.0f : 255.0f) * opacityScale, 0.0f, 255.0f));
                            if (texA < 255) SDL_SetTextureAlphaMod(tex, texA);
                            SDL_FRect dst{c.cx - isz * 0.5f, c.cy - isz * 0.5f - (label.empty() ? 0.0f : 3.0f), isz, isz};
                            SDL_RenderTexture(renderer, tex, nullptr, &dst);
                            if (texA < 255) SDL_SetTextureAlphaMod(tex, 255);
                            drewArt = true;
                        }
                    } else if (targetCrosshair) {
                        SDL_SetRenderDrawColor(renderer, 255, 226, 160, static_cast<Uint8>(245.0f * opacityScale));
                        const SDL_FRect box{c.cx - 6.0f, c.cy - 9.0f, 12.0f, 12.0f};
                        SDL_RenderRect(renderer, &box);
                        SDL_RenderLine(renderer, c.cx - 9.0f, c.cy - 3.0f, c.cx + 9.0f, c.cy - 3.0f);
                        SDL_RenderLine(renderer, c.cx, c.cy - 12.0f, c.cx, c.cy + 6.0f);
                        drewArt = true;
                    }
                    if (!label.empty()) {
                        const float lblScale = (cr >= 40.0f) ? 0.92f : 0.72f;
                        const float lw = measureUiText(label) * lblScale;
                        const float ly = drewArt ? (c.cy + cr * 0.34f) : (c.cy - 5.0f * lblScale);
                        SDL_SetRenderDrawColor(renderer, 244, 247, 255, fgA);
                        drawScaledDebugText(renderer, c.cx - lw * 0.5f, ly, lblScale, label);
                    }
                    if (!costLabel.empty() && reqLv <= 0 && cdSec <= 0) {
                        const float cw = measureUiText(costLabel) * 0.65f;
                        if (lowCost) SDL_SetRenderDrawColor(renderer, 255, 118, 118, fgA);
                        else SDL_SetRenderDrawColor(renderer, 130, 232, 255, fgA);
                        drawScaledDebugText(renderer, c.cx - cw * 0.5f, c.cy - cr * 0.78f, 0.65f, costLabel);
                    }
                    if (count > 0) {
                        const std::string cs = "x" + std::to_string(count);
                        const float cw = measureUiText(cs) * 0.75f;
                        SDL_SetRenderDrawColor(renderer, 255, 232, 158, fgA);
                        drawScaledDebugText(renderer, c.cx + cr * 0.55f - cw * 0.5f, c.cy + cr * 0.42f, 0.75f, cs);
                    }
                    if (cdSec > 0 || reqLv > 0) {
                        const float sweepH = (cdSec > 0 && cdFrac > 0.0f) ? (cr * 1.9f * std::clamp(cdFrac, 0.1f, 1.0f)) : (cr * 1.9f);
                        render::ui::drawDisc(renderer, c.cx, c.cy, cr - 2.0f, 8, 12, 20, static_cast<Uint8>(165.0f * opacityScale));
                        if (cdSec > 0 && cdFrac > 0.0f) {
                            SDL_SetRenderDrawColor(renderer, 56, 189, 248, static_cast<Uint8>(65.0f * opacityScale));
                            SDL_FRect sweepR{c.cx - cr * 0.55f, c.cy + cr * 0.95f - sweepH, cr * 1.1f, sweepH};
                            SDL_RenderFillRect(renderer, &sweepR);
                        }
                        const std::string ov = (cdSec > 0) ? (std::to_string(cdSec) + "s") : (trf("Lv{reqLv}", {{"reqLv", std::to_string(reqLv)}}));
                        const float ow = measureUiText(ov) * 0.88f;
                        SDL_SetRenderDrawColor(renderer, 255, 216, 122, fgA);
                        drawScaledDebugText(renderer, c.cx - ow * 0.5f, c.cy - 5.0f, 0.88f, ov);
                    }
                };

                // ATK button
                if (touchLayout.atk.visible) {
                    int atkIcon = 0, atkCd = 0;
                    if (const auto* wset = activeWeaponSet(); wset && !wset->entries.empty()) {
                        const int pid = wset->entries[0].skillId;
                        if (auto sit = actionSkillCatalog.find(pid); sit != actionSkillCatalog.end()) atkIcon = sit->second.iconId;
                        if (auto cdIt = worldState.skillCooldownUntilMs.find(pid); cdIt != worldState.skillCooldownUntilMs.end() && cdIt->second > nowMs) {
                            atkCd = static_cast<int>((cdIt->second - nowMs + 999) / 1000);
                        }
                    }
                    if (isTerm) drawTouchCircleBtn(touchLayout.atk, 72, 20, 32, 245, 158, 11, atkIcon, "ATK", atkCd, 0, false, -1, false, touchState.atkHeld, combatOpacity, combatRadius);
                    else drawTouchCircleBtn(touchLayout.atk, 168, 42, 48, 212, 166, 86, atkIcon, "ATK", atkCd, 0, false, -1, false, touchState.atkHeld, combatOpacity, combatRadius);
                }

                // Skill buttons 1..4 + Dash (5)
                for (int s = 0; s < 5; ++s) {
                    const auto& c = touchLayout.skills[static_cast<std::size_t>(s)];
                    if (!c.visible) continue;
                    const int sid = touchBarSlots[static_cast<std::size_t>(s)].skillId;
                    std::string lbl = (sid <= 0) ? "LOCK" : ((s == 4) ? tr("Dash") : (s == 3 && !touchBarSlots[3].gear ? "ULT" : touchBarSlots[static_cast<std::size_t>(s)].token));
                    int iconId = 0, reqLv = 0, cdSec = 0;
                    float cdFrac = 0.0f;
                    bool lowCost = (sid <= 0);
                    std::string costLabel;
                    if (auto sit = actionSkillCatalog.find(sid); sid > 0 && sit != actionSkillCatalog.end()) {
                        if (auto b = world::skillButtonLabel(sit->second); !b.empty()) lbl = b;
                        iconId = sit->second.iconId;
                        if (!isActionSkillUnlocked(sid)) {
                            reqLv = sit->second.weaponProficiencyLevelReq > 0 ? sit->second.weaponProficiencyLevelReq : sit->second.levelReq;
                        } else {
                            for (const auto& [vital, amount] : sit->second.costs) {
                                if (localVitalCur(vital) < amount) lowCost = true;
                                if (amount > 0 && costLabel.empty()) {
                                    std::string vTag = (vital == "mp") ? "MP" : (vital == "stamina" ? "SP" : vital);
                                    costLabel = std::to_string(amount) + vTag;
                                }
                            }
                        }
                    }
                    if (auto cdIt = worldState.skillCooldownUntilMs.find(sid); sid > 0 && cdIt != worldState.skillCooldownUntilMs.end() && cdIt->second > nowMs) {
                        const std::uint64_t remMs = cdIt->second - nowMs;
                        cdSec = static_cast<int>((remMs + 999) / 1000);
                        cdFrac = std::clamp(static_cast<float>(remMs) / 5000.0f, 0.08f, 1.0f);
                    }
                    if (s == 4) {
                        if (isTerm) drawTouchCircleBtn(c, 10, 48, 66, 103, 232, 249, iconId, lbl, cdSec, reqLv, lowCost, -1, false, false, combatOpacity, combatRadius, costLabel, cdFrac);
                        else drawTouchCircleBtn(c, 28, 94, 112, 136, 216, 232, iconId, lbl, cdSec, reqLv, lowCost, -1, false, false, combatOpacity, combatRadius, costLabel, cdFrac);
                    } else {
                        if (isTerm) drawTouchCircleBtn(c, 18, 28, 64, 56, 232, 249, iconId, lbl, cdSec, reqLv, lowCost, -1, false, false, combatOpacity, combatRadius, costLabel, cdFrac);
                        else drawTouchCircleBtn(c, 62, 38, 102, 201, 164, 100, iconId, lbl, cdSec, reqLv, lowCost, -1, false, false, combatOpacity, combatRadius, costLabel, cdFrac);
                    }
                }

                // Sparring zone indicator when stepping inside a Safe Zone training yard
                if (inSafeZoneSparring() && touchLayout.atk.visible) {
                    const float sx = touchLayout.atk.cx - 58.0f;
                    const float sy = touchLayout.atk.cy - touchLayout.atk.r - 30.0f;
                    render::ui::drawToastPill(renderer, SDL_FRect{sx, sy, 116.0f, 20.0f}, 251, 191, 36, 0.92f);
                    SDL_SetRenderDrawColor(renderer, 253, 224, 71, 255);
                    drawScaledDebugText(renderer, sx + 10.0f, sy + 5.0f, 0.85f, tr("SPARRING ZONE"));
                }

                // Context button (TALK / SHOP / LOOT / USE / TGT)
                if (touchLayout.context.visible) {
                    Uint8 fr = 32, fg = 98, fb = 64, rr = 138, rg = 230, rb = 176;
                    std::string lbl = "USE";
                    bool cross = false, glow = false;
                    if (touchCtx == "tgt") {
                        lbl = "TGT"; cross = true; glow = !selectedTargetId.empty();
                        fr = 126; fg = 82; fb = 24;
                        rr = glow ? 255 : 240; rg = glow ? 106 : 192; rb = glow ? 90 : 96;
                    } else if (touchCtx == "talk") {
                        lbl = "TALK"; fr = 14; fg = 92; fb = 114; rr = 103; rg = 232; rb = 249;
                    } else if (touchCtx == "open") {
                        lbl = "OPEN"; fr = 138; fg = 88; fb = 16; rr = 251; rg = 191; rb = 36;
                    } else if (touchCtx == "shop") {
                        lbl = "SHOP"; fr = 122; fg = 88; fb = 18; rr = 250; rg = 204; rb = 21;
                    } else if (touchCtx == "loot") {
                        lbl = "LOOT"; fr = 24; fg = 110; fb = 64; rr = 74; rg = 222; rb = 128;
                    }
                    drawTouchCircleBtn(touchLayout.context, fr, fg, fb, rr, rg, rb, 0, lbl, 0, 0, false, -1, cross, glow);
                }

                // Quick Potion / Slot 1 & Slot 2 buttons
                if (touchLayout.potion.visible) {
                    const auto q0 = resolveQuickSlot(0, nowMs);
                    if (q0.iconId > 0) {
                        if (isTerm) drawTouchCircleBtn(touchLayout.potion, 54, 16, 30, 251, 113, 133, q0.iconId, "", q0.cdSec, 0, false, q0.count, false, false);
                        else drawTouchCircleBtn(touchLayout.potion, 108, 30, 42, 226, 144, 136, q0.iconId, "", q0.cdSec, 0, false, q0.count, false, false);
                    }
                }
                if (touchLayout.potion2.visible) {
                    const auto q1 = resolveQuickSlot(1, nowMs);
                    if (q1.iconId > 0) {
                        if (isTerm) drawTouchCircleBtn(touchLayout.potion2, 16, 44, 62, 56, 189, 248, q1.iconId, "", q1.cdSec, 0, false, q1.count, false, false);
                        else drawTouchCircleBtn(touchLayout.potion2, 28, 62, 92, 110, 174, 224, q1.iconId, "", q1.cdSec, 0, false, q1.count, false, false);
                    }
                }
                if (touchLayout.cmdToggle.visible) {
                    drawTouchCircleBtn(touchLayout.cmdToggle, 24, 34, 62, 56, 189, 248, 0, "CMD", 0, 0, false, -1, false, touchState.cmdWheelOpen);
                    if (touchState.cmdWheelOpen) {
                        struct CmdSliceStyle { const char* lbl; Uint8 fr, fg, fb, rr, rg, rb; };
                        static constexpr CmdSliceStyle kSlices[5] = {
                            { N_("Heal!"),  16,  58, 34,  74, 222, 128 },
                            { N_("Atk!"),   68,  20, 24, 248, 113, 113 },
                            { N_("Rev!"),   14,  48, 68,  56, 189, 248 },
                            { N_("Hold!"),  66,  48, 12, 250, 204,  21 },
                            { N_("Esc!"),   38,  44, 58, 148, 163, 184 },
                        };
                        for (int i = 0; i < 5; ++i) {
                            const auto& sc = touchLayout.cmdSlices[static_cast<std::size_t>(i)];
                            if (!sc.visible) continue;
                            const auto& st = kSlices[i];
                            drawTouchCircleBtn(sc, st.fr, st.fg, st.fb, st.rr, st.rg, st.rb, 0, tr(st.lbl), 0, 0, false, -1, false, false);
                        }
                    }
                }

                // Top-right Menu button (clean bordered button, optional gold badge for unspent stat points)
                {
                    const SDL_FRect mr{touchLayout.menuBtn.x, touchLayout.menuBtn.y, touchLayout.menuBtn.w, touchLayout.menuBtn.h};
                    render::ui::drawFantasyPanel(renderer, mr, isTerm ? 8 : 18, isTerm ? 18 : 24, isTerm ? 34 : 38, 225, false);
                    const float mw = measureUiText(tr("Menu"));
                    SDL_SetRenderDrawColor(renderer, isTerm ? 230 : 246, isTerm ? 246 : 231, isTerm ? 255 : 193, 255);
                    drawScaledDebugText(renderer, mr.x + (mr.w - mw) * 0.5f, mr.y + (mr.h - 10.0f) * 0.5f, 1.0f, tr("Menu"));
                    if (worldState.unspentStatPoints > 0) {
                        const std::string badge = std::to_string(worldState.unspentStatPoints);
                        render::ui::drawDisc(renderer, mr.x + mr.w - 4.0f, mr.y + 4.0f, 8.0f, 220, 160, 28, 255);
                        SDL_SetRenderDrawColor(renderer, 18, 20, 26, 255);
                        drawScaledDebugText(renderer, mr.x + mr.w - 7.0f, mr.y + 0.0f, 0.8f, badge);
                    }
                }

                // Slide-down Menu Drawer
                if (touchState.menuOpen) {
                    const auto drawer = ui::computeTouchMenuDrawer(touchLayout, static_cast<float>(sh), touchMenuRows);
                    const SDL_FRect dp{drawer.panel.x, drawer.panel.y, drawer.panel.w, drawer.panel.h};
                    render::ui::drawFantasyPanel(renderer, dp, 8, 18, 34, 240, false);
                    for (std::size_t ri = 0; ri < touchMenuRows.size(); ++ri) {
                        const auto& row = touchMenuRows[ri];
                        const auto& rr = drawer.rowRects[ri];
                        if (rr.y + rr.h > dp.y + dp.h - 2.0f) continue;
                        if (row.isHeader) {
                            SDL_SetRenderDrawColor(renderer, 103, 232, 249, 200);
                            drawScaledDebugText(renderer, rr.x + 6.0f, rr.y + 5.0f, 0.85f, row.label);
                        } else {
                            const SDL_FRect rRect{rr.x, rr.y, rr.w, rr.h};
                            if (row.isDanger) {
                                render::ui::drawFantasyPanel(renderer, rRect, 110, 26, 36, 232, false);
                            } else {
                                render::ui::drawFantasyPanel(renderer, rRect, 12, 26, 46, row.enabled ? 220 : 135, false);
                            }
                            SDL_SetRenderDrawColor(renderer, row.enabled ? 230 : 125, row.enabled ? 246 : 140, row.enabled ? 255 : 165, 255);
                            drawScaledDebugText(renderer, rr.x + 10.0f, rr.y + (rr.h - 10.0f) * 0.5f, 0.95f, row.label);
                        }
                    }
                }
            }
#endif
            // Ghost / Downed Recovery Card
            if (online && worldState.localIsGhost && !modalOpen) {
                const float gw = std::min(320.0f, static_cast<float>(sw) - 24.0f);
                const float gh = 86.0f;
                const float gx = (static_cast<float>(sw) - gw) * 0.5f;
                const float gy = static_cast<float>(sh) * 0.24f;
                const SDL_FRect gr{gx, gy, gw, gh};
                drawWindowPanel(renderer, gr, 238);
                SDL_SetRenderDrawColor(renderer, 255, 155, 140, 255);
                const std::string gTitle = isTermSkin ? tr("SIGNAL LOST") : "FALLEN";
                drawScaledDebugText(renderer, gx + (gw - measureUiText(gTitle)) * 0.5f, gy + 10.0f, 1.0f, gTitle);
                SDL_SetRenderDrawColor(renderer, 200, 224, 242, 255);
                const std::string gSub = isTermSkin
                    ? tr("Wait for ally Revive or return to safe zone.")
                    : tr("Wait for an ally to revive you, or open your bag.");
                drawScaledDebugText(renderer, gx + (gw - measureUiText(gSub) * 0.9f) * 0.5f, gy + 28.0f, 0.9f, gSub);
                const auto* escBtn = findEscapeHudButton();
                std::string btnLbl = escBtn ? escBtn->label : tr("Open Bag");
                if (gamepadActive) {
                    const auto gl = core::glyphLabelsFor(effectiveGlyphFamily());
                    btnLbl += std::string(" [") + gl.south + "]";
                }
                ghostReturnBtnRect = SDL_FRect{gx + (gw - 168.0f) * 0.5f, gy + 48.0f, 168.0f, 28.0f};
                render::ui::drawFantasyPanel(renderer, ghostReturnBtnRect, 14, 52, 80, 242, false);
                if (gamepadActive) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &ghostReturnBtnRect);
                }
                SDL_SetRenderDrawColor(renderer, 230, 248, 255, 255);
                drawScaledDebugText(renderer, ghostReturnBtnRect.x + (ghostReturnBtnRect.w - measureUiText(btnLbl)) * 0.5f, ghostReturnBtnRect.y + 9.0f, 1.0f, btnLbl);
            }
            if (hoverTip.active && (!touchControlsVisible || longPressTipReady)) {
                const float tipW = 248.0f;
                const float tipH = 48.0f + static_cast<float>(hoverTip.lines.size()) * 14.0f;
                float tipX = tipAnchorX + 16.0f;
                float tipY = tipAnchorY + 14.0f;
                if (tipX + tipW > static_cast<float>(sw) - 10.0f) tipX = tipAnchorX - tipW - 12.0f;
                if (tipY + tipH > static_cast<float>(sh) - 10.0f) tipY = tipAnchorY - tipH - 12.0f;
                tipX = std::clamp(tipX, 10.0f, std::max(10.0f, static_cast<float>(sw) - tipW - 10.0f));
                tipY = std::clamp(tipY, 10.0f, std::max(10.0f, static_cast<float>(sh) - tipH - 10.0f));
                drawPanel(renderer, SDL_FRect{tipX, tipY, tipW, tipH}, 12, 16, 26, 246);
                SDL_SetRenderDrawColor(renderer, 250, 218, 120, 255);
                drawScaledDebugText(renderer, tipX + 10.0f, tipY + 10.0f, 1.0f, hoverTip.title);
                if (!hoverTip.subtitle.empty()) {
                    SDL_SetRenderDrawColor(renderer, 155, 185, 225, 255);
                    drawScaledDebugText(renderer, tipX + 10.0f, tipY + 25.0f, 0.9f, hoverTip.subtitle);
                }
                float hty = tipY + 41.0f;
                for (const auto& hl : hoverTip.lines) {
                    SDL_SetRenderDrawColor(renderer, hl.r, hl.g, hl.b, 255);
                    drawScaledDebugText(renderer, tipX + 10.0f, hty, 0.9f, hl.text);
                    hty += 14.0f;
                }
            }
        }

        if (screen != ClientScreen::IN_WORLD) {
            const std::string verTag = std::string("v") + MORGANA_CLIENT_VERSION + "-" + MORGANA_BUILD_SHA;
            const float vw = (gUiFont && gUiFont->isLoaded()) ? gUiFont->measureWidth(verTag, 1.0f) : measureUiText(verTag);
            SDL_SetRenderDrawColor(renderer, 145, 165, 198, 210);
            drawScaledDebugText(renderer, static_cast<float>(sw) - vw - 14.0f, static_cast<float>(sh) - 20.0f, 1.0f, verTag);
        }

        if (audioEngine) audioEngine->update();
        drawAssetProgress();
        if (editorMode && screen == ClientScreen::IN_WORLD) {
            const auto ea = editorUi.renderPanels(
                renderer, mapEditor, eventEditor, showEventEditor,
                contentEditor, showContentEditor, contentCatalog, *assets, online && ws.isConnected()
            );
            SDL_SetRenderScale(renderer, dpiScaleX, dpiScaleY);
            if (ea.draftModified && mapEditor.hasDraft()) {
                map = mapEditor.draft();
                clearMinimap();
            }
            if (ea.saveServer) saveEditedMapToServer();
            if (ea.saveLocal) saveEditedMapLocal();
            if (ea.revert && mapEditor.revert()) {
                map = mapEditor.draft();
                clearMinimap();
            }
            if (ea.closeEditor) {
                editorMode = false;
                editorStrokeActive = false;
                mapEditor.cancelRect();
            }
            if (ea.eventActions.selectEventId > 0) {
                auto it = contentCatalog.events.find(ea.eventActions.selectEventId);
                if (it != contentCatalog.events.end()) eventEditor.loadEvent(it->second);
            }
            if (ea.eventActions.selectCommonEventId > 0) {
                auto it = contentCatalog.commonEvents.find(ea.eventActions.selectCommonEventId);
                if (it != contentCatalog.commonEvents.end()) eventEditor.loadCommonEvent(it->second);
            }
            if (ea.eventActions.createEventAtMap) {
                int maxId = 0;
                for (const auto& [id, _] : contentCatalog.events) maxId = std::max(maxId, id);
                const auto* lpEv = worldState.localPlayer();
                const int ex = lpEv ? static_cast<int>(std::lround(lpEv->targetX)) : 0;
                const int ey = lpEv ? static_cast<int>(std::lround(lpEv->targetY)) : 0;
                eventEditor.createNewEvent(maxId + 1, map.id, ex, ey);
            }
            if (ea.eventActions.createCommonEvent) {
                createNewCommonEvent();
            }
            if (ea.eventActions.saveServer) saveEditedEventToServer();
            if (ea.eventActions.saveLocal) saveEditedEventLocal();
            if (ea.eventActions.testRun) testEditedEventOnServer();
            if (ea.eventActions.revert) eventEditor.revert();

            if (ea.contentActions.createNew && ea.contentActions.selectKind.has_value()) {
                createContentRecord(*ea.contentActions.selectKind);
            } else if (ea.contentActions.selectKind.has_value()) {
                selectContentRecord(*ea.contentActions.selectKind, ea.contentActions.selectId);
            }
            if (ea.contentActions.duplicateCurrent) duplicateContentRecord();
            if (ea.contentActions.saveServer) saveEditedContentToServer();
            if (ea.contentActions.saveLocal) saveEditedContentLocal();
            if (ea.contentActions.revert) contentEditor.revert();
        }
        if (screenFlashAlpha > 0.005f) {
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
            const Uint8 fa = static_cast<Uint8>(std::clamp(screenFlashAlpha, 0.0f, 0.35f) * 255.0f);
            SDL_SetRenderDrawColor(renderer, screenFlashR, screenFlashG, screenFlashB, fa);
            SDL_FRect fRect{0.0f, 0.0f, static_cast<float>(sw), static_cast<float>(sh)};
            SDL_RenderFillRect(renderer, &fRect);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        }
        if (glitchBurstStartMs != 0) {
            const float elapsed = static_cast<float>(nowMs - glitchBurstStartMs);
            if (elapsed >= 440.0f) {
                glitchBurstStartMs = 0;
            } else {
                if (elapsed < 260.0f) {
                    render::drawGlitchBurst(renderer, elapsed / 260.0f, static_cast<float>(sw), static_cast<float>(sh));
                }
                if (!reducedMotion) {
                    const float p = elapsed / 440.0f;
                    const float ease = std::sin(p * 3.14159265f);
                    const float barH = std::round(22.0f * ease);
                    if (barH >= 1.0f) {
                        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                        SDL_SetRenderDrawColor(renderer, 4, 6, 12, static_cast<Uint8>(215.0f * ease));
                        SDL_FRect topBarR{0.0f, 0.0f, static_cast<float>(sw), barH};
                        SDL_FRect botBarR{0.0f, static_cast<float>(sh) - barH, static_cast<float>(sw), barH};
                        SDL_RenderFillRect(renderer, &topBarR);
                        SDL_RenderFillRect(renderer, &botBarR);
                    }
                }
            }
        }
        if (!game.hud.readouts.empty()) {
            const auto hudSt = customHudState();
            for (const auto& r : game.hud.readouts) {
                if (r.warnEffect != "glitch_edges" || r.warnAt < 0) continue;
                if (r.showWhen == "combat" && !onCombatMap()) continue;
                if (r.showWhen == "town" && onCombatMap()) continue;
                const long long val = ui::sourceValue(r.source, hudSt);
                if (val < r.warnAt) continue;
                const long long maxV = ui::readoutMax(r, hudSt);
                const float denom = static_cast<float>(std::max<long long>(1, (maxV > r.warnAt ? maxV : r.warnAt + 40) - r.warnAt));
                const float intensity = std::clamp(static_cast<float>(val - r.warnAt) / denom, 0.0f, 1.0f);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                if (reducedMotion) {
                    const Uint8 edgeA = static_cast<Uint8>(68.0f + 72.0f * intensity);
                    SDL_SetRenderDrawColor(renderer, colorblindPalette ? 245 : 34, colorblindPalette ? 168 : 211, colorblindPalette ? 32 : 238, edgeA);
                    SDL_FRect topEdge{0.0f, 0.0f, static_cast<float>(sw), 4.0f};
                    SDL_FRect botEdge{0.0f, static_cast<float>(sh) - 4.0f, static_cast<float>(sw), 4.0f};
                    SDL_FRect leftEdge{0.0f, 0.0f, 4.0f, static_cast<float>(sh)};
                    SDL_FRect rightEdge{static_cast<float>(sw) - 4.0f, 0.0f, 4.0f, static_cast<float>(sh)};
                    SDL_RenderFillRect(renderer, &topEdge);
                    SDL_RenderFillRect(renderer, &botEdge);
                    SDL_RenderFillRect(renderer, &leftEdge);
                    SDL_RenderFillRect(renderer, &rightEdge);
                } else {
                    const float pulse = 0.6f + 0.4f * std::sin(static_cast<float>(nowMs) * 0.012f);
                    const Uint8 edgeA = static_cast<Uint8>((28.0f + 56.0f * intensity) * pulse);
                    SDL_SetRenderDrawColor(renderer, 34, 211, 238, edgeA);
                    SDL_FRect topEdge{0.0f, 0.0f, static_cast<float>(sw), 6.0f};
                    SDL_FRect botEdge{0.0f, static_cast<float>(sh) - 6.0f, static_cast<float>(sw), 6.0f};
                    SDL_RenderFillRect(renderer, &topEdge);
                    SDL_RenderFillRect(renderer, &botEdge);
                    SDL_SetRenderDrawColor(renderer, 232, 121, 249, edgeA);
                    SDL_FRect leftEdge{0.0f, 0.0f, 6.0f, static_cast<float>(sh)};
                    SDL_FRect rightEdge{static_cast<float>(sw) - 6.0f, 0.0f, 6.0f, static_cast<float>(sh)};
                    SDL_RenderFillRect(renderer, &leftEdge);
                    SDL_RenderFillRect(renderer, &rightEdge);
                    const std::uint64_t bucket = nowMs / 120ULL;
                    const int barCount = 2 + static_cast<int>(intensity * 2.5f);
                    for (int gi = 0; gi < barCount; ++gi) {
                        const std::uint64_t h = (bucket * 2654435761ULL + static_cast<std::uint64_t>(gi) * 97ULL);
                        const float gy = static_cast<float>(h % static_cast<std::uint64_t>(std::max(32, sh - 8)));
                        const float gh = 2.0f + static_cast<float>((h >> 8) % 4ULL);
                        const float gx = static_cast<float>((h >> 12) % static_cast<std::uint64_t>(std::max(32, sw / 3)));
                        const float gw = static_cast<float>(sw) * (0.28f + 0.45f * static_cast<float>((h >> 16) % 100ULL) / 100.0f);
                        SDL_SetRenderDrawColor(renderer, (gi % 2 == 0) ? 34 : 232, (gi % 2 == 0) ? 211 : 121, (gi % 2 == 0) ? 238 : 249, static_cast<Uint8>(38.0f + 54.0f * intensity));
                        SDL_FRect gBar{gx, gy, gw, gh};
                        SDL_RenderFillRect(renderer, &gBar);
                    }
                }
                break;
            }
        }
        while (!activeCaptions.empty() && nowMs >= activeCaptions.front().createdMs &&
               (nowMs - activeCaptions.front().createdMs) >= 2600ULL) {
            activeCaptions.pop_front();
        }
        if (soundCaptions && !activeCaptions.empty()) {
            float capY = static_cast<float>(sh) - (tvSafeArea ? 132.0f : 114.0f);
            for (int ci = static_cast<int>(activeCaptions.size()) - 1; ci >= 0; --ci) {
                const auto& cap = activeCaptions[static_cast<std::size_t>(ci)];
                const std::uint64_t age = (nowMs >= cap.createdMs) ? (nowMs - cap.createdMs) : 0ULL;
                const float alphaF = (age > 2100ULL) ? std::clamp(1.0f - static_cast<float>(age - 2100ULL) / 500.0f, 0.0f, 1.0f) : 1.0f;
                const float tw = measureUiText(cap.text);
                const float pw = tw + 22.0f;
                const float ph = 22.0f;
                const float px = (static_cast<float>(sw) - pw) * 0.5f;
                render::ui::drawToastPill(renderer, SDL_FRect{px, capY, pw, ph}, 56, 224, 255, alphaF * 0.95f);
                SDL_SetRenderDrawColor(renderer, 245, 250, 255, static_cast<Uint8>(255.0f * alphaF));
                drawScaledDebugText(renderer, px + 11.0f, capY + 5.0f, 1.0f, cap.text);
                capY -= (ph + 5.0f);
            }
        }
        if (crtOverlay && !reducedMotion) {
            render::drawCrtOverlay(renderer, static_cast<float>(sw), static_cast<float>(sh), nowMs);
        }
        drawDebugBoundsOverlay(sw, sh);
        drawDebugOverlayPanel(sw, sh);
        frameCount++;
        if (exitAfterFrames > 0 && frameCount >= exitAfterFrames && !captureWritten) {
            writeScreenshot();
            writeStateDump();
            captureWritten = true;
            running = false;
        }
        SDL_RenderPresent(renderer);
    }

    void shutdown() {
        editorUi.shutdown();
        clientLog.info("Client shutting down cleanly");
        clientLog.close();
        gUiFont = nullptr;
        clearPreview();
        clearMinimap();
        uiFont.reset();
        audioEngine.reset();
        if (textInputActive && window) SDL_StopTextInput(window);
        ws.disconnect();
        if (gamepad) {
            SDL_CloseGamepad(gamepad);
            gamepad = nullptr;
        }
        mapRenderer.reset();
        assets.reset();
        if (renderer) {
            SDL_DestroyRenderer(renderer);
            renderer = nullptr;
        }
        if (window) {
            SDL_DestroyWindow(window);
            window = nullptr;
        }
        SDL_Quit();
    }
};

static AppContext* gApp = nullptr;

#ifdef __EMSCRIPTEN__
extern "C" {

EMSCRIPTEN_KEEPALIVE void morgana_set_touch_move(float dx, float dy) {
    if (!gApp) return;
    gApp->touchDx = std::clamp(dx, -1.0f, 1.0f);
    gApp->touchDy = std::clamp(dy, -1.0f, 1.0f);
}

EMSCRIPTEN_KEEPALIVE void morgana_set_touch_cam(float dxPx, float dyPx, int active) {
    if (!gApp) return;
    if (active != 0) {
        if (gApp->cameraTilt != 0 && !gApp->game.cameraLock) {
            gApp->touchCamActive = true;
            gApp->lockOnCamEnabled = false;
            gApp->beginCameraTiltDrag();
            gApp->cameraYawCustomized = true;
            gApp->cameraYawTargetRad += dxPx * 0.0065f;
            gApp->cameraTiltDragTarget = std::clamp(gApp->cameraTiltDragTarget + dyPx * 0.0030f, 0.35f, 1.0f);
        }
    } else if (gApp->touchCamActive) {
        gApp->touchCamActive = false;
        gApp->endCameraTiltDrag();
    }
}

EMSCRIPTEN_KEEPALIVE void morgana_set_touch_visible(int visible) {
    if (!gApp) return;
    gApp->touchControlsVisible = (visible != 0);
}

EMSCRIPTEN_KEEPALIVE void morgana_set_gamepad_active(int active) {
    if (!gApp) return;
    const bool b = (active != 0);
    gApp->gamepadActive = b;
    gApp->prevGamepadActiveForWeb = b;
    if (b) gApp->gamepadDisconnectUntilMs = 0;
}

EMSCRIPTEN_KEEPALIVE void morgana_trigger_attack() {
    if (!gApp) return;
    gApp->triggerAttack(SDL_GetTicks());
}

EMSCRIPTEN_KEEPALIVE void morgana_trigger_interact() {
    if (!gApp) return;
    gApp->triggerInteract();
}

/** Runs the game HUD button at [index] (a `menu` button, listed as a row of the phone Menu). */
EMSCRIPTEN_KEEPALIVE void morgana_hud_button(int index) {
    if (!gApp) return;
    gApp->runHudButton(index);
}

/** The web shell's joystick area asks first: 1 when (x, y), in CSS pixels of the canvas, hit a game HUD button. */
EMSCRIPTEN_KEEPALIVE int morgana_hud_tap(float x, float y) {
    if (!gApp) return 0;
    return gApp->tapCustomHud(x, y) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE void morgana_cycle_target() {
    if (!gApp) return;
    gApp->cycleHostileTarget();
    if (gApp->cameraTilt != 0 && !gApp->selectedTargetId.empty()) {
        gApp->lockOnCamEnabled = true;
    }
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_inventory() {
    if (!gApp) return;
    gApp->toggleInventory();
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_character() {
    if (!gApp) return;
    gApp->toggleCharacter();
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_quests() {
    if (!gApp) return;
    gApp->toggleQuests();
}

EMSCRIPTEN_KEEPALIVE int morgana_toggle_mute() {
    if (!gApp) return 0;
    return gApp->toggleMute() ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_settings() {
    if (!gApp) return;
    gApp->toggleSettings();
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_world_map() {
    if (!gApp) return;
    gApp->toggleWorldMap();
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_social() {
    if (!gApp) return;
    gApp->toggleSocial();
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_market() {
    if (!gApp) return;
    gApp->toggleMarket();
}

EMSCRIPTEN_KEEPALIVE void morgana_trigger_skill(int index) {
    if (!gApp) return;
    gApp->triggerActionSkillIndex(index, SDL_GetTicks());
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_skills() {
    if (!gApp) return;
    gApp->toggleSkills();
}

EMSCRIPTEN_KEEPALIVE void morgana_assign_skill_slot(int slotIdx, int entryIdx) {
    if (!gApp) return;
    gApp->assignSkillSlot(slotIdx, entryIdx);
}

EMSCRIPTEN_KEEPALIVE void morgana_use_hotbar(int index) {
    if (!gApp) return;
    gApp->activateHotbarSlot(index, SDL_GetTicks());
}

EMSCRIPTEN_KEEPALIVE void morgana_send_chat(const char* text) {
    if (!gApp || !text) return;
    gApp->sendChatMessage(std::string(text));
}

EMSCRIPTEN_KEEPALIVE void morgana_cycle_zoom() {
    if (!gApp) return;
    gApp->zoomSetting = core::WorldZoom::nextSetting(gApp->zoomSetting);
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_night() {
    if (!gApp) return;
    gApp->nightMode = !gApp->nightMode;
    gApp->daylight = gApp->nightMode ? 0.35f : 1.0f;
}

// The page's name text box (see __morganaEditName in web/index.html) reports each change, Enter and closing.
EMSCRIPTEN_KEEPALIVE void morgana_set_char_name(const char* text) {
    if (!gApp || !text) return;
    gApp->setCharName(std::string(text));
}

EMSCRIPTEN_KEEPALIVE void morgana_submit_char_name() {
    if (!gApp) return;
    gApp->sendCreateCharacter();
}

EMSCRIPTEN_KEEPALIVE void morgana_name_box_closed() {
    if (!gApp) return;
    gApp->nameFocused = false;
}

EMSCRIPTEN_KEEPALIVE void morgana_logout() {
    if (!gApp) return;
    gApp->logout();
}

EMSCRIPTEN_KEEPALIVE void morgana_connect(const char* spec, int useTls, const char* user, const char* pass) {
    if (!gApp) return;
    gApp->connectOnline(spec ? spec : "localhost:7002", useTls != 0, user ? user : "", pass ? pass : "");
}

EMSCRIPTEN_KEEPALIVE void morgana_play_offline() {
    if (!gApp) return;
    gApp->startOffline();
}

EMSCRIPTEN_KEEPALIVE const char* morgana_desktop_state() {
    static std::string buf;
    if (!gApp) {
        buf = "{}";
        return buf.c_str();
    }
    const auto* lp = gApp->worldState.localPlayer();
    int unread = 0;
    nlohmann::json mails = nlohmann::json::array();
    for (const auto& mm : gApp->worldState.mailInbox) {
        if (!mm.read) ++unread;
        std::string att;
        if (mm.attachedItem.has_value()) {
            auto iit = gApp->itemCatalog.find(mm.attachedItem->itemId);
            const std::string iname = (iit != gApp->itemCatalog.end()) ? iit->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(mm.attachedItem->itemId)}}));
            att = iname + " x" + std::to_string(mm.attachedItem->amount);
        }
        mails.push_back({
            {"id", mm.id},
            {"sender", mm.senderName},
            {"subject", mm.subject},
            {"body", mm.body},
            {"read", mm.read ? 1 : 0},
            {"claimed", mm.claimed ? 1 : 0},
            {"attachment", att}
        });
    }
    const int story = gApp->worldState.variables.count("story") ? static_cast<int>(gApp->worldState.variables.at("story")) : 0;
    const int gold = (gApp->currencyItemId > 0) ? gApp->worldState.countItem(gApp->currencyItemId) : 0;
    int virusCores = 0;
    for (const auto& [iid, idef] : gApp->contentCatalog.items) {
        if (idef.name == "Virus Core") {
            virusCores = gApp->worldState.countItem(iid);
            break;
        }
    }
    nlohmann::json replied = nlohmann::json::object();
    for (const auto& [vk, vv] : gApp->worldState.variables) {
        if (vk.rfind("reply_", 0) == 0 && vv > 0) {
            replied[vk.substr(6)] = 1;
        }
    }
    const int bgmPct = gApp->audioEngine ? static_cast<int>(std::round(gApp->audioEngine->bgmVolume() * 100.0f)) : 0;
    const int sfxPct = gApp->audioEngine ? static_cast<int>(std::round(gApp->audioEngine->sfxVolume() * 100.0f)) : 0;
    int winW = 1280, winH = 720;
    float winDensity = 1.0f;
    if (gApp->window) {
        SDL_GetWindowSize(gApp->window, &winW, &winH);
        winDensity = SDL_GetWindowDisplayScale(gApp->window);
    }
    const int resolvedZoom = gApp->zoomSetting == 0
        ? core::WorldZoom::resolve(gApp->zoomSetting, winW, winH, winDensity)
        : gApp->zoomSetting;
    nlohmann::json settingsObj = {
        {"bgmPct", bgmPct},
        {"sfxPct", sfxPct},
        {"muted", (gApp->audioEngine && gApp->audioEngine->isMuted()) ? 1 : 0},
        {"minimap", gApp->minimapVisible ? 1 : 0},
        {"night", gApp->nightMode ? 1 : 0},
        {"zoomLabel", core::WorldZoom::label(resolvedZoom)},
        {"chatFade", gApp->ephemeralChat ? 1 : 0},
        {"autoLoot", gApp->autoLootEnabled ? 1 : 0},
        {"shake", gApp->screenShakeEnabled ? 1 : 0},
        {"rumble", gApp->rumbleEnabled ? 1 : 0},
        {"safeArea", gApp->tvSafeArea ? 1 : 0},
        {"autoPot", gApp->autoPotionThresholdPercent},
        {"colorblind", gApp->colorblindPalette ? 1 : 0},
        {"cameraTilt", gApp->cameraTilt},
        {"crt", gApp->crtOverlay ? 1 : 0},
        {"reducedMotion", gApp->reducedMotion ? 1 : 0},
        {"highContrast", gApp->highContrast ? 1 : 0},
        {"captions", gApp->soundCaptions ? 1 : 0},
        {"controlHints", gApp->gamepadCheatSheetOpen ? 1 : 0},
        {"language", gApp->currentLanguageName()},
        {"languageTag", i18n::localizer().language()},
        {"version", std::string(MORGANA_CLIENT_VERSION) + "-" + MORGANA_BUILD_SHA}
    };
    nlohmann::json j = {
        {"unreadMail", unread},
        {"story", story},
        {"level", gApp->worldState.localLevel},
        {"name", lp ? lp->name : gApp->username},
        {"gold", gold},
        {"virusCores", virusCores},
        {"replied", replied},
        {"inTown", gApp->onCombatMap() ? 0 : 1},
        {"crt", gApp->crtOverlay ? 1 : 0},
        {"gameName", gApp->game.name.empty() ? tr("World") : gApp->game.name},
        {"mails", mails},
        {"settings", settingsObj}
    };
    buf = j.dump();
    return buf.c_str();
}

EMSCRIPTEN_KEEPALIVE void morgana_mail_action(const char* action, const char* mailId) {
    if (!gApp || !action || !gApp->online || !gApp->ws.isConnected()) return;
    gApp->ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{action, mailId ? mailId : ""}));
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_crt() {
    if (!gApp) return;
    gApp->crtOverlay = !gApp->crtOverlay;
    gApp->savePersistedSettings();
}

EMSCRIPTEN_KEEPALIVE void morgana_setting_action(const char* key, int delta) {
    if (!gApp || !key) return;
    const std::string k(key);
    if (k == "bgm" && gApp->audioEngine) {
        gApp->audioEngine->setBgmVolume(gApp->audioEngine->bgmVolume() + static_cast<float>(delta) * 0.1f);
        gApp->savePersistedSettings();
    } else if (k == "sfx" && gApp->audioEngine) {
        gApp->audioEngine->setSfxVolume(gApp->audioEngine->sfxVolume() + static_cast<float>(delta) * 0.1f);
        gApp->savePersistedSettings();
    } else if (k == "mute") {
        gApp->toggleMute();
    } else if (k == "minimap") {
        gApp->minimapVisible = !gApp->minimapVisible;
        gApp->savePersistedSettings();
    } else if (k == "night") {
        gApp->nightMode = !gApp->nightMode;
        gApp->daylight = gApp->nightMode ? 0.35f : 1.0f;
    } else if (k == "zoom") {
        gApp->zoomSetting = core::WorldZoom::nextSetting(gApp->zoomSetting);
        gApp->savePersistedSettings();
    } else if (k == "chatFade") {
        gApp->ephemeralChat = !gApp->ephemeralChat;
        gApp->savePersistedSettings();
    } else if (k == "autoLoot") {
        gApp->autoLootEnabled = !gApp->autoLootEnabled;
        gApp->savePersistedSettings();
    } else if (k == "shake") {
        gApp->screenShakeEnabled = !gApp->screenShakeEnabled;
        if (!gApp->screenShakeEnabled) gApp->shakeIntensity = 0.0f;
        gApp->savePersistedSettings();
    } else if (k == "rumble") {
        gApp->rumbleEnabled = !gApp->rumbleEnabled;
        gApp->savePersistedSettings();
    } else if (k == "safeArea") {
        gApp->tvSafeArea = !gApp->tvSafeArea;
        gApp->savePersistedSettings();
    } else if (k == "autoPot") {
        gApp->autoPotionThresholdPercent = (gApp->autoPotionThresholdPercent == 0) ? 35 : (gApp->autoPotionThresholdPercent == 35 ? 50 : 0);
        gApp->savePersistedSettings();
    } else if (k == "colorblind") {
        gApp->colorblindPalette = !gApp->colorblindPalette;
        gApp->savePersistedSettings();
    } else if (k == "cameraTilt") {
        gApp->cameraTilt = (gApp->cameraTilt + 1) % 3;
        gApp->cameraTiltChosen = true;
        gApp->savePersistedSettings();
    } else if (k == "crt") {
        gApp->crtOverlay = !gApp->crtOverlay;
        gApp->savePersistedSettings();
    } else if (k == "reducedMotion") {
        gApp->reducedMotion = !gApp->reducedMotion;
        if (gApp->reducedMotion) {
            gApp->shakeIntensity = 0.0f;
            gApp->hitStopRemainingSec = 0.0f;
            gApp->screenFlashAlpha = 0.0f;
            gApp->glitchBurstStartMs = 0;
        }
        gApp->savePersistedSettings();
    } else if (k == "highContrast") {
        gApp->highContrast = !gApp->highContrast;
        render::ui::setHighContrast(gApp->highContrast);
        gApp->savePersistedSettings();
    } else if (k == "captions") {
        gApp->soundCaptions = !gApp->soundCaptions;
        if (!gApp->soundCaptions) gApp->activeCaptions.clear();
        gApp->savePersistedSettings();
    } else if (k == "controlHints") {
        gApp->gamepadCheatSheetOpen = !gApp->gamepadCheatSheetOpen;
    } else if (k == "language") {
        gApp->cycleLanguage();
    }
}

EMSCRIPTEN_KEEPALIVE void morgana_run_command(const char* cmd) {
    if (!gApp || !cmd) return;
    gApp->sendChatMessage(std::string(cmd));
}

EMSCRIPTEN_KEEPALIVE const char* morgana_probe() {
    static std::string buf;
    if (!gApp) {
        buf = "{\"ready\":false}";
        return buf.c_str();
    }
    const char* screenStr = "UNKNOWN";
    switch (gApp->screen) {
        case ClientScreen::LOGIN: screenStr = "LOGIN"; break;
        case ClientScreen::CONNECTING: screenStr = "CONNECTING"; break;
        case ClientScreen::CHARACTER_SELECT: screenStr = "CHARACTER_SELECT"; break;
        case ClientScreen::IN_WORLD: screenStr = "IN_WORLD"; break;
        case ClientScreen::AUTH_FAILED: screenStr = "AUTH_FAILED"; break;
    }
    const auto* lp = gApp->worldState.localPlayer();
    const float px = lp ? lp->visX : gApp->localTileX;
    const float py = lp ? lp->visY : gApp->localTileY;
    const int gold = (gApp->currencyItemId > 0) ? gApp->worldState.countItem(gApp->currencyItemId) : 0;

    nlohmann::json playerObj = {
        {"name", lp ? lp->name : gApp->username},
        {"x", px},
        {"y", py},
        {"tileX", static_cast<int>(std::floor(px + 0.5f))},
        {"tileY", static_cast<int>(std::floor(py + 0.5f))},
        {"hp", gApp->worldState.localHp},
        {"maxHp", gApp->worldState.localMaxHp},
        {"mp", gApp->worldState.localMp},
        {"maxMp", gApp->worldState.localMaxMp},
        {"stamina", gApp->worldState.localStamina},
        {"maxStamina", gApp->worldState.localMaxStamina},
        {"level", gApp->worldState.localLevel},
        {"xp", gApp->worldState.localXp},
        {"xpToNext", gApp->worldState.localXpToNext},
        {"gold", gold},
        {"isGhost", gApp->worldState.localIsGhost},
        {"moving", lp ? lp->moving : false}
    };

    struct NpcDist { const state::NpcEntity* npc; float dist; };
    std::vector<NpcDist> nearNpcs;
    nearNpcs.reserve(gApp->worldState.npcs.size());
    for (const auto& [_, ne] : gApp->worldState.npcs) {
        if (!ne.alive) continue;
        const float dx = ne.visX - px;
        const float dy = ne.visY - py;
        nearNpcs.push_back({&ne, std::sqrt(dx * dx + dy * dy)});
    }
    std::sort(nearNpcs.begin(), nearNpcs.end(), [](const NpcDist& a, const NpcDist& b) {
        return a.dist < b.dist;
    });
    nlohmann::json npcsArr = nlohmann::json::array();
    const std::size_t maxNpcs = std::min<std::size_t>(nearNpcs.size(), 80);
    for (std::size_t i = 0; i < maxNpcs; ++i) {
        const auto* ne = nearNpcs[i].npc;
        npcsArr.push_back({
            {"id", ne->instanceId},
            {"npcId", ne->npcId},
            {"name", ne->name},
            {"x", ne->visX},
            {"y", ne->visY},
            {"hp", ne->hp},
            {"maxHp", ne->maxHp},
            {"ownerId", ne->ownerId},
            {"dist", nearNpcs[i].dist}
        });
    }

    nlohmann::json groundArr = nlohmann::json::array();
    const std::size_t maxGround = std::min<std::size_t>(gApp->worldState.groundItems.size(), 10);
    for (std::size_t i = 0; i < maxGround; ++i) {
        const auto& gi = gApp->worldState.groundItems[i];
        groundArr.push_back({
            {"itemId", gi.itemId},
            {"x", gi.tileX},
            {"y", gi.tileY},
            {"amount", gi.quantity}
        });
    }

    nlohmann::json dlgJson = nullptr;
    if (gApp->worldState.activeDialogue.has_value()) {
        const auto& d = *gApp->worldState.activeDialogue;
        dlgJson = {
            {"eventId", d.eventId},
            {"speaker", d.speakerName},
            {"text", d.dialogueText},
            {"choices", d.choiceLabels}
        };
    }

    nlohmann::json plugJson = nullptr;
    if (gApp->worldState.activePluginWindow.has_value()) {
        const auto& pw = *gApp->worldState.activePluginWindow;
        nlohmann::json btns = nlohmann::json::array();
        for (const auto& b : pw.buttons) {
            btns.push_back({{"id", b.id}, {"label", b.label}, {"enabled", b.enabled}});
        }
        plugJson = {
            {"id", pw.id},
            {"title", pw.title},
            {"buttons", btns}
        };
    }

    nlohmann::json chatArr = nlohmann::json::array();
    const std::size_t chatTotal = gApp->worldState.chatLog.size();
    const std::size_t chatStart = chatTotal > 8 ? chatTotal - 8 : 0;
    for (std::size_t i = chatStart; i < chatTotal; ++i) {
        chatArr.push_back(gApp->worldState.chatLog[i].message);
    }

    nlohmann::json warpsArr = nlohmann::json::array();
    {
        const auto* m = gApp->mapCache.find(gApp->worldState.activeMapId);
        if (!m) m = &gApp->map;
        for (int wy = 0; wy < m->height; ++wy) {
            for (int wx = 0; wx < m->width; ++wx) {
                const auto* mc = m->cellAt(wx, wy);
                if (!mc || !mc->isWarp) continue;
                int targetMapId = 0;
                for (const auto& attr : mc->attributes) {
                    if (attr.is_object() && attr.value("_type", "") == "Warp") {
                        targetMapId = attr.value("targetMapId", 0);
                        break;
                    }
                }
                warpsArr.push_back({{"x", wx}, {"y", wy}, {"targetMapId", targetMapId}});
            }
        }
    }

    nlohmann::json j = {
        {"ready", true},
        {"screen", screenStr},
        {"inWorld", gApp->screen == ClientScreen::IN_WORLD},
        {"connected", gApp->ws.isConnected()},
        {"statusBanner", gApp->statusBanner},
        {"mapId", gApp->worldState.activeMapId},
        {"mapName", gApp->map.name},
        {"mapWidth", gApp->map.width},
        {"mapHeight", gApp->map.height},
        {"inCombatMap", gApp->onCombatMap()},
        {"daylight", gApp->sceneDaylight(SDL_GetTicks())},
        {"clock", gApp->game.clock.present ? gApp->game.clock.at(gApp->serverTickEstimate.at(SDL_GetTicks())).clockText() : std::string()},
        {"player", playerObj},
        {"npcs", npcsArr},
        {"warps", warpsArr},
        {"groundItems", groundArr},
        {"dialogue", dlgJson},
        {"pluginWindow", plugJson},
        {"activeShopId", gApp->worldState.activeShopId},
        {"modalOpen", gApp->prevModalOpen},
        {"recentChat", chatArr}
    };
    buf = j.dump();
    return buf.c_str();
}

EMSCRIPTEN_KEEPALIVE int morgana_is_walkable(int x, int y) {
    if (!gApp) return 0;
    const auto* m = gApp->mapCache.find(gApp->worldState.activeMapId);
    if (!m) m = &gApp->map;
    if (x < 0 || y < 0 || x >= m->width || y >= m->height) return 0;
    const auto* c = m->cellAt(x, y);
    return (c && !c->blocked) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE void morgana_choose_dialogue(int choiceIndex) {
    if (!gApp) return;
    gApp->chooseDialogue(choiceIndex);
}

EMSCRIPTEN_KEEPALIVE void morgana_plugin_click(const char* buttonId) {
    if (!gApp || !gApp->worldState.activePluginWindow.has_value() || !gApp->ws.isConnected()) return;
    gApp->sendPluginAction(gApp->worldState.activePluginWindow->id, buttonId ? buttonId : "");
}

EMSCRIPTEN_KEEPALIVE void morgana_close_modal() {
    if (!gApp) return;
    gApp->closeActiveModal();
}

} // extern "C"

static void emscriptenTick(void* arg) {
    auto* ctx = static_cast<AppContext*>(arg);
    if (!ctx) return;
    try {
        ctx->tick();
    } catch (const std::exception& ex) {
        // An uncaught exception aborts the whole wasm module and freezes the page; say what it was instead.
        std::cerr << "[error] frame failed: " << ex.what() << "\n";
    }
    if (!ctx->running) {
        emscripten_cancel_main_loop();
        gApp = nullptr;
        ctx->shutdown();
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE const char* morgana_ui_telemetry_json() {
    static std::string buf;
    buf = gApp ? gApp->uiTelemetry.toJson() : "{}";
    return buf.c_str();
}
#endif

int main(int argc, char* argv[]) {
#ifdef __EMSCRIPTEN__
    std::string gameDir = "/game";
#else
    std::string gameDir = "../games/blank";
#endif
    int mapId = 0;
    bool smoke = false;
    bool explicitGameDir = false;
#ifdef __EMSCRIPTEN__
    std::string cacheDir = "/cache";
#else
    std::string cacheDir;
#endif
    std::string connectSpec;
    bool useTls = false;
    std::string username = "Admin";
    std::string password = "password";
    std::string ticket;
    std::string preferredChar;
    std::string langOverride;
    int exitAfterFrames = 0;
    std::string screenshotPath;
    std::string dumpStatePath;
    std::string dumpUiTelemetryPath;
    std::string weatherOverride;
    int timePermilleOverride = -1;
    int cameraXOverride = -1;
    int cameraYOverride = -1;
    float tiltOverride = -1.0f;
    bool headless = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--game" && i + 1 < argc) { gameDir = argv[++i]; explicitGameDir = true; }
        else if (arg == "--map" && i + 1 < argc) mapId = std::atoi(argv[++i]);
        else if (arg == "--connect" && i + 1 < argc) connectSpec = argv[++i];
        else if (arg == "--tls") useTls = true;
        else if (arg == "--user" && i + 1 < argc) username = argv[++i];
        else if (arg == "--pass" && i + 1 < argc) password = argv[++i];
        else if (arg == "--ticket" && i + 1 < argc) ticket = argv[++i];
        else if (arg == "--char" && i + 1 < argc) preferredChar = argv[++i];
        else if (arg == "--smoke") smoke = true;
        else if (arg == "--cache" && i + 1 < argc) cacheDir = argv[++i];
        else if (arg == "--exit-after-frames" && i + 1 < argc) exitAfterFrames = std::atoi(argv[++i]);
        else if (arg == "--screenshot" && i + 1 < argc) screenshotPath = argv[++i];
        else if (arg == "--dump-state" && i + 1 < argc) dumpStatePath = argv[++i];
        else if (arg == "--dump-ui-telemetry" && i + 1 < argc) dumpUiTelemetryPath = argv[++i];
        else if (arg == "--weather" && i + 1 < argc) weatherOverride = argv[++i];
        else if (arg == "--time-permille" && i + 1 < argc) timePermilleOverride = std::atoi(argv[++i]);
        else if (arg == "--camera-x" && i + 1 < argc) cameraXOverride = std::atoi(argv[++i]);
        else if (arg == "--camera-y" && i + 1 < argc) cameraYOverride = std::atoi(argv[++i]);
        else if (arg == "--tilt" && i + 1 < argc) tiltOverride = static_cast<float>(std::atof(argv[++i]));
        else if (arg == "--lang" && i + 1 < argc) langOverride = argv[++i];
        else if (arg == "--headless") headless = true;
    }

    if (smoke) return runSmokeCheck(gameDir, mapId);

    auto ctx = std::make_unique<AppContext>();
    ctx->gameDir = gameDir;
#ifdef __EMSCRIPTEN__
    // Downloaded art lives in IndexedDB, so a returning player fetches only what changed.
    EM_ASM({
        Module.morganaCacheReady = false;
        try {
            FS.mkdir('/cache');
            FS.mount(IDBFS, {}, '/cache');
            FS.syncfs(true, function(error) {
                if (error) console.warn('[assets] no saved cache', error);
                Module.morganaCacheReady = true;
            });
        } catch (error) {
            console.warn('[assets] cache is in memory only', error);
            Module.morganaCacheReady = true;
        }
    });
#else
    if (cacheDir.empty()) {
        if (char* pref = SDL_GetPrefPath("Morgana", "RealmsClient")) {
            cacheDir = std::string(pref) + "assets";
            SDL_free(pref);
        }
    }
#endif
    ctx->library.setCacheDir(cacheDir);
    ctx->username = username;
    ctx->preferredChar = preferredChar;
    ctx->newCharName = preferredChar.empty() ? username : preferredChar;
    ctx->exitAfterFrames = exitAfterFrames;
    ctx->screenshotPath = screenshotPath;
    ctx->dumpStatePath = dumpStatePath;
    ctx->dumpUiTelemetryPath = dumpUiTelemetryPath;
#ifdef __ANDROID__
    ctx->touchControlsVisible = true;
    ctx->touchSeen = true;
#endif
    if (!connectSpec.empty()) {
        ctx->clearGameContent();
    } else if (explicitGameDir) {
        ctx->loadLocalContent(mapId);
    } else {
#ifdef __ANDROID__
        ctx->clearGameContent();
        ctx->screen = ClientScreen::LOGIN;
#else
        if (!ctx->loadLocalContent(mapId)) {
            ctx->clearGameContent();
            ctx->screen = ClientScreen::LOGIN;
        }
#endif
    }

    if (!weatherOverride.empty()) ctx->map.weather = weatherOverride;
    if (cameraXOverride >= 0) ctx->localTileX = cameraXOverride;
    if (cameraYOverride >= 0) ctx->localTileY = cameraYOverride;
    if (tiltOverride >= 0.0f) {
        ctx->cameraTiltCurrent = tiltOverride;
        ctx->cameraTiltDragTarget = tiltOverride;
    }
    if (timePermilleOverride >= 0) {
        const long long dayLen = std::max(1, ctx->game.clock.def.dayLengthTicks);
        const long long startOff = static_cast<long long>(ctx->game.clock.def.startTimePermille) * dayLen / 1000LL;
        const long long desiredTick = std::max(0LL, static_cast<long long>(std::clamp(timePermilleOverride, 0, 999)) * dayLen / 1000LL - startOff);
        ctx->daylight = static_cast<float>(ctx->game.clock.at(desiredTick).light) / 1000.0f;
    }

    if (!connectSpec.empty()) {
        std::string host;
        int port = 7002;
        if (parseHostPort(connectSpec, host, port) && ctx->ws.connect(host, port, useTls)) {
            ctx->online = true;
            ctx->connectHost = host;
            ctx->connectPort = port;
            ctx->connectTls = useTls;
            ctx->screen = ClientScreen::CONNECTING;
            ctx->statusBanner = ticket.empty() ? (trf("Authenticating as {username}...", {{"username", username}})) : tr("Authenticating with ticket...");
            std::cout << "[net] connected to " << host << ":" << port << "\n";
            if (!ticket.empty()) {
                ctx->ws.sendText(protocol::encodeClientJson(protocol::ResumeSessionPacket{ticket}));
            } else {
                ctx->ws.sendText(protocol::encodeClientJson(protocol::AuthenticatePacket{username, password}));
            }
        } else {
            ctx->online = true;
            ctx->screen = ClientScreen::AUTH_FAILED;
            ctx->statusBanner = trf("Failed to connect to {connectSpec}: {lastError}", {{"connectSpec", connectSpec}, {"lastError", ctx->ws.lastError()}});
            std::cerr << "[net] " << ctx->statusBanner << "\n";
        }
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO)) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        return 1;
    }

    {
        int padCount = 0;
        if (SDL_JoystickID* pads = SDL_GetGamepads(&padCount)) {
            if (padCount > 0) {
                ctx->gamepad = SDL_OpenGamepad(pads[0]);
                ctx->gamepadFamily = AppContext::detectGamepadFamily(ctx->gamepad);
            }
            SDL_free(pads);
        }
    }

    ctx->window = SDL_CreateWindow(
        ("Morgana Realms C++ (SDL3) - " + ctx->game.name).c_str(),
        1280, 720,
        (headless ? SDL_WINDOW_HIDDEN : SDL_WINDOW_RESIZABLE) | SDL_WINDOW_HIGH_PIXEL_DENSITY
    );
    if (!ctx->window) {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        SDL_Quit();
        return 1;
    }

    ctx->renderer = SDL_CreateRenderer(ctx->window, nullptr);
    if (!ctx->renderer) {
        std::cerr << "SDL_CreateRenderer failed: " << SDL_GetError() << "\n";
        SDL_DestroyWindow(ctx->window);
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderVSync(ctx->renderer, 1);

#ifndef __EMSCRIPTEN__
    if (char* pref = SDL_GetPrefPath("MorganaEngine", "Client")) {
        ctx->clientLog.open(std::filesystem::path(pref) / "morgana_client.log");
        SDL_free(pref);
        const char* plat = SDL_GetPlatform();
        const char* rname = SDL_GetRendererName(ctx->renderer);
        ctx->clientLog.info(
            std::string("Startup v") + MORGANA_CLIENT_VERSION + "-" + MORGANA_BUILD_SHA +
            " platform=" + (plat ? plat : "unknown") +
            " renderer=" + (rname ? rname : "unknown")
        );
    }
#endif

    const auto resolveAsset = [library = &ctx->library](const std::string& path) { return library->resolve(path); };
    ctx->assets = std::make_unique<assets::AssetStore>(ctx->renderer, resolveAsset);
    ctx->uiFont = std::make_unique<render::FontRenderer>();
    for (const std::string& fp : {
             gameDir + "/assets/fonts/ui.ttf",
             std::string("/engine_assets/ui_font.ttf"),
             std::string("ui_font.ttf"),
             std::string("assets/ui_font.ttf"),
             std::string("../assets/ui_font.ttf"),
             std::string("client-cpp/assets/ui_font.ttf")
         }) {
        if (ctx->uiFont->load(ctx->renderer, fp, 13.0f)) {
            gUiFont = ctx->uiFont.get();
            ctx->engineFontPath = fp;
            break;
        }
    }
    ctx->audioEngine = std::make_unique<audio::AudioEngine>(resolveAsset);
    ctx->loadPersistedSettings();
    if (!langOverride.empty()) ctx->languageSetting = langOverride;
    ctx->loadEngineLanguages();
    if (!ctx->online && !ctx->gameDir.empty()) ctx->reloadGameLanguages();
    else ctx->applyLanguage(true);
    if (!ctx->map.bgmTrackId.empty()) {
        ctx->audioEngine->playMusic(ctx->map.bgmTrackId);
    }
    ctx->audioEngine->playAmbient(ctx->resolveAmbientTrack());
    ctx->mapRenderer = std::make_unique<render::MapRenderer>(*ctx->assets);
    ctx->editorUi.init(ctx->window, ctx->renderer);

    ctx->lastMs = SDL_GetTicks();
    gApp = ctx.get();

#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop_arg(emscriptenTick, ctx.release(), 0, true);
    return 0;
#else
    while (ctx->running) {
        ctx->tick();
    }
    gApp = nullptr;
    ctx->shutdown();
    return 0;
#endif
}
