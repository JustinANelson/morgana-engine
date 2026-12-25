#include "app/TickFrame.hpp"

namespace {

ui::CanvasRect computeCanvasArea(const TickFrame& tf, const protocol::PluginWindowDto& pw) {
    if (pw.backdrop == "transparent") {
        return ui::CanvasRect{0.0f, 0.0f, static_cast<float>(tf.sw), static_cast<float>(tf.sh)};
    }
    const auto& c = tf.plugLayout.content;
    if (c.w >= 80.0f && c.h >= 60.0f) {
        return ui::CanvasRect{c.x, c.y, c.w, c.h};
    }
    const float pad = 12.0f;
    return ui::CanvasRect{
        tf.plugRect.x + pad,
        tf.plugRect.y + 42.0f,
        std::max(80.0f, tf.plugRect.w - pad * 2.0f),
        std::max(60.0f, tf.plugRect.h - 54.0f)
    };
}

} // namespace

bool AppContext::handlePluginCanvasPointer(TickFrame& tf, int phase, float mx, float my) {
    if (!worldState.activePluginWindow.has_value()) {
        retainedCanvas.clear();
        return false;
    }
    const auto& pw = *worldState.activePluginWindow;
    if (pw.canvasNodes.empty()) return false;

    const ui::CanvasRect area = computeCanvasArea(tf, pw);
    const ui::CanvasViewport vp = ui::CanvasViewport::fit(area, pw.canvasWidth, pw.canvasHeight);
    retainedCanvas.sync(pw.id, pw.canvasNodes, tf.nowMs, reducedMotion);

    if (phase == 0) {
        // Pointer down
        return retainedCanvas.onPointerDown(pw.id, vp, tf.nowMs, mx, my);
    }
    if (phase == 1) {
        // Pointer move
        if (!retainedCanvas.hasPointerCapture()) return false;
        retainedCanvas.onPointerMove(vp, mx, my);
        return true;
    }
    // Pointer up
    if (!retainedCanvas.hasPointerCapture()) return false;
    auto pktOpt = retainedCanvas.onPointerUp(pw.id, vp, tf.nowMs, mx, my);
    if (pktOpt.has_value() && online && ws.isConnected()) {
        for (const auto& inp : pw.inputs) {
            if (auto vit = worldState.pluginInputValues.find(inp.id); vit != worldState.pluginInputValues.end()) {
                pktOpt->values.emplace(inp.id, vit->second);
            }
        }
        ws.sendText(protocol::encodeClientJson(*pktOpt));
    }
    return true;
}

void AppContext::renderPluginCanvas(TickFrame& tf) {
    if (!worldState.activePluginWindow.has_value()) {
        retainedCanvas.clear();
        return;
    }
    const auto& pw = *worldState.activePluginWindow;
    if (pw.canvasNodes.empty()) return;

    const ui::CanvasRect area = computeCanvasArea(tf, pw);
    const ui::CanvasViewport vp = ui::CanvasViewport::fit(area, pw.canvasWidth, pw.canvasHeight);
    retainedCanvas.sync(pw.id, pw.canvasNodes, tf.nowMs, reducedMotion);

    const auto nodes = retainedCanvas.resolve(vp, tf.nowMs, lastMouseX, lastMouseY, hasMousePos);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    auto clipTo = [&](std::string s, float maxW) {
        while (s.size() > 1 && measureUiText(s) > maxW) i18n::utf8::popBack(s);
        return s;
    };

    auto drawTex = [&](SDL_Texture* tex, const SDL_FRect& dst, Uint8 alpha, float rotDeg) {
        if (!tex) return;
        SDL_SetTextureAlphaMod(tex, alpha);
        if (std::abs(rotDeg) < 0.01f) {
            SDL_RenderTexture(renderer, tex, nullptr, &dst);
        } else {
            SDL_RenderTextureRotated(renderer, tex, nullptr, &dst, static_cast<double>(rotDeg), nullptr, SDL_FLIP_NONE);
        }
        SDL_SetTextureAlphaMod(tex, 255);
    };

    auto drawSpriteThumb = [&](int spriteId, const SDL_FRect& dst, Uint8 alpha, float rotDeg) {
        if (spriteId <= 0 || !assets) return false;
        SDL_Texture* tex = nullptr;
        if (auto it = partyPortraitTextures.find(spriteId); it != partyPortraitTextures.end()) {
            tex = it->second;
        } else if (const auto* sheet = assets->getSpriteSheet(spriteId)) {
            const int cw = std::clamp(game.sprites.cellWidth, 16, sheet->width);
            const int ch = std::clamp(game.sprites.cellHeight, 16, sheet->height);
            render::RgbaBuffer cell(cw, ch);
            for (int y = 0; y < ch; ++y) {
                for (int x = 0; x < cw; ++x) {
                    cell.pixels[static_cast<std::size_t>(y * cw + x)] =
                        sheet->pixels[static_cast<std::size_t>(y * sheet->width + x)];
                }
            }
            tex = assets->createNearestTexture(cell);
            if (tex) partyPortraitTextures[spriteId] = tex;
        }
        if (!tex) return false;
        drawTex(tex, dst, alpha, rotDeg);
        return true;
    };

    for (const auto& rn : nodes) {
        const auto& n = rn.spec;
        const SDL_FRect r{rn.screenRect.x, rn.screenRect.y, rn.screenRect.w, rn.screenRect.h};
        const float dim = n.enabled ? 1.0f : 0.55f;
        const Uint8 alpha = static_cast<Uint8>(std::clamp(rn.alpha * dim, 0.0f, 1.0f) * 255.0f);
        if (alpha == 0) continue;

        unsigned char fgR = 235, fgG = 244, fgB = 255, fgA = 255;
        const bool hasFg = ui::parseColor(n.color, fgR, fgG, fgB, fgA);
        unsigned char bgR = 20, bgG = 28, bgB = 46, bgA = 255;
        const bool hasBg = ui::parseColor(n.bgColor, bgR, bgG, bgB, bgA);

        if (rn.isDragging) {
            const SDL_FRect shadow{r.x + 6.0f, r.y + 8.0f, r.w, r.h};
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, static_cast<Uint8>(alpha * 0.42f));
            SDL_RenderFillRect(renderer, &shadow);
        }

        if (n.kind == "picture") {
            if (assets && !n.picture.empty()) {
                drawTex(assets->getPicture(n.picture), r, alpha, rn.rotationDeg);
            }
        } else if (n.kind == "icon") {
            if (assets && n.iconId > 0) {
                drawTex(assets->getIcon(n.iconId), r, alpha, rn.rotationDeg);
            }
        } else if (n.kind == "sprite") {
            drawSpriteThumb(n.spriteId, r, alpha, rn.rotationDeg);
        } else if (n.kind == "rect") {
            if (hasBg || !hasFg) {
                SDL_SetRenderDrawColor(renderer, bgR, bgG, bgB, alpha);
                SDL_RenderFillRect(renderer, &r);
            }
            if (hasFg || n.selected || rn.isHovered || rn.isDropHighlight) {
                SDL_SetRenderDrawColor(renderer,
                    rn.isDropHighlight ? 120 : (rn.isHovered ? 250 : fgR),
                    rn.isDropHighlight ? 255 : (rn.isHovered ? 224 : fgG),
                    rn.isDropHighlight ? 180 : (rn.isHovered ? 120 : fgB),
                    alpha);
                SDL_RenderRect(renderer, &r);
            }
        } else if (n.kind == "bar") {
            const float ratio = (n.barMax > 0) ? std::clamp(static_cast<float>(std::max(0, n.barValue)) / static_cast<float>(n.barMax), 0.0f, 1.0f) : 0.0f;
            render::ui::drawStyledBar(renderer, r, ratio, 0.0f, hasFg ? fgR : 56, hasFg ? fgG : 189, hasFg ? fgB : 248, alpha);
            if (!n.text.empty()) {
                const std::string t = clipTo(n.text, std::max(8.0f, r.w - 8.0f));
                SDL_SetRenderDrawColor(renderer, 245, 250, 255, alpha);
                drawScaledDebugText(renderer, r.x + 5.0f, r.y + std::max(0.0f, (r.h - 10.0f) * 0.5f), 0.85f, t);
            }
        } else if (n.kind == "text") {
            if (hasBg) {
                SDL_SetRenderDrawColor(renderer, bgR, bgG, bgB, static_cast<Uint8>(alpha * 0.82f));
                SDL_RenderFillRect(renderer, &r);
            }
            SDL_SetRenderDrawColor(renderer, fgR, fgG, fgB, alpha);
            const auto lines = ui::wrapText(n.text, std::max(16.0f, r.w - 10.0f), [this](const std::string& s) { return measureUiText(s); });
            float ty = r.y + 4.0f;
            for (const auto& line : lines) {
                if (ty + 12.0f > r.y + r.h) break;
                drawScaledDebugText(renderer, r.x + 5.0f, ty, 1.0f, line);
                ty += 15.0f;
            }
            if (!n.subtitle.empty() && ty + 12.0f <= r.y + r.h) {
                SDL_SetRenderDrawColor(renderer, 185, 206, 232, alpha);
                drawScaledDebugText(renderer, r.x + 5.0f, ty + 2.0f, 0.88f, clipTo(n.subtitle, std::max(12.0f, r.w - 10.0f)));
            }
        } else if (n.kind == "drop_zone") {
            const Uint8 fillA = rn.isDropHighlight ? 96 : (rn.isDropCompatible ? 64 : 38);
            SDL_SetRenderDrawColor(renderer,
                rn.isDropHighlight ? 56 : (hasBg ? bgR : 30),
                rn.isDropHighlight ? 220 : (hasBg ? bgG : 48),
                rn.isDropHighlight ? 140 : (hasBg ? bgB : 72),
                static_cast<Uint8>(fillA * alpha / 255));
            SDL_RenderFillRect(renderer, &r);
            SDL_SetRenderDrawColor(renderer,
                rn.isDropHighlight ? 134 : (rn.isDropCompatible ? 96 : (hasFg ? fgR : 110)),
                rn.isDropHighlight ? 255 : (rn.isDropCompatible ? 228 : (hasFg ? fgG : 150)),
                rn.isDropHighlight ? 172 : (rn.isDropCompatible ? 255 : (hasFg ? fgB : 200)),
                alpha);
            SDL_RenderRect(renderer, &r);
            if (!n.text.empty()) {
                const std::string lbl = clipTo(n.text, std::max(12.0f, r.w - 10.0f));
                const float tw = measureUiText(lbl) * 0.9f;
                drawScaledDebugText(renderer, r.x + (r.w - tw) * 0.5f, r.y + (r.h - 10.0f) * 0.5f, 0.9f, lbl);
            }
        } else if (n.kind == "card") {
            drawPanel(renderer, r, bgR, bgG, bgB, static_cast<Uint8>(std::max(180, static_cast<int>(alpha))));
            if (hasFg || n.selected || rn.isHovered || rn.isDragging) {
                SDL_SetRenderDrawColor(renderer,
                    (n.selected || rn.isHovered || rn.isDragging) ? 250 : fgR,
                    (n.selected || rn.isHovered || rn.isDragging) ? 224 : fgG,
                    (n.selected || rn.isHovered || rn.isDragging) ? 120 : fgB,
                    alpha);
                SDL_RenderRect(renderer, &r);
                const SDL_FRect stripe{r.x, r.y, r.w, 4.0f};
                SDL_RenderFillRect(renderer, &stripe);
            }
            float cy = r.y + 8.0f;
            const float artH = std::max(24.0f, std::min(r.h * 0.44f, r.w - 16.0f));
            const SDL_FRect artBox{r.x + (r.w - artH) * 0.5f, cy, artH, artH};
            bool drewArt = false;
            if (assets && !n.picture.empty()) {
                drawTex(assets->getPicture(n.picture), artBox, alpha, 0.0f);
                drewArt = true;
            } else if (assets && n.iconId > 0) {
                drawTex(assets->getIcon(n.iconId), artBox, alpha, 0.0f);
                drewArt = true;
            } else if (n.spriteId > 0) {
                drewArt = drawSpriteThumb(n.spriteId, artBox, alpha, 0.0f);
            }
            if (drewArt) cy += artH + 4.0f;
            if (!n.badge.empty()) {
                unsigned char br = 148, bg = 163, bb = 184, ba = 255;
                ui::parseColor(n.badgeColor, br, bg, bb, ba);
                const float bw = std::max(24.0f, measureUiText(n.badge) * 0.78f + 8.0f);
                const SDL_FRect pill{r.x + r.w - bw - 4.0f, r.y + 6.0f, bw, 15.0f};
                drawPanel(renderer, pill, br / 4, bg / 4, bb / 4, alpha);
                SDL_SetRenderDrawColor(renderer, br, bg, bb, alpha);
                SDL_RenderRect(renderer, &pill);
                drawScaledDebugText(renderer, pill.x + 4.0f, pill.y + 3.0f, 0.78f, n.badge);
            }
            if (!n.text.empty() && cy + 12.0f <= r.y + r.h) {
                SDL_SetRenderDrawColor(renderer, 245, 250, 255, alpha);
                drawScaledDebugText(renderer, r.x + 6.0f, cy, 0.88f, clipTo(n.text, std::max(8.0f, r.w - 12.0f)));
                cy += 14.0f;
            }
            if (!n.subtitle.empty() && cy + 10.0f <= r.y + r.h) {
                SDL_SetRenderDrawColor(renderer, 180, 205, 235, alpha);
                drawScaledDebugText(renderer, r.x + 6.0f, cy, 0.78f, clipTo(n.subtitle, std::max(8.0f, r.w - 12.0f)));
            }
            if (n.barValue >= 0 && n.barMax > 0) {
                const SDL_FRect barR{r.x + 6.0f, r.y + r.h - 12.0f, std::max(12.0f, r.w - 12.0f), 7.0f};
                const float ratio = std::clamp(static_cast<float>(n.barValue) / static_cast<float>(n.barMax), 0.0f, 1.0f);
                render::ui::drawStyledBar(renderer, barR, ratio, 0.0f, hasFg ? fgR : 56, hasFg ? fgG : 189, hasFg ? fgB : 248, alpha);
            }
        } else {
            // Default: "panel"
            drawPanel(renderer, r, bgR, bgG, bgB, static_cast<Uint8>(alpha * 0.94f));
            if (hasFg || n.selected || rn.isHovered || rn.isDropHighlight) {
                SDL_SetRenderDrawColor(renderer,
                    rn.isDropHighlight ? 120 : (n.selected ? 250 : fgR),
                    rn.isDropHighlight ? 255 : (n.selected ? 224 : fgG),
                    rn.isDropHighlight ? 180 : (n.selected ? 120 : fgB),
                    alpha);
                SDL_RenderRect(renderer, &r);
            }
            if (!n.text.empty()) {
                SDL_SetRenderDrawColor(renderer, 240, 246, 255, alpha);
                drawScaledDebugText(renderer, r.x + 8.0f, r.y + 8.0f, 0.95f, clipTo(n.text, std::max(10.0f, r.w - 16.0f)));
            }
            if (!n.subtitle.empty()) {
                SDL_SetRenderDrawColor(renderer, 178, 202, 232, alpha);
                drawScaledDebugText(renderer, r.x + 8.0f, r.y + 26.0f, 0.85f, clipTo(n.subtitle, std::max(10.0f, r.w - 16.0f)));
            }
        }
    }
}
