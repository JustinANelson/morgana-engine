#include "morgana/domain/chat/RolePlayChat.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <stdexcept>

namespace morgana::domain::chat {

namespace {

std::string trimAscii(std::string_view sv) {
    size_t start = 0;
    while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start])) != 0) ++start;
    size_t end = sv.size();
    while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1])) != 0) --end;
    return std::string(sv.substr(start, end - start));
}

std::string toLowerAscii(std::string_view sv) {
    std::string out(sv);
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

std::string stripOocBrackets(std::string_view text) {
    std::string t = trimAscii(text);
    if (t.size() >= 2 && t[0] == '(' && t[1] == '(') {
        t.erase(0, 2);
    }
    if (t.size() >= 2 && t[t.size() - 2] == ')' && t[t.size() - 1] == ')') {
        t.erase(t.size() - 2);
    }
    return trimAscii(t);
}

const std::map<std::string, ChatStyle>& commandStyleMap() {
    static const std::map<std::string, ChatStyle> kMap = {
        {"describe", ChatStyle::NARRATION},
        {"em", ChatStyle::ACTION},
        {"emote", ChatStyle::ACTION},
        {"me", ChatStyle::ACTION},
        {"mutter", ChatStyle::QUIET},
        {"narrate", ChatStyle::NARRATION},
        {"ooc", ChatStyle::OOC},
        {"quiet", ChatStyle::QUIET},
        {"say", ChatStyle::NORMAL},
        {"shout", ChatStyle::SHOUT},
        {"yell", ChatStyle::SHOUT},
    };
    return kMap;
}

} // namespace

RolePlayChatSettings::RolePlayChatSettings(int sayRadiusIn, int quietRadiusIn, bool shoutReachesNeighborsIn)
    : sayRadius(sayRadiusIn),
      quietRadius(quietRadiusIn),
      shoutReachesNeighbors(shoutReachesNeighborsIn) {
    if (sayRadius < 0 || sayRadius > kMaxRadius) {
        throw std::invalid_argument("sayRadius must be between 0 and " + std::to_string(kMaxRadius));
    }
    if (quietRadius < 1 || quietRadius > kMaxRadius) {
        throw std::invalid_argument("quietRadius must be between 1 and " + std::to_string(kMaxRadius));
    }
}

const std::vector<std::string_view>& RolePlayChat::commands() {
    static const std::vector<std::string_view> kCommands = {
        "me", "em", "emote", "ooc", "say", "shout", "yell", "quiet", "mutter", "narrate", "describe"
    };
    return kCommands;
}

std::string_view RolePlayChat::usage(ChatStyle style) noexcept {
    switch (style) {
        case ChatStyle::ACTION: return "Usage: /me <action>, e.g. /me draws her sword";
        case ChatStyle::OOC: return "Usage: /ooc <message> (or wrap it in double brackets: ((message)))";
        case ChatStyle::NORMAL: return "Usage: /say <message>";
        case ChatStyle::SHOUT: return "Usage: /shout <message>";
        case ChatStyle::QUIET: return "Usage: /quiet <message>";
        case ChatStyle::NARRATION: return "Usage: /narrate <scene description>";
    }
    return "";
}

std::optional<RolePlayLine> RolePlayChat::parseCommand(std::string_view line) {
    const std::string trimmed = trimAscii(line);
    if (trimmed.empty() || trimmed[0] != '/') return std::nullopt;
    const std::string_view body(trimmed.data() + 1, trimmed.size() - 1);
    const size_t spacePos = body.find(' ');
    const std::string_view rawWord = (spacePos == std::string_view::npos) ? body : body.substr(0, spacePos);
    const std::string word = toLowerAscii(rawWord);

    const auto& styles = commandStyleMap();
    auto it = styles.find(word);
    if (it == styles.end()) return std::nullopt;

    const std::string rawText = trimAscii(body.substr(rawWord.size()));
    const ChatStyle style = it->second;
    return RolePlayLine{
        style,
        style == ChatStyle::OOC ? stripOocBrackets(rawText) : rawText,
        word
    };
}

RolePlayLine RolePlayChat::parseText(std::string_view text, bool emoteChannel) {
    const std::string trimmed = trimAscii(text);
    if (trimmed.size() >= 2 && trimmed[0] == '(' && trimmed[1] == '(') {
        return {ChatStyle::OOC, stripOocBrackets(trimmed), ""};
    }
    if (emoteChannel) {
        return {ChatStyle::ACTION, trimmed, ""};
    }
    return {ChatStyle::NORMAL, trimmed, ""};
}

int RolePlayChat::radiusFor(ChatStyle style, const RolePlayChatSettings& settings) noexcept {
    switch (style) {
        case ChatStyle::NORMAL:
        case ChatStyle::ACTION:
            return settings.sayRadius;
        case ChatStyle::QUIET:
            return settings.quietRadius;
        case ChatStyle::OOC:
        case ChatStyle::SHOUT:
        case ChatStyle::NARRATION:
            return 0;
    }
    return 0;
}

std::vector<std::string> RolePlayChat::recipients(const Listener& speaker,
                                                  const std::vector<Listener>& everyone,
                                                  ChatStyle style,
                                                  const RolePlayChatSettings& settings,
                                                  const NeighborsFn& neighborsOf) {
    const int radius = radiusFor(style, settings);
    std::set<int> extraMaps;
    if (style == ChatStyle::SHOUT && settings.shoutReachesNeighbors) {
        for (int m : neighborsOf(speaker.mapId)) {
            if (m > 0 && m != speaker.mapId) {
                extraMaps.insert(m);
            }
        }
    }

    std::vector<std::string> out;
    for (const Listener& other : everyone) {
        bool heard = false;
        if (other.id == speaker.id) {
            heard = true;
        } else if (other.mapId == speaker.mapId) {
            heard = (radius == 0) ||
                    (std::max(std::abs(other.tileX - speaker.tileX),
                              std::abs(other.tileY - speaker.tileY)) <= radius);
        } else {
            heard = extraMaps.contains(other.mapId);
        }
        if (heard) {
            out.push_back(other.id);
        }
    }
    return out;
}

std::pair<std::string, std::string> RolePlayChat::plainFallback(ChatStyle style,
                                                                std::string_view senderName,
                                                                std::string_view text) {
    const std::string sender(senderName);
    const std::string body(text);
    switch (style) {
        case ChatStyle::NORMAL: return {sender, body};
        case ChatStyle::ACTION: return {sender, "* " + sender + " " + body};
        case ChatStyle::OOC: return {sender, "(( " + body + " ))"};
        case ChatStyle::SHOUT: return {sender, "(shouts) " + body};
        case ChatStyle::QUIET: return {sender, "(quietly) " + body};
        case ChatStyle::NARRATION: return {kNarratorName, body};
    }
    return {sender, body};
}

} // namespace morgana::domain::chat
