#include "morgana/server/MorganaWorldCoordinator.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"
#include "morgana/domain/validation/ContentValidation.hpp"
#include "morgana/persistence/ServerConfig.hpp"
#include "morgana/protocol/Base64Codec.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"
#include "morgana/server/GameAssets.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>
#include <variant>

namespace morgana::server {

namespace {

using namespace morgana::domain;
using namespace morgana::protocol;
namespace fs = std::filesystem;

std::string trim(std::string_view s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return std::string(s.substr(a, b - a));
}

std::string toLower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string toUpper(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

bool endsWith(std::string_view s, std::string_view suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::optional<int> parseIntStrict(std::string_view s) {
    if (s.empty()) return std::nullopt;
    int v = 0;
    const auto* begin = s.data();
    const auto* end = s.data() + s.size();
    auto [ptr, ec] = std::from_chars(begin, end, v);
    if (ec != std::errc{} || ptr != end) return std::nullopt;
    return v;
}

std::string readTextFile(const fs::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

std::vector<uint8_t> readBinaryFile(const fs::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs) return {};
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(ifs), std::istreambuf_iterator<char>());
}

void writeBinaryFile(const fs::path& p, const std::vector<uint8_t>& bytes) {
    if (p.has_parent_path()) fs::create_directories(p.parent_path());
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    ofs.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

void writeTextFile(const fs::path& p, std::string_view text) {
    if (p.has_parent_path()) fs::create_directories(p.parent_path());
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    ofs.write(text.data(), static_cast<std::streamsize>(text.size()));
}

std::string joinStrings(const std::vector<std::string>& vals, std::string_view sep) {
    std::string out;
    for (size_t i = 0; i < vals.size(); ++i) {
        if (i > 0) out += sep;
        out += vals[i];
    }
    return out;
}

std::string assetKindName(realms::AssetKind k) {
    switch (k) {
        case realms::AssetKind::TILESET: return "TILESET";
        case realms::AssetKind::SPRITE: return "SPRITE";
        case realms::AssetKind::PAPERDOLL: return "PAPERDOLL";
        case realms::AssetKind::SOUND: return "SOUND";
        case realms::AssetKind::MUSIC: return "MUSIC";
        case realms::AssetKind::FONT: return "FONT";
        case realms::AssetKind::MISC: return "MISC";
        case realms::AssetKind::ICON: return "ICON";
        case realms::AssetKind::PROJECTILE: return "PROJECTILE";
        case realms::AssetKind::ANIMATION: return "ANIMATION";
    }
    return "MISC";
}

std::string formatKnownCollections() {
    std::vector<std::string> names;
    for (const auto& e : schema::EnumTraits<validation::ContentCollection>::entries()) {
        names.emplace_back(validation::contentCollectionDirectory(e.value));
    }
    return joinStrings(names, ", ");
}

std::string formatDocErrors(const std::vector<validation::ContentIssue>& errs) {
    std::string out;
    const size_t cap = std::min<size_t>(5, errs.size());
    for (size_t i = 0; i < cap; ++i) {
        if (i > 0) out += "; ";
        out += errs[i].pointer + " [" + errs[i].code + "] " + errs[i].message;
    }
    return out;
}

} // namespace

std::vector<admin::AdminContentEntry> MorganaWorldCoordinator::adminContentList(
    const std::optional<std::string>& collection
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    std::vector<validation::ContentCollection> wanted;
    if (!collection.has_value()) {
        for (const auto& e : schema::EnumTraits<validation::ContentCollection>::entries()) {
            wanted.push_back(e.value);
        }
    } else if (auto c = collectionNamed(collection); c.has_value()) {
        wanted.push_back(*c);
    }

    std::vector<admin::AdminContentEntry> out;
    std::error_code ec;
    for (auto col : wanted) {
        const std::string dirName = validation::contentCollectionDirectory(col);
        const std::string prefix = std::string(validation::contentCollectionPrefix(col)) + "_";
        const fs::path dir = dataStore_.contentDir() / dirName;
        if (!fs::is_directory(dir, ec)) continue;
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            const std::string fname = entry.path().filename().string();
            if (fname.size() > prefix.size() + 5 &&
                fname.compare(0, prefix.size(), prefix) == 0 &&
                endsWith(fname, ".json")) {
                const std::string numPart = fname.substr(prefix.size(), fname.size() - prefix.size() - 5);
                if (auto id = parseIntStrict(numPart); id.has_value()) {
                    out.push_back(admin::AdminContentEntry{dirName, *id, dirName + "/" + fname});
                }
            }
        }
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
        if (a.collection != b.collection) return a.collection < b.collection;
        return a.id < b.id;
    });
    return out;
}

std::optional<std::string> MorganaWorldCoordinator::adminContentGet(const std::string& collection, int id) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    const auto col = collectionNamed(collection);
    if (!col.has_value()) return std::nullopt;
    const auto file = contentFile(*col, id);
    std::error_code ec;
    if (!fs::is_regular_file(file, ec)) return std::nullopt;
    return readTextFile(file);
}

admin::AdminResult MorganaWorldCoordinator::adminContentPut(
    const std::string& collection,
    int id,
    const std::string& jsonText,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    const auto col = collectionNamed(collection);
    if (!col.has_value()) {
        return admin::AdminResult{false, "Unknown collection '" + collection + "'. Known: " + formatKnownCollections() + "."};
    }
    nlohmann::json parsed;
    try {
        parsed = nlohmann::json::parse(jsonText);
    } catch (const std::exception& e) {
        return admin::AdminResult{false, std::string("Not valid JSON: ") + std::string(e.what()).substr(0, 120)};
    }
    if (!parsed.is_object()) {
        return admin::AdminResult{false, "A document must be a JSON object."};
    }
    if (parsed.contains("id") && !parsed["id"].is_null()) {
        std::optional<int> declaredId;
        if (parsed["id"].is_number_integer()) declaredId = parsed["id"].get<int>();
        else if (parsed["id"].is_string()) declaredId = parseIntStrict(parsed["id"].get<std::string>());
        if (declaredId.has_value() && *declaredId != id) {
            return admin::AdminResult{false, "The document's id (" + std::to_string(*declaredId) +
                ") does not match the address (" + std::to_string(id) + ")."};
        }
    }

    const std::string dirName = validation::contentCollectionDirectory(*col);
    const std::string stem = validation::contentCollectionFileStem(*col, id);
    const auto file = contentFile(*col, id);
    std::error_code ec;
    std::optional<std::vector<uint8_t>> previous;
    if (fs::is_regular_file(file, ec)) previous = readBinaryFile(file);
    writeTextFile(file, jsonText);

    const auto result = reloadContent();
    const auto errs = result.report.forDocument(*col, id).errors();
    if (!result.applied || !errs.empty()) {
        if (previous.has_value()) writeBinaryFile(file, *previous);
        else fs::remove(file, ec);
        reloadContent();
        std::string why = formatDocErrors(errs);
        if (trim(why).empty()) why = result.summary;
        moderation_.audit(actor, "content_put_rejected", dirName + "/" + std::to_string(id), why.substr(0, std::min<size_t>(200, why.size())));
        return admin::AdminResult{false, "Rejected, nothing changed: " + why};
    }
    moderation_.audit(actor, "content_put", dirName + "/" + std::to_string(id), result.summary.substr(0, std::min<size_t>(200, result.summary.size())));
    return admin::AdminResult{true, "Saved " + dirName + "/" + stem + ".json. " + result.summary};
}

admin::AdminResult MorganaWorldCoordinator::adminContentDelete(
    const std::string& collection,
    int id,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    const auto col = collectionNamed(collection);
    if (!col.has_value()) {
        return admin::AdminResult{false, "Unknown collection '" + collection + "'. Known: " + formatKnownCollections() + "."};
    }
    const std::string dirName = validation::contentCollectionDirectory(*col);
    const std::string stem = validation::contentCollectionFileStem(*col, id);
    const auto file = contentFile(*col, id);
    std::error_code ec;
    if (!fs::is_regular_file(file, ec)) {
        return admin::AdminResult{false, "No such document " + dirName + "/" + std::to_string(id) + "."};
    }
    const auto previous = readBinaryFile(file);
    fs::remove(file, ec);
    const auto result = reloadContent();
    const auto errs = result.report.errors();
    if (!result.applied || !errs.empty()) {
        writeBinaryFile(file, previous);
        reloadContent();
        std::string why = formatDocErrors(errs);
        if (trim(why).empty()) why = result.summary;
        moderation_.audit(actor, "content_delete_rejected", dirName + "/" + std::to_string(id), why.substr(0, std::min<size_t>(200, why.size())));
        return admin::AdminResult{false, "Cannot delete (referenced or invalid after removal): " + why};
    }
    moderation_.audit(actor, "content_delete", dirName + "/" + std::to_string(id), result.summary.substr(0, std::min<size_t>(200, result.summary.size())));
    return admin::AdminResult{true, "Deleted " + dirName + "/" + stem + ".json. " + result.summary};
}

admin::AdminModulesResponse MorganaWorldCoordinator::adminModulesGet() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    admin::AdminModulesResponse resp;
    for (const auto& info : sim::allOptionalModules()) {
        admin::AdminModuleDescriptor d;
        d.id = std::string(info.configKey);
        d.displayName = std::string(info.displayName);
        d.description = std::string(info.description);
        d.enabled = sim_->modules.isEnabled(info.module);
        d.builtIn = true;
        for (auto t : info.tags) d.tags.emplace_back(t);
        for (auto r : info.requiresKeys) d.requiresKeys.emplace_back(r);
        resp.modules.push_back(std::move(d));
    }
    for (const auto& [k, v] : sim::SystemTags::titles()) {
        resp.genreTitles[std::string(k)] = std::string(v);
    }
    return resp;
}

admin::AdminResult MorganaWorldCoordinator::adminModulesPut(
    const std::vector<std::string>& disabled,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    std::vector<std::string> unknown;
    for (const auto& k : disabled) {
        if (!sim::optionalModuleFromConfigKey(k).has_value()) unknown.push_back(k);
    }
    if (!unknown.empty()) {
        return admin::AdminResult{false, "Unknown module(s): " + joinStrings(unknown, ", ") + "."};
    }
    std::set<std::string> disabledSet(disabled.begin(), disabled.end());
    persistence::ServerConfig current;
    try { current = persistence::ServerConfig::load(dataStore_.rootDir()); } catch (...) {}
    std::map<std::string, bool> updatedModules;
    for (const auto& [k, v] : current.modules) {
        if (!sim::optionalModuleFromConfigKey(k).has_value()) updatedModules[k] = v;
    }
    for (const auto& info : sim::allOptionalModules()) {
        updatedModules[std::string(info.configKey)] = !disabledSet.contains(std::string(info.configKey));
    }
    current.modules = std::move(updatedModules);
    persistence::ServerConfig::save(dataStore_.rootDir(), current);
    sim_->modules = current.moduleFlags();
    if (recorder_) recorder_->markGap("optional systems changed");

    std::string summary;
    if (disabledSet.empty()) {
        summary = "all on.";
    } else {
        std::vector<std::string> sorted(disabledSet.begin(), disabledSet.end());
        summary = "off: " + joinStrings(sorted, ", ") + ".";
    }
    moderation_.audit(actor, "modules_set", "server.json", summary.substr(0, std::min<size_t>(200, summary.size())));
    return admin::AdminResult{true, std::string("Systems saved to ") + persistence::ServerConfig::kFileName + ": " + summary};
}

admin::AdminAssetListResponse MorganaWorldCoordinator::adminAssetsList() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    admin::AdminAssetListResponse resp;
    for (const auto& [_, entry] : gameAssets_->manifest.assets) {
        resp.assets.push_back(admin::AdminAssetEntry{
            entry.path, assetKindName(entry.kind), entry.sizeBytes, entry.sha256
        });
    }
    std::sort(resp.assets.begin(), resp.assets.end(), [](const auto& a, const auto& b) {
        return a.path < b.path;
    });
    resp.errors = gameAssets_->errors;
    return resp;
}

std::optional<admin::AdminBinaryResponse> MorganaWorldCoordinator::adminAssetFile(const std::string& path) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    const auto file = gameAssets_->fileFor(path);
    std::error_code ec;
    if (!file.has_value() || !fs::is_regular_file(*file, ec)) return std::nullopt;
    const std::string lower = toLower(path);
    std::string contentType = "application/octet-stream";
    if (endsWith(lower, ".png")) contentType = "image/png";
    else if (endsWith(lower, ".ogg")) contentType = "audio/ogg";
    else if (endsWith(lower, ".wav")) contentType = "audio/wav";
    else if (endsWith(lower, ".json")) contentType = "application/json; charset=utf-8";
    return admin::AdminBinaryResponse{std::move(contentType), readBinaryFile(*file)};
}

admin::AdminResult MorganaWorldCoordinator::adminAssetUploadPng(
    const std::string& kind,
    int assetId,
    const std::string& pngBase64,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (assetId <= 0) return admin::AdminResult{false, "assetId must be positive."};
    const std::string up = toUpper(kind);
    realms::AssetKind assetKind;
    if (up == "TILESET" || up == "TILESETS") assetKind = realms::AssetKind::TILESET;
    else if (up == "SPRITE" || up == "SPRITES") assetKind = realms::AssetKind::SPRITE;
    else if (up == "ICON" || up == "ICONS") assetKind = realms::AssetKind::ICON;
    else if (up == "PAPERDOLL" || up == "PAPERDOLLS") assetKind = realms::AssetKind::PAPERDOLL;
    else if (up == "PROJECTILE" || up == "PROJECTILES") assetKind = realms::AssetKind::PROJECTILE;
    else if (up == "ANIMATION" || up == "ANIMATIONS") assetKind = realms::AssetKind::ANIMATION;
    else return admin::AdminResult{false, "Unsupported asset kind '" + kind + "'."};

    const auto bytes = Base64Codec::decodeOrNull(pngBase64);
    if (!bytes.has_value()) {
        return admin::AdminResult{false, "Art import rejected: invalid PNG payload encoding."};
    }

    const auto outcome = GameAssets::importPng(
        dataStore_.gameDir(),
        sim_->game.definition().id,
        assetKind,
        std::to_string(assetId),
        *bytes,
        sim_->game.definition().sprites,
        sim_->game.definition().tileArtSize
    );
    if (const auto* rej = std::get_if<GameAssets::ImportRejected>(&outcome)) {
        return admin::AdminResult{false, "Art import rejected: " + rej->reason};
    }
    const auto& acc = std::get<GameAssets::ImportAccepted>(outcome);
    gameAssets_ = acc.updated;
    if (recorder_) recorder_->markGap("live Art import " + acc.entry.path);
    for (const auto& [_, target] : sessionByCharacterId_) {
        if (!target) continue;
        auto cit = clientCapabilitiesBySession_.find(target->sessionId());
        const bool artV2 = (cit != clientCapabilitiesBySession_.end() &&
                            cit->second.contains(std::string(ProtocolCapabilities::kArtV2)));
        if (artV2 || acc.entry.kind == realms::AssetKind::TILESET || acc.entry.kind == realms::AssetKind::SPRITE) {
            target->send(server_pkt::GameArtUpdated{acc.entry, acc.updated->manifestFor(artV2), pngBase64});
        }
    }
    moderation_.audit(actor, "asset_upload", acc.entry.path, std::to_string(bytes->size()) + " bytes");
    return admin::AdminResult{true, "Uploaded assets/" + acc.entry.path + "."};
}

} // namespace morgana::server
