#include "core_tests_decls.hpp"

#include "ui/CustomHud.hpp"

using namespace morgana;

// The touch chat log rises over the game's own buttons at the bottom edge, and over nothing else.
void testChatLiftedOverPanels() {
    std::vector<ui::HudPanelLayout> panels(3);
    panels[0].x = 130.0f; panels[0].y = 530.0f; panels[0].w = 54.0f; panels[0].h = 56.0f;
    panels[1].x = 0.0f; panels[1].y = 100.0f; panels[1].w = 360.0f; panels[1].h = 420.0f; // starts in the upper half
    panels[2].x = 330.0f; panels[2].y = 530.0f; panels[2].w = 30.0f; panels[2].h = 56.0f; // beside the log
    assert(ui::liftedOverPanels(panels, 80.0f, 500.0f, 200.0f, 90.0f, 598.0f) == 434.0f);
    assert(ui::liftedOverPanels(panels, 200.0f, 500.0f, 100.0f, 90.0f, 598.0f) == 500.0f);
    assert(ui::liftedOverPanels({}, 80.0f, 500.0f, 200.0f, 90.0f, 598.0f) == 500.0f);
}

// A column on the right edge moves left past the minimap and the Talk button when the screen is too short for all three.
void testRightPanelsKeepClear() {
    ui::HudDef def;
    ui::HudPanelDef seeds;
    seeds.id = "seeds";
    seeds.anchor = "right";
    seeds.x = 8.0f;
    seeds.y = 0.0f;
    seeds.spacing = 6.0f;
    seeds.background = false;
    def.panels.push_back(seeds);
    for (int i = 0; i < 2; ++i) {
        ui::HudButtonDef b;
        b.id = "b" + std::to_string(i);
        b.panel = "seeds";
        b.width = 54.0f;
        b.height = 56.0f;
        def.buttons.push_back(b);
    }
    const ui::HudSourceState st;
    const auto at = [&](float w, float h) {
        const std::vector<ui::HudKeepClear> keep{{w - 90.0f, 36.0f, 80.0f, 80.0f}, {w - 104.0f, h - 104.0f, 104.0f, 104.0f}};
        return ui::layoutHud(def, st, w, h, true, {}, keep).at(0);
    };
    const auto tall = at(443.0f, 736.0f);
    assert(tall.x == 443.0f - 54.0f - 8.0f);
    const auto low = at(885.0f, 270.0f);
    assert(low.x == 885.0f - 104.0f - 6.0f - 54.0f && low.widgets[0].x == low.x);
    assert(ui::layoutHud(def, st, 885.0f, 270.0f, true).at(0).x == 885.0f - 54.0f - 8.0f);
}
