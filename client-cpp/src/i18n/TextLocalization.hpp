#pragma once

#include "i18n/Localization.hpp"
#include "protocol/Packets.hpp"
#include "world/MapData.hpp"

// Where text from a server or a game becomes the player's language. Each function translates in place, using the
// client-wide localizer; with the English source selected they change nothing.
//
// Only copies the game shows are translated. The F1 editors work on the raw catalog (ContentCatalog::rawByFolder,
// events) and on maps, so a translation is never saved back into a game's files.
namespace morgana::i18n {

/** System and NPC text in a server packet (chat from players is never translated). */
void localizeServerPacket(protocol::ServerPacket& packet, Localizer& loc = localizer());

/** True for chat a server or an NPC wrote, as opposed to a player. */
bool isServerAuthoredChat(const protocol::ChatBroadcastPacket& chat);

/** Item, spell, quest, NPC, shop, recipe, resource and skill names and descriptions, by exact match. */
void localizeCatalog(world::ContentCatalog& catalog, Localizer& loc = localizer());

/** The game's own labels: attributes, vitals, equipment slots, passives and HUD readouts and buttons. */
void localizeGameMetadata(world::GameMetadata& game, Localizer& loc = localizer());

/** The names in a character-creation catalog (skin tones, hair styles, classes). */
void localizeAppearance(protocol::CharacterAppearanceCatalog& appearance, Localizer& loc = localizer());

} // namespace morgana::i18n
