#pragma once

#include "protocol/ProtocolDtos.hpp"
#include "protocol/ClientPackets.hpp"
#include "protocol/ServerPackets.hpp"

namespace morgana::protocol::inline client_wire {

std::string toString(Direction d);
Direction directionFromString(const std::string& s);
Direction primaryCardinal(Direction d);
std::string toString(PaperdollSlot s);
PaperdollSlot paperdollSlotFromString(const std::string& s);

std::string encodeClientJson(const ClientPacket& packet);
ServerPacket decodeServerJson(const std::string& payload);

/** True when [payload] is a binary CBOR frame rather than JSON text (a CBOR map starts with a byte from 0xA0 to 0xBF; JSON with '{'). */
bool isCborPayload(const std::string& payload);

/** Parses a server frame, JSON text or CBOR, into the same JSON tree. Throws on a malformed frame. */
nlohmann::json parseServerPayload(const std::string& payload);

void from_json(const nlohmann::json& j, CharacterAppearanceCatalog& out);
void from_json(const nlohmann::json& j, CharacterAppearanceChoice& out);
void to_json(nlohmann::json& j, const CharacterAppearanceChoice& in);

} // namespace morgana::protocol::inline client_wire
