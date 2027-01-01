#pragma once

#include "morgana/domain/SchemaReflect.hpp"

#include <array>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace morgana::domain::chat {

enum class ChatStyle {
    NORMAL,
    ACTION,
    OOC,
    SHOUT,
    QUIET,
    NARRATION,
};

struct RolePlayChatSettings {
    static constexpr int kMaxRadius = 64;
    static constexpr int kDefaultQuietRadius = 2;

    int sayRadius = 0;
    int quietRadius = kDefaultQuietRadius;
    bool shoutReachesNeighbors = true;

    RolePlayChatSettings() = default;
    RolePlayChatSettings(int sayRadius, int quietRadius, bool shoutReachesNeighbors = true);
};

struct RolePlayLine {
    ChatStyle style = ChatStyle::NORMAL;
    std::string text;
    std::string command;

    bool operator==(const RolePlayLine&) const = default;
};

struct Listener {
    std::string id;
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
};

// Pure deterministic rules for role-play chat matching RolePlayChat.kt.
struct RolePlayChat {
    static constexpr const char* kNarratorName = "Narrator";

    using NeighborsFn = std::function<std::set<int>(int mapId)>;

    static const std::vector<std::string_view>& commands();
    static std::string_view usage(ChatStyle style) noexcept;
    static std::optional<RolePlayLine> parseCommand(std::string_view line);
    static RolePlayLine parseText(std::string_view text, bool emoteChannel);
    static int radiusFor(ChatStyle style, const RolePlayChatSettings& settings) noexcept;

    static std::vector<std::string> recipients(
        const Listener& speaker,
        const std::vector<Listener>& everyone,
        ChatStyle style,
        const RolePlayChatSettings& settings,
        const NeighborsFn& neighborsOf = [](int) { return std::set<int>{}; });

    static std::pair<std::string, std::string> plainFallback(ChatStyle style,
                                                             std::string_view senderName,
                                                             std::string_view text);
};

} // namespace morgana::domain::chat

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::chat::ChatStyle> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.chat.ChatStyle"; }
    struct Entry {
        const char* name;
        morgana::domain::chat::ChatStyle value;
    };
    static constexpr std::array<Entry, 6> entries() noexcept {
        using C = morgana::domain::chat::ChatStyle;
        return {{
            {"NORMAL", C::NORMAL}, {"ACTION", C::ACTION}, {"OOC", C::OOC},
            {"SHOUT", C::SHOUT}, {"QUIET", C::QUIET}, {"NARRATION", C::NARRATION},
        }};
    }
};

} // namespace morgana::domain::schema
