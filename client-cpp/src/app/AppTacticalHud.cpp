#include "app/TickFrame.hpp"

// The parts of the twin-stick HUD that are not tied to one screen corner: the skin switch, the menu backdrop, the boss
// bar and the tip column.

void AppContext::applyUiSkin() {
    const auto desired = game.uiSkin == "tactical" ? render::ui::SkinMode::Tactical
        : game.uiSkin == "terminal"                ? render::ui::SkinMode::Terminal
        : game.uiSkin == "cozy"                    ? render::ui::SkinMode::Cozy
                                                   : render::ui::SkinMode::Classic;
    if (render::ui::skinMode() == desired) return;
    render::ui::setSkinMode(desired);
    clearMinimap();
}

// Behind the sign-in and character screens in the tactical skin: carbon, a faint grid, and one slow scan line.
void AppContext::renderTacticalBackdrop(TickFrame& tf) {
    if (render::ui::skinMode() != render::ui::SkinMode::Tactical) return;
    const float w = static_cast<float>(tf.sw), h = static_cast<float>(tf.sh);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    const SDL_FColor top{0.050f, 0.060f, 0.085f, 0.94f}, low{0.085f, 0.060f, 0.055f, 0.94f};
    const SDL_Vertex v[4] = {{{0, 0}, top, {0, 0}}, {{w, 0}, top, {0, 0}}, {{w, h}, low, {0, 0}}, {{0, h}, low, {0, 0}}};
    const int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(renderer, nullptr, v, 4, idx, 6);
    constexpr float kCell = 32.0f;
    for (int i = 1; static_cast<float>(i) * kCell < w; ++i) {
        SDL_SetRenderDrawColor(renderer, 148, 163, 184, i % 4 == 0 ? 26 : 11);
        SDL_RenderLine(renderer, static_cast<float>(i) * kCell, 0.0f, static_cast<float>(i) * kCell, h);
    }
    for (int i = 1; static_cast<float>(i) * kCell < h; ++i) {
        SDL_SetRenderDrawColor(renderer, 148, 163, 184, i % 4 == 0 ? 26 : 11);
        SDL_RenderLine(renderer, 0.0f, static_cast<float>(i) * kCell, w, static_cast<float>(i) * kCell);
    }
    if (reducedMotion) return;
    const float sy = std::fmod(static_cast<float>(tf.nowMs % 60000ULL) * 0.045f, h + 60.0f) - 30.0f;
    for (int i = 0; i < 24; ++i) {
        SDL_SetRenderDrawColor(renderer, 255, 94, 26, static_cast<Uint8>(22 - i * 22 / 24));
        SDL_RenderLine(renderer, 0.0f, sy - static_cast<float>(i), w, sy - static_cast<float>(i));
    }
}

// A wide bar at the top for the nearest boss (an NPC with an `encounter`), marked where its phases begin.
void AppContext::renderBossBar(TickFrame& tf) {
    centreHudBottom = 0.0f;
    if (!game.ui.twinStickAim || !online || tf.modalOpen || inventoryOpen || characterOpen || questsOpen || game.hud.hides("target_frame")) return;
    const state::NpcEntity* boss = nullptr;
    const world::NpcSummary* def = nullptr;
    float best = 18.0f; // tiles
    for (const auto& [_, ne] : worldState.npcs) {
        if (!ne.alive || ne.maxHp <= 0) continue;
        const auto it = npcCatalog.find(ne.npcId);
        if (it == npcCatalog.end() || !it->second.boss || !isHostileNpc(ne)) continue;
        const float d = std::hypot(ne.visX - localTileX, ne.visY - localTileY);
        if (d >= best) continue;
        best = d;
        boss = &ne;
        def = &it->second;
    }
    if (!boss) {
        bossTrailId.clear();
        return;
    }
    const float ratio = std::clamp(static_cast<float>(boss->hp) / static_cast<float>(boss->maxHp), 0.0f, 1.0f);
    if (bossTrailId != boss->instanceId) {
        bossTrailId = boss->instanceId;
        bossHpTrail = ratio;
    }
    bossHpTrail = std::max(ratio, bossHpTrail - tf.dt * 0.22f);

    const float sw = static_cast<float>(tf.sw);
    const float left = tf.hudLeft + (touchControlsVisible ? 216.0f : 244.0f) + 14.0f;
    float right = sw - 12.0f;
    if (minimapShown()) right = std::min(right, minimapBoxRect(tf.sw, tf.sh).x - 14.0f);
    if (!touchControlsVisible) right = std::min(right, sw - 12.0f - 6.0f * 59.0f - 14.0f); // the menu buttons
    float w = std::min(560.0f, right - left);
    float x = std::clamp((sw - w) * 0.5f, left, std::max(left, right - w));
    float y = tf.hudTop;
    if (w < 200.0f) { // no room beside the status box: under it and the radar
        w = std::min(420.0f, sw - 24.0f);
        x = (sw - w) * 0.5f;
        const SDL_FRect mm = minimapBoxRect(tf.sw, tf.sh);
        y = std::max(tf.hudTop + tf.unitFrameH, minimapShown() ? mm.y + mm.h + (portraitTouchLayout(tf.sw, tf.sh) ? 70.0f : 44.0f) : 0.0f);
        if (questCardBottom < static_cast<float>(tf.sh) * 0.5f) y = std::max(y, questCardBottom);
        y += 8.0f;
    }
    const SDL_FRect box{x, y, w, 42.0f};
    const bool tactical = render::ui::skinMode() == render::ui::SkinMode::Tactical;
    if (tactical) render::ui::drawChamferedRect(renderer, box, 8.0f, 20, 12, 14, 226, 190, 62, 58, 235, true, 239, 68, 68);
    else drawPanel(renderer, box, 36, 14, 20, 226);

    const std::string pct = std::to_string(std::max(1, static_cast<int>(std::ceil(ratio * 100.0f)))) + "%";
    const float pctW = measureUiText(pct);
    std::string name = resolveNpcName(boss->name, boss->npcId);
    const std::string title = def->title;
    const float room = w - 28.0f - pctW;
    while (name.size() > 3 && measureUiText(name) > room) i18n::utf8::popBack(name);
    SDL_SetRenderDrawColor(renderer, 255, 236, 230, 255);
    drawScaledDebugText(renderer, x + 12.0f, y + 6.0f, 1.0f, name);
    const float nameW = measureUiText(name);
    if (!title.empty() && nameW + 12.0f + measureUiText(title) * 0.8f < room) {
        SDL_SetRenderDrawColor(renderer, 240, 140, 124, 235);
        drawScaledDebugText(renderer, x + 12.0f + nameW + 10.0f, y + 8.0f, 0.8f, title);
    }
    SDL_SetRenderDrawColor(renderer, 255, 214, 200, 255);
    drawScaledDebugText(renderer, x + w - pctW - 10.0f, y + 6.0f, 1.0f, pct);

    const SDL_FRect bar{x + 12.0f, y + 22.0f, w - 22.0f, 13.0f};
    render::ui::drawStyledBar(renderer, bar, ratio, bossHpTrail,
                              colorblindPalette ? 235 : 226, colorblindPalette ? 138 : 48, colorblindPalette ? 32 : 56, 250);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    for (const int at : def->bossPhases) {
        const float px = bar.x + bar.w * static_cast<float>(at) / 100.0f;
        const bool passed = ratio * 100.0f <= static_cast<float>(at);
        const SDL_FRect mark{px - 1.0f, bar.y - 3.0f, 2.0f, bar.h + 5.0f};
        SDL_SetRenderDrawColor(renderer, passed ? 255 : 250, passed ? 94 : 240, passed ? 26 : 230, 245);
        SDL_RenderFillRect(renderer, &mark);
    }
    centreHudBottom = y + box.h;
}

// New-player tips under the status box, one at a time: the ones behind it wait, so none expires unread.
void AppContext::renderTwinStickTip(TickFrame& tf, float top) {
    bool shown = false;
    const bool hidden = tf.modalOpen || inventoryOpen || characterOpen || questsOpen;
    for (auto& t : worldState.toasts) {
        if (t.kind != "TIP") continue;
        if (shown || hidden) {
            t.ageSec = 0.0f;
            continue;
        }
        shown = true;
        const float w = touchControlsVisible ? 216.0f : 244.0f;
        const std::string title = ui::fillTipText(t.title, touchControlsVisible);
        constexpr float kScale = 0.9f;
        auto lines = ui::wrapText(ui::fillTipText(t.text, touchControlsVisible), (w - 24.0f) / kScale, measureUiText);
        if (lines.size() > 7) lines.resize(7);
        const float headH = title.empty() ? 0.0f : 16.0f;
        const float left = std::max(0.0f, t.durationSec - t.ageSec);
        const float a = std::min(std::clamp(left / 0.6f, 0.0f, 1.0f), std::clamp(t.ageSec / 0.2f, 0.0f, 1.0f));
        const SDL_FRect box{tf.hudLeft, std::max(top, tf.mobileLeftBottomY + 8.0f), w, 14.0f + headH + 14.0f * static_cast<float>(lines.size())};
        render::ui::drawToastPill(renderer, box, 145, 215, 255, a);
        float y = box.y + 7.0f;
        if (!title.empty()) {
            SDL_SetRenderDrawColor(renderer, 255, 160, 110, static_cast<Uint8>(255.0f * a));
            drawScaledDebugText(renderer, box.x + 13.0f, y, 1.0f, title);
            y += headH;
        }
        SDL_SetRenderDrawColor(renderer, 214, 222, 234, static_cast<Uint8>(255.0f * a));
        for (const auto& ln : lines) {
            drawScaledDebugText(renderer, box.x + 13.0f, y, kScale, ln);
            y += 14.0f;
        }
    }
}
