#include "app/TickFrame.hpp"

void AppContext::tickRenderPluginRich(TickFrame& tf) {
    if (!worldState.activePluginWindow.has_value()) {
        retainedCanvas.clear();
        return;
    }
    auto& sw = tf.sw; (void)sw;
    auto& sh = tf.sh; (void)sh;
    auto& plugLayout = tf.plugLayout;
    auto& plugRect = tf.plugRect;
    const auto& pw = *worldState.activePluginWindow;
    if (!pw.canvasNodes.empty() && pw.backdrop == "transparent") {
        renderPluginCanvas(tf);
        return;
    }
    const auto& L = plugLayout;
    const bool isTerm = (render::ui::skinMode() == render::ui::SkinMode::Terminal);
    const bool isTac = (render::ui::skinMode() == render::ui::SkinMode::Tactical);
    auto fr = [](const ui::PwRect& r) { return SDL_FRect{r.x, r.y, r.w, r.h}; };
    auto clipTo = [&](std::string s, float maxW) {
        while (s.size() > 1 && measureUiText(s) > maxW) i18n::utf8::popBack(s);
        return s;
    };
    auto drawSpriteThumb = [&](int spriteId, const SDL_FRect& dst) {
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
        const float cw = static_cast<float>(std::max(16, game.sprites.cellWidth));
        const float ch = static_cast<float>(std::max(16, game.sprites.cellHeight));
        const SDL_FRect src{0.0f, 0.0f, cw, ch};
        SDL_RenderTexture(renderer, tex, &src, &dst);
        return true;
    };
    auto drawBadge = [&](const std::string& badge, const std::string& colorHex, float rightX, float topY) {
        if (badge.empty()) return;
        unsigned char br = 148, bg = 163, bb = 184, ba = 255;
        ui::parseColor(colorHex, br, bg, bb, ba);
        const float bw = std::max(28.0f, measureUiText(badge) * 0.8f + 10.0f);
        const SDL_FRect pill{rightX - bw, topY, bw, 16.0f};
        drawPanel(renderer, pill, br / 4, bg / 4, bb / 4, 240);
        SDL_SetRenderDrawColor(renderer, br, bg, bb, 255);
        SDL_RenderRect(renderer, &pill);
        const float tw = measureUiText(badge) * 0.8f;
        drawScaledDebugText(renderer, pill.x + (pill.w - tw) * 0.5f, pill.y + 3.0f, 0.8f, badge);
    };
    auto drawMiniBar = [&](const SDL_FRect& r, int value, int maxV, const std::string& colorHex, const std::string& caption) {
        if (maxV <= 0) return;
        unsigned char cr = 56, cg = 189, cb = 248, ca = 255;
        ui::parseColor(colorHex, cr, cg, cb, ca);
        const float ratio = std::clamp(static_cast<float>(value) / static_cast<float>(maxV), 0.0f, 1.0f);
        render::ui::drawStyledBar(renderer, r, ratio, 0.0f, cr, cg, cb, 238);
        if (!caption.empty()) {
            const float sc = r.h < 14.0f ? 0.72f : 0.88f;
            const std::string txt = clipTo(caption, r.w - 8.0f);
            SDL_SetRenderDrawColor(renderer, 245, 250, 255, 255);
            drawScaledDebugText(renderer, r.x + 5.0f, r.y + std::max(0.0f, (r.h - 12.0f * sc) * 0.5f), sc, txt);
        }
    };

    if (L.fullscreen) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 4, 8, 16, 200);
        const SDL_FRect dim{0.0f, 0.0f, static_cast<float>(sw), static_cast<float>(sh)};
        SDL_RenderFillRect(renderer, &dim);
    }

    if (isTerm) {
        drawWindowPanel(renderer, plugRect, 246);
    } else {
        drawPanel(renderer, plugRect, 14, 18, 30, 246);
    }
    if (L.closable && L.close.w > 0.0f) {
        drawModalHeader(renderer, plugRect, pw.title, fr(L.close));
    } else {
        const SDL_FRect hdr{plugRect.x + 2.0f, plugRect.y + 2.0f, std::max(0.0f, plugRect.w - 4.0f), 34.0f};
        drawPanel(renderer, hdr, isTerm ? 12 : 22, isTerm ? 34 : 28, isTerm ? 56 : 44, 240);
        SDL_SetRenderDrawColor(renderer, isTerm ? 56 : 212, isTerm ? 232 : 170, isTerm ? 255 : 96, 170);
        SDL_RenderLine(renderer, hdr.x, hdr.y + hdr.h, hdr.x + hdr.w, hdr.y + hdr.h);
        SDL_SetRenderDrawColor(renderer, 250, 224, 148, 255);
        drawScaledDebugText(renderer, plugRect.x + 14.0f, plugRect.y + 13.0f, 1.0f, pw.title);
    }
    if (isTerm) {
        const std::string rank = ui::extractRankBadge(pw.title);
        if (!rank.empty()) {
            Uint8 br = 148, bg = 163, bb = 184;
            if (rank == "S") { br = 253; bg = 224; bb = 71; }
            else if (rank == "A") { br = 56; bg = 214; bb = 248; }
            else if (rank == "B") { br = 74; bg = 222; bb = 128; }
            const float bx = (L.closable && L.close.w > 0.0f) ? (L.close.x - 84.0f) : (plugRect.x + plugRect.w - 92.0f);
            const SDL_FRect badge{bx, plugRect.y + 8.0f, 76.0f, 26.0f};
            drawPanel(renderer, badge, br / 5, bg / 5, bb / 5, 242);
            SDL_SetRenderDrawColor(renderer, br, bg, bb, 255);
            SDL_RenderRect(renderer, &badge);
            const std::string btxt = trf("RANK {rank}", {{"rank", rank}});
            const float bw = measureUiText(btxt) * 0.9f;
            drawScaledDebugText(renderer, badge.x + (badge.w - bw) * 0.5f, badge.y + 6.0f, 0.9f, btxt);
        }
    }

    const int tabCount = static_cast<int>(L.tabs.size());
    const int cardCount = static_cast<int>(L.cards.size());
    const int rowCount = static_cast<int>(L.tapRows.size());
    const int tabBase = 0;
    const int cardBase = tabCount;
    const int rowBase = tabCount + cardCount;
    const int btnBase = tabCount + cardCount + rowCount;

    // Tabs
    for (int i = 0; i < tabCount; ++i) {
        const auto& tab = L.tabs[static_cast<std::size_t>(i)];
        const SDL_FRect trR = fr(tab.rect);
        const bool gpFocused = gamepadActive && (focusedPluginButton == tabBase + i);
        if (tab.active) {
            drawPanel(renderer, trR, isTerm ? 20 : 42, isTerm ? 76 : 64, isTerm ? 112 : 98, 246);
            if (isTac) SDL_SetRenderDrawColor(renderer, 255, 94, 26, 255);
            else SDL_SetRenderDrawColor(renderer, isTerm ? 86 : 230, isTerm ? 228 : 190, isTerm ? 255 : 108, 255);
            const SDL_FRect line{trR.x + 2.0f, trR.y + trR.h - 2.0f, std::max(0.0f, trR.w - 4.0f), 2.0f};
            SDL_RenderFillRect(renderer, &line);
        } else {
            drawPanel(renderer, trR, isTerm ? 10 : 20, isTerm ? 22 : 26, isTerm ? 38 : 42, 232);
        }
        if (gpFocused) {
            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
            SDL_RenderRect(renderer, &trR);
        }
        const std::string lbl = clipTo(tab.label, trR.w - 10.0f);
        const float lw = measureUiText(lbl);
        SDL_SetRenderDrawColor(renderer, tab.active ? 255 : 190, tab.active ? 250 : 206, tab.active ? 235 : 228, 255);
        drawScaledDebugText(renderer, trR.x + std::max(4.0f, (trR.w - lw) * 0.5f), trR.y + 8.0f, 1.0f, lbl);
    }

    // Bars
    for (const auto& bar : L.bars) {
        const SDL_FRect br = fr(bar.rect);
        const std::string cap = !bar.text.empty() ? bar.text : (bar.label.empty() ? (std::to_string(bar.value) + "/" + std::to_string(bar.max)) : (bar.label + " " + std::to_string(bar.value) + "/" + std::to_string(bar.max)));
        drawMiniBar(br, bar.value, bar.max, bar.color, cap);
    }

    // Cards
    for (int i = 0; i < cardCount; ++i) {
        const auto& card = L.cards[static_cast<std::size_t>(i)];
        const SDL_FRect cr = fr(card.rect);
        const bool gpFocused = gamepadActive && (focusedPluginButton == cardBase + i);
        unsigned char br = isTerm ? 56 : 96, bg = isTerm ? 200 : 120, bb = isTerm ? 242 : 162, ba = 255;
        const bool hasColor = ui::parseColor(card.color, br, bg, bb, ba);
        const float dim = card.enabled ? 1.0f : 0.5f;
        drawPanel(renderer, cr, static_cast<Uint8>((isTerm ? 12 : 24) * dim), static_cast<Uint8>((isTerm ? 28 : 34) * dim), static_cast<Uint8>((isTerm ? 48 : 54) * dim), 240);
        if (hasColor || card.selected || gpFocused) {
            if (gpFocused) SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
            else if (card.selected) SDL_SetRenderDrawColor(renderer, 250, 224, 128, 255);
            else SDL_SetRenderDrawColor(renderer, br, bg, bb, 220);
            SDL_RenderRect(renderer, &cr);
        }
        if (hasColor) {
            SDL_SetRenderDrawColor(renderer, br, bg, bb, 240);
            const SDL_FRect stripe{cr.x, cr.y, 4.0f, cr.h};
            SDL_RenderFillRect(renderer, &stripe);
        }
        const bool hovered = !card.action.empty() && card.enabled && !touchControlsVisible && pointInRect(lastMouseX, lastMouseY, cr);
        if (hovered) {
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, br, bg, bb, 34);
            const SDL_FRect wash{cr.x + 1.0f, cr.y + 1.0f, cr.w - 2.0f, cr.h - 2.0f};
            SDL_RenderFillRect(renderer, &wash);
        }
        float textX = cr.x + 8.0f;
        const SDL_FRect artBox = card.tall ? SDL_FRect{cr.x + (cr.w - 44.0f) * 0.5f, cr.y + 14.0f, 44.0f, 44.0f}
                                           : SDL_FRect{cr.x + 8.0f, cr.y + 8.0f, 32.0f, 32.0f};
        bool drewArt = false;
        if (card.iconId > 0 && assets) {
            if (SDL_Texture* ico = assets->getIcon(card.iconId)) {
                SDL_RenderTexture(renderer, ico, nullptr, &artBox);
                drewArt = true;
            }
        }
        if (!drewArt && card.spriteId > 0) {
            drewArt = drawSpriteThumb(card.spriteId, artBox);
        }
        if (drewArt) textX = cr.x + 46.0f;
        if (!card.badge.empty()) {
            drawBadge(card.badge, card.badgeColor, cr.x + cr.w - 6.0f, cr.y + 6.0f);
        }
        if (card.tall) {
            float ly = cr.y + ui::kPwTallCardText;
            for (const auto& ln : card.titleLines) {
                SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(248 * dim), static_cast<Uint8>(250 * dim), static_cast<Uint8>(255 * dim), 255);
                drawScaledDebugText(renderer, cr.x + (cr.w - measureUiText(ln)) * 0.5f, ly, 1.0f, ln);
                ly += ui::kPwLineHeight;
            }
            ly = cr.y + ui::kPwTallCardText + static_cast<float>(card.titleLines.size()) * ui::kPwLineHeight + 4.0f;
            for (const auto& ln : card.subtitleLines) {
                SDL_SetRenderDrawColor(renderer, static_cast<Uint8>((hasColor ? (br + 255) / 2 : 190) * dim), static_cast<Uint8>((hasColor ? (bg + 255) / 2 : 204) * dim),
                                       static_cast<Uint8>((hasColor ? (bb + 255) / 2 : 222) * dim), 255);
                drawScaledDebugText(renderer, cr.x + (cr.w - measureUiText(ln) * 0.9f) * 0.5f, ly, 0.9f, ln);
                ly += ui::kPwLineHeight;
            }
            if (card.barValue >= 0 && card.barMax > 0) {
                drawMiniBar(SDL_FRect{cr.x + 8.0f, cr.y + cr.h - 14.0f, std::max(16.0f, cr.w - 16.0f), 8.0f}, card.barValue, card.barMax, card.barColor, "");
            }
            continue;
        }
        const float maxTitleW = std::max(24.0f, (cr.x + cr.w - 8.0f) - textX);
        SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(245 * dim), static_cast<Uint8>(250 * dim), static_cast<Uint8>(255 * dim), 255);
        drawScaledDebugText(renderer, textX, cr.y + 10.0f, 0.92f, clipTo(card.title, maxTitleW));
        if (!card.subtitle.empty()) {
            SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(175 * dim), static_cast<Uint8>(202 * dim), static_cast<Uint8>(232 * dim), 255);
            drawScaledDebugText(renderer, textX, cr.y + 28.0f, 0.80f, clipTo(card.subtitle, maxTitleW));
        }
        if (card.barValue >= 0 && card.barMax > 0) {
            const SDL_FRect barR{cr.x + 8.0f, cr.y + cr.h - 14.0f, std::max(16.0f, cr.w - 16.0f), 8.0f};
            drawMiniBar(barR, card.barValue, card.barMax, card.barColor, "");
        }
    }

    // Rich & action row backgrounds, stripes, art, badges, inline bars
    int tapIdx = 0;
    for (const auto& row : L.rows) {
        const SDL_FRect rr = fr(row.rect);
        const bool tappable = !row.action.empty();
        const bool gpFocused = tappable && gamepadActive && (focusedPluginButton == rowBase + tapIdx);
        if (tappable) ++tapIdx;
        if (isTerm) {
            drawPanel(renderer, rr, gpFocused ? 22 : (tappable ? 14 : 10), gpFocused ? 54 : (tappable ? 34 : 24), gpFocused ? 86 : (tappable ? 60 : 42), 238);
        } else {
            drawPanel(renderer, rr, gpFocused ? 38 : (tappable ? 26 : 18), gpFocused ? 54 : (tappable ? 38 : 26), gpFocused ? 88 : (tappable ? 64 : 44), 238);
        }
        unsigned char sr = isTerm ? 56 : 110, sg = isTerm ? 214 : 150, sb = isTerm ? 248 : 200, sa = 255;
        const bool hasColor = ui::parseColor(row.color, sr, sg, sb, sa);
        if (tappable || hasColor) {
            if (gpFocused) SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
            else SDL_SetRenderDrawColor(renderer, sr, sg, sb, 255);
            const SDL_FRect stripe{rr.x, rr.y, 4.0f, rr.h};
            SDL_RenderFillRect(renderer, &stripe);
        }
        if (gpFocused) {
            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
            SDL_RenderRect(renderer, &rr);
        }
        const SDL_FRect artBox{rr.x + 8.0f, rr.y + std::max(2.0f, (rr.h - 24.0f) * 0.5f), 24.0f, 24.0f};
        bool drewArt = false;
        if (row.iconId > 0 && assets) {
            if (SDL_Texture* ico = assets->getIcon(row.iconId)) {
                SDL_RenderTexture(renderer, ico, nullptr, &artBox);
                drewArt = true;
            }
        }
        if (!drewArt && row.spriteId > 0) {
            drawSpriteThumb(row.spriteId, artBox);
        }
        if (!row.badge.empty()) {
            drawBadge(row.badge, row.badgeColor, rr.x + rr.w - 6.0f, rr.y + 5.0f);
        }
        if (row.barValue >= 0 && row.barMax > 0) {
            const float bx = (row.iconId > 0 || row.spriteId > 0) ? (rr.x + 38.0f) : (rr.x + 8.0f);
            const SDL_FRect barR{bx, rr.y + rr.h - 11.0f, std::max(20.0f, (rr.x + rr.w - 8.0f) - bx), 7.0f};
            drawMiniBar(barR, row.barValue, row.barMax, row.barColor, "");
        }
    }

    // Text (plain lines, plain rows, rich/action row text)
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
        while (showTxt.size() > 1 && measureUiText(showTxt) > inpR.w - 16.0f) showTxt.erase(0, 1);
        SDL_SetRenderDrawColor(renderer, val.empty() ? 130 : 240, val.empty() ? 145 : 248, val.empty() ? 170 : 255, 255);
        drawScaledDebugText(renderer, inpR.x + 8.0f, inpR.y + 7.0f, 1.0f, showTxt);
    }

    for (std::size_t i = 0; i < L.buttons.size(); ++i) {
        const auto& btn = pw.buttons[i];
        const SDL_FRect bR = fr(L.buttons[i]);
        unsigned char cr = isTerm ? 18 : 40, cg = isTerm ? 74 : 92, cb = isTerm ? 108 : 132, ca = 255;
        const bool tinted = btn.enabled && ui::parseColor(btn.color, cr, cg, cb, ca);
        if (tinted) {
            drawPanel(renderer, bR, cr / 2, cg / 2, cb / 2, 242);
            SDL_SetRenderDrawColor(renderer, cr, cg, cb, 235);
            SDL_RenderRect(renderer, &bR);
        } else if (isTerm) {
            drawPanel(renderer, bR, btn.enabled ? 18 : 14, btn.enabled ? 74 : 24, btn.enabled ? 108 : 40, btn.enabled ? 242 : 220);
            if (btn.enabled) {
                SDL_SetRenderDrawColor(renderer, 86, 218, 248, 220);
                SDL_RenderRect(renderer, &bR);
            }
        } else {
            drawPanel(renderer, bR, btn.enabled ? 40 : 26, btn.enabled ? 92 : 30, btn.enabled ? 132 : 42, 240);
        }
        if (gamepadActive && btnBase + static_cast<int>(i) == focusedPluginButton) {
            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
            SDL_RenderRect(renderer, &bR);
        }
        float contentX = bR.x + 8.0f;
        float iconSpace = 0.0f;
        if (btn.iconId > 0 && assets) {
            if (SDL_Texture* ico = assets->getIcon(btn.iconId)) {
                const SDL_FRect ir{bR.x + 8.0f, bR.y + (bR.h - 20.0f) * 0.5f, 20.0f, 20.0f};
                SDL_RenderTexture(renderer, ico, nullptr, &ir);
                contentX += 24.0f;
                iconSpace = 24.0f;
            }
        }
        const std::string label = clipTo(btn.label, bR.w - 12.0f - iconSpace);
        const float lw = measureUiText(label);
        SDL_SetRenderDrawColor(renderer, btn.enabled ? 245 : 140, btn.enabled ? 250 : 150, 255, 255);
        drawScaledDebugText(renderer, contentX + std::max(0.0f, (bR.w - 12.0f - iconSpace - lw) * 0.5f), bR.y + 12.0f, 1.0f, label);
    }

    if (!pw.canvasNodes.empty()) {
        renderPluginCanvas(tf);
    }
}
