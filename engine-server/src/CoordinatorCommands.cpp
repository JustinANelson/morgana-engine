#include "morgana/server/MorganaWorldCoordinator.hpp"
#include "morgana/domain/access/AccessLevel.hpp"
#include "morgana/domain/chat/RolePlayChat.hpp"
#include "morgana/domain/game/GameSchedule.hpp"
#include "morgana/persistence/AddressRange.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>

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

std::string joinTail(const std::vector<std::string>& parts, size_t start) {
    std::string out;
    for (size_t i = start; i < parts.size(); ++i) {
        if (i > start) out.push_back(' ');
        out += parts[i];
    }
    return out;
}

std::optional<int64_t> parseInt64(const std::string& s) {
    if (s.empty()) return std::nullopt;
    try {
        size_t idx = 0;
        int64_t v = std::stoll(s, &idx);
        return (idx == s.size()) ? std::optional<int64_t>(v) : std::nullopt;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<int> parseInt32(const std::string& s) {
    auto v = parseInt64(s);
    if (!v.has_value() || *v < -2'147'483'648LL || *v > 2'147'483'647LL) return std::nullopt;
    return static_cast<int>(*v);
}

} // namespace

void MorganaWorldCoordinator::sendSystemMessage(ClientSession* session, const std::string& text) const {
    if (!session) return;
    server_pkt::ChatBroadcast pkt;
    pkt.channel = ChatChannel::SYSTEM;
    pkt.senderName = "Server";
    pkt.message = text;
    pkt.colorHex = std::string(chatChannelColorHex(ChatChannel::SYSTEM));
    pkt.showOverheadBubble = false;
    session->send(pkt);
}

bool MorganaWorldCoordinator::handleIpCommand(ClientSession* session, const std::string& charId, const std::string& line) {
    std::string cleaned = trim(line);
    if (!cleaned.empty() && cleaned.front() == '/') cleaned.erase(0, 1);
    const auto parts = splitWs(cleaned);
    if (parts.empty()) return false;
    const std::string cmd = toLower(parts[0]);
    if (cmd != "ipban" && cmd != "ipunban" && cmd != "ipbans") return false;
    auto pit = sim_->players.find(charId);
    if (pit == sim_->players.end()) return true;
    if (!access::hasPermission(pit->second.accessLevel, access::PermissionFlag::BAN_PLAYER)) {
        sendSystemMessage(session, "You do not have permission to manage IP bans.");
        return true;
    }
    auto* gate = connectionGate_.load();
    if (!gate) {
        sendSystemMessage(session, "Connection limits are not active on this server.");
        return true;
    }
    if (cmd == "ipbans") {
        const auto bans = gate->bans();
        if (bans.empty()) sendSystemMessage(session, "No active IP bans.");
        const int64_t now = wallClockMillis_();
        const size_t limit = std::min<size_t>(10, bans.size());
        for (size_t i = 0; i < limit; ++i) {
            const int64_t mins = std::max<int64_t>(0, (bans[i].untilMillis - now) / 60'000LL);
            sendSystemMessage(session, bans[i].key + ": " + std::to_string(mins) + " min left (" + bans[i].reason + ")");
        }
        if (bans.size() > 10) sendSystemMessage(session, "... and " + std::to_string(bans.size() - 10) + " more.");
    } else if (cmd == "ipban") {
        if (parts.size() < 2 || !persistence::AddressRange::parseLiteralBytes(parts[1]).has_value()) {
            sendSystemMessage(session, "Usage: /ipban <ip> [minutes] [reason]");
            return true;
        }
        const std::string addr = parts[1];
        const auto parsedMins = (parts.size() >= 3) ? parseInt64(parts[2]) : std::nullopt;
        const int64_t minutes = parsedMins.value_or(1440);
        std::string reason = joinTail(parts, parsedMins.has_value() ? 3 : 2);
        if (trim(reason).empty()) reason = "banned by " + pit->second.name;
        reason = reason.substr(0, std::min<size_t>(100, reason.size()));
        const auto ban = gate->ban(addr, minutes, reason);
        moderation_.audit(pit->second.name, "ipban", addr, std::to_string(minutes) + " min: " + reason);
        if (!ban.has_value()) {
            sendSystemMessage(session, addr + " is exempt (this machine or the allow-list) and cannot be banned.");
        } else {
            const int64_t clamped = std::clamp<int64_t>(minutes, 1, ConnectionGate::kMaxManualMinutes);
            sendSystemMessage(session, "Banned " + ban->key + " for " + std::to_string(clamped) + " minutes.");
        }
    } else {
        if (parts.size() < 2 || !persistence::AddressRange::parseLiteralBytes(parts[1]).has_value()) {
            sendSystemMessage(session, "Usage: /ipunban <ip>");
        } else {
            const bool ok = gate->unban(parts[1]);
            if (ok) moderation_.audit(pit->second.name, "ipunban", parts[1]);
            const std::string key = ConnectionGate::keyOf(parts[1]);
            sendSystemMessage(session, ok ? ("Lifted the ban on " + key + ".") : (key + " is not banned."));
        }
    }
    return true;
}

bool MorganaWorldCoordinator::handleServerCommand(ClientSession* session, const std::string& charId, const std::string& line) {
    return handleIpCommand(session, charId, line) ||
           handlePluginCommand(session, charId, line) ||
           handleModerationCommand(session, charId, line) ||
           handleIgnoreCommand(session, charId, line) ||
           handleRolePlayCommand(session, charId, line) ||
           handleTipsCommand(session, charId, line) ||
           handleWhisperCommand(session, charId, line) ||
           handleUnstuckCommand(session, charId, line);
}

bool MorganaWorldCoordinator::handleUnstuckCommand(ClientSession* session, const std::string& charId, const std::string& line) {
    std::string trimmed = trim(line);
    if (!trimmed.empty() && trimmed.front() == '/') trimmed.erase(0, 1);
    const size_t sp = trimmed.find(' ');
    const std::string verb = toLower(trimmed.substr(0, sp));
    if (verb != "unstuck" && verb != "stuck") return false;
    if (sim_->scripts && sim_->scripts->registry().getCommand("unstuck") != nullptr) return false;
    auto pit = sim_->players.find(charId);
    if (pit == sim_->players.end()) return true;
    const auto player = pit->second;

    const int64_t now = wallClockMillis_();
    if (auto prevIt = lastUnstuckAtMs_.find(charId); prevIt != lastUnstuckAtMs_.end() && (now - prevIt->second) < 5000) {
        const int64_t waitSec = ((5000 - (now - prevIt->second)) + 999) / 1000;
        sendSystemMessage(session, "Please wait " + std::to_string(waitSec) + "s before using /unstuck again.");
        return true;
    }

    const content::ClassDefinition* classDef = nullptr;
    if (auto cit = sim_->classes.find(player.classId); cit != sim_->classes.end()) classDef = &cit->second;
    const map::MapDefinition* safeMap = nullptr;
    if (classDef) {
        if (auto mit = sim_->maps.find(classDef->startMapId); mit != sim_->maps.end()) safeMap = &mit->second;
    }
    if (!safeMap) {
        for (const auto& [_, m] : sim_->maps) {
            if (m.moral == map::MapMoral::SAFE_ZONE) { safeMap = &m; break; }
        }
    }
    if (!safeMap) {
        if (auto mit = sim_->maps.find(player.position.mapId); mit != sim_->maps.end()) safeMap = &mit->second;
    }
    if (!safeMap) {
        sendSystemMessage(session, "No safe destination map found.");
        return true;
    }

    const int baseX = std::clamp((classDef && classDef->startMapId == safeMap->id) ? classDef->startX : (safeMap->width / 2), 0, std::max(0, safeMap->width - 1));
    const int baseY = std::clamp((classDef && classDef->startMapId == safeMap->id) ? classDef->startY : (safeMap->height / 2), 0, std::max(0, safeMap->height - 1));
    auto isSafeCell = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= safeMap->width || y >= safeMap->height) return false;
        const auto* cell = safeMap->getCell(x, y);
        if (!cell || cell->isBlocked() || cell->has<map::tile_attr::ZBlock>() || cell->has<map::tile_attr::Warp>()) return false;
        if (auto nit = sim_->mapNpcs.find(safeMap->id); nit != sim_->mapNpcs.end()) {
            for (const auto& n : nit->second) {
                if (n.isAlive(sim_->game.lifeVitalId()) && n.tileX == x && n.tileY == y) return false;
            }
        }
        return true;
    };

    int destX = baseX, destY = baseY;
    bool found = isSafeCell(baseX, baseY);
    for (int r = 1; r <= 6 && !found; ++r) {
        for (int dy = -r; dy <= r && !found; ++dy) {
            for (int dx = -r; dx <= r && !found; ++dx) {
                if (std::abs(dx) != r && std::abs(dy) != r) continue;
                if (isSafeCell(baseX + dx, baseY + dy)) { destX = baseX + dx; destY = baseY + dy; found = true; }
            }
        }
    }
    lastUnstuckAtMs_[charId] = now;
    applyScriptEffect(script::effect::WarpPlayer{player.id, safeMap->id, destX, destY});
    sendSystemMessage(session, "Unstuck! Teleported to " + (safeMap->name.empty() ? ("Map " + std::to_string(safeMap->id)) : safeMap->name) + ".");
    return true;
}

bool MorganaWorldCoordinator::handleWhisperCommand(ClientSession* session, const std::string& charId, const std::string& line) {
    std::string trimmed = trim(line);
    if (!trimmed.empty() && trimmed.front() == '/') trimmed.erase(0, 1);
    const size_t sp = trimmed.find(' ');
    const std::string verb = toLower(trimmed.substr(0, sp));
    const std::string rest = (sp == std::string::npos) ? "" : trim(trimmed.substr(sp + 1));

    std::string targetName, text;
    if (verb == "w" || verb == "whisper" || verb == "tell") {
        const size_t sp2 = rest.find(' ');
        targetName = rest.substr(0, sp2);
        text = (sp2 == std::string::npos) ? "" : trim(rest.substr(sp2 + 1));
    } else if (verb == "r") {
        auto it = lastWhisperFrom_.find(charId);
        if (it == lastWhisperFrom_.end()) {
            if (sim_->scripts && sim_->scripts->registry().getCommand(verb) != nullptr) return false;
            sendSystemMessage(session, "Nobody has whispered to you yet.");
            return true;
        }
        targetName = it->second;
        text = rest;
    } else {
        return false;
    }

    auto pit = sim_->players.find(charId);
    if (pit == sim_->players.end()) return true;
    const auto sender = pit->second;
    if (targetName.empty() || text.empty()) {
        sendSystemMessage(session, (verb == "r") ? "Usage: /r <message>" : "Usage: /w <name> <message>");
        return true;
    }
    const entity::CharacterState* target = nullptr;
    for (const auto& [_, p] : sim_->players) {
        if (eqIgnoreCase(p.name, targetName)) { target = &p; break; }
    }
    if (!target) {
        if (sim_->scripts && sim_->scripts->registry().getCommand(verb) != nullptr) return false;
        sendSystemMessage(session, "No player named \"" + targetName + "\" is online.");
        return true;
    }
    if (target->id == charId) {
        sendSystemMessage(session, "You whisper to yourself. Nobody hears it.");
        return true;
    }
    if (refuseIfMuted(session, sender)) return true;
    hookRegistry_->dispatchPlayerChat(sender, ChatChannel::WHISPER, text, *sim_);
    auto makePkt = [&](const std::string& name) {
        server_pkt::ChatBroadcast pkt;
        pkt.channel = ChatChannel::WHISPER;
        pkt.senderEntityId = sender.id;
        pkt.senderName = name;
        pkt.message = text;
        pkt.colorHex = std::string(chatChannelColorHex(ChatChannel::WHISPER));
        pkt.showOverheadBubble = false;
        return pkt;
    };
    if (!isIgnoredBy(target->id, sender)) {
        if (auto tsit = sessionByCharacterId_.find(target->id); tsit != sessionByCharacterId_.end() && tsit->second) {
            tsit->second->send(makePkt("From " + sender.name));
        }
        lastWhisperFrom_[target->id] = sender.name;
    }
    session->send(makePkt("To " + target->name));
    return true;
}

bool MorganaWorldCoordinator::handleTipsCommand(ClientSession* session, const std::string& charId, const std::string& line) {
    std::string cleaned = trim(line);
    if (!cleaned.empty() && cleaned.front() == '/') cleaned.erase(0, 1);
    const auto parts = splitWs(cleaned);
    if (parts.empty() || toLower(parts[0]) != "tips") return false;
    const std::string arg = (parts.size() >= 2) ? toLower(parts[1]) : "";
    TipsAction action;
    if (arg == "off") action = TipsAction::OFF;
    else if (arg == "on") action = TipsAction::ON;
    else if (arg == "reset") action = TipsAction::RESET;
    else { sendSystemMessage(session, "Usage: /tips off | on | reset"); return true; }
    sendSystemMessage(session, tips_.control(charId, action));
    return true;
}

std::optional<chat::RolePlayLine> MorganaWorldCoordinator::rolePlayCommandOf(const std::string& line) const {
    if (!sim_->modules.isEnabled(sim::OptionalModule::ROLE_PLAY_CHAT)) return std::nullopt;
    return chat::RolePlayChat::parseCommand(line);
}

ChatChannel MorganaWorldCoordinator::channelFor(chat::ChatStyle style) noexcept {
    return (style == chat::ChatStyle::ACTION) ? ChatChannel::EMOTE : ChatChannel::MAP;
}

bool MorganaWorldCoordinator::handleRolePlayCommand(ClientSession* session, const std::string& charId, const std::string& line) {
    const auto parsed = rolePlayCommandOf(line);
    if (!parsed.has_value()) return false;
    if (parsed->text.empty()) {
        sendSystemMessage(session, std::string(chat::RolePlayChat::usage(parsed->style)));
        return true;
    }
    auto pit = sim_->players.find(charId);
    if (pit == sim_->players.end()) return true;
    deliverSpeech(session, pit->second, *parsed);
    return true;
}

bool MorganaWorldCoordinator::refuseIfMuted(ClientSession* session, const entity::CharacterState& sender) {
    const auto mute = moderation_.active(SanctionKind::MUTE, sender.accountId);
    if (!mute.has_value()) return false;
    sendSystemMessage(session, "You are muted (" + ModerationService::describeDuration(mute->untilMillis, wallClockMillis_()) + "): " + mute->reason);
    return true;
}

void MorganaWorldCoordinator::deliverSpeech(
    ClientSession* session,
    const entity::CharacterState& sender,
    const chat::RolePlayLine& line
) {
    if (line.style == chat::ChatStyle::NARRATION && !access::hasPermission(sender.accessLevel, access::PermissionFlag::NARRATE)) {
        sendSystemMessage(session, "Only staff can narrate.");
        return;
    }
    if (refuseIfMuted(session, sender)) return;
    const ChatChannel ch = channelFor(line.style);
    hookRegistry_->dispatchPlayerChat(sender, ch, line.text, *sim_);

    const chat::Listener speaker{sender.id, sender.position.mapId, sender.position.tileX, sender.position.tileY};
    std::vector<chat::Listener> everyone;
    everyone.reserve(sim_->players.size());
    for (const auto& [_, p] : sim_->players) {
        everyone.push_back(chat::Listener{p.id, p.position.mapId, p.position.tileX, p.position.tileY});
    }
    const auto hearers = chat::RolePlayChat::recipients(speaker, everyone, line.style, rolePlayChat_, [this](int mapId) -> std::set<int> {
        auto mit = sim_->maps.find(mapId);
        if (mit == sim_->maps.end()) return {};
        const auto& n = mit->second.neighbors;
        return {n.northMapId, n.southMapId, n.eastMapId, n.westMapId};
    });

    const bool narration = (line.style == chat::ChatStyle::NARRATION);
    const bool bubble = (line.style != chat::ChatStyle::OOC && !narration);
    server_pkt::ChatBroadcast styled;
    styled.channel = ch;
    styled.senderEntityId = narration ? "" : sender.id;
    styled.senderName = narration ? std::string(chat::RolePlayChat::kNarratorName) : sender.name;
    styled.message = line.text;
    styled.colorHex = std::string(chatChannelColorHex(ch));
    styled.showOverheadBubble = bubble;
    styled.style = line.style;

    const auto [plainName, plainText] = chat::RolePlayChat::plainFallback(line.style, sender.name, line.text);
    auto plain = styled;
    plain.senderName = plainName;
    plain.message = plainText;
    plain.style = chat::ChatStyle::NORMAL;

    for (const auto& id : hearers) {
        if (isIgnoredBy(id, sender)) continue;
        auto sit = sessionByCharacterId_.find(id);
        if (sit == sessionByCharacterId_.end() || !sit->second) continue;
        auto cit = clientCapabilitiesBySession_.find(sit->second->sessionId());
        const bool knowsStyles = (cit != clientCapabilitiesBySession_.end() &&
                                  cit->second.contains(std::string(ProtocolCapabilities::kRpChat)));
        sit->second->send((knowsStyles || line.style == chat::ChatStyle::NORMAL) ? styled : plain);
    }
}

std::optional<std::string> MorganaWorldCoordinator::banMessage(const entity::AccountDocument& account) {
    if (auto ban = moderation_.active(SanctionKind::BAN, account.id); ban.has_value()) {
        const std::string length = (ban->untilMillis == 0)
            ? "permanently"
            : ("for another " + ModerationService::describeDuration(ban->untilMillis, wallClockMillis_()));
        return "This account is banned " + length + ": " + ban->reason;
    }
    if (account.banned) return "This account is banned.";
    return std::nullopt;
}

void MorganaWorldCoordinator::recordTick(int64_t startedNanos) {
    const int64_t nowNanos = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()
    ).count();
    const int64_t micros = std::max<int64_t>(0, (nowNanos - startedNanos) / 1000);
    tickAvgMicros_ = (tickAvgMicros_ == 0.0) ? static_cast<double>(micros) : (tickAvgMicros_ * 0.99 + static_cast<double>(micros) * 0.01);
    if (micros > tickMaxMicros_) tickMaxMicros_ = micros;
    if (sim_->currentTick % 1200 == 0) {
        metricSamples_.push_back(admin::AdminMetricSample{wallClockMillis_(), static_cast<int>(sessionByCharacterId_.size()), tickAvgMicros_ / 1000.0});
        while (metricSamples_.size() > static_cast<size_t>(CoordinatorConstants::kMaxMetricSamples)) metricSamples_.pop_front();
        tickMaxMicros_ = 0;
    }
}

std::optional<MorganaWorldCoordinator::ModTarget> MorganaWorldCoordinator::findModTarget(const std::string& name) const {
    for (const auto& [_, p] : sim_->players) {
        if (eqIgnoreCase(p.name, name)) {
            const auto acc = dataStore_.accounts.findById(p.accountId);
            const int rank = acc.has_value() ? access::accessRank(acc->accessLevel) : access::accessRank(p.accessLevel);
            return ModTarget{p.accountId, p.name, rank, p.id};
        }
    }
    const auto stored = dataStore_.characters.findByName(name);
    if (!stored.has_value()) return std::nullopt;
    const auto acc = dataStore_.accounts.findById(stored->accountId);
    if (!acc.has_value()) return std::nullopt;
    return ModTarget{acc->id, stored->name, access::accessRank(acc->accessLevel), std::nullopt};
}

void MorganaWorldCoordinator::disconnectWithReason(const std::string& characterId, const std::string& text) {
    auto sit = sessionByCharacterId_.find(characterId);
    if (sit == sessionByCharacterId_.end() || !sit->second) return;
    ClientSession* s = sit->second;
    s->send(server_pkt::SessionEnded{text, false});
    onSessionDisconnected(s);
    s->setCharacterId(std::nullopt);
    s->close(text);
}

bool MorganaWorldCoordinator::handleModerationCommand(ClientSession* session, const std::string& charId, const std::string& line) {
    std::string cleaned = trim(line);
    if (!cleaned.empty() && cleaned.front() == '/') cleaned.erase(0, 1);
    const auto parts = splitWs(cleaned);
    if (parts.empty()) return false;
    const std::string cmd = toLower(parts[0]);
    if (!CoordinatorConstants::moderationCommands().contains(cmd)) return false;
    auto pit = sim_->players.find(charId);
    if (pit == sim_->players.end()) return true;
    const auto me = pit->second;

    auto say = [&](const std::string& text) { sendSystemMessage(session, text); };
    auto need = [&](access::PermissionFlag flag) {
        if (access::hasPermission(me.accessLevel, flag)) return true;
        say("You do not have permission to use /" + cmd + ".");
        return false;
    };
    auto resolve = [&](size_t idx) -> std::optional<ModTarget> {
        if (idx >= parts.size()) {
            say("Usage: " + CoordinatorConstants::moderationUsage().at(cmd));
            return std::nullopt;
        }
        auto t = findModTarget(parts[idx]);
        if (!t.has_value()) say("No player named " + parts[idx] + ".");
        return t;
    };
    auto allowed = [&](const ModTarget& t) {
        if (t.accountId == me.accountId) { say("You cannot do that to yourself."); return false; }
        if (t.rank >= access::accessRank(me.accessLevel)) { say(t.name + " has the same or a higher access level than you."); return false; }
        return true;
    };
    const int64_t now = wallClockMillis_();

    if (cmd == "report") {
        if (parts.size() >= 2 && toLower(parts[1]) == "close") {
            if (!need(access::PermissionFlag::KICK_MUTE)) return true;
            const auto id = (parts.size() >= 3) ? parseInt32(parts[2]) : std::nullopt;
            if (!id.has_value()) { say("Usage: /report close <id> [note]"); return true; }
            const auto closed = moderation_.closeReport(*id, me.name, joinTail(parts, 3));
            say(!closed.has_value() ? ("No open report #" + std::to_string(*id) + ".") : ("Closed report #" + std::to_string(*id) + "."));
            return true;
        }
        const std::string targetName = (parts.size() >= 2) ? parts[1] : "";
        const std::string reason = trim(joinTail(parts, 2));
        if (targetName.empty() || reason.empty()) { say("Usage: /report <player> <what happened>"); return true; }
        const auto target = findModTarget(targetName);
        if (!target.has_value()) { say("No player named " + targetName + "."); return true; }
        if (target->accountId == me.accountId) { say("You cannot report yourself."); return true; }
        const auto res = moderation_.report(me.accountId, me.name, target->name, reason);
        if (const auto* r = std::get_if<ReportRefused>(&res)) say(r->why);
        else if (const auto* f = std::get_if<ReportFiled>(&res)) {
            say("Report #" + std::to_string(f->report.id) + " sent. A moderator will look at it.");
            for (const auto& [cid, s] : sessionByCharacterId_) {
                if (s && sim_->players.contains(cid) && access::hasPermission(sim_->players.at(cid).accessLevel, access::PermissionFlag::KICK_MUTE)) {
                    sendSystemMessage(s, "New report #" + std::to_string(f->report.id) + ": " + me.name + " reported " + target->name + ": " + f->report.reason.substr(0, std::min<size_t>(80, f->report.reason.size())));
                }
            }
        }
    } else if (cmd == "reports") {
        if (!need(access::PermissionFlag::KICK_MUTE)) return true;
        const auto open = moderation_.openReports();
        if (open.empty()) say("No open reports.");
        for (size_t i = 0; i < std::min<size_t>(10, open.size()); ++i) {
            const auto& r = open[i];
            say("#" + std::to_string(r.id) + " " + r.reporterName + " about " + r.targetName + ", " +
                ModerationService::describeDuration(now + (now - r.atMillis), now) + " ago: " + r.reason);
        }
        if (open.size() > 10) say("... and " + std::to_string(open.size() - 10) + " more.");
    } else if (cmd == "modlog") {
        if (!need(access::PermissionFlag::KICK_MUTE)) return true;
        const std::optional<std::string> filter = (parts.size() >= 2) ? std::optional<std::string>(parts[1]) : std::nullopt;
        const auto entries = moderation_.recentAudit(filter, 10);
        if (entries.empty()) say("Nothing logged.");
        for (const auto& e : entries) {
            std::string ts = game::UtcScheduleCalendar::formatIso(e.atMillis).substr(0, 16);
            std::replace(ts.begin(), ts.end(), 'T', ' ');
            say(trim(ts + " " + e.actor + " " + e.action + " " + e.target + " " + e.detail));
        }
    } else if (cmd == "kick") {
        if (!need(access::PermissionFlag::KICK_MUTE)) return true;
        auto target = resolve(1);
        if (!target.has_value() || !allowed(*target)) return true;
        std::string reason = joinTail(parts, 2);
        if (trim(reason).empty()) reason = "no reason given";
        reason = reason.substr(0, std::min(ModerationService::kMaxReason, reason.size()));
        if (!target->onlineCharId.has_value()) { say(target->name + " is not online."); return true; }
        moderation_.audit(me.name, "kick", target->name, reason);
        disconnectWithReason(*target->onlineCharId, "You were kicked by " + me.name + ": " + reason);
        say("Kicked " + target->name + ".");
    } else if (cmd == "mute") {
        if (!need(access::PermissionFlag::KICK_MUTE)) return true;
        auto target = resolve(1);
        if (!target.has_value()) return true;
        const auto dur = (parts.size() >= 3) ? ModerationService::parseDuration(parts[2]) : std::nullopt;
        if (!dur.has_value()) { say("Usage: " + CoordinatorConstants::moderationUsage().at("mute")); return true; }
        if (!allowed(*target)) return true;
        std::string reason = joinTail(parts, 3);
        if (trim(reason).empty()) reason = "no reason given";
        const auto s = moderation_.sanction(SanctionKind::MUTE, target->accountId, target->name, reason, me.name, *dur);
        const auto desc = ModerationService::describeDuration(s.untilMillis, now);
        if (target->onlineCharId.has_value()) {
            if (auto tsit = sessionByCharacterId_.find(*target->onlineCharId); tsit != sessionByCharacterId_.end() && tsit->second) {
                sendSystemMessage(tsit->second, "You have been muted (" + desc + "): " + s.reason);
            }
        }
        say("Muted " + target->name + " (" + desc + ").");
    } else if (cmd == "unmute") {
        if (!need(access::PermissionFlag::KICK_MUTE)) return true;
        auto target = resolve(1);
        if (!target.has_value()) return true;
        const bool lifted = moderation_.lift(SanctionKind::MUTE, target->accountId, target->name, me.name);
        if (lifted && target->onlineCharId.has_value()) {
            if (auto tsit = sessionByCharacterId_.find(*target->onlineCharId); tsit != sessionByCharacterId_.end() && tsit->second) {
                sendSystemMessage(tsit->second, "You can chat again.");
            }
        }
        say(lifted ? ("Unmuted " + target->name + ".") : (target->name + " is not muted."));
    } else if (cmd == "mutes" || cmd == "bans") {
        const SanctionKind kind = (cmd == "mutes") ? SanctionKind::MUTE : SanctionKind::BAN;
        if (!need(kind == SanctionKind::MUTE ? access::PermissionFlag::KICK_MUTE : access::PermissionFlag::BAN_PLAYER)) return true;
        const auto list = moderation_.activeList(kind);
        if (list.empty()) say("No active " + cmd + ".");
        for (size_t i = 0; i < std::min<size_t>(10, list.size()); ++i) {
            const auto& s = list[i];
            say(s.accountName + ": " + ModerationService::describeDuration(s.untilMillis, now) + ", by " + s.byName + ": " + s.reason);
        }
        if (list.size() > 10) say("... and " + std::to_string(list.size() - 10) + " more.");
    } else if (cmd == "ban") {
        if (!need(access::PermissionFlag::BAN_PLAYER)) return true;
        auto target = resolve(1);
        if (!target.has_value() || !allowed(*target)) return true;
        const auto parsed = (parts.size() >= 3) ? ModerationService::parseDuration(parts[2]) : std::nullopt;
        const int64_t dur = parsed.value_or(0);
        std::string reason = joinTail(parts, parsed.has_value() ? 3 : 2);
        if (trim(reason).empty()) reason = "no reason given";
        const auto s = moderation_.sanction(SanctionKind::BAN, target->accountId, target->name, reason, me.name, dur);
        const auto desc = ModerationService::describeDuration(s.untilMillis, now);
        if (target->onlineCharId.has_value()) {
            disconnectWithReason(*target->onlineCharId, "You were banned by " + me.name + " (" + desc + "): " + s.reason);
        }
        say("Banned " + target->name + " (" + desc + ").");
    } else if (cmd == "unban") {
        if (!need(access::PermissionFlag::BAN_PLAYER)) return true;
        auto target = resolve(1);
        if (!target.has_value()) return true;
        say(moderation_.lift(SanctionKind::BAN, target->accountId, target->name, me.name)
            ? ("Lifted the ban on " + target->name + ".")
            : (target->name + " is not banned."));
    }
    return true;
}

bool MorganaWorldCoordinator::handlePluginCommand(ClientSession* session, const std::string& charId, const std::string& line) {
    std::string cleaned = trim(line);
    if (!cleaned.empty() && cleaned.front() == '/') cleaned.erase(0, 1);
    const auto parts = splitWs(cleaned);
    if (parts.empty()) return false;
    const std::string cmd = toLower(parts[0]);
    if (cmd != "plugins" && cmd != "plugin") return false;
    auto pit = sim_->players.find(charId);
    if (pit == sim_->players.end()) return true;
    if (!access::hasPermission(pit->second.accessLevel, access::PermissionFlag::SERVER_MAINTENANCE)) {
        sendSystemMessage(session, "You do not have permission to manage plugins.");
        return true;
    }
    if (!luaPlugins_.has_value()) {
        sendSystemMessage(session, "This server does not load plugins.");
        return true;
    }
    if (luaPlugins_->ordered.empty() && luaPlugins_->errors.empty()) {
        sendSystemMessage(session, "No plugins installed.");
        return true;
    }
    for (const auto& p : luaPlugins_->ordered) {
        sendSystemMessage(session, p.manifest.id + " " + p.manifest.version + ": enabled (lua)");
    }
    for (const auto& e : luaPlugins_->errors) {
        sendSystemMessage(session, e.pluginId + ": failed (" + e.reason + ")");
    }
    return true;
}

} // namespace morgana::server
