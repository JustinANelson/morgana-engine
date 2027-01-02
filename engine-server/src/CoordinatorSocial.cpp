#include "morgana/server/MorganaWorldCoordinator.hpp"
#include "morgana/domain/chat/RolePlayChat.hpp"
#include "morgana/domain/social/GuildRules.hpp"
#include "morgana/domain/social/SocialRules.hpp"

#include <algorithm>
#include <cctype>
#include <regex>

namespace morgana::server {

namespace {

using namespace morgana::domain;
using namespace morgana::protocol;

std::string trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return std::string(s);
}

std::string toLower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool eqIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

std::string capitalizeFirst(std::string s) {
    if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

std::vector<std::string> splitWs(std::string_view s) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
        if (i >= s.size()) break;
        size_t j = i;
        while (j < s.size() && !std::isspace(static_cast<unsigned char>(s[j]))) ++j;
        out.emplace_back(s.substr(i, j - i));
        i = j;
    }
    return out;
}

} // namespace

void MorganaWorldCoordinator::handleChat(
    ClientSession* session,
    const std::string& charId,
    const client_pkt::SendChat& pkt
) {
    auto pit = sim_->players.find(charId);
    if (pit == sim_->players.end()) return;
    const auto sender = pit->second;
    const std::string text = trim(pkt.message);
    if (text.empty()) return;

    if (!text.empty() && text.front() == '/') {
        if (!handleServerCommand(session, charId, text)) {
            dispatchEvents(runInput(replay::input::AdminCommand{charId, text}));
        }
        return;
    }
    if ((pkt.channel == ChatChannel::MAP || pkt.channel == ChatChannel::EMOTE) &&
        sim_->modules.isEnabled(sim::OptionalModule::ROLE_PLAY_CHAT)) {
        const auto line = chat::RolePlayChat::parseText(text, pkt.channel == ChatChannel::EMOTE);
        if (!line.text.empty()) deliverSpeech(session, sender, line);
        return;
    }
    if (refuseIfMuted(session, sender)) return;
    hookRegistry_->dispatchPlayerChat(sender, pkt.channel, text, *sim_);

    server_pkt::ChatBroadcast chatPacket;
    chatPacket.channel = pkt.channel;
    chatPacket.senderEntityId = sender.id;
    chatPacket.senderName = sender.name;
    chatPacket.message = text;
    chatPacket.colorHex = std::string(chatChannelColorHex(pkt.channel));
    chatPacket.showOverheadBubble = (pkt.channel == ChatChannel::MAP || pkt.channel == ChatChannel::EMOTE);

    switch (pkt.channel) {
        case ChatChannel::MAP:
        case ChatChannel::EMOTE:
            for (const auto& [id, p] : sim_->players) {
                if (p.position.mapId == sender.position.mapId) deliverChat(id, sender, chatPacket);
            }
            break;
        case ChatChannel::GLOBAL: {
            std::vector<std::string> ids;
            for (const auto& [id, _] : sim_->players) ids.push_back(id);
            for (const auto& id : ids) deliverChat(id, sender, chatPacket);
            break;
        }
        case ChatChannel::BROADCAST:
        case ChatChannel::SYSTEM:
            broadcastToAll(chatPacket);
            break;
        case ChatChannel::PARTY:
            if (sender.partyId.has_value()) {
                if (auto it = sim_->parties.find(*sender.partyId); it != sim_->parties.end()) {
                    for (const auto& mid : it->second.memberCharacterIds) deliverChat(mid, sender, chatPacket);
                }
            }
            break;
        case ChatChannel::GUILD:
            if (sender.guildId.has_value()) {
                if (auto it = sim_->guilds.find(*sender.guildId); it != sim_->guilds.end()) {
                    for (const auto& [mid, _] : it->second.memberRanks.entries) deliverChat(mid, sender, chatPacket);
                }
            }
            break;
        case ChatChannel::WHISPER:
            for (const auto& [id, p] : sim_->players) {
                if (eqIgnoreCase(p.name, pkt.targetPlayerName)) {
                    deliverChat(id, sender, chatPacket);
                    if (session) session->send(chatPacket);
                    break;
                }
            }
            break;
    }
}

void MorganaWorldCoordinator::handlePartyAction(const std::string& charId, const client_pkt::PartyAction& pkt) {
    if (recorder_) recorder_->markGap("party action");
    auto pit = sim_->players.find(charId);
    if (pit == sim_->players.end()) return;
    const auto player = pit->second;
    auto sayTo = [this](const std::string& id, const std::string& msg) {
        if (auto sit = sessionByCharacterId_.find(id); sit != sessionByCharacterId_.end() && sit->second) {
            sendSystemMessage(sit->second, msg);
        }
    };

    switch (pkt.action) {
        case PartyActionType::INVITE: {
            const entity::CharacterState* target = nullptr;
            for (const auto& [_, p] : sim_->players) {
                if (eqIgnoreCase(p.name, pkt.targetPlayerName)) { target = &p; break; }
            }
            if (!target) {
                sayTo(charId, "No player named \"" + pkt.targetPlayerName + "\" is online.");
                return;
            }
            if (target->id == charId) return;
            if (isIgnoredBy(target->id, player)) {
                sayTo(charId, "Invitation sent to " + target->name + ".");
                return;
            }
            const std::string partyId = player.partyId.value_or("party-" + randomHex(6));
            const int cap = sim_->game.definition().gameplayTuning().maxPartySize;
            size_t curSize = 1;
            if (auto pIt = sim_->parties.find(partyId); pIt != sim_->parties.end()) {
                curSize = pIt->second.memberCharacterIds.size();
            }
            if (cap > 0 && static_cast<int>(curSize) >= cap) {
                sayTo(charId, "Your party is full (" + std::to_string(cap) + " members).");
                return;
            }
            auto& party = sim_->parties.try_emplace(partyId, entity::PartyState{partyId, player.id, {player.id}, true}).first->second;
            auto updatedLeader = player;
            updatedLeader.partyId = partyId;
            setPlayerState(updatedLeader);
            sim_->pendingPartyInvites[target->id] = partyId;
            sayTo(target->id, player.name + " invited you to a party. Open Party & Social in the menu and press Accept.");
            sayTo(charId, "Invitation sent to " + target->name + ".");
            if (auto sit = sessionByCharacterId_.find(player.id); sit != sessionByCharacterId_.end() && sit->second) {
                sit->second->send(server_pkt::PartyUpdated{party});
            }
            break;
        }
        case PartyActionType::ACCEPT: {
            auto invIt = sim_->pendingPartyInvites.find(charId);
            if (invIt == sim_->pendingPartyInvites.end()) {
                sayTo(charId, "You have no party invitation.");
                return;
            }
            const std::string partyId = invIt->second;
            sim_->pendingPartyInvites.erase(invIt);
            auto pIt = sim_->parties.find(partyId);
            if (pIt == sim_->parties.end()) return;
            const int cap = sim_->game.definition().gameplayTuning().maxPartySize;
            const bool alreadyIn = std::find(pIt->second.memberCharacterIds.begin(), pIt->second.memberCharacterIds.end(), charId) != pIt->second.memberCharacterIds.end();
            if (cap > 0 && !alreadyIn && static_cast<int>(pIt->second.memberCharacterIds.size()) >= cap) {
                sayTo(charId, "That party is full (" + std::to_string(cap) + " members).");
                return;
            }
            if (!alreadyIn) pIt->second.memberCharacterIds.push_back(charId);
            const auto nextParty = pIt->second;
            auto updated = player;
            updated.partyId = partyId;
            setPlayerState(updated);
            for (const auto& mid : nextParty.memberCharacterIds) {
                if (auto sit = sessionByCharacterId_.find(mid); sit != sessionByCharacterId_.end() && sit->second) {
                    sit->second->send(server_pkt::PartyUpdated{nextParty});
                }
            }
            break;
        }
        case PartyActionType::LEAVE: {
            if (!player.partyId.has_value()) return;
            const std::string partyId = *player.partyId;
            auto pIt = sim_->parties.find(partyId);
            if (pIt == sim_->parties.end()) return;
            std::vector<std::string> rem;
            for (const auto& m : pIt->second.memberCharacterIds) {
                if (m != charId) rem.push_back(m);
            }
            auto updated = player;
            updated.partyId = std::nullopt;
            setPlayerState(updated);
            if (auto sit = sessionByCharacterId_.find(charId); sit != sessionByCharacterId_.end() && sit->second) {
                sit->second->send(server_pkt::PartyUpdated{std::nullopt});
            }
            if (rem.empty()) {
                sim_->parties.erase(pIt);
            } else {
                pIt->second.leaderCharacterId = rem.front();
                pIt->second.memberCharacterIds = rem;
                for (const auto& mid : rem) {
                    if (auto sit = sessionByCharacterId_.find(mid); sit != sessionByCharacterId_.end() && sit->second) {
                        sit->second->send(server_pkt::PartyUpdated{pIt->second});
                    }
                }
            }
            break;
        }
        case PartyActionType::TOGGLE_XP_SHARE: {
            if (!player.partyId.has_value()) return;
            auto pIt = sim_->parties.find(*player.partyId);
            if (pIt == sim_->parties.end()) return;
            pIt->second.shareXp = !pIt->second.shareXp;
            for (const auto& mid : pIt->second.memberCharacterIds) {
                if (auto sit = sessionByCharacterId_.find(mid); sit != sessionByCharacterId_.end() && sit->second) {
                    sit->second->send(server_pkt::PartyUpdated{pIt->second});
                }
            }
            break;
        }
    }
}

int MorganaWorldCoordinator::guildRank(std::string_view rank) noexcept {
    if (rank == social::GuildRules::kFounder) return 0;
    if (rank == social::GuildRules::kOfficer) return 1;
    return 2;
}

std::vector<GuildMemberEntry> MorganaWorldCoordinator::guildRoster(const entity::GuildDocument& guild) const {
    std::vector<GuildMemberEntry> out;
    out.reserve(guild.memberRanks.size());
    for (const auto& [id, rank] : guild.memberRanks.entries) {
        auto lit = sim_->players.find(id);
        if (lit != sim_->players.end()) {
            out.push_back(GuildMemberEntry{lit->second.name, rank, true, lit->second.level});
        } else {
            auto stored = dataStore_.characters.findById(id);
            out.push_back(GuildMemberEntry{stored ? stored->name : id, rank, false, 0});
        }
    }
    std::sort(out.begin(), out.end(), [](const GuildMemberEntry& a, const GuildMemberEntry& b) {
        const int ra = guildRank(a.rank);
        const int rb = guildRank(b.rank);
        if (ra != rb) return ra < rb;
        if (a.online != b.online) return a.online && !b.online;
        return toLower(a.name) < toLower(b.name);
    });
    return out;
}

void MorganaWorldCoordinator::saveGuild(const entity::GuildDocument& guild) {
    sim_->guilds[guild.id] = guild;
    dataStore_.social.guilds->save(guild.id, guild);
}

void MorganaWorldCoordinator::pushGuild(const entity::GuildDocument& guild) {
    const auto roster = guildRoster(guild);
    for (const auto& [id, _] : guild.memberRanks.entries) {
        if (auto sit = sessionByCharacterId_.find(id); sit != sessionByCharacterId_.end() && sit->second) {
            sit->second->send(server_pkt::GuildUpdated{guild});
            sit->second->send(server_pkt::GuildRoster{roster});
        }
    }
}

void MorganaWorldCoordinator::setGuildMembership(
    const std::string& characterId,
    const std::optional<std::string>& guildId,
    const std::string& rank
) {
    if (auto lit = sim_->players.find(characterId); lit != sim_->players.end()) {
        auto updated = lit->second;
        updated.guildId = guildId;
        updated.guildRank = guildId.has_value() ? rank : "";
        setPlayerState(updated);
        if (auto sit = sessionByCharacterId_.find(characterId); sit != sessionByCharacterId_.end() && sit->second) {
            sit->second->send(characterSync(updated));
            if (!guildId.has_value()) {
                sit->second->send(server_pkt::GuildUpdated{std::nullopt});
                sit->second->send(server_pkt::GuildRoster{{}});
            }
        }
        broadcastToMap(updated.position.mapId, server_pkt::PlayerUpdated{toPublicSnapshot(updated)});
        dispatchEvents(runInput(replay::input::EjectFromGuildHall{characterId}));
    } else if (auto stored = dataStore_.characters.findById(characterId); stored.has_value()) {
        stored->guildId = guildId;
        stored->guildRank = guildId.has_value() ? rank : "";
        persistenceWriter_.saveCharacterNow(*stored);
    }
}

void MorganaWorldCoordinator::announceGuildOnLogin(ClientSession* session, const entity::CharacterState& character) {
    if (!session || !character.guildId.has_value()) return;
    auto git = sim_->guilds.find(*character.guildId);
    if (git == sim_->guilds.end()) {
        setGuildMembership(character.id, std::nullopt, "");
        sendSystemMessage(session, "You are no longer in a guild.");
        return;
    }
    const auto* rit = git->second.memberRanks.find(character.id);
    if (!rit) {
        setGuildMembership(character.id, std::nullopt, "");
        sendSystemMessage(session, "You are no longer in a guild.");
        return;
    }
    if (character.guildRank != *rit) {
        setGuildMembership(character.id, *character.guildId, *rit);
    }
    session->send(server_pkt::GuildUpdated{git->second});
    session->send(server_pkt::GuildRoster{guildRoster(git->second)});
    if (!trim(git->second.motd).empty()) {
        sendSystemMessage(session, "[" + git->second.tag + "] " + git->second.motd);
    }
}

void MorganaWorldCoordinator::handleGuildAction(const std::string& charId, const client_pkt::GuildAction& pkt) {
    if (recorder_) recorder_->markGap("guild action");
    auto sit = sessionByCharacterId_.find(charId);
    auto pit = sim_->players.find(charId);
    if (sit == sessionByCharacterId_.end() || !sit->second || pit == sim_->players.end()) return;
    auto* session = sit->second;
    const auto player = pit->second;
    const entity::GuildDocument* guild = nullptr;
    if (player.guildId.has_value()) {
        if (auto git = sim_->guilds.find(*player.guildId); git != sim_->guilds.end()) guild = &git->second;
    }
    const std::string arg = trim(pkt.primaryArg);
    auto say = [&](const std::string& text) { sendSystemMessage(session, text); };
    auto tellMembers = [&](const entity::GuildDocument& g, const std::string& text) {
        for (const auto& [mid, _] : g.memberRanks.entries) {
            if (auto msit = sessionByCharacterId_.find(mid); msit != sessionByCharacterId_.end() && msit->second) {
                sendSystemMessage(msit->second, text);
            }
        }
    };
    auto memberByName = [&](const entity::GuildDocument& g, const std::string& name) -> std::optional<std::string> {
        for (const auto& [mid, _] : g.memberRanks.entries) {
            std::string mname;
            if (auto lit = sim_->players.find(mid); lit != sim_->players.end()) mname = lit->second.name;
            else if (auto st = dataStore_.characters.findById(mid); st.has_value()) mname = st->name;
            if (eqIgnoreCase(mname, name)) return mid;
        }
        return std::nullopt;
    };

    switch (pkt.action) {
        case GuildActionType::REFRESH:
            if (guild) pushGuild(*guild);
            break;
        case GuildActionType::CREATE: {
            if (guild) { say("Leave your current guild before creating another."); return; }
            std::string tag = trim(pkt.secondaryArg);
            if (tag.empty()) tag = arg.substr(0, std::min<size_t>(3, arg.size()));
            std::vector<std::string> existingNames;
            for (const auto& [_, g] : sim_->guilds) existingNames.push_back(g.name);
            if (auto prob = social::GuildRules::creationProblem(arg, tag, existingNames); prob.has_value()) {
                say(*prob);
                return;
            }
            const auto created = social::GuildRules::create("guild-" + randomHex(6), arg, tag, charId);
            saveGuild(created);
            setGuildMembership(charId, created.id, std::string(social::GuildRules::kFounder));
            pushGuild(created);
            say("You founded " + created.name + " [" + created.tag + "].");
            break;
        }
        case GuildActionType::INVITE: {
            if (!guild) { say("You are not in a guild."); return; }
            std::string myRank;
            if (const auto* rit = guild->memberRanks.find(charId); rit) myRank = *rit;
            if (!social::GuildRules::canInvite(myRank)) { say("Only the founder and officers can invite."); return; }
            const entity::CharacterState* target = nullptr;
            for (const auto& [_, p] : sim_->players) {
                if (eqIgnoreCase(p.name, arg)) { target = &p; break; }
            }
            if (!target) { say("No player named \"" + arg + "\" is online."); return; }
            if (target->guildId.has_value()) { say(target->name + " is already in a guild."); return; }
            if (!isIgnoredBy(target->id, player)) {
                pendingGuildInvites_[target->id] = guild->id;
                if (auto tsit = sessionByCharacterId_.find(target->id); tsit != sessionByCharacterId_.end() && tsit->second) {
                    sendSystemMessage(tsit->second, player.name + " invited you to " + guild->name + ". Open the Guild window and press Accept.");
                }
            }
            say("Invitation sent to " + target->name + ".");
            break;
        }
        case GuildActionType::ACCEPT: {
            if (guild) { say("Leave your current guild first."); return; }
            auto iit = pendingGuildInvites_.find(charId);
            if (iit == pendingGuildInvites_.end()) { say("You have no guild invitation."); return; }
            const std::string invitedId = iit->second;
            pendingGuildInvites_.erase(iit);
            auto git = sim_->guilds.find(invitedId);
            if (git == sim_->guilds.end()) { say("You have no guild invitation."); return; }
            const auto change = social::GuildRules::join(git->second, charId, sim_->game.definition().gameplayTuning().maxGuildMembers);
            if (change.status == social::GuildChangeStatus::Refused) {
                say(change.reason);
            } else if (change.status == social::GuildChangeStatus::Updated) {
                saveGuild(change.guild);
                setGuildMembership(charId, invitedId, std::string(social::GuildRules::kMember));
                pushGuild(change.guild);
                tellMembers(change.guild, player.name + " joined the guild.");
            }
            break;
        }
        case GuildActionType::LEAVE: {
            if (!guild) { say("You are not in a guild."); return; }
            const auto oldCopy = *guild;
            const auto change = social::GuildRules::leave(oldCopy, charId);
            if (change.status == social::GuildChangeStatus::Refused) {
                say(change.reason);
            } else if (change.status == social::GuildChangeStatus::Disbanded) {
                sim_->guilds.erase(oldCopy.id);
                dataStore_.social.guilds->deleteById(oldCopy.id);
                setGuildMembership(charId, std::nullopt, "");
                say("You left " + oldCopy.name + ", and it was disbanded.");
            } else if (change.status == social::GuildChangeStatus::Updated) {
                saveGuild(change.guild);
                setGuildMembership(charId, std::nullopt, "");
                if (change.guild.founderCharacterId != oldCopy.founderCharacterId) {
                    setGuildMembership(change.guild.founderCharacterId, oldCopy.id, std::string(social::GuildRules::kFounder));
                }
                pushGuild(change.guild);
                tellMembers(change.guild, player.name + " left the guild.");
                say("You left " + oldCopy.name + ".");
            }
            break;
        }
        case GuildActionType::KICK:
        case GuildActionType::PROMOTE:
        case GuildActionType::DEMOTE: {
            if (!guild) { say("You are not in a guild."); return; }
            const auto targetId = memberByName(*guild, arg);
            if (!targetId.has_value()) { say("\"" + arg + "\" is not in your guild."); return; }
            const auto oldCopy = *guild;
            social::GuildChange change;
            if (pkt.action == GuildActionType::KICK) {
                change = (*targetId == charId)
                    ? social::GuildChange{social::GuildChangeStatus::Refused, {}, "Use Leave to leave the guild."}
                    : social::GuildRules::kick(oldCopy, charId, *targetId);
            } else {
                change = social::GuildRules::setRank(oldCopy, charId, *targetId, pkt.action == GuildActionType::PROMOTE);
            }
            if (change.status == social::GuildChangeStatus::Refused) {
                say(change.reason);
            } else if (change.status == social::GuildChangeStatus::Updated) {
                saveGuild(change.guild);
                if (pkt.action == GuildActionType::KICK) {
                    setGuildMembership(*targetId, std::nullopt, "");
                    if (auto tsit = sessionByCharacterId_.find(*targetId); tsit != sessionByCharacterId_.end() && tsit->second) {
                        sendSystemMessage(tsit->second, "You were removed from " + oldCopy.name + ".");
                    }
                    tellMembers(change.guild, arg + " was removed from the guild.");
                } else {
                    const auto* rankPtr = change.guild.memberRanks.find(*targetId);
                    const std::string rank = rankPtr ? *rankPtr : std::string(social::GuildRules::kMember);
                    setGuildMembership(*targetId, oldCopy.id, rank);
                    tellMembers(change.guild, arg + " is now " + (rank == social::GuildRules::kOfficer ? "an officer." : "a member."));
                }
                pushGuild(change.guild);
            }
            break;
        }
        case GuildActionType::SET_MOTD: {
            if (!guild) { say("You are not in a guild."); return; }
            const auto change = social::GuildRules::setMotd(*guild, charId, pkt.primaryArg);
            if (change.status == social::GuildChangeStatus::Refused) say(change.reason);
            else if (change.status == social::GuildChangeStatus::Updated) { saveGuild(change.guild); pushGuild(change.guild); }
            break;
        }
    }
}

bool MorganaWorldCoordinator::isIgnoredBy(const std::string& recipientId, const entity::CharacterState& sender) const {
    if (!sim_->modules.isEnabled(sim::OptionalModule::IGNORE) || access::accessRank(sender.accessLevel) > 0) return false;
    auto it = sim_->players.find(recipientId);
    if (it == sim_->players.end()) return false;
    return social::IgnoreRules::contains(it->second.ignoredNames, sender.name);
}

void MorganaWorldCoordinator::deliverChat(
    const std::string& recipientId,
    const entity::CharacterState& sender,
    const ServerPacket& packet
) {
    if (isIgnoredBy(recipientId, sender)) return;
    if (auto sit = sessionByCharacterId_.find(recipientId); sit != sessionByCharacterId_.end() && sit->second) {
        sit->second->send(packet);
    }
}

void MorganaWorldCoordinator::sendIgnoreList(const std::string& characterId) {
    auto pit = sim_->players.find(characterId);
    auto sit = sessionByCharacterId_.find(characterId);
    if (pit == sim_->players.end() || sit == sessionByCharacterId_.end() || !sit->second) return;
    std::vector<std::string> names(pit->second.ignoredNames.begin(), pit->second.ignoredNames.end());
    std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) { return toLower(a) < toLower(b); });
    sit->second->send(server_pkt::IgnoreList{std::move(names)});
}

void MorganaWorldCoordinator::changeIgnore(const std::string& charId, const std::string& name, bool add) {
    auto sit = sessionByCharacterId_.find(charId);
    auto pit = sim_->players.find(charId);
    if (sit == sessionByCharacterId_.end() || !sit->second || pit == sim_->players.end()) return;
    auto* session = sit->second;
    const auto player = pit->second;
    const std::string typed = trim(name);

    social::NameListChange change;
    if (add) {
        std::optional<entity::CharacterState> target;
        for (const auto& [_, p] : sim_->players) {
            if (eqIgnoreCase(p.name, typed)) { target = p; break; }
        }
        if (!target.has_value()) target = dataStore_.characters.findByName(typed);
        if (!target.has_value()) {
            change = social::NameListChange{false, {}, "No character named \"" + typed + "\" exists."};
        } else if (access::accessRank(target->accessLevel) > 0) {
            change = social::NameListChange{false, {}, "Staff cannot be ignored. Use Report if someone is bothering you."};
        } else {
            change = social::IgnoreRules::add(player.ignoredNames, player.name, target->name, sim_->game.definition().gameplayTuning().maxIgnored);
        }
    } else {
        change = social::IgnoreRules::remove(player.ignoredNames, typed);
    }

    if (!change.updated) {
        sendSystemMessage(session, change.reason);
    } else {
        if (recorder_) recorder_->markGap("ignore");
        auto updated = player;
        updated.ignoredNames = change.names;
        setPlayerState(updated);
        session->send(characterSync(updated));
        sendSystemMessage(session, add ? ("You now ignore " + capitalizeFirst(typed) + ".") : ("You no longer ignore " + typed + "."));
    }
    sendIgnoreList(charId);
}

void MorganaWorldCoordinator::handleIgnoreAction(const std::string& charId, const client_pkt::IgnoreAction& pkt) {
    switch (pkt.action) {
        case IgnoreActionType::REFRESH: sendIgnoreList(charId); break;
        case IgnoreActionType::ADD: changeIgnore(charId, pkt.name, true); break;
        case IgnoreActionType::REMOVE: changeIgnore(charId, pkt.name, false); break;
    }
}

bool MorganaWorldCoordinator::handleIgnoreCommand(ClientSession* session, const std::string& charId, const std::string& line) {
    std::string cleaned = trim(line);
    if (!cleaned.empty() && cleaned.front() == '/') cleaned.erase(0, 1);
    const auto parts = splitWs(cleaned);
    if (parts.empty()) return false;
    const std::string cmd = toLower(parts[0]);
    if (cmd != "ignore" && cmd != "unignore" && cmd != "ignorelist") return false;
    if (!sim_->modules.isEnabled(sim::OptionalModule::IGNORE)) {
        sendSystemMessage(session, "Ignore list is switched off on this server.");
        return true;
    }
    if (cmd == "ignorelist") {
        std::vector<std::string> names;
        if (auto pit = sim_->players.find(charId); pit != sim_->players.end()) {
            names.assign(pit->second.ignoredNames.begin(), pit->second.ignoredNames.end());
            std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) { return toLower(a) < toLower(b); });
        }
        if (names.empty()) {
            sendSystemMessage(session, "You are not ignoring anyone.");
        } else {
            std::string joined;
            for (size_t i = 0; i < names.size(); ++i) { if (i) joined += ", "; joined += names[i]; }
            sendSystemMessage(session, "Ignoring: " + joined + ".");
        }
    } else if (parts.size() < 2 || trim(parts[1]).empty()) {
        sendSystemMessage(session, "Usage: /" + cmd + " <name>");
    } else {
        changeIgnore(charId, parts[1], cmd == "ignore");
    }
    return true;
}

std::vector<FriendEntry> MorganaWorldCoordinator::friendEntries(const entity::CharacterState& owner) const {
    auto findLive = [this](std::string_view n) -> const entity::CharacterState* {
        for (const auto& [_, p] : sim_->players) {
            if (eqIgnoreCase(p.name, n)) return &p;
        }
        return nullptr;
    };
    const std::vector<std::string> friendVec(owner.friendNames.begin(), owner.friendNames.end());
    const auto sorted = social::FriendRules::sorted(friendVec, [&](const std::string& n) { return findLive(n) != nullptr; });
    std::vector<FriendEntry> out;
    out.reserve(sorted.size());
    for (const auto& name : sorted) {
        if (const auto* live = findLive(name)) out.push_back(FriendEntry{live->name, true, live->level, live->position.mapId});
        else out.push_back(FriendEntry{name, false, 0, 0});
    }
    return out;
}

void MorganaWorldCoordinator::sendFriends(const std::string& characterId) {
    auto pit = sim_->players.find(characterId);
    auto sit = sessionByCharacterId_.find(characterId);
    if (pit == sim_->players.end() || sit == sessionByCharacterId_.end() || !sit->second) return;
    sit->second->send(server_pkt::FriendList{friendEntries(pit->second)});
}

void MorganaWorldCoordinator::notifyFriendWatchers(const std::string& name, bool online, const std::string& exceptId) {
    if (!sim_->modules.isEnabled(sim::OptionalModule::FRIENDS)) return;
    for (const auto& [id, watcher] : sim_->players) {
        if (id == exceptId || !social::FriendRules::contains(watcher.friendNames, name)) continue;
        if (auto sit = sessionByCharacterId_.find(id); sit != sessionByCharacterId_.end() && sit->second) {
            sendSystemMessage(sit->second, name + " is now " + (online ? "online." : "offline."));
            sit->second->send(server_pkt::FriendList{friendEntries(watcher)});
        }
    }
}

void MorganaWorldCoordinator::announceFriendsOnLogin(ClientSession* session, const entity::CharacterState& character) {
    if (!session || !sim_->modules.isEnabled(sim::OptionalModule::FRIENDS)) return;
    if (!character.friendNames.empty()) {
        session->send(server_pkt::FriendList{friendEntries(character)});
        std::string here;
        for (const auto& f : character.friendNames) {
            for (const auto& [_, p] : sim_->players) {
                if (eqIgnoreCase(p.name, f)) {
                    if (!here.empty()) here += ", ";
                    here += f;
                    break;
                }
            }
        }
        if (!here.empty()) sendSystemMessage(session, "Friends online: " + here + ".");
    }
    notifyFriendWatchers(character.name, true, character.id);
}

void MorganaWorldCoordinator::handleFriendAction(const std::string& charId, const client_pkt::FriendAction& pkt) {
    auto sit = sessionByCharacterId_.find(charId);
    auto pit = sim_->players.find(charId);
    if (sit == sessionByCharacterId_.end() || !sit->second || pit == sim_->players.end()) return;
    auto* session = sit->second;
    const auto player = pit->second;
    if (pkt.action == FriendActionType::REFRESH) { sendFriends(charId); return; }
    const std::string typed = trim(pkt.name);
    social::NameListChange change;
    if (pkt.action == FriendActionType::ADD) {
        std::optional<entity::CharacterState> target;
        for (const auto& [_, p] : sim_->players) {
            if (eqIgnoreCase(p.name, typed)) { target = p; break; }
        }
        if (!target.has_value()) target = dataStore_.characters.findByName(typed);
        change = target.has_value()
            ? social::FriendRules::add(player.friendNames, player.name, target->name, sim_->game.definition().gameplayTuning().maxFriends)
            : social::NameListChange{false, {}, "No character named \"" + typed + "\" exists."};
    } else {
        change = social::FriendRules::remove(player.friendNames, typed);
    }
    if (!change.updated) {
        sendSystemMessage(session, change.reason);
    } else {
        if (recorder_) recorder_->markGap("friends");
        auto updated = player;
        updated.friendNames = change.names;
        setPlayerState(updated);
        session->send(characterSync(updated));
    }
    sendFriends(charId);
}

} // namespace morgana::server
