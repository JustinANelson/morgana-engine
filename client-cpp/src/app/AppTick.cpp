#include "app/TickFrame.hpp"

void AppContext::tick() {
    TickFrame tf;
    tickNetwork(tf);
    tickComputeLayout(tf);
    tickPollEvents(tf);
    tickSimStep(tf);
    if (screen != ClientScreen::IN_WORLD) {
        tickRenderMenus(tf);
    } else {
        tickRenderWorld(tf);
        tickRenderHud(tf);
        tickRenderChatCustom(tf);
        tickRenderInvChar(tf);
        tickRenderShop(tf);
        tickRenderMinimap(tf);
        tickRenderModalsA(tf);
        tickRenderModalsB(tf);
        if (worldState.activePluginWindow.has_value()) {
            tickRenderPluginRich(tf);
        }
        tickRenderBars(tf);
        tickRenderTouchUi(tf);
    }
    tickRenderEditors(tf);
}
