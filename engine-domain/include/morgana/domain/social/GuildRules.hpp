#pragma once

#include "morgana/domain/entity/WorldDocuments.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::domain::social {

enum class GuildChangeStatus {
    Updated,
    Disbanded,
    Refused,
};

struct GuildChange {
    GuildChangeStatus status = GuildChangeStatus::Refused;
    entity::GuildDocument guild;
    std::string reason;
};

// Pure rules for guilds matching GuildRules.kt.
struct GuildRules {
    static constexpr const char* kFounder = "Founder";
    static constexpr const char* kOfficer = "Officer";
    static constexpr const char* kMember = "Member";

    static constexpr int kMaxMembers = 50;
    static constexpr int kMinName = 2;
    static constexpr int kMaxName = 24;
    static constexpr int kMaxTag = 5;
    static constexpr int kMaxMotd = 200;

    static bool atLeast(std::string_view rank, std::string_view minRank) noexcept;
    static bool canInvite(std::string_view rank) noexcept;
    static bool canSetMotd(std::string_view rank) noexcept;
    static bool canChangeRanks(std::string_view rank) noexcept;
    static bool canKick(std::string_view actorRank, std::string_view targetRank) noexcept;

    static std::optional<std::string> creationProblem(std::string_view name,
                                                      std::string_view tag,
                                                      const std::vector<std::string>& existingNames);

    static entity::GuildDocument create(std::string id,
                                        std::string_view name,
                                        std::string_view tag,
                                        std::string founderId);

    static GuildChange join(const entity::GuildDocument& guild,
                            const std::string& characterId,
                            int maxMembers = kMaxMembers);

    static GuildChange leave(const entity::GuildDocument& guild, const std::string& characterId);

    static GuildChange kick(const entity::GuildDocument& guild,
                            const std::string& actorId,
                            const std::string& targetId);

    static GuildChange setRank(const entity::GuildDocument& guild,
                               const std::string& actorId,
                               const std::string& targetId,
                               bool promote);

    static GuildChange setMotd(const entity::GuildDocument& guild,
                               const std::string& actorId,
                               const std::string& text);
};

} // namespace morgana::domain::social
