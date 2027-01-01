#include "morgana/domain/social/GuildRules.hpp"

#include <cctype>

namespace morgana::domain::social {

namespace {

int rankOrder(std::string_view rank) noexcept {
    if (rank == GuildRules::kFounder) return 0;
    if (rank == GuildRules::kOfficer) return 1;
    if (rank == GuildRules::kMember) return 2;
    return 3;
}

std::string trimAscii(std::string_view sv) {
    size_t s = 0;
    while (s < sv.size() && std::isspace(static_cast<unsigned char>(sv[s])) != 0) ++s;
    size_t e = sv.size();
    while (e > s && std::isspace(static_cast<unsigned char>(sv[e - 1])) != 0) --e;
    return std::string(sv.substr(s, e - s));
}

std::string toUpperAscii(std::string_view sv) {
    std::string out(sv);
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

std::string_view rankOf(const entity::GuildDocument& g, std::string_view id) noexcept {
    const std::string* r = g.memberRanks.find(id);
    return r ? std::string_view(*r) : std::string_view{};
}

} // namespace

bool GuildRules::atLeast(std::string_view rank, std::string_view minRank) noexcept {
    return rankOrder(rank) <= rankOrder(minRank);
}

bool GuildRules::canInvite(std::string_view rank) noexcept {
    return rank == kFounder || rank == kOfficer;
}

bool GuildRules::canSetMotd(std::string_view rank) noexcept {
    return canInvite(rank);
}

bool GuildRules::canChangeRanks(std::string_view rank) noexcept {
    return rank == kFounder;
}

bool GuildRules::canKick(std::string_view actorRank, std::string_view targetRank) noexcept {
    if (actorRank == kFounder) return !targetRank.empty() && targetRank != kFounder;
    if (actorRank == kOfficer) return targetRank == kMember;
    return false;
}

std::optional<std::string> GuildRules::creationProblem(std::string_view name,
                                                       std::string_view tag,
                                                       const std::vector<std::string>& existingNames) {
    const std::string cleanName = trimAscii(name);
    const std::string cleanTag = trimAscii(tag);
    if (static_cast<int>(cleanName.size()) < kMinName || static_cast<int>(cleanName.size()) > kMaxName) {
        return "A guild name needs " + std::to_string(kMinName) + " to " + std::to_string(kMaxName) + " characters.";
    }
    if (cleanTag.empty() || static_cast<int>(cleanTag.size()) > kMaxTag) {
        return "A guild tag needs 1 to " + std::to_string(kMaxTag) + " characters.";
    }
    for (const auto& existing : existingNames) {
        if (equalsIgnoreCase(existing, cleanName)) {
            return "A guild with that name already exists.";
        }
    }
    return std::nullopt;
}

entity::GuildDocument GuildRules::create(std::string id,
                                         std::string_view name,
                                         std::string_view tag,
                                         std::string founderId) {
    entity::GuildDocument g;
    g.id = std::move(id);
    g.name = trimAscii(name);
    g.tag = toUpperAscii(trimAscii(tag));
    g.founderCharacterId = founderId;
    g.memberRanks.set(std::move(founderId), kFounder);
    return g;
}

GuildChange GuildRules::join(const entity::GuildDocument& guild,
                             const std::string& characterId,
                             int maxMembers) {
    if (guild.memberRanks.contains(characterId)) {
        return {GuildChangeStatus::Refused, {}, "You are already in that guild."};
    }
    if (static_cast<int>(guild.memberRanks.size()) >= maxMembers) {
        return {GuildChangeStatus::Refused, {}, guild.name + " is full (" + std::to_string(maxMembers) + " members)."};
    }
    auto next = guild;
    next.memberRanks.set(characterId, kMember);
    return {GuildChangeStatus::Updated, std::move(next), ""};
}

GuildChange GuildRules::leave(const entity::GuildDocument& guild, const std::string& characterId) {
    const std::string_view currentRank = rankOf(guild, characterId);
    if (currentRank.empty()) {
        return {GuildChangeStatus::Refused, {}, "You are not in that guild."};
    }
    auto next = guild;
    next.memberRanks.erase(characterId);
    if (next.memberRanks.empty()) {
        return {GuildChangeStatus::Disbanded, {}, ""};
    }
    if (currentRank != kFounder) {
        return {GuildChangeStatus::Updated, std::move(next), ""};
    }
    std::string heir;
    for (const auto& [id, rank] : next.memberRanks.entries) {
        if (rank == kOfficer) { heir = id; break; }
    }
    if (heir.empty()) {
        heir = next.memberRanks.entries.front().first;
    }
    next.founderCharacterId = heir;
    next.memberRanks.set(heir, kFounder);
    return {GuildChangeStatus::Updated, std::move(next), ""};
}

GuildChange GuildRules::kick(const entity::GuildDocument& guild,
                             const std::string& actorId,
                             const std::string& targetId) {
    const std::string_view targetRank = rankOf(guild, targetId);
    if (targetRank.empty()) {
        return {GuildChangeStatus::Refused, {}, "That player is not in your guild."};
    }
    if (!canKick(rankOf(guild, actorId), targetRank)) {
        return {GuildChangeStatus::Refused, {}, "You cannot remove a " + std::string(targetRank) + "."};
    }
    auto next = guild;
    next.memberRanks.erase(targetId);
    return {GuildChangeStatus::Updated, std::move(next), ""};
}

GuildChange GuildRules::setRank(const entity::GuildDocument& guild,
                                const std::string& actorId,
                                const std::string& targetId,
                                bool promote) {
    if (!canChangeRanks(rankOf(guild, actorId))) {
        return {GuildChangeStatus::Refused, {}, "Only the founder can change ranks."};
    }
    const std::string_view current = rankOf(guild, targetId);
    if (current.empty()) {
        return {GuildChangeStatus::Refused, {}, "That player is not in your guild."};
    }
    if (current == kFounder) {
        return {GuildChangeStatus::Refused, {}, "The founder's rank cannot change."};
    }
    std::string nextRank;
    if (promote && current == kMember) nextRank = kOfficer;
    else if (!promote && current == kOfficer) nextRank = kMember;
    else {
        return {GuildChangeStatus::Refused, {},
                std::string("That player is already ") + (promote ? "an officer." : "a plain member.")};
    }
    auto next = guild;
    next.memberRanks.set(targetId, std::move(nextRank));
    return {GuildChangeStatus::Updated, std::move(next), ""};
}

GuildChange GuildRules::setMotd(const entity::GuildDocument& guild,
                                const std::string& actorId,
                                const std::string& text) {
    if (!canSetMotd(rankOf(guild, actorId))) {
        return {GuildChangeStatus::Refused, {}, "Only the founder and officers can change the message of the day."};
    }
    if (static_cast<int>(text.size()) > kMaxMotd) {
        return {GuildChangeStatus::Refused, {}, "The message of the day is too long (max " + std::to_string(kMaxMotd) + " characters)."};
    }
    auto next = guild;
    next.motd = text;
    return {GuildChangeStatus::Updated, std::move(next), ""};
}

} // namespace morgana::domain::social
