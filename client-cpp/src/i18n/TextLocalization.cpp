#include "i18n/TextLocalization.hpp"

#include <type_traits>

namespace morgana::i18n {

namespace {

void content(std::string& s, Localizer& loc) {
    if (!s.empty()) s = loc.localizeContent(s);
}

void server(std::string& s, Localizer& loc) {
    if (!s.empty()) s = loc.localizeServerText(s);
}

} // namespace

bool isServerAuthoredChat(const protocol::ChatBroadcastPacket& chat) {
    if (chat.channel == "SYSTEM" || chat.channel == "BROADCAST") return true;
    const std::string& id = chat.senderEntityId;
    return id.empty() || id == "system" || id == "SYSTEM" || id == "server" || id.rfind("npc-", 0) == 0;
}

void localizeServerPacket(protocol::ServerPacket& packet, Localizer& loc) {
    if (loc.language().empty()) return;
    std::visit([&](auto& p) {
        using T = std::decay_t<decltype(p)>;
        if constexpr (std::is_same_v<T, protocol::ChatBroadcastPacket>) {
            if (!isServerAuthoredChat(p)) return;
            server(p.message, loc);
            if (p.senderName == "System" || p.senderName == "Server") p.senderName = loc.tr(p.senderName);
            else content(p.senderName, loc);
        } else if constexpr (std::is_same_v<T, protocol::FloatingTextPacket>) {
            server(p.text, loc);
        } else if constexpr (std::is_same_v<T, protocol::OpenUiWindowPacket>) {
            content(p.speakerName, loc);
            server(p.dialogueText, loc);
            for (auto& c : p.choiceLabels) server(c, loc);
        } else if constexpr (std::is_same_v<T, protocol::TipPacket>) {
            server(p.title, loc);
            server(p.text, loc);
        } else if constexpr (std::is_same_v<T, protocol::TextInputPromptPacket>) {
            server(p.prompt, loc);
        } else if constexpr (std::is_same_v<T, protocol::PluginWindowPacket>) {
            server(p.window.title, loc);
            for (auto& t : p.window.tabs) server(t.label, loc);
            for (auto& br : p.window.bars) { server(br.label, loc); server(br.text, loc); }
            for (auto& c : p.window.cards) { server(c.title, loc); server(c.subtitle, loc); server(c.badge, loc); }
            for (auto& n : p.window.canvasNodes) { server(n.text, loc); server(n.subtitle, loc); server(n.badge, loc); }
            for (auto& l : p.window.lines) server(l, loc);
            for (auto& r : p.window.rows) { server(r.label, loc); content(r.value, loc); server(r.badge, loc); }
            for (auto& b : p.window.buttons) server(b.label, loc);
            for (auto& in : p.window.inputs) { server(in.label, loc); server(in.hint, loc); }
        } else if constexpr (std::is_same_v<T, protocol::ShowPicturePacket>) {
            server(p.title, loc);
        } else if constexpr (std::is_same_v<T, protocol::AuthResultPacket>) {
            server(p.message, loc);
        } else if constexpr (std::is_same_v<T, protocol::SessionEndedPacket>) {
            server(p.reason, loc);
        } else if constexpr (std::is_same_v<T, protocol::CharacterListPacket>) {
            server(p.message, loc);
            content(p.gameName, loc);
            for (auto& c : p.classes) { content(c.name, loc); content(c.description, loc); }
            for (auto& s : p.characters) content(s.className, loc);
            if (p.appearance) localizeAppearance(*p.appearance, loc);
        } else if constexpr (std::is_same_v<T, protocol::QuestGuidesPacket>) {
            for (auto& g : p.guides) {
                content(g.targetMapName, loc);
                content(g.viaMapName, loc);
                server(g.label, loc);
            }
        } else if constexpr (std::is_same_v<T, protocol::BossTelegraphPacket>) {
            server(p.label, loc);
        } else if constexpr (std::is_same_v<T, protocol::OfflineTrainingReportPacket>) {
            content(p.focusName, loc);
        }
    }, packet);
}

void localizeCatalog(world::ContentCatalog& c, Localizer& loc) {
    if (loc.language().empty()) return;
    for (auto& [id, v] : c.items) { content(v.name, loc); content(v.description, loc); }
    for (auto& [id, v] : c.shops) content(v.name, loc);
    for (auto& [id, v] : c.spells) { content(v.name, loc); content(v.description, loc); }
    for (auto& [id, v] : c.quests) {
        content(v.name, loc);
        content(v.summary, loc);
        for (auto& o : v.objectives) content(o.description, loc);
    }
    for (auto& [id, v] : c.recipes) content(v.name, loc);
    for (auto& [id, v] : c.resources) content(v.name, loc);
    for (auto& [id, v] : c.animations) content(v.name, loc);
    for (auto& [id, v] : c.actionSkills) { content(v.name, loc); content(v.shortName, loc); content(v.description, loc); }
    for (auto& [id, v] : c.classNames) content(v, loc);
    for (auto& [id, v] : c.weaponSets) content(v.name, loc);
    for (auto& [id, v] : c.npcs) { content(v.name, loc); content(v.title, loc); }
}

void localizeAppearance(protocol::CharacterAppearanceCatalog& a, Localizer& loc) {
    if (loc.language().empty()) return;
    for (auto* list : {&a.skinTones, &a.eyeColors, &a.hairColors, &a.shirtColors, &a.pantsColors}) {
        for (auto& o : *list) content(o.name, loc);
    }
    for (auto* list : {&a.hairStyles, &a.shirtStyles, &a.pantsStyles}) {
        for (auto& o : *list) content(o.name, loc);
    }
}

void localizeGameMetadata(world::GameMetadata& g, Localizer& loc) {
    if (loc.language().empty()) return;
    content(g.name, loc);
    for (auto& a : g.attributes) { content(a.name, loc); content(a.shortName, loc); content(a.description, loc); }
    for (auto& r : g.rarities) content(r.name, loc);
    for (auto& v : g.vitals) { content(v.name, loc); content(v.shortName, loc); }
    for (auto& s : g.equipmentSlots) content(s.label, loc);
    for (auto& p : g.equipmentPassives) {
        content(p.name, loc);
        content(p.passiveName, loc);
        content(p.passiveDescription, loc);
    }
    for (auto& r : g.hud.readouts) { content(r.label, loc); content(r.tooltip, loc); for (auto& n : r.valueNames) content(n, loc); }
    for (auto& b : g.hud.buttons) { content(b.label, loc); content(b.tooltip, loc); }
    content(g.ui.townLabel, loc);
    content(g.ui.wildsLabel, loc);
    content(g.ui.ghostTitle, loc);
    content(g.ui.ghostText, loc);
    for (auto& [_, w] : g.ui.buttonLabels) content(w, loc);
    for (auto& [_, w] : g.ui.menuLabels) content(w, loc);
    content(g.ui.commandWheel.label, loc);
    for (auto& w : g.ui.commandWheel.badges) content(w, loc);
    for (auto& cmd : g.ui.commandWheel.commands) { content(cmd.label, loc); content(cmd.shortLabel, loc); }
    if (g.ui.desktop.is_object()) world::forEachDesktopText(g.ui.desktop, [&](std::string& s) { content(s, loc); });
    if (g.appearance) localizeAppearance(*g.appearance, loc);
}

} // namespace morgana::i18n
