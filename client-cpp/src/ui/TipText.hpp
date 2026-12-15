#pragma once

#include <string>

namespace morgana::ui {

/**
 * A new-player tip as the player reads it (core-domain `TipDefinition`): `{key:ACTION}` becomes this client's key for the
 * action (`E`, `Ctrl`, `I`), or on a touch screen the button or Menu row that does it (`USE`, `Menu > Bag`); `{abilities}`
 * becomes "skills". An action it does not know is written in plain words, so a tip never shows a raw placeholder.
 */
std::string fillTipText(const std::string& text, bool touch);

/** How long a tip stays up: long enough to read, 5.5 s for a short one, up to 20 s. */
float tipSeconds(const std::string& title, const std::string& text);

} // namespace morgana::ui
