#include "core_tests_decls.hpp"

void testGateWindowText() {
    // The lines Project Fragment's gate window sends once all three words are picked.
    const std::vector<std::string> lines = {
        "ADDRESS > Static Labyrinth of the Abyss [UNEXPLORED]",
        "Theme: broken signal: Signal Raptor, Glitch Wisp, Static Ape",
        "Shape: catacombs, 2 floors; guardian: the Hall Sentinel",
        "Danger: Nightmare. Brutal: Monsters hit a quarter harder. +25% experience.",
        "Depth: 3 floors. Area level 6+ (you: 8). Monsters grow with your party's level.",
        "Event today: Drowned Expanse of the Rift (anyone may open it: +50% experience, Rich caches)",
        "Party: just you (0/2)",
    };
    auto g = ui::parseGateWindowLines(lines);
    assert(g.address == lines[0] && !g.cleared);
    assert(g.theme == "broken signal: Signal Raptor, Glitch Wisp, Static Ape");
    assert(g.danger.rfind("Nightmare.", 0) == 0);
    assert(g.depth.rfind("3 floors. Area level 6+", 0) == 0); // the old client looked for "Area"/"Lv" and never found it
    assert(g.party == "Party: just you (0/2)");
    const std::string picked[3] = {"static", "labyrinth", "abyss"};
    auto rows = ui::gateMatrixRows(g, picked);
    assert(rows.size() == 6);
    assert(rows[0].value == "Static (broken signal)");
    assert(rows[1].value == "Labyrinth (catacombs, 2 floors)");
    assert(rows[2].value == "6+");
    assert(rows[3].value == "Signal Raptor, Glitch Wisp, Static Ape");
    assert(rows[4].value == "Standard");
    assert(rows[5].value == "Nightmare, Brutal");
    assert(rows[3].parts[0] && rows[3].parts[2] && !rows[3].parts[1]);
    assert(rows[0].tones[0] == ui::GatePipTone::Neutral);
    assert(rows[3].tones[2] == ui::GatePipTone::Hazard);
    assert(rows[5].tones[2] == ui::GatePipTone::Hazard);

    // Explicit Matrix line from script drives per-keyword columns and polarity tones, while unpicked columns stay None.
    auto withMatrix = ui::parseGateWindowLines({
        "ADDRESS > Volcanic Crypt of the Zenith [UNEXPLORED]",
        "Theme: Ember [Savage]: +1 Portal per floor & +10% XP",
        "Shape: tunnels [Treasury]: +2 extra Data Chests & loose floor drops",
        "Danger: Nightmare. Rich: Archive Monuments hold half again the gold and a second piece of gear.",
        "Depth: 3 floors. Area level 6+ (you: 8).",
        "Element: Volt (+30%)",
        "Matrix: P..,BB.,.BP,P.P,.GG,PP.",
        "Party: just you (0/2)",
    });
    assert(withMatrix.element == "Volt (+30%)");
    const std::string modPicked[3] = {"volcanic", "crypt", "zenith"};
    auto mrows = ui::gateMatrixRows(withMatrix, modPicked);
    assert(mrows[0].tones[0] == ui::GatePipTone::Hazard && mrows[0].tones[1] == ui::GatePipTone::None && mrows[0].tones[2] == ui::GatePipTone::None);
    assert(mrows[1].tones[0] == ui::GatePipTone::Neutral && mrows[1].tones[1] == ui::GatePipTone::Neutral && mrows[1].tones[2] == ui::GatePipTone::None);
    assert(mrows[2].tones[0] == ui::GatePipTone::None && mrows[2].tones[1] == ui::GatePipTone::Neutral && mrows[2].tones[2] == ui::GatePipTone::Hazard);
    assert(mrows[3].tones[0] == ui::GatePipTone::Hazard && mrows[3].tones[1] == ui::GatePipTone::None && mrows[3].tones[2] == ui::GatePipTone::Hazard);
    assert(mrows[4].tones[0] == ui::GatePipTone::None && mrows[4].tones[1] == ui::GatePipTone::Positive && mrows[4].tones[2] == ui::GatePipTone::Positive);
    assert(mrows[4].value == "Treasury, Rich");
    assert(mrows[5].tones[0] == ui::GatePipTone::Hazard && mrows[5].tones[1] == ui::GatePipTone::Hazard && mrows[5].tones[2] == ui::GatePipTone::None);
    assert(!mrows[0].parts[1] && mrows[4].parts[1] && mrows[4].parts[2]);

    const std::string onlyThemeMod[3] = {"volcanic", "", ""};
    auto mpartial = ui::gateMatrixRows(withMatrix, onlyThemeMod);
    assert(mpartial[0].tones[0] == ui::GatePipTone::Hazard);
    assert(mpartial[1].tones[1] == ui::GatePipTone::None && mpartial[4].tones[2] == ui::GatePipTone::None);

    // Only a theme picked: the theme rows fill, the others stay empty, and the hint asks for the next empty part.
    auto partial = ui::parseGateWindowLines({"ADDRESS > Static ___ of the ___", lines[1], lines[6]});
    const std::string themeWord[3] = {"static", "", ""};
    auto prow = ui::gateMatrixRows(partial, themeWord);
    assert(prow[0].value == "Static (broken signal)" && prow[1].value.empty() && prow[2].value.empty() && prow[5].value.empty());
    bool themeOnly[3] = {true, false, false};
    assert(ui::gateHelperText(partial, 1, themeOnly) == "Part B: pick a Shape word.");
    assert(ui::gateHelperText(partial, 0, themeOnly) == "Part B: pick a Shape word."); // the filled part points on to an empty one
    bool all[3] = {true, true, true};
    assert(ui::gateHelperText(g, 2, all) == "Brutal: Monsters hit a quarter harder. +25% experience. Tap Gate In to open it.");
    assert(ui::parseGateWindowLines({"ADDRESS > Static Labyrinth of the Abyss [CLEARED]"}).cleared);
}

void testPluginWindowLayout() {
    const ui::TextMeasure m = [](const std::string& s) { return 8.0f * static_cast<float>(s.size()); };
    // Word wrap: whole words, long words cut, newlines kept.
    auto w = ui::wrapText("the silent places are quiet for a reason", 80.0f, m);
    assert(w.size() == 4 && w[0] == "the silent" && w[2] == "quiet for" && w[3] == "a reason");
    assert(ui::wrapText("abcdefghijklmnop", 40.0f, m).size() == 4);
    assert(ui::wrapText("a\nb", 400.0f, m).size() == 2);
    assert(ui::wrapText("", 100.0f, m).size() == 1);

    // A forum-like window: a header line, many tappable threads, an input and four buttons, on a phone screen.
    protocol::PluginWindowDto dto;
    dto.id = "script:forum";
    dto.title = "The Board";
    dto.lines = {"Threads, newest first. Tap one to read it."};
    for (int i = 0; i < 20; ++i) dto.rows.push_back({"Thread " + std::to_string(i), "juno.dat - 3 replies", "open:" + std::to_string(i)});
    dto.inputs.push_back({"text", "Post", "Say something", "", 200});
    for (const char* b : {"New thread", "Refresh", "Older", "Newer"}) dto.buttons.push_back({b, b, true});
    auto L = ui::layoutPluginWindow(dto, 390.0f, 700.0f, 0.0f, m);
    assert(L.window.w == 374.0f && L.window.h == 560.0f);
    assert(L.scrollable && L.maxScroll > 0.0f && L.scroll == 0.0f);
    assert(L.buttons.size() == 4);
    assert(L.buttons[0].y < L.buttons[3].y || L.buttons[0].y == L.buttons[3].y); // a grid of 3 + 1 at this width
    assert(L.buttons[3].y > L.buttons[0].y);
    assert(L.inputs.size() == 1 && L.inputs[0].y + L.inputs[0].h <= L.buttons[0].y);
    assert(L.content.y + L.content.h <= L.inputs[0].y);
    assert(!L.tapRows.empty() && L.tapRows.front().action == "open:0");
    for (const auto& tr : L.tapRows) assert(tr.rect.y >= L.content.y && tr.rect.y + tr.rect.h <= L.content.y + L.content.h + 0.5f);
    assert(ui::extractRankBadge("AREA CLEAR // RANK S") == "S");
    assert(ui::extractRankBadge("area clear // rank a") == "A");
    assert(ui::extractRankBadge("AREA CLEAR // RANK B") == "B");
    assert(ui::extractRankBadge("AREA CLEAR // RANK C") == "C");
    assert(ui::extractRankBadge("The Board").empty());
    for (const auto& t : L.texts) assert(t.y >= L.content.y && t.x + m(t.text) <= L.content.x + L.content.w + 0.5f);

    // Scrolling to the end shows the last thread; asking for too much is clamped.
    auto end = ui::layoutPluginWindow(dto, 390.0f, 700.0f, 99999.0f, m);
    assert(end.scroll == end.maxScroll);
    assert(end.tapRows.back().action == "open:19");
    assert(end.tapRows.front().action != "open:0");

    // A short window does not scroll and gives the text area its whole width.
    protocol::PluginWindowDto small;
    small.title = "Hi";
    small.lines = {"one line"};
    small.rows = {{"Gold", "100", ""}};
    auto S = ui::layoutPluginWindow(small, 1280.0f, 720.0f, 50.0f, m);
    assert(!S.scrollable && S.scroll == 0.0f && S.content.w == 560.0f - 32.0f);
    assert(S.texts.size() == 3 && S.texts[1].text == "Gold" && S.texts[2].x > S.texts[1].x);

    // Rich declarative UI v2: wide/fullscreen, closable=false, tabs, bars, cards grid, rich rows.
    protocol::PluginWindowDto rich;
    rich.id = "script:deck";
    rich.title = "Deck";
    rich.layout = "wide";
    rich.closable = false;
    rich.cardColumns = 2;
    rich.tabs = {{"t1", "Cards", true}, {"t2", "Stats", false}};
    rich.bars = {{"Energy", 3, 5, "#38bdf8", "3/5"}};
    rich.cards = {
        {"c1", "Strike", "6 dmg", "ATK", "#ef4444", 0, 0, 6, 10, "#ef4444", "#ef4444", "pick:1", true, true},
        {"c2", "Guard", "5 block", "DEF", "#38bdf8", 0, 0, -1, 0, "", "", "pick:2", false, true}
    };
    rich.rows = {{"Bonus", "+2", "", 3, 0, 2, 4, "#22c55e", "NEW", "#eab308", "#22c55e"}};
    auto R = ui::layoutPluginWindow(rich, 1280.0f, 720.0f, 0.0f, m);
    assert(R.window.w == 840.0f && R.window.h == 580.0f);
    assert(!R.closable && R.close.w == 0.0f && !R.fullscreen);
    assert(R.tabs.size() == 2 && R.tabs[0].active && R.tabs[0].id == "t1");
    assert(R.content.y == R.window.y + 80.0f);
    assert(R.bars.size() == 1 && R.bars[0].label == "Energy");
    assert(R.cards.size() == 2 && R.cards[0].rect.y == R.cards[1].rect.y && R.cards[1].rect.x > R.cards[0].rect.x);
    assert(R.rows.size() == 1 && R.rows[0].iconId == 3 && R.rows[0].badge == "NEW");

    rich.layout = "fullscreen";
    auto F = ui::layoutPluginWindow(rich, 1000.0f, 600.0f, 0.0f, m);
    assert(F.fullscreen && F.window.w == 976.0f && F.window.h == 576.0f);

    // A compact window is as tall as what it holds; its cards stand upright, or become a list where they would be too thin.
    protocol::PluginWindowDto pick;
    pick.layout = "compact";
    pick.cardColumns = 3;
    pick.lines = {"Pick one."};
    for (const char* id : {"a", "b", "c"}) {
        protocol::PluginWindowCard c;
        c.id = id; c.title = "Overcharged Coils"; c.subtitle = "+5 weapon damage"; c.action = id;
        pick.cards.push_back(c);
    }
    auto P = ui::layoutPluginWindow(pick, 1280.0f, 720.0f, 0.0f, m);
    assert(P.window.w == 600.0f && P.window.h < 260.0f && !P.scrollable);
    assert(P.cards.size() == 3 && P.cards[0].tall && !P.cards[0].titleLines.empty() && P.cards[2].rect.y == P.cards[0].rect.y);
    auto N = ui::layoutPluginWindow(pick, 340.0f, 700.0f, 0.0f, m);
    assert(N.cards.size() == 3 && !N.cards[0].tall && N.cards[1].rect.y > N.cards[0].rect.y && !N.scrollable);
    pick.buttons = {{"later", "Later"}};
    auto B = ui::layoutPluginWindow(pick, 1280.0f, 720.0f, 0.0f, m);
    assert(B.window.h == P.window.h + 48.0f && !B.scrollable && B.cards.size() == 3);
}

void testHudMenuButtons() {
    // A `menu` button is a row of the touch Menu: left out of the touch layout, drawn on desktop, listed by menuButtons.
    const auto def = ui::parseHud(nlohmann::json::parse(R"({
        "panels": [{"id": "p", "anchor": "left"}],
        "buttons": [
            {"id": "board", "panel": "p", "label": "Board", "action": "command:/board", "menu": true, "showWhen": "town"},
            {"id": "go", "panel": "p", "label": "Go", "action": "command:/go"}
        ]
    })"));
    assert(def.buttons.size() == 2 && def.buttons[0].menu && !def.buttons[1].menu);
    ui::HudSourceState st;
    auto touch = ui::layoutHud(def, st, 800.0f, 400.0f, true);
    assert(touch.size() == 1 && touch[0].widgets.size() == 1 && touch[0].widgets[0].index == 1);
    auto desk = ui::layoutHud(def, st, 800.0f, 400.0f, false);
    assert(desk.size() == 1 && desk[0].widgets.size() == 2);
    assert(ui::menuButtons(def, st) == std::vector<int>{0});
    st.combat = true; // `showWhen: town` no longer holds
    assert(ui::menuButtons(def, st).empty());
}

void testCustomHud() {
    // The format of docs/GAME_DEFINITION.md section 12, as Project Fragment uses it.
    const auto def = ui::parseHud(nlohmann::json::parse(R"({
        "hide": ["tips"],
        "panels": [
            { "id": "side", "anchor": "left", "x": 8, "y": 40, "direction": "column", "spacing": 4 },
            { "id": "keys", "anchor": "bottom_right", "x": 10, "y": 20, "direction": "row", "wrap": 2, "background": false },
            { "id": "pc", "anchor": "top", "showOn": "desktop" }
        ],
        "readouts": [
            { "id": "static", "panel": "side", "source": "var:static", "label": "Static", "style": "bar", "max": 100, "color": "#22D3EE", "width": 120, "height": 10 },
            { "id": "hp", "panel": "pc", "source": "vital:hp" }
        ],
        "buttons": [
            { "id": "rewrite", "panel": "side", "label": "Rewrite", "action": "command:/rewrite", "key": "G", "enableWhen": "var:static" },
            { "id": "a", "panel": "keys", "label": "A", "action": "open:inventory" },
            { "id": "b", "panel": "keys", "label": "B", "action": "open:quests", "width": 50 },
            { "id": "c", "panel": "keys", "label": "C", "action": "open:chat", "showWhen": "switch:c_on" }
        ]
    })"));
    assert(def.panels.size() == 3 && def.readouts.size() == 2 && def.buttons.size() == 4);
    assert(def.panels[0].x == 8.0f && def.panels[1].wrap == 2 && !def.panels[1].background);
    assert(def.buttons[1].width == 64.0f && def.buttons[1].height == 44.0f);  // the schema's defaults
    assert(def.hides("tips") && !def.hides("chat"));

    ui::HudSourceState st;
    st.variables["static"] = 30;
    st.vitals["hp"] = {80, 120};
    st.xp = 40;
    st.xpToNext = 200;
    st.itemCount = [](int id) { return id == 42 ? 3 : 0; };
    assert(ui::sourceValue("var:static", st) == 30);
    assert(ui::sourceValue("var:missing", st) == 0);
    assert(ui::sourceValue("vital:hp", st) == 80);
    assert(ui::sourceValue("item:42", st) == 3);
    assert(ui::sourceValue("spell:4", st) == 0);
    st.knowsSpell = [](int id) { return id == 4; };
    assert(ui::sourceValue("spell:4", st) == 1 && ui::sourceValue("spell:5", st) == 0);
    assert(ui::conditionHolds("spell:4", st) && !ui::conditionHolds("spell:x", st));
    assert(ui::sourceText("switch:c_on", st) == "Off");
    assert(ui::conditionHolds("", st));
    assert(ui::conditionHolds("var:static", st));
    assert(!ui::conditionHolds("switch:c_on", st));
    assert(ui::conditionHolds("town", st) && !ui::conditionHolds("combat", st));
    st.combat = true;
    assert(ui::conditionHolds("combat", st) && !ui::conditionHolds("town", st));
    st.combat = false;
    assert(ui::readoutMax(def.readouts[0], st) == 100);
    assert(ui::readoutMax(def.readouts[1], st) == 120);
    ui::HudReadoutDef xpBar;
    xpBar.source = "xp";
    assert(ui::readoutMax(xpBar, st) == 200);

    // Touch: the desktop-only panel is left out; the hidden button takes no room.
    auto layout = ui::layoutHud(def, st, 800.0f, 400.0f, true);
    assert(layout.size() == 2);
    const auto& side = layout[0];
    assert(side.widgets.size() == 2);
    const float pad = ui::kHudPanelPadding;
    assert(side.x == 8.0f);
    assert(std::fabs(side.widgets[0].h - (10.0f + ui::kHudLabelLine)) < 0.01f);  // bar plus its label line
    assert(std::fabs(side.w - (120.0f + pad * 2)) < 0.01f);
    assert(std::fabs(side.h - (10.0f + ui::kHudLabelLine + 4.0f + 44.0f + pad * 2)) < 0.01f);
    assert(std::fabs(side.y - ((400.0f - side.h) * 0.5f - 40.0f)) < 0.01f);  // centred axis: positive y moves up
    assert(side.widgets[1].kind == ui::HudWidgetKind::BUTTON && side.widgets[1].enabled);
    assert(std::fabs(side.widgets[1].y - (side.widgets[0].y + side.widgets[0].h + 4.0f)) < 0.01f);
    const auto& keys = layout[1];
    assert(keys.widgets.size() == 2);  // C is hidden
    assert(std::fabs(keys.w - (64.0f + 4.0f + 50.0f)) < 0.01f);  // no background, no padding
    assert(std::fabs(keys.x - (800.0f - keys.w - 10.0f)) < 0.01f);
    assert(std::fabs(keys.y - (400.0f - 44.0f - 20.0f)) < 0.01f);

    // Desktop: the desktop panel appears; a zero Static disables Rewrite; wrap starts a second row.
    st.variables["static"] = 0;
    st.switches["c_on"] = true;
    layout = ui::layoutHud(def, st, 800.0f, 400.0f, false);
    assert(layout.size() == 3);
    assert(!layout[0].widgets[1].enabled);
    const auto& wrapped = layout[1];
    assert(wrapped.widgets.size() == 3);
    assert(wrapped.widgets[2].x == wrapped.widgets[0].x && wrapped.widgets[2].y > wrapped.widgets[0].y);
    assert(std::fabs(layout[2].x - ((800.0f - layout[2].w) * 0.5f + 8.0f)) < 0.01f);  // default x 8: right of centre

    assert(ui::sdlKeyName("G") == "G" && ui::sdlKeyName("F5") == "F5" && ui::sdlKeyName("PAGE_UP") == "PageUp");
    assert(ui::sdlKeyName("NOPE").empty());
    unsigned char r = 0, g = 0, b = 0, a = 0;
    assert(ui::parseColor("#22D3EE", r, g, b, a) && r == 0x22 && g == 0xD3 && b == 0xEE && a == 255);
    assert(!ui::parseColor("teal", r, g, b, a));

    // Compared conditions, round buttons and gauges under the status frame.
    st.variables["link"] = 100;
    assert(ui::conditionHolds("var:link>=100", st) && !ui::conditionHolds("var:link<100", st));
    assert(ui::conditionHolds("var:link == 100", st) && !ui::conditionHolds("var:link!=100", st));
    assert(ui::conditionHolds("vital:hp>79", st) && !ui::conditionHolds("vital:hp>80", st));
    assert(!ui::conditionHolds("var:link>=lots", st));
    const auto framed = ui::parseHud(nlohmann::json::parse(R"({
        "panels": [
            { "id": "g1", "anchor": "unit_frame", "x": 0, "y": 0, "background": false },
            { "id": "g2", "anchor": "unit_frame", "x": 4, "y": 0, "background": false },
            { "id": "arc", "anchor": "bottom_right", "x": 10, "y": 10, "background": false }
        ],
        "readouts": [
            { "id": "s", "panel": "g1", "source": "var:static", "label": "Static", "style": "gauge", "max": 100, "width": 150, "height": 12 },
            { "id": "l", "panel": "g2", "source": "var:link", "label": "Link", "style": "gauge", "max": 100, "width": 150, "height": 12 }
        ],
        "buttons": [
            { "id": "fin", "panel": "arc", "label": "Finisher", "action": "command:/finisher", "shape": "round", "width": 60, "height": 48, "enableWhen": "var:link>=100" }
        ]
    })"));
    const ui::HudUnitFrameSpot spot{10.0f, 73.0f};
    const auto fl = ui::layoutHud(framed, st, 800.0f, 400.0f, true, spot);
    assert(fl.size() == 3);
    assert(fl[0].x == 10.0f && fl[0].y == 73.0f && fl[0].h == 12.0f);  // a gauge takes no label line
    assert(fl[1].x == 14.0f && fl[1].y == 73.0f + 12.0f + 2.0f);       // the second stacks under the first
    assert(fl[2].widgets[0].w == 48.0f && fl[2].widgets[0].h == 48.0f && fl[2].widgets[0].enabled);
    assert(framed.buttons[0].shape == "round");
    assert(ui::unitFramePanelsHeight(framed, fl, spot) == 12.0f * 2 + 2.0f * 2);
    st.variables["link"] = 40;
    assert(!ui::layoutHud(framed, st, 800.0f, 400.0f, true, spot)[2].widgets[0].enabled);
    // A button that a window shows right now is left out of its own panel, so it is not on screen twice.
    std::size_t before = 0, after = 0;
    for (const auto& p : ui::layoutHud(framed, st, 800.0f, 400.0f, true, spot)) before += p.widgets.size();
    ui::HudSourceState elsewhere = st;
    elsewhere.shownElsewhere = framed.buttons.front().id;
    for (const auto& p : ui::layoutHud(framed, elsewhere, 800.0f, 400.0f, true, spot)) after += p.widgets.size();
    assert(after + 1 == before);

    // A game definition's hud reaches GameMetadata; a char sync carries the variables the readouts read.
    const auto meta = world::parseGameMetadata(nlohmann::json::parse(R"({"id":"g","hud":{"panels":[{"id":"p"}],"buttons":[{"id":"b","panel":"p","label":"B","action":"open:menu"}]}})"));
    assert(meta.hud.buttons.size() == 1 && meta.hud.panels[0].id == "p");
    const auto sync = protocol::decodeServerJson(R"({"pkt":"s_char_sync","character":{"id":"c1","name":"A",
        "variables":{"static":45},"switches":{"seen":true},"stringVariables":{"gate":"ashen"}}})");
    const auto& cs = std::get<protocol::CharacterSyncPacket>(sync);
    assert(cs.variables.at("static") == 45 && cs.switches.at("seen") && cs.stringVariables.at("gate") == "ashen");

    // Gear skills: the char sync carries the skills learned from gear.
    const auto gearSync = protocol::decodeServerJson(R"({"pkt":"s_char_sync","character":{"id":"c1","name":"A","learnedItemSkillIds":[31,32]}})");
    const auto& gs = std::get<protocol::CharacterSyncPacket>(gearSync);
    assert(gs.learnedItemSkillIds.size() == 2 && gs.learnedItemSkillIds[1] == 32);
}

void testSettingsLayout() {
    const std::pair<float, float> screens[] = {{1280, 720}, {1920, 1080}, {844, 390}, {390, 844}, {667, 375}, {960, 540}, {740, 360}};
    for (const auto& [sw, sh] : screens) {
        const auto lay = ui::layoutSettings(sw, sh);
        assert(lay.window.x >= 0.0f && lay.window.y >= 0.0f && lay.window.x + lay.window.w <= sw && lay.window.y + lay.window.h <= sh);
        for (std::size_t i = 0; i < lay.items.size(); ++i) {
            const auto& a = lay.items[i];
            assert(a.w >= 120.0f && a.h >= 20.0f);
            assert(a.x >= lay.window.x && a.x + a.w <= lay.window.x + lay.window.w);
            assert(a.y >= lay.window.y + 40.0f && a.y + a.h <= lay.window.y + lay.window.h);
            for (std::size_t k = i + 1; k < lay.items.size(); ++k) {
                const auto& b = lay.items[k];
                assert(a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y);
            }
        }
    }
    const auto tall = ui::layoutSettings(1280.0f, 720.0f);
    assert(tall.columns == 2 && tall.neighbour(2, 1, 0) == 3 && tall.neighbour(3, 1, 0) == 3 && tall.neighbour(2, 0, 1) == 4);
    const auto phone = ui::layoutSettings(844.0f, 390.0f);
    assert(phone.columns == 4 && phone.neighbour(2, 0, 1) == 6 && phone.neighbour(0, 1, 0) == 1);
    // Every item can be reached with a controller going down and across.
    for (const auto& lay : {tall, phone}) {
        std::vector<int> seen{0};
        for (std::size_t i = 0; i < seen.size(); ++i) {
            for (const auto& [dx, dy] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
                const int n = lay.neighbour(seen[i], dx, dy);
                if (std::find(seen.begin(), seen.end(), n) == seen.end()) seen.push_back(n);
            }
        }
        assert(static_cast<int>(seen.size()) == ui::SettingsLayout::kItems);
    }
}

void testItemAndSkillText() {
    const auto cat = world::parseContentCatalog(nlohmann::json::parse(R"({
        "items": [{"id": 3, "name": "Stim", "type": "CONSUMABLE", "restore": {"hp": 75, "en": 0}}],
        "spells": [{"id": 1, "name": "Mend", "description": "Heals.", "costs": {"en": 16}}],
        "actionSkills": [{"id": 7, "name": "Burst", "description": "Three shots."}],
        "classes": [{"id": 2, "name": "Recon"}]
    })"));
    assert(cat.items.at(3).restores.size() == 1 && cat.items.at(3).restores[0].second == 75);
    assert(cat.spells.at(1).description == "Heals." && cat.spells.at(1).costs[0] == (std::pair<std::string, int>{"en", 16}));
    assert(cat.actionSkills.at(7).description == "Three shots." && cat.classNames.at(2) == "Recon");
}

void testHudLabelsPartyAndLoot() {
    // Names: the first placed keeps its spot; one that would cover it moves up a line; with no room left a name that
    // must show stays where it is, any other is dropped.
    std::vector<ui::NameLabelRequest> reqs{
        {100.0f, 50.0f, 60.0f, 14.0f, 5, false},  // a monster
        {105.0f, 50.0f, 60.0f, 14.0f, 0, true},   // yourself, placed first
        {110.0f, 50.0f, 60.0f, 14.0f, 5, false},  // another monster: two lines up
        {108.0f, 50.0f, 60.0f, 14.0f, 5, false},  // a third: no room within two lines, dropped
        {400.0f, 50.0f, 60.0f, 14.0f, 5, false},  // far away: untouched
    };
    const auto spots = ui::placeNameLabels(reqs, 14.0f, 2);
    assert(spots[1] && *spots[1] == 50.0f);
    assert(spots[0] && *spots[0] == 36.0f);
    assert(spots[2] && *spots[2] == 22.0f);
    assert(!spots[3]);
    assert(spots[4] && *spots[4] == 50.0f);
    reqs[3].mustShow = true;
    assert(ui::placeNameLabels(reqs, 14.0f, 2)[3] == std::optional<float>(50.0f));

    // Party rows: the other members first (yourself left out), then the NPCs that follow you.
    state::WorldState ws;
    ws.localCharacterId = "me";
    protocol::PartyState party;
    party.leaderCharacterId = "ann";
    party.memberCharacterIds = {"me", "ann", "bob"};
    ws.party = party;
    state::PlayerEntity ann;
    ann.characterId = "ann";
    ann.name = "Ann";
    ann.hp = 30;
    ann.maxHp = 60;
    ws.players["ann"] = ann;
    state::NpcEntity juno;
    juno.instanceId = "companion-me-72";
    juno.name = "juno.dat";
    juno.hp = 90;
    juno.maxHp = 100;
    juno.ownerId = "me";
    juno.npcId = 82;
    ws.npcs[juno.instanceId] = juno;
    state::NpcEntity stray = juno;
    stray.instanceId = "companion-other-70";
    stray.ownerId = "other";
    ws.npcs[stray.instanceId] = stray;
    const auto rows = ws.partyRows();
    assert(rows.size() == 3);
    assert(rows[0].name == "Ann" && rows[0].leader && rows[0].here && rows[0].hp == 30);
    assert(rows[1].id == "bob" && !rows[1].here);
    assert(rows[2].name == "juno.dat" && rows[2].companion && rows[2].maxHp == 100 && rows[2].npcId == 82);
    assert(ws.partyRows(2).size() == 2);

    // Loot lines close together join into one; anything else, or a later pickup, starts a new line.
    state::WorldState chat;
    chat.addChatLine("System", "+12 Gold", "#fff", 1000);
    chat.addChatLine("System", "+Data Scrap", "#fff", 2000);
    chat.addChatLine("System", "+Hollow Shard", "#fff", 3000);
    assert(chat.chatLog.size() == 1 && chat.chatLog.back().message == "+12 Gold, Data Scrap, Hollow Shard");
    chat.addChatLine("Ann", "hi", "#fff", 3100);
    chat.addChatLine("System", "+2 Gold", "#fff", 3200);
    chat.addChatLine("System", "+1 Gold", "#fff", 3200 + state::WorldState::kLootMergeMs + 1);
    assert(chat.chatLog.size() == 4);
}

void testTouchControlsLayout() {
    // 1. Landscape combat layout matches web index.html CSS coordinates.
    ui::TouchLayoutInput in;
    in.screenW = 800.0f;
    in.screenH = 400.0f;
    in.combatMap = true;
    in.portraitLayout = false;
    in.contextAction = "tgt";
    in.skillVisible = {true, true, false, true, true};
    in.hasPotion = true;
    in.cmdCount = 2;
    in.cmdWheelOpen = true;
    const auto lay = ui::computeTouchLayout(in);

    assert(std::abs(lay.joyArea.x - 0.0f) < 0.01f);
    assert(std::abs(lay.joyArea.y - 164.0f) < 0.01f);
    assert(std::abs(lay.joyArea.w - 336.0f) < 0.01f);
    assert(std::abs(lay.joyArea.h - 236.0f) < 0.01f);

    // anchorR = 800 - 10 = 790, anchorB = 400 - 14 = 386
    // atk: right=10, bottom=10, diam=80 -> cx = 790 - 10 - 40 = 740, cy = 386 - 10 - 40 = 336, r = 40
    assert(lay.atk.visible);
    assert(std::abs(lay.atk.cx - 740.0f) < 0.01f);
    assert(std::abs(lay.atk.cy - 336.0f) < 0.01f);
    assert(std::abs(lay.atk.r - 40.0f) < 0.01f);

    assert(lay.skills[0].visible);
    assert(lay.skills[1].visible);
    assert(!lay.skills[2].visible);
    assert(lay.skills[3].visible);
    assert(lay.skills[4].visible);
    assert(lay.context.visible);
    assert(std::abs(lay.context.r - 26.0f) < 0.01f);
    assert(lay.potion.visible);
    assert(lay.cmdToggle.visible && lay.cmdSlices[1].visible && !lay.cmdSlices[2].visible);

    // Menu button in landscape: top=10, right=10, w=58, h=28
    assert(std::abs(lay.menuBtn.x - 732.0f) < 0.01f);
    assert(std::abs(lay.menuBtn.y - 10.0f) < 0.01f);

    // 2. Non-combat town layout: hides ATK & skills, enlarges USE to 72px at (18, 18), hides when idle.
    in.combatMap = false;
    in.cmdCount = 0;
    in.contextAction = "talk";
    const auto townLay = ui::computeTouchLayout(in);
    assert(!townLay.atk.visible);
    assert(!townLay.potion.visible);
    assert(!townLay.potion2.visible);
    assert(!townLay.cmdToggle.visible);
    for (int i = 0; i < 5; ++i) assert(!townLay.skills[static_cast<std::size_t>(i)].visible);
    assert(townLay.context.visible);
    assert(std::abs(townLay.context.r - 36.0f) < 0.01f);
    assert(std::abs(townLay.context.cx - (790.0f - 18.0f - 36.0f)) < 0.01f);
    assert(std::abs(townLay.context.cy - (386.0f - 18.0f - 36.0f)) < 0.01f);

    in.contextAction = "idle";
    const auto idleLay = ui::computeTouchLayout(in);
    assert(!idleLay.context.visible);

    // 3. Portrait layout offsets menu button by +110px.
    in.screenW = 390.0f;
    in.screenH = 844.0f;
    in.portraitLayout = true;
    const auto portLay = ui::computeTouchLayout(in);
    assert(std::abs(portLay.menuBtn.y - 120.0f) < 0.01f);

    // 4. Menu drawer uses 2 columns on short screens (<= 560px) and 1 column on tall screens.
    std::vector<ui::TouchMenuRow> rows = {
        {"hdr", "// MENU", false, true, false, -1},
        {"bag", "Items", true, false, false, -1},
        {"skills", "Skills", true, false, false, -1},
        {"logout", "Log Out", true, false, true, -1},
    };
    const auto shortDrawer = ui::computeTouchMenuDrawer(lay, 400.0f, rows);
    assert(shortDrawer.twoColumns);
    assert(shortDrawer.rowRects.size() == rows.size());
    assert(std::abs(shortDrawer.rowRects[1].y - shortDrawer.rowRects[2].y) < 0.01f);

    const auto tallDrawer = ui::computeTouchMenuDrawer(portLay, 844.0f, rows);
    assert(!tallDrawer.twoColumns);
    assert(tallDrawer.rowRects[2].y > tallDrawer.rowRects[1].y);

    // 5. Joystick deadzone (< 0.18), 40px clamp, hit-test, and attack repeat (360ms).
    ui::TouchControlState st;
    assert(st.hitTestButton(lay, 735.0f, 331.0f) == ui::TouchButtonId::Atk);
    assert(st.hitTestButton(lay, 740.0f, 25.0f) == ui::TouchButtonId::MenuBtn);
    assert(st.inJoyArea(lay, 100.0f, 200.0f));
    assert(!st.inJoyArea(lay, 100.0f, 50.0f));

    st.startJoystick(1, 120.0f, 240.0f);
    st.updateJoystick(124.0f, 240.0f); // 4/40 = 0.10 < 0.18 deadzone
    assert(st.moveX == 0.0f && st.moveY == 0.0f);
    st.updateJoystick(220.0f, 240.0f); // +100px clamped to +40px -> moveX = 1.0
    assert(std::abs(st.knobOffsetX - 40.0f) < 0.01f);
    assert(std::abs(st.moveX - 1.0f) < 0.01f);

    st.startAtkHold(2, 1000ULL);
    assert(!st.shouldRepeatAttack(1359ULL));
    assert(st.shouldRepeatAttack(1360ULL));
    assert(!st.shouldRepeatAttack(1500ULL));

    st.menuOpen = true;
    st.resetAll();
    assert(!st.joyActive && !st.atkHeld && !st.menuOpen && st.moveX == 0.0f && st.moveY == 0.0f);

    // 6. Right-side 1:1 swipe camera engages only on drag >= kCamJoyEngageDist and emits per-step deltas.
    assert(st.inCamJoyArea(lay, 600.0f, 240.0f));
    assert(!st.inCamJoyArea(lay, 100.0f, 240.0f));
    st.beginCamJoystick(3, 600.0f, 240.0f);
    assert(st.camJoyPending && !st.camJoyActive);
    st.updateCamJoystick(605.0f, 240.0f); // 5px < 10px engage threshold
    assert(st.camJoyPending && !st.camJoyActive && st.camDeltaX == 0.0f && st.camDeltaY == 0.0f);
    st.updateCamJoystick(620.0f, 245.0f); // engages -> delta from origin (20, 5)
    assert(!st.camJoyPending && st.camJoyActive);
    assert(std::abs(st.camDeltaX - 20.0f) < 0.01f && std::abs(st.camDeltaY - 5.0f) < 0.01f);
    st.updateCamJoystick(632.0f, 242.0f); // next step delta (12, -3)
    assert(std::abs(st.camDeltaX - 12.0f) < 0.01f && std::abs(st.camDeltaY + 3.0f) < 0.01f);
    st.resetCamJoystick();
    assert(!st.camJoyPending && !st.camJoyActive && st.camDeltaX == 0.0f && st.camDeltaY == 0.0f);
}

void testUiTelemetry() {
    morgana::ui::UiTelemetryRecorder rec;
    rec.beginFrame(1280, 720);
    rec.record({"btn_a", "button", 10, 10, 100, 40, true, false});
    rec.record({"btn_b", "button", 80, 20, 100, 40, true, true});
    rec.record({"off_r", "panel", 1250, 10, 60, 40, false, false});
    const auto report = rec.audit();
    assert(report.widgets.size() == 3);
    assert(report.offscreenIds.size() == 1 && report.offscreenIds[0] == "off_r");
    assert(report.overlaps.size() == 1 && report.overlaps[0].first == "btn_a" && report.overlaps[0].second == "btn_b");
    assert(report.textOverflows.size() == 1 && report.textOverflows[0] == "btn_b");
    const std::string json = rec.toJson();
    assert(json.find("\"off_r\"") != std::string::npos);
    assert(json.find("\"overlaps\"") != std::string::npos);
}
