#include "app/TickFrame.hpp"

void AppContext::renderTwinStickReticle(TickFrame& tf) {
    if (!game.ui.twinStickAim || editorMode || !fightingAllowed() || tf.modalOpen || !mapRenderer) return;
    if (game.ui.sceneMode == "ui_only" || map.width <= 0 || map.height <= 0) return;

    const std::uint64_t nowMs = tf.nowMs;
    const float ts = static_cast<float>(std::max(1, map.tileSize));
    const float pwx = (localTileX + 0.5f) * ts;
    const float pwy = (localTileY + 0.5f) * ts;

    float aimWx = 0.0f;
    float aimWy = 0.0f;
    float fade = 1.0f;
    if (twinStick.hasAimWorld && twinStick.firing) {
        aimWx = twinStick.aimWorldX;
        aimWy = twinStick.aimWorldY;
    } else if (twinStick.hasAimWorld && twinStick.hasRecentAim(nowMs, 1800ULL)) {
        const std::uint64_t age = nowMs - twinStick.lastAimMs;
        fade = (age < 900ULL) ? 1.0f : std::clamp(1.0f - static_cast<float>(age - 900ULL) / 900.0f, 0.2f, 1.0f);
        aimWx = pwx + twinStick.lastAimDirX * ts * 4.5f;
        aimWy = pwy + twinStick.lastAimDirY * ts * 4.5f;
        if (!touchControlsVisible && hasMousePos) {
            aimWx = twinStick.aimWorldX;
            aimWy = twinStick.aimWorldY;
            fade = 0.92f;
        }
    } else if (localMoving) {
        const auto [fdx, fdy] = facingStep(localDir);
        const float flen = std::max(1.0f, std::hypot(static_cast<float>(fdx), static_cast<float>(fdy)));
        aimWx = pwx + (static_cast<float>(fdx) / flen) * ts * 3.8f;
        aimWy = pwy + (static_cast<float>(fdy) / flen) * ts * 3.8f;
        fade = 0.42f;
    } else {
        return;
    }

    float psx = 0.0f, psy = 0.0f, pk = 1.0f;
    float asx = 0.0f, asy = 0.0f, ak = 1.0f;
    if (!mapRenderer->worldToScreen(pwx, pwy, psx, psy, pk) ||
        !mapRenderer->worldToScreen(aimWx, aimWy, asx, asy, ak)) {
        return;
    }
    // Raise origin slightly to torso height so the laser sight leaves the weapon rather than the feet.
    psy -= 14.0f * pk;

    const float dx = asx - psx;
    const float dy = asy - psy;
    const float dist = std::hypot(dx, dy);
    if (dist < 10.0f) return;

    const bool isTactical = (render::ui::skinMode() == render::ui::SkinMode::Tactical);
    const Uint8 lr = isTactical ? (twinStick.firing ? 255 : 226) : (twinStick.firing ? 255 : 56);
    const Uint8 lg = isTactical ? (twinStick.firing ? 94 : 232) : (twinStick.firing ? 196 : 228);
    const Uint8 lb = isTactical ? (twinStick.firing ? 26 : 240) : (twinStick.firing ? 72 : 255);

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    // Segmented neon laser sightline from weapon toward aim point.
    const float startOff = std::min(dist * 0.25f, 18.0f * pk);
    const float endOff = std::max(startOff + 4.0f, dist - 14.0f);
    const float ux = dx / dist;
    const float uy = dy / dist;
    constexpr int kSegs = 6;
    const float span = endOff - startOff;
    for (int i = 0; i < kSegs; ++i) {
        const float t0 = static_cast<float>(i) / static_cast<float>(kSegs);
        const float t1 = t0 + 0.62f / static_cast<float>(kSegs);
        const float x0 = psx + ux * (startOff + span * t0);
        const float y0 = psy + uy * (startOff + span * t0);
        const float x1 = psx + ux * (startOff + span * std::min(1.0f, t1));
        const float y1 = psy + uy * (startOff + span * std::min(1.0f, t1));
        const Uint8 a = static_cast<Uint8>(fade * (twinStick.firing ? 185.0f : 120.0f) * (0.45f + 0.55f * t0));
        SDL_SetRenderDrawColor(renderer, lr, lg, lb, a);
        SDL_RenderLine(renderer, x0, y0, x1, y1);
    }

    // Crisp crosshair reticle at the aim point.
    const float pulse = twinStick.firing ? (1.0f + 0.14f * std::sin(static_cast<float>(nowMs) * 0.025f)) : 1.0f;
    const float r = (twinStick.firing ? 12.0f : 10.0f) * pulse;
    const float inner = 4.0f;
    const Uint8 ra = static_cast<Uint8>(std::clamp(fade * 240.0f, 40.0f, 245.0f));

    // Outer subtle dark halo for readability on bright tiles.
    SDL_SetRenderDrawColor(renderer, 6, 12, 22, static_cast<Uint8>(ra * 0.6f));
    const SDL_FRect dotBg{asx - 2.5f, asy - 2.5f, 5.0f, 5.0f};
    SDL_RenderFillRect(renderer, &dotBg);

    SDL_SetRenderDrawColor(renderer, lr, lg, lb, ra);
    // 4 cardinal crosshair ticks
    SDL_RenderLine(renderer, asx - r, asy, asx - inner, asy);
    SDL_RenderLine(renderer, asx + inner, asy, asx + r, asy);
    SDL_RenderLine(renderer, asx, asy - r, asx, asy - inner);
    SDL_RenderLine(renderer, asx, asy + inner, asx, asy + r);

    // 4 corner bracket ticks framing the reticle
    const float c = r * 0.92f;
    const float arm = 3.5f;
    SDL_RenderLine(renderer, asx - c, asy - c, asx - c + arm, asy - c);
    SDL_RenderLine(renderer, asx - c, asy - c, asx - c, asy - c + arm);
    SDL_RenderLine(renderer, asx + c, asy - c, asx + c - arm, asy - c);
    SDL_RenderLine(renderer, asx + c, asy - c, asx + c, asy - c + arm);
    SDL_RenderLine(renderer, asx - c, asy + c, asx - c + arm, asy + c);
    SDL_RenderLine(renderer, asx - c, asy + c, asx - c, asy + c - arm);
    SDL_RenderLine(renderer, asx + c, asy + c, asx + c - arm, asy + c);
    SDL_RenderLine(renderer, asx + c, asy + c, asx + c, asy + c - arm);

    // Center dot
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, ra);
    const SDL_FRect dot{asx - 1.5f, asy - 1.5f, 3.0f, 3.0f};
    SDL_RenderFillRect(renderer, &dot);
}

void AppContext::renderTwinStickStatusHud(TickFrame& tf) {
    auto vitalRatio = [](const VitalView& v) {
        return v.max > 0 ? std::clamp(static_cast<float>(v.cur) / static_cast<float>(v.max), 0.0f, 1.0f) : 0.0f;
    };
    const float x = tf.hudLeft;
    const float y = tf.hudTop;
    const float w = touchControlsVisible ? 216.0f : 244.0f;
    const bool isTactical = (render::ui::skinMode() == render::ui::SkinMode::Tactical);
    const float h = isTactical ? 62.0f : 58.0f;
    const SDL_FRect box{x, y, w, h};
    phoneStripHitRect = box;
    tf.unitFrameH = h;
    tf.mobileLeftBottomY = y + h + hudUnitFrameExtra;

    // Tactical skin: chamfered carbon-obsidian plate with bold Signal-Orange rail.
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    if (isTactical) {
        // Under 30% health the plate's edge and rail beat red.
        const bool critical = !tf.vitalViews.empty() && tf.vitalViews[0].cur > 0 && vitalRatio(tf.vitalViews[0]) < 0.30f;
        const float beat = critical ? (reducedMotion ? 1.0f : 0.5f + 0.5f * std::sin(static_cast<float>(tf.nowMs) * 0.010f)) : 0.0f;
        const auto toRed = [&](int from, int to) { return static_cast<Uint8>(static_cast<float>(from) + static_cast<float>(to - from) * beat); };
        render::ui::drawChamferedRect(renderer, box, 8.0f, toRed(13, 58), 15, 20, 224, toRed(120, 239), toRed(134, 68), toRed(154, 68), 225, true, 255, toRed(94, 40), 26);
        // Header row: solid Signal-Orange LV chip + tungsten callsign + credits
        const std::string lvTxt = trf("Lv {lvl}", {{"lvl", std::to_string(tf.lvl)}});
        const float lvW = measureUiText(lvTxt) + 10.0f;
        const SDL_FRect lvBg{x + 9.0f, y + 5.0f, lvW, 14.0f};
        SDL_SetRenderDrawColor(renderer, 255, 94, 26, 250);
        SDL_RenderFillRect(renderer, &lvBg);
        SDL_SetRenderDrawColor(renderer, 13, 15, 20, 255);
        drawScaledDebugText(renderer, lvBg.x + 5.0f, lvBg.y + 2.0f, 0.90f, lvTxt);

        std::string rightTxt = (online && currencyItemId > 0) ? std::to_string(tf.curMoney) : "";
        SDL_Texture* coin = nullptr;
        if (!rightTxt.empty() && assets) {
            if (auto cit = itemCatalog.find(currencyItemId); cit != itemCatalog.end()) coin = assets->getIcon(cit->second.iconId);
        }
        const float rightW = rightTxt.empty() ? 0.0f : (measureUiText(rightTxt) + 8.0f + (coin ? 15.0f : 0.0f));
        const std::string ptsTxt = worldState.unspentStatPoints > 0
            ? trf("+{points} pts", {{"points", std::to_string(worldState.unspentStatPoints)}}) : "";
        const float ptsW = ptsTxt.empty() ? 0.0f : (measureUiText(ptsTxt) * 0.85f + 14.0f);
        const float nameX = lvBg.x + lvBg.w + 7.0f;
        const float nameMaxW = w - (nameX - x) - rightW - ptsW - 8.0f;
        std::string head = tf.heroName; // the GHOST mark is under the box
        while (head.size() > 3 && measureUiText(head) > nameMaxW) i18n::utf8::popBack(head);
        SDL_SetRenderDrawColor(renderer, worldState.localIsGhost ? 175 : 241, worldState.localIsGhost ? 185 : 245, worldState.localIsGhost ? 198 : 249, 255);
        drawScaledDebugText(renderer, nameX, y + 6.0f, 0.95f, head);

        if (!ptsTxt.empty()) {
            // Unspent stat points: a chip, so it reads as something to act on (the box opens the Character window).
            const SDL_FRect chip{x + w - rightW - ptsW - 2.0f, y + 5.0f, ptsW - 5.0f, 14.0f};
            SDL_SetRenderDrawColor(renderer, 132, 204, 22, 235);
            SDL_RenderFillRect(renderer, &chip);
            SDL_SetRenderDrawColor(renderer, 13, 20, 8, 255);
            drawScaledDebugText(renderer, chip.x + 4.0f, chip.y + 2.0f, 0.85f, ptsTxt);
        }
        if (!rightTxt.empty()) {
            if (coin) {
                const SDL_FRect cr{x + w - rightW - 2.0f, y + 5.0f, 13.0f, 13.0f};
                SDL_RenderTexture(renderer, coin, nullptr, &cr);
            }
            SDL_SetRenderDrawColor(renderer, 251, 191, 36, 250);
            drawScaledDebugText(renderer, x + w - rightW - 4.0f + (coin ? 16.0f : 0.0f), y + 6.0f, 0.90f, rightTxt);
        }

        const float innerX = x + 9.0f;
        const float innerW = w - 16.0f;
        if (!tf.vitalViews.empty()) {
            const auto& hp = tf.vitalViews[0];
            const float ratio = vitalRatio(hp);
            const Uint8 hr = ratio < 0.30f ? 239 : (ratio < 0.60f ? 245 : 132);
            const Uint8 hg = ratio < 0.30f ? 68 : (ratio < 0.60f ? 158 : 204);
            const Uint8 hb = ratio < 0.30f ? 68 : (ratio < 0.60f ? 11 : 22);
            const SDL_FRect hpR{innerX, y + 23.0f, innerW, 14.0f};
            render::ui::drawStyledBar(renderer, hpR, ratio, hp.trail, hr, hg, hb, 245);
            SDL_SetRenderDrawColor(renderer, 250, 252, 255, 255);
            drawScaledDebugText(renderer, hpR.x + 5.0f, hpR.y + 2.0f, 0.92f,
                                hp.shortName + " " + std::to_string(hp.cur) + "/" + std::to_string(hp.max));
        }
        const int subCount = static_cast<int>(std::min<std::size_t>(2, tf.vitalViews.size() > 1 ? tf.vitalViews.size() - 1 : 0));
        if (subCount > 0) {
            const float gap = 5.0f;
            const float subW = (innerW - gap * static_cast<float>(subCount - 1)) / static_cast<float>(subCount);
            for (int i = 0; i < subCount; ++i) {
                const auto& v = tf.vitalViews[static_cast<std::size_t>(1 + i)];
                const Uint8 srCol = (i == 0) ? 59 : 245;
                const Uint8 sgCol = (i == 0) ? 130 : 158;
                const Uint8 sbCol = (i == 0) ? 246 : 11;
                const SDL_FRect sr{innerX + static_cast<float>(i) * (subW + gap), y + 41.0f, subW, 11.0f};
                render::ui::drawStyledBar(renderer, sr, vitalRatio(v), v.trail, srCol, sgCol, sbCol, 240);
                SDL_SetRenderDrawColor(renderer, 248, 250, 252, 255);
                drawScaledDebugText(renderer, sr.x + 4.0f, sr.y + 1.0f, 0.78f,
                                    v.shortName + " " + std::to_string(v.cur));
            }
        }
        // Experience through this level, along the bottom edge.
        if (online && worldState.localXpToNext > 0) {
            const float xr = std::clamp(static_cast<float>(static_cast<double>(tf.xp) / static_cast<double>(worldState.localXpToNext)), 0.0f, 1.0f);
            const SDL_FRect track{innerX, y + 55.0f, innerW, 3.0f};
            SDL_SetRenderDrawColor(renderer, 32, 36, 46, 240);
            SDL_RenderFillRect(renderer, &track);
            const SDL_FRect fill{track.x, track.y, track.w * xr, track.h};
            SDL_SetRenderDrawColor(renderer, 168, 122, 246, 255);
            SDL_RenderFillRect(renderer, &fill);
        }
        return;
    }

    // Dark translucent tactical glass panel with crisp cyan edge accents (no RPG portrait frame).
    SDL_SetRenderDrawColor(renderer, 7, 13, 24, 212);
    SDL_RenderFillRect(renderer, &box);
    SDL_SetRenderDrawColor(renderer, 56, 189, 248, 120);
    SDL_RenderRect(renderer, &box);
    // Bright cyan top-left & amber bottom-right corner accents
    SDL_SetRenderDrawColor(renderer, 56, 228, 255, 235);
    SDL_RenderLine(renderer, x, y, x + 22.0f, y);
    SDL_RenderLine(renderer, x, y, x, y + 14.0f);
    SDL_SetRenderDrawColor(renderer, 250, 204, 21, 215);
    SDL_RenderLine(renderer, x + w - 20.0f, y + h - 1.0f, x + w - 1.0f, y + h - 1.0f);
    SDL_RenderLine(renderer, x + w - 1.0f, y + h - 12.0f, x + w - 1.0f, y + h - 1.0f);

    // Header row: LV badge + callsign + unspent pts + currency chip
    const std::string lvTxt = trf("Lv {lvl}", {{"lvl", std::to_string(tf.lvl)}});
    const float lvW = measureUiText(lvTxt) + 10.0f;
    const SDL_FRect lvBg{x + 6.0f, y + 5.0f, lvW, 14.0f};
    SDL_SetRenderDrawColor(renderer, 18, 48, 72, 235);
    SDL_RenderFillRect(renderer, &lvBg);
    SDL_SetRenderDrawColor(renderer, 56, 228, 255, 210);
    SDL_RenderRect(renderer, &lvBg);
    SDL_SetRenderDrawColor(renderer, 232, 248, 255, 255);
    drawScaledDebugText(renderer, lvBg.x + 5.0f, lvBg.y + 2.0f, 0.90f, lvTxt);

    std::string rightTxt;
    if (online && currencyItemId > 0) {
        rightTxt = std::to_string(tf.curMoney);
    }
    const float rightW = rightTxt.empty() ? 0.0f : (measureUiText(rightTxt) + 8.0f);
    const std::string ptsTxt = worldState.unspentStatPoints > 0 ? ("+" + std::to_string(worldState.unspentStatPoints)) : "";
    const float ptsW = ptsTxt.empty() ? 0.0f : (measureUiText(ptsTxt) + 8.0f);
    const float nameX = lvBg.x + lvBg.w + 7.0f;
    const float nameMaxW = w - (nameX - x) - rightW - ptsW - 8.0f;
    std::string head = tf.heroName; // the GHOST mark is under the box
    while (head.size() > 3 && measureUiText(head) > nameMaxW) i18n::utf8::popBack(head);
    SDL_SetRenderDrawColor(renderer, worldState.localIsGhost ? 175 : 224, worldState.localIsGhost ? 205 : 244, 255, 255);
    drawScaledDebugText(renderer, nameX, y + 6.0f, 0.95f, head);

    if (!ptsTxt.empty()) {
        SDL_SetRenderDrawColor(renderer, 74, 222, 128, 255);
        drawScaledDebugText(renderer, x + w - rightW - ptsW - 2.0f, y + 6.0f, 0.90f, ptsTxt);
    }
    if (!rightTxt.empty()) {
        SDL_SetRenderDrawColor(renderer, 250, 204, 21, 245);
        drawScaledDebugText(renderer, x + w - rightW - 2.0f, y + 6.0f, 0.90f, rightTxt);
    }

    // Primary Hull/HP bar (shifts emerald -> amber -> crimson as HP drops)
    const float innerX = x + 6.0f;
    const float innerW = w - 12.0f;
    if (!tf.vitalViews.empty()) {
        const auto& hp = tf.vitalViews[0];
        const float ratio = vitalRatio(hp);
        const Uint8 hr = ratio < 0.30f ? 239 : (ratio < 0.60f ? 245 : 52);
        const Uint8 hg = ratio < 0.30f ? 68 : (ratio < 0.60f ? 158 : 211);
        const Uint8 hb = ratio < 0.30f ? 68 : (ratio < 0.60f ? 11 : 153);
        const SDL_FRect hpR{innerX, y + 23.0f, innerW, 14.0f};
        render::ui::drawStyledBar(renderer, hpR, ratio, hp.trail, hr, hg, hb, 245);
        // Subtle 25% tactical segment dividers
        SDL_SetRenderDrawColor(renderer, 6, 12, 22, 130);
        for (int s = 1; s < 4; ++s) {
            const float sx = hpR.x + hpR.w * (static_cast<float>(s) * 0.25f);
            SDL_RenderLine(renderer, sx, hpR.y + 1.0f, sx, hpR.y + hpR.h - 1.0f);
        }
        SDL_SetRenderDrawColor(renderer, 248, 252, 255, 255);
        drawScaledDebugText(renderer, hpR.x + 5.0f, hpR.y + 2.0f, 0.92f,
                            hp.shortName + " " + std::to_string(hp.cur) + "/" + std::to_string(hp.max));
    }

    // Side-by-side compact secondary bars (EN + THR)
    const float subCount = static_cast<float>(std::min<std::size_t>(2, tf.vitalViews.size() > 1 ? tf.vitalViews.size() - 1 : 0));
    if (subCount > 0.5f) {
        const int n = static_cast<int>(subCount);
        const float gap = 5.0f;
        const float subW = (innerW - gap * static_cast<float>(n - 1)) / subCount;
        for (int i = 0; i < n; ++i) {
            const auto& v = tf.vitalViews[static_cast<std::size_t>(1 + i)];
            const SDL_FRect sr{innerX + static_cast<float>(i) * (subW + gap), y + 41.0f, subW, 11.0f};
            render::ui::drawStyledBar(renderer, sr, vitalRatio(v), v.trail, v.r, v.g, v.b, 238);
            SDL_SetRenderDrawColor(renderer, 245, 250, 255, 250);
            drawScaledDebugText(renderer, sr.x + 4.0f, sr.y + 1.0f, 0.78f,
                                v.shortName + " " + std::to_string(v.cur));
        }
    }
}

namespace {

// Clips a textured convex polygon against an inward half-plane (p - m) . (nx, ny) >= 0.
std::vector<SDL_Vertex> clipPolyHalfPlane(
    const std::vector<SDL_Vertex>& in,
    float mx, float my, float nx, float ny
) {
    std::vector<SDL_Vertex> out;
    if (in.empty()) return out;
    out.reserve(in.size() + 1);
    auto dist = [&](const SDL_Vertex& v) {
        return (v.position.x - mx) * nx + (v.position.y - my) * ny;
    };
    SDL_Vertex prev = in.back();
    float prevD = dist(prev);
    for (const auto& cur : in) {
        const float curD = dist(cur);
        const bool prevIn = prevD >= 0.0f;
        const bool curIn = curD >= 0.0f;
        if (prevIn != curIn) {
            const float denom = prevD - curD;
            const float t = (std::fabs(denom) > 1e-6f) ? std::clamp(prevD / denom, 0.0f, 1.0f) : 0.0f;
            SDL_Vertex mid{};
            mid.position = {
                prev.position.x + (cur.position.x - prev.position.x) * t,
                prev.position.y + (cur.position.y - prev.position.y) * t
            };
            mid.tex_coord = {
                prev.tex_coord.x + (cur.tex_coord.x - prev.tex_coord.x) * t,
                prev.tex_coord.y + (cur.tex_coord.y - prev.tex_coord.y) * t
            };
            mid.color = cur.color;
            out.push_back(mid);
        }
        if (curIn) out.push_back(cur);
        prev = cur;
        prevD = curD;
    }
    return out;
}

void drawCircleClippedTexture(
    SDL_Renderer* renderer,
    SDL_Texture* tex,
    const SDL_FRect& dst,
    float cx, float cy, float radius
) {
    if (!tex || dst.w <= 0.0f || dst.h <= 0.0f || radius <= 1.0f) return;
    const SDL_FColor white{1.0f, 1.0f, 1.0f, 1.0f};
    std::vector<SDL_Vertex> poly = {
        {{dst.x, dst.y}, white, {0.0f, 0.0f}},
        {{dst.x + dst.w, dst.y}, white, {1.0f, 0.0f}},
        {{dst.x + dst.w, dst.y + dst.h}, white, {1.0f, 1.0f}},
        {{dst.x, dst.y + dst.h}, white, {0.0f, 1.0f}}
    };
    constexpr int kSides = 20;
    constexpr float kTwoPi = 6.28318530718f;
    for (int i = 0; i < kSides && !poly.empty(); ++i) {
        const float midA = (static_cast<float>(i) + 0.5f) * (kTwoPi / static_cast<float>(kSides));
        const float apothem = radius * std::cos(kTwoPi / (2.0f * static_cast<float>(kSides)));
        const float ox = std::cos(midA);
        const float oy = std::sin(midA);
        poly = clipPolyHalfPlane(poly, cx + ox * apothem, cy + oy * apothem, -ox, -oy);
    }
    if (poly.size() < 3) return;
    std::vector<int> indices;
    indices.reserve((poly.size() - 2) * 3);
    for (std::size_t i = 1; i + 1 < poly.size(); ++i) {
        indices.push_back(0);
        indices.push_back(static_cast<int>(i));
        indices.push_back(static_cast<int>(i + 1));
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(renderer, tex, poly.data(), static_cast<int>(poly.size()), indices.data(), static_cast<int>(indices.size()));
}

} // namespace

void AppContext::renderTacticalRadar(TickFrame& tf, const SDL_FRect& mmBox, SDL_Texture* activeMm) {
    const float boxCx = mmBox.x + mmBox.w * 0.5f;
    const float boxCy = mmBox.y + mmBox.h * 0.5f;
    const float R = mmBox.w * 0.5f - 3.0f;
    const float innerR = R - 2.5f;
    const float mmSize = innerR * 2.0f;

    // Carbon-obsidian circular radar disc backdrop.
    render::ui::drawDisc(renderer, boxCx, boxCy, R, 13, 15, 20, 232);

    float radarRadius = 26.0f;
    float viewCx = localTileX + 0.5f, viewCy = localTileY + 0.5f;
    if (tf.nbDraws.empty()) {
        const float w = static_cast<float>(map.width), h = static_cast<float>(map.height);
        radarRadius = std::clamp(std::max(w, h) * 0.5f, 6.0f, 26.0f);
        auto fitAxis = [&](float c, float size) {
            return size <= radarRadius * 2.0f ? size * 0.5f : std::clamp(c, radarRadius, size - radarRadius);
        };
        viewCx = fitAxis(viewCx, w);
        viewCy = fitAxis(viewCy, h);
    }
    const float pxPerTile = mmSize / (radarRadius * 2.0f);
    auto toMm = [&](float tx, float ty) -> std::pair<float, float> {
        return {boxCx + (tx - viewCx) * pxPerTile, boxCy + (ty - viewCy) * pxPerTile};
    };
    auto inCircle = [&](float px, float py, float margin) {
        return std::hypot(px - boxCx, py - boxCy) <= std::max(0.0f, innerR - margin);
    };

    for (const auto& nb : tf.nbDraws) {
        if (!nb.map || nb.map->width <= 0 || nb.map->height <= 0) continue;
        if (SDL_Texture* nbTex = ensureMinimapFor(*nb.map)) {
            auto [nx, ny] = toMm(static_cast<float>(nb.dx), static_cast<float>(nb.dy));
            SDL_FRect nbRect{nx, ny, static_cast<float>(nb.map->width) * pxPerTile, static_cast<float>(nb.map->height) * pxPerTile};
            drawCircleClippedTexture(renderer, nbTex, nbRect, boxCx, boxCy, innerR);
        }
    }
    auto [mx0, my0] = toMm(0.0f, 0.0f);
    SDL_FRect curRect{mx0, my0, static_cast<float>(map.width) * pxPerTile, static_cast<float>(map.height) * pxPerTile};
    drawCircleClippedTexture(renderer, activeMm, curRect, boxCx, boxCy, innerR);

    // Subtle concentric range rings + crosshairs.
    render::ui::drawRing(renderer, boxCx, boxCy, innerR * 0.36f, 1.0f, 148, 163, 184, 52);
    render::ui::drawRing(renderer, boxCx, boxCy, innerR * 0.68f, 1.0f, 148, 163, 184, 48);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 148, 163, 184, 40);
    SDL_RenderLine(renderer, boxCx - innerR + 4.0f, boxCy, boxCx + innerR - 4.0f, boxCy);
    SDL_RenderLine(renderer, boxCx, boxCy - innerR + 4.0f, boxCx, boxCy + innerR - 4.0f);

    const bool hideDistant = onCombatMap() && game.ui.minimapSightTiles > 0;
    auto rvit = worldState.variables.find(game.ui.minimapRevealVariable);
    const bool mapRevealed = (rvit != worldState.variables.end() && rvit->second == map.id);
    const float kDetectRadius = static_cast<float>(game.ui.minimapSightTiles);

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
            auto [sx, sy] = toMm(static_cast<float>(wx) + 0.5f, static_cast<float>(wy) + 0.5f);
            if (!inCircle(sx, sy, 3.5f)) continue;
            const auto* wcell = map.cellAt(wx, wy);
            const bool isExit = (wcell != nullptr) && world::isReturnExitWarp(*wcell, map.id, &tf.safeZoneMapIds);
            SDL_SetRenderDrawColor(renderer, isExit ? 132 : 255, isExit ? 204 : 94, isExit ? 22 : 26, 255);
            SDL_FRect outer{sx - 3.0f, sy - 3.0f, 6.0f, 6.0f};
            SDL_RenderFillRect(renderer, &outer);
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
            SDL_FRect inner{sx - 1.0f, sy - 1.0f, 2.0f, 2.0f};
            SDL_RenderFillRect(renderer, &inner);
        }
    }

    for (const auto& [_, res] : tf.renderResources) {
        if (res.depleted) continue;
        if (hideDistant && !mapRevealed &&
            std::hypot(static_cast<float>(res.tileX) - localTileX, static_cast<float>(res.tileY) - localTileY) > kDetectRadius) continue;
        auto [rx, ry] = toMm(static_cast<float>(res.tileX) + 0.5f, static_cast<float>(res.tileY) + 0.5f);
        if (!inCircle(rx, ry, 2.5f)) continue;
        SDL_SetRenderDrawColor(renderer, 132, 204, 22, 225);
        SDL_FRect rDot{rx - 1.0f, ry - 1.0f, 2.0f, 2.0f};
        SDL_RenderFillRect(renderer, &rDot);
    }

    auto drawBlip = [&](float vx, float vy, const state::NpcEntity& ne) {
        auto [nx, ny] = toMm(vx + 0.5f, vy + 0.5f);
        if (!inCircle(nx, ny, 3.5f)) return;
        auto qit = worldState.npcQuestMarkers.find(ne.npcId);
        const bool hasQuest = (qit != worldState.npcQuestMarkers.end() &&
            (qit->second == "AVAILABLE" || qit->second == "TURN_IN"));
        if (hasQuest) {
            SDL_SetRenderDrawColor(renderer, 13, 15, 20, 240);
            SDL_FRect bg{nx - 3.5f, ny - 3.5f, 7.0f, 7.0f};
            SDL_RenderFillRect(renderer, &bg);
            SDL_SetRenderDrawColor(renderer, 255, 94, 26, 255);
            SDL_FRect d{nx - 2.25f, ny - 2.25f, 4.5f, 4.5f};
            SDL_RenderFillRect(renderer, &d);
        } else if (isHostileNpc(ne)) {
            SDL_SetRenderDrawColor(renderer, 239, 68, 68, 255);
            SDL_FRect d{nx - 1.75f, ny - 1.75f, 3.5f, 3.5f};
            SDL_RenderFillRect(renderer, &d);
        } else {
            SDL_SetRenderDrawColor(renderer, 226, 232, 240, 245);
            SDL_FRect d{nx - 1.75f, ny - 1.75f, 3.5f, 3.5f};
            SDL_RenderFillRect(renderer, &d);
        }
    };
    for (const auto& [_, ne] : worldState.npcs) {
        if (!ne.alive) continue;
        const bool isCompanion = ne.instanceId.rfind("companion-", 0) == 0;
        if (hideDistant && !mapRevealed && !isCompanion &&
            std::hypot(ne.visX - localTileX, ne.visY - localTileY) > kDetectRadius) continue;
        drawBlip(ne.visX, ne.visY, ne);
    }
    for (const auto& [pid, pe] : worldState.players) {
        if (pid == worldState.localCharacterId) continue;
        auto [px, py] = toMm(pe.visX + 0.5f, pe.visY + 0.5f);
        if (!inCircle(px, py, 3.5f)) continue;
        SDL_SetRenderDrawColor(renderer, 132, 204, 22, 255);
        SDL_FRect d{px - 2.0f, py - 2.0f, 4.0f, 4.0f};
        SDL_RenderFillRect(renderer, &d);
    }

    const Uint8 qPulse = static_cast<Uint8>(190.0f + 65.0f * std::sin(static_cast<float>(tf.nowMs) * 0.008f));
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
        if (!inCircle(gx, gy, 3.5f)) continue;
        SDL_SetRenderDrawColor(renderer, 255, 94, 26, qPulse);
        SDL_FRect qDot{gx - 2.5f, gy - 2.5f, 5.0f, 5.0f};
        SDL_RenderFillRect(renderer, &qDot);
    }

    const auto [meCx, meCy] = toMm(localTileX + 0.5f, localTileY + 0.5f);
    if (cameraTilt != 0) {
        const float fovHalf = 0.52f;
        const float coneR = std::min(22.0f, innerR * 0.62f);
        const SDL_FColor cApex{1.0f, 0.37f, 0.10f, 0.36f};
        const SDL_FColor cEdge{1.0f, 0.37f, 0.10f, 0.02f};
        SDL_Vertex cv[5]{};
        cv[0] = {{meCx, meCy}, cApex, {0.0f, 0.0f}};
        for (int s = 0; s < 4; ++s) {
            const float ang = cameraYawRad - fovHalf + (2.0f * fovHalf) * (static_cast<float>(s) / 3.0f);
            cv[s + 1] = {{meCx + std::sin(ang) * coneR, meCy - std::cos(ang) * coneR}, cEdge, {0.0f, 0.0f}};
        }
        const int cIdx[9] = {0, 1, 2, 0, 2, 3, 0, 3, 4};
        SDL_RenderGeometry(renderer, nullptr, cv, 5, cIdx, 9);
    }

    // Player chevron (Tungsten-White core + dark outline + Signal-Orange apex).
    if (inCircle(meCx, meCy, 1.0f)) {
        float dirX = 0.0f, dirY = 1.0f;
        const auto [fdx, fdy] = facingStep(localDir);
        if (fdx != 0 || fdy != 0) {
            const float len = std::hypot(static_cast<float>(fdx), static_cast<float>(fdy));
            dirX = static_cast<float>(fdx) / len;
            dirY = static_cast<float>(fdy) / len;
        }
        const float perpX = -dirY, perpY = dirX;
        const float tip = 6.0f, back = 4.0f, wing = 4.2f;
        const SDL_FColor arrowCol{1.0f, 0.37f, 0.10f, 1.0f};
        const SDL_FColor outCol{0.05f, 0.06f, 0.08f, 0.96f};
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

    // Outer double bezel rings + cardinal ticks.
    render::ui::drawRing(renderer, boxCx, boxCy, R, 2.0f, 120, 134, 154, 225);
    render::ui::drawRing(renderer, boxCx, boxCy, R + 2.0f, 1.5f, 255, 94, 26, 215);
    SDL_SetRenderDrawColor(renderer, 255, 94, 26, 235);
    SDL_RenderLine(renderer, boxCx, boxCy - R - 4.0f, boxCx, boxCy - R + 2.0f);
    SDL_RenderLine(renderer, boxCx, boxCy + R - 2.0f, boxCx, boxCy + R + 4.0f);
    SDL_RenderLine(renderer, boxCx - R - 4.0f, boxCy, boxCx - R + 2.0f, boxCy);
    SDL_RenderLine(renderer, boxCx + R - 2.0f, boxCy, boxCx + R + 4.0f, boxCy);
    SDL_SetRenderDrawColor(renderer, 248, 250, 252, 230);
    drawScaledDebugText(renderer, boxCx - 2.5f, boxCy - innerR + 2.0f, 0.72f, "N"); // i18n-ignore

    // Compact chamfered zone label tucked beneath the circular bezel.
    const std::string zoneName = map.name.empty() ? (trf("Map {map}", {{"map", std::to_string(map.id)}})) : map.name;
    constexpr float kLblScale = 0.76f;
    std::string shown = zoneName;
    const auto txtW = [&](const std::string& t) { return measureUiText(t) * kLblScale; };
    // As wide as the name needs, within reason: a cut-off zone name helps nobody.
    const float pillW = std::clamp(txtW(zoneName) + 18.0f, std::max(mmBox.w + 18.0f, 96.0f), 190.0f);
    while (shown.size() > 3 && txtW(shown) > pillW - 14.0f) i18n::utf8::popBack(shown);
    if (shown.size() < zoneName.size()) {
        while (shown.size() > 3 && txtW(shown + "..") > pillW - 14.0f) i18n::utf8::popBack(shown);
        shown += "..";
    }
    SDL_FRect pill{mmBox.x + mmBox.w - pillW, mmBox.y + mmBox.h + 3.0f, pillW, 15.0f};
    // Upright phones have the Menu and Chat buttons right under the radar: the name goes below them.
    const auto& menu = tf.touchLayout.menuBtn;
    if (touchControlsVisible && menu.w > 0.0f && pill.y < menu.y + menu.h && pill.y + pill.h > menu.y) {
        pill.y = menu.y + menu.h + 4.0f;
    } else if (touchControlsVisible && portraitTouchLayout(tf.sw, tf.sh)) {
        // On the web page the Menu button is part of the page, but the row it shares with Chat (28 high) is in the same place.
        pill.y = mmBox.y + mmBox.h + 6.0f + 28.0f + 4.0f;
    }
    render::ui::drawChamferedRect(renderer, pill, 4.0f, 13, 15, 20, 224, 112, 126, 146, 210, true, 255, 94, 26);
    SDL_SetRenderDrawColor(renderer, 226, 232, 240, 255);
    drawScaledDebugText(renderer, pill.x + 8.0f, pill.y + 3.0f, kLblScale, shown);
}

void AppContext::renderTacticalQuestTicker(
    TickFrame& tf,
    const SDL_FRect& qcR,
    const std::string& title,
    const std::string& objLine,
    bool allDone
) {
    (void)tf;
    questCardRect = qcR;
    questCardInfoBtnRect = qcR;
    const Uint8 railR = allDone ? 132 : 255;
    const Uint8 railG = allDone ? 204 : 94;
    const Uint8 railB = allDone ? 22 : 26;
    render::ui::drawChamferedRect(renderer, qcR, 6.0f, 13, 15, 20, 216, 112, 126, 146, 205, true, railR, railG, railB);
    std::string shownTitle = title;
    constexpr float kTitleScale = 0.84f;
    while (shownTitle.size() > 3 && measureUiText(shownTitle) * kTitleScale > qcR.w - 16.0f) {
        i18n::utf8::popBack(shownTitle);
    }
    SDL_SetRenderDrawColor(renderer, 248, 250, 252, 255);
    drawScaledDebugText(renderer, qcR.x + 8.0f, qcR.y + 4.0f, kTitleScale, shownTitle);
    if (!objLine.empty()) {
        std::string shownObj = objLine;
        constexpr float kObjScale = 0.76f;
        // The count at the end ("0/2") is what the player looks for: shorten the words before it, never the count.
        std::string count;
        if (const auto sp = shownObj.rfind(' '); sp != std::string::npos && shownObj.find('/', sp) != std::string::npos) {
            count = shownObj.substr(sp);
            shownObj.resize(sp);
        }
        while (shownObj.size() > 3 && measureUiText(shownObj + count) * kObjScale > qcR.w - 16.0f) {
            i18n::utf8::popBack(shownObj);
        }
        shownObj += count;
        SDL_SetRenderDrawColor(renderer, allDone ? 163 : 186, allDone ? 230 : 196, allDone ? 53 : 210, 245);
        drawScaledDebugText(renderer, qcR.x + 8.0f, qcR.y + 18.0f, kObjScale, shownObj);
    }
}
