#pragma once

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
#include "host/LocalServerHost.hpp"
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
#include "ui/RetainedCanvas.hpp"
#include "ui/SettingsLayout.hpp"
#include "ui/TipText.hpp"
#include "ui/TouchControlsLayout.hpp"
#include "ui/UiTelemetry.hpp"
#include "world/MapData.hpp"
#include "world/WorldObjectSprites.hpp"

#include <SDL3/SDL.h>
#include "render/WorldFxDraw.hpp"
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
inline std::string clipChars(const std::string& s, std::size_t n) { return std::string(i18n::utf8::prefixCodePoints(s, n)); }

/** Appends what the player typed (any language) to [dst], skipping control characters, up to [maxChars] characters. */
inline void appendTyped(std::string& dst, const std::string& typed, std::size_t maxChars) {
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

inline const char* screenName(ClientScreen s) {
    switch (s) {
        case ClientScreen::LOGIN: return "LOGIN";
        case ClientScreen::CONNECTING: return "CONNECTING";
        case ClientScreen::CHARACTER_SELECT: return "CHARACTER_SELECT";
        case ClientScreen::IN_WORLD: return "IN_WORLD";
        case ClientScreen::AUTH_FAILED: return "AUTH_FAILED";
    }
    return "UNKNOWN";
}

inline std::uint32_t pngCrc32(const std::uint8_t* data, std::size_t len) {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return ~crc;
}

inline void appendBe32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<std::uint8_t>(v & 0xFF));
}

inline void appendPngChunk(std::vector<std::uint8_t>& out, const char* type, const std::vector<std::uint8_t>& data) {
    appendBe32(out, static_cast<std::uint32_t>(data.size()));
    const std::size_t typePos = out.size();
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(type[i]));
    out.insert(out.end(), data.begin(), data.end());
    appendBe32(out, pngCrc32(out.data() + typePos, 4 + data.size()));
}

inline bool writeUncompressedRgbaPng(const std::string& path, int w, int h, const std::uint8_t* rgba, int pitch) {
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

inline std::string formatMapPath(const std::string& gameDir, int mapId) {
    std::ostringstream ss;
    ss << gameDir << "/data/maps/map_" << std::setw(3) << std::setfill('0') << mapId << ".json";
    return ss.str();
}

inline std::string formatEventPath(const std::string& gameDir, int eventId) {
    std::ostringstream ss;
    ss << gameDir << "/data/events/event_" << std::setw(3) << std::setfill('0') << eventId << ".json";
    return ss.str();
}

inline std::string formatCommonEventPath(const std::string& gameDir, int commonEventId) {
    std::ostringstream ss;
    ss << gameDir << "/data/common_events/common_event_" << std::setw(3) << std::setfill('0') << commonEventId << ".json";
    return ss.str();
}

inline bool parseHostPort(const std::string& spec, std::string& host, int& port) {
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

inline const render::FontRenderer* gUiFont = nullptr;

/** Width of [text] as drawScaledDebugText draws it at scale 1 (the UI font, else SDL's 8 px debug font). */
/** The phone status strip (top left, in place of the portrait frame on touch screens). */
constexpr float kHudMargin = 10.0f;
constexpr float kPhoneStripW = 212.0f;
constexpr float kPhoneStripH = 68.0f;

inline float measureUiText(const std::string& text) {
    if (gUiFont && gUiFont->isLoaded()) return gUiFont->measureWidth(text);
    return 8.0f * static_cast<float>(i18n::utf8::length(text));
}

inline void drawScaledDebugText(SDL_Renderer* renderer, float x, float y, float scale, const std::string& text) {
    if (text.empty()) return;
    Uint8 r = 255, g = 255, b = 255, a = 255;
    SDL_GetRenderDrawColor(renderer, &r, &g, &b, &a);
    const bool onCard = render::ui::skinMode() == render::ui::SkinMode::Cozy && render::ui::onLightSurface(x + 2.0f, y + 5.0f * scale);
    if (onCard) render::ui::inkFor(r, g, b);
    if (gUiFont && gUiFont->isLoaded()) {
        gUiFont->drawText(renderer, x, y, text, r, g, b, a, scale, !onCard);
        return;
    }
    float prevScaleX = 1.0f, prevScaleY = 1.0f;
    SDL_GetRenderScale(renderer, &prevScaleX, &prevScaleY);
    Uint8 pr = 255, pg = 255, pb = 255, pa = 255;
    SDL_GetRenderDrawColor(renderer, &pr, &pg, &pb, &pa);
    SDL_SetRenderDrawColor(renderer, r, g, b, a);
    SDL_SetRenderScale(renderer, prevScaleX * scale, prevScaleY * scale);
    SDL_RenderDebugText(renderer, x / scale, y / scale, text.c_str());
    SDL_SetRenderScale(renderer, prevScaleX, prevScaleY);
    SDL_SetRenderDrawColor(renderer, pr, pg, pb, pa);
}

inline void drawPanel(SDL_Renderer* renderer, const SDL_FRect& r, Uint8 bgR, Uint8 bgG, Uint8 bgB, Uint8 bgA) {
    render::ui::drawFantasyPanel(renderer, r, bgR, bgG, bgB, bgA, r.w >= 48.0f && r.h >= 36.0f);
}

inline void drawWindowPanel(SDL_Renderer* renderer, const SDL_FRect& r, Uint8 bgA = 248) {
    drawPanel(renderer, r, 12, 16, 26, bgA);
    const auto sm = render::ui::skinMode();
    if (r.w >= 24.0f && sm != render::ui::SkinMode::Terminal && sm != render::ui::SkinMode::Tactical &&
        sm != render::ui::SkinMode::Cozy) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 92, 214, 236, 220);
        SDL_RenderLine(renderer, r.x + 6.0f, r.y + 1.0f, r.x + r.w - 6.0f, r.y + 1.0f);
    }
}

inline void drawModalHeader(SDL_Renderer* renderer, const SDL_FRect& winR, const std::string& title, const SDL_FRect& closeR) {
    const auto sm = render::ui::skinMode();
    if (sm == render::ui::SkinMode::Tactical) {
        const SDL_FRect hdr{winR.x + 2.0f, winR.y + 2.0f, std::max(0.0f, winR.w - 4.0f), 34.0f};
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 22, 26, 34, 244);
        SDL_RenderFillRect(renderer, &hdr);
        SDL_SetRenderDrawColor(renderer, 255, 94, 26, 250);
        SDL_FRect tab{hdr.x, hdr.y, 4.0f, hdr.h};
        SDL_RenderFillRect(renderer, &tab);
        SDL_RenderLine(renderer, hdr.x, hdr.y + hdr.h, hdr.x + hdr.w, hdr.y + hdr.h);
        SDL_SetRenderDrawColor(renderer, 241, 245, 249, 255);
        drawScaledDebugText(renderer, winR.x + 14.0f, winR.y + 13.0f, 1.0f, title);
        render::ui::drawChamferedRect(renderer, closeR, 5.0f, 52, 20, 24, 240, 239, 68, 68, 225, false);
        SDL_SetRenderDrawColor(renderer, 254, 226, 226, 255);
        const float cw = measureUiText(tr("Close"));
        drawScaledDebugText(renderer, closeR.x + (closeR.w - cw) * 0.5f, closeR.y + (closeR.h - 10.0f) * 0.5f, 1.0f, tr("Close"));
    } else if (sm == render::ui::SkinMode::Terminal) {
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
    } else if (sm == render::ui::SkinMode::Cozy) {
        const SDL_FRect hdr{winR.x + 4.0f, winR.y + 4.0f, std::max(0.0f, winR.w - 8.0f), 32.0f};
        render::ui::drawRoundedRect(renderer, hdr, 10.0f, SDL_FColor{1.0f, 0.90f, 0.62f, 1.0f}, SDL_FColor{0.99f, 0.82f, 0.47f, 1.0f});
        render::ui::noteSurface(hdr, true);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        drawScaledDebugText(renderer, winR.x + 16.0f, winR.y + 13.0f, 1.1f, title);
        drawPanel(renderer, closeR, 205, 74, 58, 255);
        SDL_SetRenderDrawColor(renderer, 255, 250, 240, 255);
        drawScaledDebugText(renderer, closeR.x + (closeR.w - measureUiText(tr("Close"))) * 0.5f, closeR.y + (closeR.h - 12.0f) * 0.5f, 1.0f, tr("Close"));
    } else {
        SDL_SetRenderDrawColor(renderer, 238, 244, 255, 255);
        drawScaledDebugText(renderer, winR.x + 14.0f, winR.y + 14.0f, 1.0f, title);
        drawPanel(renderer, closeR, 50, 34, 42, 235);
        SDL_SetRenderDrawColor(renderer, 255, 215, 215, 255);
        drawScaledDebugText(renderer, closeR.x + 10.0f, closeR.y + 8.0f, 1.0f, tr("Close"));
    }
}

inline bool pointInRect(float px, float py, const SDL_FRect& r) {
    return px >= r.x && px <= r.x + r.w && py >= r.y && py <= r.y + r.h;
}

inline void predictSubTileStep(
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

inline int runSmokeCheck(const std::string& gameDir, int mapId) {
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

inline void parseHexColor(const std::string& hex, Uint8& r, Uint8& g, Uint8& b) {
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


struct AppContext;
inline AppContext* gApp = nullptr;
