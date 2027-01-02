#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/protocol/ServerIdentity.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::protocol::realms {

enum class AssetKind {
    TILESET,
    SPRITE,
    PAPERDOLL,
    SOUND,
    MUSIC,
    FONT,
    MISC,
    ICON,
    PROJECTILE,
    ANIMATION,
};

struct AssetManifestEntry {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.realms.AssetManifestEntry"; }
    std::string path;
    std::string sha256;
    int64_t sizeBytes = 0;
    AssetKind kind = AssetKind::MISC;
    bool operator==(const AssetManifestEntry&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("path", &AssetManifestEntry::path),
            domain::schema::field("sha256", &AssetManifestEntry::sha256),
            domain::schema::field("sizeBytes", &AssetManifestEntry::sizeBytes),
            domain::schema::field("kind", &AssetManifestEntry::kind)
        );
    }
};

struct AssetManifest {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.realms.AssetManifest"; }
    std::string gameId;
    std::string version = "1.0.0";
    std::map<std::string, AssetManifestEntry> assets;
    int schemaVersion = 1;
    bool operator==(const AssetManifest&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("gameId", &AssetManifest::gameId),
            domain::schema::field("version", &AssetManifest::version),
            domain::schema::field("assets", &AssetManifest::assets),
            domain::schema::field("schemaVersion", &AssetManifest::schemaVersion)
        );
    }
};

struct RealmClassSummary {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.realms.RealmClassSummary"; }
    int id = 0;
    std::string name;
    std::string description;
    int spriteId = 1;
    bool operator==(const RealmClassSummary&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &RealmClassSummary::id),
            domain::schema::field("name", &RealmClassSummary::name),
            domain::schema::field("description", &RealmClassSummary::description),
            domain::schema::field("spriteId", &RealmClassSummary::spriteId)
        );
    }
};

struct RealmSummary {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.realms.RealmSummary"; }
    std::string id;
    std::string name;
    std::string description;
    std::string host;
    int port = tls::InviteCode::kDefaultPort;
    bool tls = false;
    std::optional<std::string> fingerprint = std::nullopt;
    std::string gameTitle = "Morgana ORPG";
    int engineApi = 1;
    int onlinePlayers = 0;
    int maxPlayers = 100;
    std::vector<std::string> tags;
    std::string websiteUrl;
    std::optional<std::string> bannerAssetHash = std::nullopt;
    std::string assetBaseUrl;
    std::string assetManifestUrl;
    std::vector<RealmClassSummary> classes;
    bool operator==(const RealmSummary&) const = default;

    std::string toInviteCode() const {
        return tls::InviteCode{host, port, tls ? fingerprint : std::nullopt}.format();
    }

    static std::optional<RealmSummary> fromInviteCode(
        std::string_view code,
        std::string_view idIn = "",
        std::string_view nameIn = "",
        std::string_view descriptionIn = ""
    ) {
        const auto invite = tls::InviteCode::parse(code);
        if (!invite.has_value()) return std::nullopt;
        RealmSummary r;
        if (!idIn.empty()) {
            r.id = std::string(idIn);
        } else {
            std::string h = invite->host;
            for (char& c : h) if (c == '.') c = '-';
            r.id = "realm-" + h + "-" + std::to_string(invite->port);
        }
        r.name = !nameIn.empty() ? std::string(nameIn) : (invite->host + ":" + std::to_string(invite->port));
        r.description = std::string(descriptionIn);
        r.host = invite->host;
        r.port = invite->port;
        r.tls = invite->fingerprint.has_value();
        r.fingerprint = invite->fingerprint;
        return r;
    }

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &RealmSummary::id),
            domain::schema::field("name", &RealmSummary::name),
            domain::schema::field("description", &RealmSummary::description),
            domain::schema::field("host", &RealmSummary::host),
            domain::schema::field("port", &RealmSummary::port),
            domain::schema::field("tls", &RealmSummary::tls),
            domain::schema::field("fingerprint", &RealmSummary::fingerprint),
            domain::schema::field("gameTitle", &RealmSummary::gameTitle),
            domain::schema::field("engineApi", &RealmSummary::engineApi),
            domain::schema::field("onlinePlayers", &RealmSummary::onlinePlayers),
            domain::schema::field("maxPlayers", &RealmSummary::maxPlayers),
            domain::schema::field("tags", &RealmSummary::tags),
            domain::schema::field("websiteUrl", &RealmSummary::websiteUrl),
            domain::schema::field("bannerAssetHash", &RealmSummary::bannerAssetHash),
            domain::schema::field("assetBaseUrl", &RealmSummary::assetBaseUrl),
            domain::schema::field("assetManifestUrl", &RealmSummary::assetManifestUrl),
            domain::schema::field("classes", &RealmSummary::classes)
        );
    }
};

struct RealmDirectoryDocument {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.realms.RealmDirectoryDocument"; }
    std::vector<RealmSummary> realms;
    std::optional<std::string> featuredRealmId = std::nullopt;
    std::string announcement;
    int schemaVersion = 1;
    bool operator==(const RealmDirectoryDocument&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("realms", &RealmDirectoryDocument::realms),
            domain::schema::field("featuredRealmId", &RealmDirectoryDocument::featuredRealmId),
            domain::schema::field("announcement", &RealmDirectoryDocument::announcement),
            domain::schema::field("schemaVersion", &RealmDirectoryDocument::schemaVersion)
        );
    }
};

} // namespace morgana::protocol::realms

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::protocol::realms::AssetKind> {
    static constexpr const char* defName() noexcept { return "com.morgana.protocol.realms.AssetKind"; }
    struct Entry { const char* name; morgana::protocol::realms::AssetKind value; };
    static constexpr std::array<Entry, 10> entries() noexcept {
        using K = morgana::protocol::realms::AssetKind;
        return {{
            {"TILESET", K::TILESET}, {"SPRITE", K::SPRITE}, {"PAPERDOLL", K::PAPERDOLL},
            {"SOUND", K::SOUND}, {"MUSIC", K::MUSIC}, {"FONT", K::FONT}, {"MISC", K::MISC},
            {"ICON", K::ICON}, {"PROJECTILE", K::PROJECTILE}, {"ANIMATION", K::ANIMATION},
        }};
    }
};

} // namespace morgana::domain::schema
