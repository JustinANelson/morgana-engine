// Localization tests: catalogs, placeholders, plurals, server-text matching, the pseudo-language and UTF-8 helpers.
#include "core/ClientSettings.hpp"
#include "i18n/Localization.hpp"
#include "i18n/TextLocalization.hpp"
#include "i18n/Utf8.hpp"

#undef NDEBUG
#include <cassert>
#include <string>

using namespace morgana;

namespace {

void testUtf8() {
    namespace u = i18n::utf8;
    const std::string s = "a\xC3\xA9\xE6\x97\xA5\xF0\x9F\x99\x82"; // a é 日 🙂
    assert(u::length(s) == 4);
    std::size_t pos = 0;
    assert(u::next(s, pos) == U'a');
    assert(u::next(s, pos) == 0xE9);
    assert(u::next(s, pos) == 0x65E5);
    assert(u::next(s, pos) == 0x1F642);
    assert(pos == s.size());
    std::string t = s;
    u::popBack(t);
    assert(t == "a\xC3\xA9\xE6\x97\xA5");
    u::popBack(t);
    assert(t == "a\xC3\xA9");
    u::popBack(t);
    u::popBack(t);
    assert(t.empty());
    u::popBack(t); // no-op on empty
    std::string enc;
    u::append(enc, 0x1F642);
    u::append(enc, 0xE9);
    assert(enc == "\xF0\x9F\x99\x82\xC3\xA9");
    assert(u::truncateBytes(s, 3) == "a\xC3\xA9");
    assert(u::truncateBytes(s, 4) == "a\xC3\xA9");
    assert(u::prefixCodePoints(s, 2) == "a\xC3\xA9");
    assert(u::isValid(s));
    assert(!u::isValid("\xC3"));
    assert(!u::isValid("\xFF" "abc"));
    // A truncated sequence decodes as one replacement and moves on by one byte.
    const std::string bad = "\xE6\x97";
    pos = 0;
    assert(u::next(bad, pos) == u::kReplacement && pos == 1);
}

void testFormatAndPlaceholders() {
    assert(i18n::format("Hello {name}, {n} new", {{"name", "Ana"}, {"n", 3}}) == "Hello Ana, 3 new");
    assert(i18n::format("{missing} stays", {}) == "{missing} stays");
    assert(i18n::format("{{literal}} {x}", {{"x", "1"}}) == "{literal} 1");
    const auto ph = i18n::placeholders("{a} and {b} then {a}, {{not}}");
    assert(ph.size() == 2 && ph[0] == "a" && ph[1] == "b");
}

void testPluralRules() {
    auto en = i18n::pluralRuleFor("en-US");
    assert(en.formIndex(1) == 0 && en.formIndex(0) == 1 && en.formIndex(2) == 1);
    auto fr = i18n::pluralRuleFor("fr");
    assert(fr.formIndex(0) == 0 && fr.formIndex(1) == 0 && fr.formIndex(2) == 1);
    auto ru = i18n::pluralRuleFor("ru");
    assert(ru.formIndex(1) == 0 && ru.formIndex(21) == 0 && ru.formIndex(11) == 2);
    assert(ru.formIndex(3) == 1 && ru.formIndex(13) == 2 && ru.formIndex(24) == 1 && ru.formIndex(5) == 2);
    auto pl = i18n::pluralRuleFor("pl");
    assert(pl.formIndex(1) == 0 && pl.formIndex(22) == 1 && pl.formIndex(21) == 2);
    auto ja = i18n::pluralRuleFor("ja");
    assert(ja.categories.size() == 1 && ja.formIndex(1) == 0 && ja.formIndex(7) == 0);
    auto ar = i18n::pluralRuleFor("ar");
    assert(ar.categories.size() == 6 && ar.formIndex(0) == 0 && ar.formIndex(2) == 2 && ar.formIndex(5) == 3 && ar.formIndex(50) == 4 && ar.formIndex(100) == 5);
    assert(i18n::pluralRuleFor("pt-BR").formIndex(0) == 0);
    assert(i18n::pluralRuleFor("pt-PT").formIndex(0) == 1);
    assert(i18n::pluralRuleFor("xx").id == "en");
}

void testTags() {
    assert(i18n::normalizeTag("pt_br") == "pt-BR");
    assert(i18n::normalizeTag("ZH-hant-tw") == "zh-Hant-TW");
    assert(i18n::normalizeTag("fr_FR.UTF-8") == "fr-FR");
    assert(i18n::normalizeTag("es-419") == "es-419");
    const auto chain = i18n::fallbackChain("zh-Hant-TW");
    assert(chain.size() == 3 && chain[0] == "zh-Hant-TW" && chain[1] == "zh-Hant" && chain[2] == "zh");
}

i18n::Catalog french() {
    return i18n::Catalog::parseText(R"({
      "language": "fr",
      "name": "Fran\u00e7ais",
      "fonts": ["fonts/extra.ttf"],
      "strings": {
        "Inventory": "Inventaire",
        "Untranslated": "",
        "{n} item": ["{n} objet", "{n} objets"],
        "You hit {target} for {damage}.": "Vous frappez {target} : {damage} d\u00e9g\u00e2ts.",
        "You hit {target} for {damage}. Critical!": "Coup critique sur {target} : {damage} !",
        "Iron Sword": "\u00c9p\u00e9e en fer",
        "Welcome, {name}!": "Bienvenue, {name} !"
      },
      "contexts": { "verb": { "Open": "Ouvrir" }, "state": { "Open": "Ouvert" } }
    })");
}

void testCatalogAndLocalizer() {
    i18n::Localizer loc;
    // English source with no catalogs.
    assert(loc.tr("Inventory") == "Inventory");
    assert(loc.trn("{n} item", "{n} items", 1) == "1 item");
    assert(loc.trn("{n} item", "{n} items", 4) == "4 items");
    assert(loc.trf("Welcome, {name}!", {{"name", "Ana"}}) == "Welcome, Ana!");

    loc.addEngineCatalog(french());
    assert(loc.tr("Inventory") == "Inventory"); // still English until the language is chosen
    const auto rev = loc.revision();
    loc.setLanguage("fr_CA");                  // falls back to "fr"
    assert(loc.revision() != rev);
    assert(loc.tr("Inventory") == "Inventaire");
    assert(loc.tr("Untranslated") == "Untranslated");
    assert(loc.tr("Not in the file") == "Not in the file");
    assert(loc.trn("{n} item", "{n} items", 0) == "0 objet");   // French: 0 is singular
    assert(loc.trn("{n} item", "{n} items", 5) == "5 objets");
    assert(loc.trc("verb", "Open") == "Ouvrir");
    assert(loc.trc("state", "Open") == "Ouvert");
    assert(loc.trc("other", "Inventory") == "Inventaire");   // no context entry: the plain one
    assert(loc.trf("Welcome, {name}!", {{"name", "Ana"}}) == "Bienvenue, Ana !");
    assert(loc.fonts().size() == 1 && loc.fonts()[0] == "fonts/extra.ttf");

    // Server text: exact, then by pattern (most specific first), with captured content names translated.
    assert(loc.localizeServerText("Iron Sword") == "\xC3\x89p\xC3\xA9" "e en fer");
    assert(loc.localizeServerText("You hit Goblin for 12.") == "Vous frappez Goblin : 12 d\xC3\xA9g\xC3\xA2ts.");
    assert(loc.localizeServerText("You hit Goblin for 30. Critical!") == "Coup critique sur Goblin : 30 !");
    assert(loc.localizeServerText("You hit Iron Sword for 2.") == "Vous frappez \xC3\x89p\xC3\xA9" "e en fer : 2 d\xC3\xA9g\xC3\xA2ts.");
    assert(loc.localizeServerText("Something else entirely") == "Something else entirely");
    assert(loc.localizeServerText("You hit  for 2.") == "You hit  for 2."); // placeholders need at least one character
    assert(loc.localizeContent("Iron Sword") == "\xC3\x89p\xC3\xA9" "e en fer");
    assert(loc.localizeContent("You hit Goblin for 12.") == "You hit Goblin for 12."); // content is never pattern-matched

    // A game catalog overrides the engine's for the same language.
    loc.addGameCatalog(i18n::Catalog::parseText(R"({"language":"fr","strings":{"Inventory":"Sac"}})"));
    assert(loc.tr("Inventory") == "Sac");
    loc.clearGameCatalogs();
    assert(loc.tr("Inventory") == "Inventaire");

    const auto langs = loc.availableLanguages();
    bool hasFr = false, hasEn = false, hasPseudo = false;
    for (const auto& l : langs) {
        hasFr |= l.tag == "fr" && l.name == "Fran\xC3\xA7" "ais";
        hasEn |= l.tag == "en";
        hasPseudo |= l.tag == "qps";
    }
    assert(hasFr && hasEn && hasPseudo);

    loc.setLanguage("en");
    assert(loc.tr("Inventory") == "Inventory");
    assert(loc.localizeServerText("Iron Sword") == "Iron Sword");
}

void testPseudo() {
    i18n::Localizer loc;
    loc.setLanguage("qps");
    assert(loc.isPseudo());
    const std::string p = loc.tr("Bag {n}");
    assert(p.front() == '[' && p.back() == ']');
    assert(p.find("{n}") != std::string::npos);           // placeholders survive
    assert(p.find("Bag") == std::string::npos);           // letters are accented
    assert(i18n::utf8::isValid(p));
    assert(loc.trn("{n} item", "{n} items", 2).find('2') != std::string::npos);
    assert(loc.localizeServerText("Hello").front() == '[');
}

void testCatalogErrors() {
    bool threw = false;
    try { i18n::Catalog::parseText("{\"strings\":{}}"); } catch (const std::runtime_error&) { threw = true; }
    assert(threw);
    threw = false;
    try { i18n::Catalog::parseText("{\"language\":\"de\",\"strings\":{\"a\":5}}"); } catch (const std::runtime_error&) { threw = true; }
    assert(threw);
    threw = false;
    try { i18n::Catalog::parseText("not json"); } catch (const std::runtime_error&) { threw = true; }
    assert(threw);
    const auto c = i18n::Catalog::parseText(R"({"language":"de","plural":"none","strings":{"x":["",""]}})");
    assert(c.strings.empty());            // all-empty plural forms are untranslated
    assert(c.plural.id == "none");
}

void testTextLocalization() {
    i18n::Localizer loc;
    loc.addEngineCatalog(i18n::Catalog::parseText(R"({
      "language": "fr",
      "name": "Fran\u00e7ais",
      "strings": {
        "System": "Syst\u00e8me",
        "Welcome!": "Bienvenue !",
        "Hello player": "Bonjour joueur",
        "DODGE!": "ESQUIVE !",
        "Elder": "Ancien",
        "Yes": "Oui",
        "Tip Title": "Astuce",
        "Tip Body": "Corps",
        "Enter name": "Entrez un nom",
        "Plugin": "Extension",
        "Line": "Ligne",
        "Stat": "Stat",
        "Click": "Cliquer",
        "Input": "Saisie",
        "Hint": "Indice",
        "Invalid login": "Connexion invalide",
        "Kicked": "Expuls\u00e9",
        "Sample Realm": "Royaume exemple",
        "Warrior": "Guerrier",
        "Strong": "Fort",
        "Town": "Ville",
        "Forest": "For\u00eat",
        "Go north": "Allez au nord",
        "Meteor": "M\u00e9t\u00e9ore",
        "Swordsmanship": "Escrime",
        "Iron Sword": "\u00c9p\u00e9e en fer",
        "Sharp": "Tranchant",
        "First Quest": "Premi\u00e8re qu\u00eate",
        "Summary": "R\u00e9sum\u00e9",
        "Talk to Elder": "Parlez \u00e0 l'Ancien",
        "Fireball": "Boule de feu",
        "General Store": "Boutique",
        "Health": "Sant\u00e9",
        "HP": "PV",
        "Strength": "Force",
        "STR": "FOR",
        "Main Hand": "Main droite",
        "Bag": "Sac",
        "Open bag": "Ouvrir le sac",
        "Fair": "Claire",
        "Short": "Courts"
      }
    })"));

    // isServerAuthoredChat
    protocol::ChatBroadcastPacket sysChat{"SYSTEM", "system", "System", "Welcome!"};
    protocol::ChatBroadcastPacket bcastChat{"BROADCAST", "other", "System", "Welcome!"};
    protocol::ChatBroadcastPacket npcChat{"MAP", "npc-1", "Elder", "Welcome!"};
    protocol::ChatBroadcastPacket emptyIdChat{"MAP", "", "Server", "Welcome!"};
    protocol::ChatBroadcastPacket playerChat{"MAP", "player-42", "Alice", "Welcome!"};
    assert(i18n::isServerAuthoredChat(sysChat));
    assert(i18n::isServerAuthoredChat(bcastChat));
    assert(i18n::isServerAuthoredChat(npcChat));
    assert(i18n::isServerAuthoredChat(emptyIdChat));
    assert(!i18n::isServerAuthoredChat(playerChat));

    // English mode is a no-op
    protocol::ServerPacket pktEn = sysChat;
    i18n::localizeServerPacket(pktEn, loc);
    assert(std::get<protocol::ChatBroadcastPacket>(pktEn).message == "Welcome!");

    // French mode translates server/NPC packets and leaves player chat alone
    loc.setLanguage("fr");
    protocol::ServerPacket pSys = sysChat;
    i18n::localizeServerPacket(pSys, loc);
    assert(std::get<protocol::ChatBroadcastPacket>(pSys).message == "Bienvenue !");
    assert(std::get<protocol::ChatBroadcastPacket>(pSys).senderName == "Syst\xC3\xA8me");

    protocol::ServerPacket pPlayer = playerChat;
    i18n::localizeServerPacket(pPlayer, loc);
    assert(std::get<protocol::ChatBroadcastPacket>(pPlayer).message == "Welcome!");

    protocol::ServerPacket pFloat = protocol::FloatingTextPacket{1, 2, 3, "DODGE!"};
    i18n::localizeServerPacket(pFloat, loc);
    assert(std::get<protocol::FloatingTextPacket>(pFloat).text == "ESQUIVE !");

    protocol::OpenUiWindowPacket dlg;
    dlg.speakerName = "Elder";
    dlg.dialogueText = "Welcome!";
    dlg.choiceLabels = {"Yes"};
    protocol::ServerPacket pDlg = dlg;
    i18n::localizeServerPacket(pDlg, loc);
    assert(std::get<protocol::OpenUiWindowPacket>(pDlg).speakerName == "Ancien");
    assert(std::get<protocol::OpenUiWindowPacket>(pDlg).dialogueText == "Bienvenue !");
    assert(std::get<protocol::OpenUiWindowPacket>(pDlg).choiceLabels[0] == "Oui");

    protocol::ServerPacket pTip = protocol::TipPacket{"t1", "Tip Title", "Tip Body"};
    i18n::localizeServerPacket(pTip, loc);
    assert(std::get<protocol::TipPacket>(pTip).title == "Astuce");
    assert(std::get<protocol::TipPacket>(pTip).text == "Corps");

    protocol::ServerPacket pPrompt = protocol::TextInputPromptPacket{1, "Enter name"};
    i18n::localizeServerPacket(pPrompt, loc);
    assert(std::get<protocol::TextInputPromptPacket>(pPrompt).prompt == "Entrez un nom");

    protocol::PluginWindowPacket pw;
    pw.window.title = "Plugin";
    pw.window.lines = {"Line"};
    pw.window.rows.push_back({"Stat", "Iron Sword"});
    pw.window.buttons.push_back({"b1", "Click"});
    pw.window.inputs.push_back({"i1", "Input", "Hint"});
    protocol::ServerPacket pPlugin = pw;
    i18n::localizeServerPacket(pPlugin, loc);
    const auto& outPw = std::get<protocol::PluginWindowPacket>(pPlugin).window;
    assert(outPw.title == "Extension" && outPw.lines[0] == "Ligne");
    assert(outPw.rows[0].label == "Stat" && outPw.rows[0].value == "\xC3\x89p\xC3\xA9" "e en fer");
    assert(outPw.buttons[0].label == "Cliquer");
    assert(outPw.inputs[0].label == "Saisie" && outPw.inputs[0].hint == "Indice");

    protocol::AuthResultPacket auth;
    auth.message = "Invalid login";
    protocol::ServerPacket pAuth = auth;
    i18n::localizeServerPacket(pAuth, loc);
    assert(std::get<protocol::AuthResultPacket>(pAuth).message == "Connexion invalide");

    protocol::ServerPacket pEnd = protocol::SessionEndedPacket{"Kicked", false};
    i18n::localizeServerPacket(pEnd, loc);
    assert(std::get<protocol::SessionEndedPacket>(pEnd).reason == "Expuls\xC3\xA9");

    protocol::CharacterListPacket cl;
    cl.message = "Welcome!";
    cl.gameName = "Sample Realm";
    cl.classes.push_back({1, "Warrior", "Strong", 1});
    cl.characters.push_back({"c1", "Hero", 1, "Warrior", 1, 1});
    protocol::CharacterAppearanceCatalog app;
    app.skinTones.push_back({"fair", "Fair", "#fff"});
    app.hairStyles.push_back({"short", "Short", 1});
    cl.appearance = app;
    protocol::ServerPacket pCl = cl;
    i18n::localizeServerPacket(pCl, loc);
    const auto& outCl = std::get<protocol::CharacterListPacket>(pCl);
    assert(outCl.message == "Bienvenue !" && outCl.gameName == "Royaume exemple");
    assert(outCl.classes[0].name == "Guerrier" && outCl.classes[0].description == "Fort");
    assert(outCl.characters[0].className == "Guerrier");
    assert(outCl.appearance->skinTones[0].name == "Claire");
    assert(outCl.appearance->hairStyles[0].name == "Courts");

    protocol::QuestGuidesPacket qg;
    qg.guides.push_back({1, 0, 2, 0, 0, "Town", "Forest", "OBJECTIVE", "Go north"});
    protocol::ServerPacket pQg = qg;
    i18n::localizeServerPacket(pQg, loc);
    const auto& outQg = std::get<protocol::QuestGuidesPacket>(pQg).guides[0];
    assert(outQg.targetMapName == "Ville" && outQg.viaMapName == "For\xC3\xAAt" && outQg.label == "Allez au nord");

    protocol::ServerPacket pBoss = protocol::BossTelegraphPacket{1, 0, 0, 2, 10, "Meteor"};
    i18n::localizeServerPacket(pBoss, loc);
    assert(std::get<protocol::BossTelegraphPacket>(pBoss).label == "M\xC3\xA9t\xC3\xA9ore");

    protocol::OfflineTrainingReportPacket otr;
    otr.focusName = "Swordsmanship";
    protocol::ServerPacket pOtr = otr;
    i18n::localizeServerPacket(pOtr, loc);
    assert(std::get<protocol::OfflineTrainingReportPacket>(pOtr).focusName == "Escrime");

    // localizeCatalog
    world::ContentCatalog cat;
    cat.items[1].name = "Iron Sword";
    cat.items[1].description = "Sharp";
    cat.shops[1].name = "General Store";
    cat.spells[1].name = "Fireball";
    cat.quests[1].name = "First Quest";
    cat.quests[1].summary = "Summary";
    cat.quests[1].objectives.push_back({"Talk to Elder", 1});
    cat.npcs[1].name = "Elder";
    i18n::localizeCatalog(cat, loc);
    assert(cat.items[1].name == "\xC3\x89p\xC3\xA9" "e en fer" && cat.items[1].description == "Tranchant");
    assert(cat.shops[1].name == "Boutique" && cat.spells[1].name == "Boule de feu");
    assert(cat.quests[1].name == "Premi\xC3\xA8re qu\xC3\xAAte" && cat.quests[1].objectives[0].description == "Parlez \xC3\xA0 l'Ancien");
    assert(cat.npcs[1].name == "Ancien");

    // localizeGameMetadata
    world::GameMetadata meta;
    meta.name = "Sample Realm";
    meta.vitals.push_back({"hp", "Health", "HP"});
    meta.attributes.push_back({"str", "Strength", "STR"});
    meta.equipmentSlots.push_back({"weapon", "Main Hand"});
    ui::HudButtonDef btn;
    btn.id = "bag";
    btn.label = "Bag";
    btn.tooltip = "Open bag";
    meta.hud.buttons.push_back(btn);
    meta.appearance = app;
    i18n::localizeGameMetadata(meta, loc);
    assert(meta.name == "Royaume exemple");
    assert(meta.vitals[0].name == "Sant\xC3\xA9" && meta.vitals[0].shortName == "PV");
    assert(meta.attributes[0].name == "Force" && meta.attributes[0].shortName == "FOR");
    assert(meta.equipmentSlots[0].label == "Main droite");
    assert(meta.hud.buttons[0].label == "Sac" && meta.hud.buttons[0].tooltip == "Ouvrir le sac");
    assert(meta.appearance->skinTones[0].name == "Claire");

    // ClientSettings language round-trip
    core::ClientSettings s;
    s.language = "pt-BR";
    const auto parsed = core::parseClientSettings(core::serializeClientSettings(s));
    assert(parsed.language == "pt-BR");
}

} // namespace

void testLocalization() {
    testUtf8();
    testFormatAndPlaceholders();
    testPluralRules();
    testTags();
    testCatalogAndLocalizer();
    testPseudo();
    testCatalogErrors();
    testTextLocalization();
}
