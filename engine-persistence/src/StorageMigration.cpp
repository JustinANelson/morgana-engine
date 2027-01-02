#include "morgana/persistence/StorageMigration.hpp"
#include "morgana/persistence/MorganaRepositories.hpp"

#include <vector>

namespace morgana::persistence {

namespace {

template <typename T>
int copyAndVerify(
    const std::string& name,
    const DocumentCollection<std::string, T>& from,
    DocumentCollection<std::string, T>& to
) {
    const auto docs = from.findAll();
    for (const auto& doc : docs) to.save(doc.id, doc);
    const auto copied = to.findAll();
    if (copied.size() != docs.size()) {
        throw StorageMigrationException("Verification failed for " + name + ": copied " +
                                        std::to_string(copied.size()) + " of " + std::to_string(docs.size()) + " documents.");
    }
    std::map<std::string, const T*> byId;
    for (const auto& c : copied) byId[c.id] = &c;
    for (const auto& doc : docs) {
        auto it = byId.find(doc.id);
        if (it == byId.end() || !(*it->second == doc)) {
            throw StorageMigrationException("Verification failed for " + name + ": document " + doc.id + " differs after copy.");
        }
    }
    return static_cast<int>(docs.size());
}

template <typename T>
void removeCopied(const DocumentCollection<std::string, T>& from, DocumentCollection<std::string, T>& to) {
    try {
        for (const auto& doc : from.findAll()) to.deleteById(doc.id);
    } catch (...) {}
}

} // namespace

StorageMigrationReport StorageMigration::migrate(const std::filesystem::path& dataDir, PlayerDataBackend target) {
    const ServerConfig config = ServerConfig::load(dataDir);
    const PlayerDataBackend source = config.playerDataBackend();
    if (source == target) {
        throw StorageMigrationException(std::string("Player data already uses ") +
                                        std::string(playerDataBackendKey(target)) + "; nothing to do.");
    }

    std::map<std::string, int> counts;
    {
        MorganaDataStore src(dataDir, source);
        MorganaDataStore dst(dataDir, target);

        std::vector<std::string> existing;
        if (dst.accounts.documents().count() > 0) existing.push_back("accounts");
        if (dst.characters.documents().count() > 0) existing.push_back("characters");
        if (dst.social.guilds->count() > 0) existing.push_back("guilds");
        if (dst.social.mail->count() > 0) existing.push_back("mail");
        if (dst.social.marketListings->count() > 0) existing.push_back("market");
        if (dst.social.exploration->count() > 0) existing.push_back("exploration");
        if (!existing.empty()) {
            std::string list;
            for (size_t i = 0; i < existing.size(); ++i) { if (i) list += ", "; list += existing[i]; }
            throw StorageMigrationException("The " + std::string(playerDataBackendKey(target)) +
                                            " target already contains " + list + "; remove it first so data is not mixed.");
        }

        try {
            dst.inTransaction([&]() {
                counts["accounts"] = copyAndVerify("accounts", src.accounts.documents(), dst.accounts.documents());
                counts["characters"] = copyAndVerify("characters", src.characters.documents(), dst.characters.documents());
                counts["guilds"] = copyAndVerify("guilds", *src.social.guilds, *dst.social.guilds);
                counts["mail"] = copyAndVerify("mail", *src.social.mail, *dst.social.mail);
                counts["market"] = copyAndVerify("market", *src.social.marketListings, *dst.social.marketListings);
                counts["exploration"] = copyAndVerify("exploration", *src.social.exploration, *dst.social.exploration);
            });
        } catch (...) {
            removeCopied(src.accounts.documents(), dst.accounts.documents());
            removeCopied(src.characters.documents(), dst.characters.documents());
            removeCopied(*src.social.guilds, *dst.social.guilds);
            removeCopied(*src.social.mail, *dst.social.mail);
            removeCopied(*src.social.marketListings, *dst.social.marketListings);
            removeCopied(*src.social.exploration, *dst.social.exploration);
            throw;
        }
    }

    ServerConfig::save(dataDir, config.withPlayerData(target));
    return StorageMigrationReport{source, target, std::move(counts)};
}

} // namespace morgana::persistence
