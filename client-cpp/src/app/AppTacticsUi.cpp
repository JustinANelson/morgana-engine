#include "app/AppTacticsUi.hpp"
#include "app/AppContext.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace morgana::app {

bool handleTacticsEvent(AppContext& ctx, const SDL_Event& ev, int sw, int sh, float mxScale, float myScale, bool modalOpen) {
    if (ctx.screen != ClientScreen::IN_WORLD || ctx.editorMode || modalOpen) return false;
    auto& ts = ctx.worldState.tactics;

    // Click on End Turn button inside active turn banner.
    if (ts.turn.active && ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT &&
        ev.button.which != SDL_TOUCH_MOUSEID) {
        const float lx = ev.button.x * mxScale;
        const float ly = ev.button.y * myScale;
        if (ts.endTurnBtnW > 0.0f && lx >= ts.endTurnBtnX && lx <= ts.endTurnBtnX + ts.endTurnBtnW &&
            ly >= ts.endTurnBtnY && ly <= ts.endTurnBtnY + ts.endTurnBtnH) {
            ctx.sendChatMessage("/endturn");
            return true;
        }
    }

    if (!ctx.game.ui.multiSelect) return false;

    if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT &&
        ev.button.which != SDL_TOUCH_MOUSEID) {
        const float lx = ev.button.x * mxScale;
        const float ly = ev.button.y * myScale;
        ts.marqueePending = true;
        ts.marqueeActive = false;
        ts.marqueeStartX = ts.marqueeEndX = lx;
        ts.marqueeStartY = ts.marqueeEndY = ly;
        return false;
    }

    if (ev.type == SDL_EVENT_MOUSE_MOTION && ev.motion.which != SDL_TOUCH_MOUSEID && ts.marqueePending) {
        ts.marqueeEndX = ev.motion.x * mxScale;
        ts.marqueeEndY = ev.motion.y * myScale;
        if (std::hypot(ts.marqueeEndX - ts.marqueeStartX, ts.marqueeEndY - ts.marqueeStartY) > 6.0f) {
            ts.marqueeActive = true;
        }
        return ts.marqueeActive;
    }

    if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.button == SDL_BUTTON_LEFT &&
        ev.button.which != SDL_TOUCH_MOUSEID && ts.marqueePending) {
        const bool wasBox = ts.marqueeActive;
        const float x0 = std::min(ts.marqueeStartX, ts.marqueeEndX);
        const float x1 = std::max(ts.marqueeStartX, ts.marqueeEndX);
        const float y0 = std::min(ts.marqueeStartY, ts.marqueeEndY);
        const float y1 = std::max(ts.marqueeStartY, ts.marqueeEndY);
        ts.marqueePending = false;
        ts.marqueeActive = false;
        if (!wasBox) return false;

        const bool additive = (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;
        float wx0 = 0.0f, wy0 = 0.0f, wx1 = 0.0f, wy1 = 0.0f;
        if (!ctx.screenToWorldPx(x0, y0, sw, sh, wx0, wy0) || !ctx.screenToWorldPx(x1, y1, sw, sh, wx1, wy1)) {
            return true;
        }
        const float minTx = std::min(wx0, wx1) / 32.0f - 0.5f;
        const float maxTx = std::max(wx0, wx1) / 32.0f + 0.5f;
        const float minTy = std::min(wy0, wy1) / 32.0f - 0.5f;
        const float maxTy = std::max(wy0, wy1) / 32.0f + 0.5f;
        std::vector<std::string> hits;
        for (const auto& [id, pe] : ctx.worldState.players) {
            if (pe.visX >= minTx && pe.visX <= maxTx && pe.visY >= minTy && pe.visY <= maxTy) hits.push_back(id);
        }
        for (const auto& [id, ne] : ctx.worldState.npcs) {
            if (ne.alive && ne.visX >= minTx && ne.visX <= maxTx && ne.visY >= minTy && ne.visY <= maxTy) hits.push_back(id);
        }
        ts.setSelected(hits, additive);
        return true;
    }

    if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_RIGHT &&
        ev.button.which != SDL_TOUCH_MOUSEID && !ts.selectedIds.empty()) {
        const float lx = ev.button.x * mxScale;
        const float ly = ev.button.y * myScale;
        float wx = 0.0f, wy = 0.0f;
        if (ctx.screenToWorldPx(lx, ly, sw, sh, wx, wy)) {
            const int tx = static_cast<int>(std::floor(wx / 32.0f));
            const int ty = static_cast<int>(std::floor(wy / 32.0f));
            std::string targetId;
            std::string action = "move";
            for (const auto& [id, ne] : ctx.worldState.npcs) {
                if (ne.alive && std::abs(ne.visX - tx) < 0.7f && std::abs(ne.visY - ty) < 0.7f) {
                    targetId = id;
                    action = "attack";
                    break;
                }
            }
            if (ctx.online && ctx.ws.isConnected()) {
                protocol::UnitOrderPacket pkt{ts.sortedSelectedIds(), action, tx, ty, targetId};
                ctx.ws.sendText(protocol::encodeClientJson(pkt));
            }
            return true;
        }
    }
    return false;
}

void renderTacticsOverlay(AppContext& ctx, SDL_Renderer* renderer, int sw, int /*sh*/) {
    if (ctx.screen != ClientScreen::IN_WORLD) return;
    auto& ts = ctx.worldState.tactics;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    if (ts.marqueeActive) {
        const float rx = std::min(ts.marqueeStartX, ts.marqueeEndX);
        const float ry = std::min(ts.marqueeStartY, ts.marqueeEndY);
        const float rw = std::abs(ts.marqueeEndX - ts.marqueeStartX);
        const float rh = std::abs(ts.marqueeEndY - ts.marqueeStartY);
        SDL_FRect box{rx, ry, rw, rh};
        SDL_SetRenderDrawColor(renderer, 56, 189, 248, 42);
        SDL_RenderFillRect(renderer, &box);
        SDL_SetRenderDrawColor(renderer, 125, 211, 252, 230);
        SDL_RenderRect(renderer, &box);
    }

    ts.endTurnBtnW = 0.0f;
    if (ts.turn.active) {
        const int secs = (ts.turn.ticksRemaining + 19) / 20;
        const std::string banner = trf("Round {round} - {phase} ({secs}s)", {
            {"round", std::to_string(ts.turn.round)},
            {"phase", ts.turn.phase},
            {"secs", std::to_string(secs)}
        });
        const std::string endLbl = tr("End Turn");
        const float bw = measureUiText(banner) + measureUiText(endLbl) + 46.0f;
        const float bh = 28.0f;
        const float bx = (static_cast<float>(sw) - bw) * 0.5f;
        const float by = 10.0f;
        SDL_FRect bg{bx, by, bw, bh};
        SDL_SetRenderDrawColor(renderer, 14, 22, 36, 220);
        SDL_RenderFillRect(renderer, &bg);
        SDL_SetRenderDrawColor(renderer, 56, 189, 248, 210);
        SDL_RenderRect(renderer, &bg);
        SDL_SetRenderDrawColor(renderer, 236, 245, 255, 255);
        drawScaledDebugText(renderer, bx + 10.0f, by + 8.0f, 1.0f, banner);

        const float ew = measureUiText(endLbl) + 16.0f;
        const float ex = bx + bw - ew - 6.0f;
        const float ey = by + 4.0f;
        const float eh = bh - 8.0f;
        SDL_FRect eb{ex, ey, ew, eh};
        SDL_SetRenderDrawColor(renderer, 30, 64, 110, 235);
        SDL_RenderFillRect(renderer, &eb);
        SDL_SetRenderDrawColor(renderer, 125, 211, 252, 240);
        SDL_RenderRect(renderer, &eb);
        SDL_SetRenderDrawColor(renderer, 240, 249, 255, 255);
        drawScaledDebugText(renderer, ex + 8.0f, ey + 4.0f, 1.0f, endLbl);
        ts.endTurnBtnX = ex;
        ts.endTurnBtnY = ey;
        ts.endTurnBtnW = ew;
        ts.endTurnBtnH = eh;
    }
}

} // namespace morgana::app
