#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/explore/Exploration.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace morgana::domain::entity {

struct WorldObject {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.WorldObject"; }

    std::string id;
    std::string kind;
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    std::optional<std::string> ownerCharacterId = std::nullopt;
    std::optional<std::string> ownerGuildId = std::nullopt;
    int hp = 0;
    int64_t createdAtTick = 0;
    std::map<std::string, std::string> data;

    bool operator==(const WorldObject&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &WorldObject::id),
            schema::field("kind", &WorldObject::kind),
            schema::field("mapId", &WorldObject::mapId),
            schema::field("tileX", &WorldObject::tileX),
            schema::field("tileY", &WorldObject::tileY),
            schema::field("ownerCharacterId", &WorldObject::ownerCharacterId),
            schema::field("ownerGuildId", &WorldObject::ownerGuildId),
            schema::field("hp", &WorldObject::hp),
            schema::field("createdAtTick", &WorldObject::createdAtTick),
            schema::field("data", &WorldObject::data)
        );
    }
};

enum class HomeAccessPolicy { OWNER_ONLY, FRIENDS, PUBLIC };

struct HomeObjectRecord {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.HomeObjectRecord"; }

    std::string kind;
    int tileX = 0;
    int tileY = 0;
    std::map<std::string, std::string> data;

    bool operator==(const HomeObjectRecord&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("kind", &HomeObjectRecord::kind),
            schema::field("tileX", &HomeObjectRecord::tileX),
            schema::field("tileY", &HomeObjectRecord::tileY),
            schema::field("data", &HomeObjectRecord::data)
        );
    }
};

struct OwnedHome {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.OwnedHome"; }

    std::string ownerId;
    int tier = 1;
    HomeAccessPolicy access = HomeAccessPolicy::FRIENDS;
    std::set<std::string> invitedIds;
    std::vector<HomeObjectRecord> objects;

    bool operator==(const OwnedHome&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("ownerId", &OwnedHome::ownerId),
            schema::field("tier", &OwnedHome::tier),
            schema::field("access", &OwnedHome::access),
            schema::field("invitedIds", &OwnedHome::invitedIds),
            schema::field("objects", &OwnedHome::objects)
        );
    }
};

struct BankWithdrawal {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.BankWithdrawal"; }

    int64_t day = 0;
    int count = 0;

    bool operator==(const BankWithdrawal&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("day", &BankWithdrawal::day),
            schema::field("count", &BankWithdrawal::count)
        );
    }
};

struct GuildDocument {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.GuildDocument"; }

    std::string id;
    std::string name;
    std::string tag;
    std::string founderCharacterId;
    // Insertion-ordered so GuildRules::leave chooses the longest-standing member matching Kotlin LinkedHashMap.
    schema::OrderedStringMap<std::string> memberRanks;
    std::string motd = "Welcome to the guild!";
    bool holdsGuildArea = false;
    item::Inventory bank = item::Inventory(item::Inventory::kDefaultBankSlots);
    std::string bankWithdrawRank;
    std::vector<std::string> bankLog;
    int bankLevel = 0;
    std::map<std::string, BankWithdrawal> bankWithdrawn;
    int warWins = 0;
    int64_t contributionPoints = 0;
    std::map<std::string, int64_t> memberContributions;
    std::map<std::string, std::string> contributorNames;
    int schemaVersion = 1;

    bool operator==(const GuildDocument&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &GuildDocument::id),
            schema::field("name", &GuildDocument::name),
            schema::field("tag", &GuildDocument::tag),
            schema::field("founderCharacterId", &GuildDocument::founderCharacterId),
            schema::field("memberRanks", &GuildDocument::memberRanks),
            schema::field("motd", &GuildDocument::motd),
            schema::field("holdsGuildArea", &GuildDocument::holdsGuildArea),
            schema::field("bank", &GuildDocument::bank),
            schema::field("bankWithdrawRank", &GuildDocument::bankWithdrawRank),
            schema::field("bankLog", &GuildDocument::bankLog),
            schema::field("bankLevel", &GuildDocument::bankLevel),
            schema::field("bankWithdrawn", &GuildDocument::bankWithdrawn),
            schema::field("warWins", &GuildDocument::warWins),
            schema::field("contributionPoints", &GuildDocument::contributionPoints),
            schema::field("memberContributions", &GuildDocument::memberContributions),
            schema::field("contributorNames", &GuildDocument::contributorNames),
            schema::field("schemaVersion", &GuildDocument::schemaVersion)
        );
    }
};

struct TradeSessionState {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.TradeSessionState"; }

    std::string sessionId;
    std::string initiatorId;
    std::string partnerId;
    std::vector<item::ItemStack> initiatorOffer;
    std::vector<item::ItemStack> partnerOffer;
    bool initiatorLocked = false;
    bool partnerLocked = false;
    bool initiatorConfirmed = false;
    bool partnerConfirmed = false;

    bool operator==(const TradeSessionState&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("sessionId", &TradeSessionState::sessionId),
            schema::field("initiatorId", &TradeSessionState::initiatorId),
            schema::field("partnerId", &TradeSessionState::partnerId),
            schema::field("initiatorOffer", &TradeSessionState::initiatorOffer),
            schema::field("partnerOffer", &TradeSessionState::partnerOffer),
            schema::field("initiatorLocked", &TradeSessionState::initiatorLocked),
            schema::field("partnerLocked", &TradeSessionState::partnerLocked),
            schema::field("initiatorConfirmed", &TradeSessionState::initiatorConfirmed),
            schema::field("partnerConfirmed", &TradeSessionState::partnerConfirmed)
        );
    }
};

struct ExplorationDocument {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.ExplorationDocument"; }

    std::string id;
    std::map<int, explore::ExploredMap> maps;
    int schemaVersion = 1;

    bool operator==(const ExplorationDocument&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &ExplorationDocument::id),
            schema::field("maps", &ExplorationDocument::maps),
            schema::field("schemaVersion", &ExplorationDocument::schemaVersion)
        );
    }
};

struct MailMessageDocument {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.MailMessageDocument"; }

    std::string id;
    std::string senderName;
    std::string recipientCharacterId;
    std::string subject;
    std::string body;
    std::optional<item::ItemStack> attachedItem = std::nullopt;
    bool read = false;
    bool claimed = false;
    int64_t sentAtTick = 0;
    int schemaVersion = 1;

    bool operator==(const MailMessageDocument&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &MailMessageDocument::id),
            schema::field("senderName", &MailMessageDocument::senderName),
            schema::field("recipientCharacterId", &MailMessageDocument::recipientCharacterId),
            schema::field("subject", &MailMessageDocument::subject),
            schema::field("body", &MailMessageDocument::body),
            schema::field("attachedItem", &MailMessageDocument::attachedItem),
            schema::field("read", &MailMessageDocument::read),
            schema::field("claimed", &MailMessageDocument::claimed),
            schema::field("sentAtTick", &MailMessageDocument::sentAtTick),
            schema::field("schemaVersion", &MailMessageDocument::schemaVersion)
        );
    }
};

struct MarketListingDocument {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.MarketListingDocument"; }

    std::string id;
    std::string sellerCharacterId;
    std::string sellerName;
    item::ItemStack item;
    int priceCurrencyAmount = 0;
    int64_t createdAtTick = 0;
    int schemaVersion = 1;

    bool operator==(const MarketListingDocument&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &MarketListingDocument::id),
            schema::field("sellerCharacterId", &MarketListingDocument::sellerCharacterId),
            schema::field("sellerName", &MarketListingDocument::sellerName),
            schema::field("item", &MarketListingDocument::item),
            schema::field("priceCurrencyAmount", &MarketListingDocument::priceCurrencyAmount),
            schema::field("createdAtTick", &MarketListingDocument::createdAtTick),
            schema::field("schemaVersion", &MarketListingDocument::schemaVersion)
        );
    }
};

} // namespace morgana::domain::entity

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::entity::HomeAccessPolicy> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.entity.HomeAccessPolicy"; }
    struct Entry {
        const char* name;
        morgana::domain::entity::HomeAccessPolicy value;
    };
    static constexpr std::array<Entry, 3> entries() noexcept {
        using H = morgana::domain::entity::HomeAccessPolicy;
        return {{{"OWNER_ONLY", H::OWNER_ONLY}, {"FRIENDS", H::FRIENDS}, {"PUBLIC", H::PUBLIC}}};
    }
};

} // namespace morgana::domain::schema
