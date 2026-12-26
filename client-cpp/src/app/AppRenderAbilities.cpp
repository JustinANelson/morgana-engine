#include "app/TickFrame.hpp"

// The lower part of the Skills window: the spells the character knows, and what the selected skill or ability does.

namespace {

constexpr int kFirstAbility = 100; // selectedSkillRow: 0.. are the weapon's skills, 100.. the known spells

SDL_FRect cell(const SDL_FRect& window, float top, int i) {
    const float w = (window.w - 40.0f) * 0.5f;
    return {window.x + 16.0f + static_cast<float>(i % 2) * (w + 8.0f), window.y + top + static_cast<float>(i / 2) * 44.0f, w, 38.0f};
}

} // namespace

bool AppContext::tapSkillRow(const TickFrame& tf, float mx, float my) {
    const auto* wset = activeWeaponSet();
    const int skills = wset ? std::min(6, static_cast<int>(wset->entries.size())) : 0;
    for (int i = 0; i < skills; ++i) {
        if (pointInRect(mx, my, cell(tf.skillsRect, 60.0f, i))) { selectedSkillRow = i; return true; }
    }
    const int spells = std::min(6, static_cast<int>(worldState.knownSpellIds.size()));
    for (int i = 0; i < spells; ++i) {
        if (pointInRect(mx, my, cell(tf.skillsRect, tf.skAbilityY + 18.0f, i))) { selectedSkillRow = kFirstAbility + i; return true; }
    }
    return false;
}

void AppContext::tickRenderAbilities(TickFrame& tf) {
    const SDL_FRect& win = tf.skillsRect;
    if (!touchControlsVisible) tapSkillRow(tf, lastMouseX, lastMouseY); // pointing at one is enough on a desktop
    const float bottom = win.y + win.h;
    const int spells = std::min(6, static_cast<int>(worldState.knownSpellIds.size()));
    const auto* wset = activeWeaponSet();
    const int skills = wset ? std::min(6, static_cast<int>(wset->entries.size())) : 0;

    auto frame = [&](const SDL_FRect& r) {
        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 200);
        SDL_RenderRect(renderer, &r);
    };
    if (spells > 0) {
        SDL_SetRenderDrawColor(renderer, 185, 215, 255, 255);
        drawScaledDebugText(renderer, win.x + 16.0f, win.y + tf.skAbilityY + 2.0f, 1.0f, tr("Abilities"));
    }
    for (int i = 0; i < spells; ++i) {
        const SDL_FRect r = cell(win, tf.skAbilityY + 18.0f, i);
        if (r.y + r.h > bottom - 6.0f) break;
        const auto it = spellCatalog.find(worldState.knownSpellIds[static_cast<std::size_t>(i)]);
        if (it == spellCatalog.end()) continue;
        drawPanel(renderer, r, 26, 36, 56, 238);
        if (SDL_Texture* icon = assets->getIcon(it->second.iconId)) {
            const SDL_FRect dst{r.x + 5.0f, r.y + 5.0f, 28.0f, 28.0f};
            SDL_RenderTexture(renderer, icon, nullptr, &dst);
        }
        SDL_SetRenderDrawColor(renderer, 236, 244, 255, 255);
        drawScaledDebugText(renderer, r.x + 38.0f, r.y + 6.0f, 1.0f, clipChars(it->second.name, 22));
        // The key of the game's own button for it, if it has one, and what a cast costs.
        std::string line = itemtext::spellCost(*this, it->second);
        for (const auto& b : game.hud.buttons) {
            if (b.action != "spell:" + std::to_string(it->second.id)) continue;
            const std::string how = touchControlsVisible || b.key.empty()
                ? trf("Button: {input}", {{"input", b.label}}) : trf("Key: {input}", {{"input", b.key}});
            line = line.empty() ? how : how + "  |  " + line;
            break;
        }
        SDL_SetRenderDrawColor(renderer, 165, 190, 225, 255);
        drawScaledDebugText(renderer, r.x + 38.0f, r.y + 21.0f, 1.0f, line);
        if (selectedSkillRow == kFirstAbility + i) frame(r);
    }

    std::string about;
    if (selectedSkillRow >= kFirstAbility && selectedSkillRow - kFirstAbility < spells) {
        const auto it = spellCatalog.find(worldState.knownSpellIds[static_cast<std::size_t>(selectedSkillRow - kFirstAbility)]);
        if (it != spellCatalog.end()) about = it->second.name + ": " + it->second.description;
    } else if (selectedSkillRow < skills) {
        const auto it = actionSkillCatalog.find(wset->entries[static_cast<std::size_t>(selectedSkillRow)].skillId);
        if (it != actionSkillCatalog.end() && !it->second.description.empty()) about = it->second.name + ": " + it->second.description;
        if (!about.empty()) frame(cell(win, 60.0f, selectedSkillRow));
    }
    const float aboutY = win.y + tf.skAbilityY + (spells > 0 ? 20.0f + static_cast<float>((spells + 1) / 2) * 44.0f : 0.0f);
    SDL_SetRenderDrawColor(renderer, 210, 224, 245, 255);
    const auto room = static_cast<std::size_t>(std::max(0.0f, (bottom - 6.0f - aboutY) / 14.0f));
    const auto lines = itemtext::wrap(about, static_cast<std::size_t>(std::max(20.0f, (win.w - 32.0f) / 6.6f)), std::min<std::size_t>(room, 4));
    for (std::size_t i = 0; i < lines.size(); ++i) {
        drawScaledDebugText(renderer, win.x + 16.0f, aboutY + static_cast<float>(i) * 14.0f, 1.0f, lines[i]);
    }
}
