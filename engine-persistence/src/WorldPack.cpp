#include "morgana/persistence/WorldPack.hpp"
#include "morgana/persistence/ContentLoader.hpp"

#include <miniz.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>

namespace morgana::persistence {

namespace {

using namespace morgana::domain;
using nlohmann::json;

constexpr std::array<validation::ContentCollection, 15> kAllCollections = {
    validation::ContentCollection::MAPS,
    validation::ContentCollection::CLASSES,
    validation::ContentCollection::ITEMS,
    validation::ContentCollection::NPCS,
    validation::ContentCollection::SPELLS,
    validation::ContentCollection::SHOPS,
    validation::ContentCollection::RESOURCES,
    validation::ContentCollection::RECIPES,
    validation::ContentCollection::QUESTS,
    validation::ContentCollection::EVENTS,
    validation::ContentCollection::COMMON_EVENTS,
    validation::ContentCollection::ANIMATIONS,
    validation::ContentCollection::ACTION_SKILLS,
    validation::ContentCollection::WEAPON_SETS,
    validation::ContentCollection::TILESETS,
};

bool isAllowedPackPath(std::string_view path) {
    if (path.rfind("world/", 0) != 0) return false;
    const size_t slash2 = path.find('/', 6);
    if (slash2 == std::string_view::npos) return false;
    const std::string_view colDir = path.substr(6, slash2 - 6);
    const std::string_view fileName = path.substr(slash2 + 1);
    if (fileName.find('/') != std::string_view::npos || fileName.size() < 6) return false;
    if (fileName.substr(fileName.size() - 5) != ".json") return false;
    bool colOk = false;
    for (auto c : kAllCollections) {
        if (colDir == validation::contentCollectionDirectory(c)) { colOk = true; break; }
    }
    if (!colOk) return false;
    for (char ch : fileName) {
        const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                        (ch >= '0' && ch <= '9') || ch == '.' || ch == '_' || ch == '-';
        if (!ok) return false;
    }
    return true;
}

bool endsWithIgnoreCase(std::string_view s, std::string_view suffix) noexcept {
    if (s.size() < suffix.size()) return false;
    const size_t off = s.size() - suffix.size();
    for (size_t i = 0; i < suffix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(s[off + i])) !=
            std::tolower(static_cast<unsigned char>(suffix[i]))) {
            return false;
        }
    }
    return true;
}

std::string trimWs(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return std::string(s);
}

std::vector<uint8_t> readBytes(const std::filesystem::path& p, const std::string& name) {
    std::ifstream ifs(p, std::ios::binary);
    std::vector<uint8_t> out;
    char buf[16384];
    int64_t total = 0;
    while (ifs) {
        ifs.read(buf, sizeof(buf));
        const std::streamsize got = ifs.gcount();
        if (got <= 0) break;
        total += got;
        if (total > WorldPack::kMaxEntryBytes) {
            throw WorldPackException("Entry '" + name + "' exceeds the 8 MB limit");
        }
        out.insert(out.end(), reinterpret_cast<uint8_t*>(buf), reinterpret_cast<uint8_t*>(buf) + got);
    }
    return out;
}

void writeBytes(const std::filesystem::path& p, const std::vector<uint8_t>& bytes) {
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    ofs.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

std::map<std::string, std::vector<uint8_t>> collectWorldFiles(const std::filesystem::path& worldDir) {
    std::map<std::string, std::vector<uint8_t>> out;
    for (auto col : kAllCollections) {
        const std::string colDir = validation::contentCollectionDirectory(col);
        const auto dir = worldDir / colDir;
        if (!std::filesystem::is_directory(dir)) continue;
        std::vector<std::filesystem::path> files;
        for (const auto& entry : std::filesystem::directory_iterator(dir)) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") files.push_back(entry.path());
        }
        std::sort(files.begin(), files.end());
        for (const auto& f : files) {
            const std::string rel = "world/" + colDir + "/" + f.filename().string();
            out.emplace(rel, readBytes(f, rel));
        }
    }
    return out;
}

std::map<std::string, std::vector<uint8_t>> readFolder(const std::filesystem::path& root) {
    std::map<std::string, std::vector<uint8_t>> out;
    int count = 0;
    int64_t total = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
        if (!entry.is_regular_file()) continue;
        if (++count > WorldPack::kMaxEntries) {
            throw WorldPackException("Pack has too many files (" + std::to_string(count) + ")");
        }
        std::string rel = std::filesystem::relative(entry.path(), root).generic_string();
        if (rel != WorldPack::kManifest && !isAllowedPackPath(rel)) {
            throw WorldPackException("Pack contains a disallowed entry: '" + rel + "'");
        }
        auto bytes = readBytes(entry.path(), rel);
        total += static_cast<int64_t>(bytes.size());
        if (total > WorldPack::kMaxTotalBytes) throw WorldPackException("Pack is too large");
        out.emplace(std::move(rel), std::move(bytes));
    }
    return out;
}

std::map<std::string, std::vector<uint8_t>> readZip(const std::filesystem::path& pack) {
    mz_zip_archive zip;
    std::memset(&zip, 0, sizeof(zip));
    if (!mz_zip_reader_init_file(&zip, pack.string().c_str(), 0)) {
        throw WorldPackException("Not a valid zip: " + pack.string());
    }
    struct Guard {
        mz_zip_archive* z;
        ~Guard() { mz_zip_reader_end(z); }
    } guard{&zip};

    const mz_uint num = mz_zip_reader_get_num_files(&zip);
    if (static_cast<int>(num) > WorldPack::kMaxEntries) {
        throw WorldPackException("Pack has too many entries (" + std::to_string(num) + ")");
    }
    std::map<std::string, std::vector<uint8_t>> out;
    int64_t total = 0;
    for (mz_uint i = 0; i < num; ++i) {
        if (mz_zip_reader_is_file_a_directory(&zip, i)) continue;
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&zip, i, &st)) {
            throw WorldPackException("Corrupt zip entry stat");
        }
        const std::string name = st.m_filename;
        if (name != WorldPack::kManifest && !isAllowedPackPath(name)) {
            throw WorldPackException("Pack contains a disallowed entry: '" + name + "'");
        }
        if (static_cast<int64_t>(st.m_uncomp_size) > WorldPack::kMaxEntryBytes) {
            throw WorldPackException("Entry '" + name + "' exceeds the 8 MB limit");
        }
        std::vector<uint8_t> bytes(static_cast<size_t>(st.m_uncomp_size));
        if (!bytes.empty() && !mz_zip_reader_extract_to_mem(&zip, i, bytes.data(), bytes.size(), 0)) {
            throw WorldPackException("Failed to extract entry '" + name + "'");
        }
        total += static_cast<int64_t>(bytes.size());
        if (total > WorldPack::kMaxTotalBytes) throw WorldPackException("Pack is too large when extracted");
        out.emplace(name, std::move(bytes));
    }
    return out;
}

std::pair<WorldPackManifest, std::map<std::string, std::vector<uint8_t>>> readPack(const std::filesystem::path& pack) {
    if (!std::filesystem::exists(pack)) {
        throw WorldPackException("Pack '" + pack.string() + "' not found");
    }
    auto raw = std::filesystem::is_directory(pack) ? readFolder(pack) : readZip(pack);
    auto mit = raw.find(WorldPack::kManifest);
    if (mit == raw.end()) {
        throw WorldPackException(std::string("Not a world pack: missing ") + WorldPack::kManifest);
    }
    WorldPackManifest manifest;
    try {
        const std::string text(reinterpret_cast<const char*>(mit->second.data()), mit->second.size());
        manifest = schema::fromJson<WorldPackManifest>(json::parse(text));
    } catch (const std::exception& e) {
        throw WorldPackException(std::string("Invalid ") + WorldPack::kManifest + ": " + e.what());
    }
    if (manifest.formatVersion != WorldPack::kFormatVersion) {
        throw WorldPackException("Unsupported pack format " + std::to_string(manifest.formatVersion) +
                                 " (this build reads " + std::to_string(WorldPack::kFormatVersion) + ")");
    }
    raw.erase(mit);
    if (raw.empty()) throw WorldPackException("Pack contains no world content");
    return {std::move(manifest), std::move(raw)};
}

} // namespace

WorldPackManifest WorldPack::exportPack(
    const std::filesystem::path& worldDir,
    const std::filesystem::path& out,
    std::string_view name,
    std::string_view description,
    std::string_view author
) {
    if (!std::filesystem::is_directory(worldDir)) {
        throw WorldPackException("World directory '" + worldDir.string() + "' not found");
    }
    const auto loaded = ContentLoader::load(worldDir);
    const auto report = loaded.fullReport();
    if (!report.isValid()) {
        throw WorldPackException("World has " + std::to_string(report.errors().size()) +
                                 " validation error(s); fix them before exporting.", report);
    }
    const auto files = collectWorldFiles(worldDir);
    if (files.empty()) {
        throw WorldPackException("World '" + worldDir.string() + "' has no content to export");
    }

    std::map<std::string, int> counts;
    for (auto col : kAllCollections) {
        const std::string dirName = validation::contentCollectionDirectory(col);
        const std::string prefix = "world/" + dirName + "/";
        int n = 0;
        for (const auto& [k, _] : files) {
            if (k.rfind(prefix, 0) == 0) ++n;
        }
        if (n > 0) counts[dirName] = n;
    }

    WorldPackManifest manifest;
    manifest.formatVersion = kFormatVersion;
    const std::string trimmed = trimWs(name);
    manifest.name = trimmed.empty() ? "Untitled World" : trimmed;
    manifest.description = std::string(description);
    manifest.author = std::string(author);
    manifest.counts = std::move(counts);

    const std::string manifestStr = schema::toJson(manifest).dump(2) + "\n";
    std::vector<uint8_t> manifestBytes(manifestStr.begin(), manifestStr.end());

    if (endsWithIgnoreCase(out.filename().string(), ".zip")) {
        if (out.has_parent_path()) std::filesystem::create_directories(out.parent_path());
        mz_zip_archive zip;
        std::memset(&zip, 0, sizeof(zip));
        if (!mz_zip_writer_init_file(&zip, out.string().c_str(), 0)) {
            throw WorldPackException("Failed to create zip archive: " + out.string());
        }
        struct Guard {
            mz_zip_archive* z;
            bool finalized = false;
            ~Guard() {
                if (!finalized) mz_zip_writer_end(z);
            }
        } guard{&zip};

        // Fixed DOS epoch (1980-01-01 00:00:00 UTC) keeps zip archives byte-reproducible.
        MZ_TIME_T zipEpoch = 315532800;
        auto addEntry = [&](const std::string& entryName, const std::vector<uint8_t>& bytes) {
            if (!mz_zip_writer_add_mem_ex_v2(&zip, entryName.c_str(), bytes.data(), bytes.size(),
                                             nullptr, 0, MZ_DEFAULT_COMPRESSION, 0, 0,
                                             &zipEpoch, nullptr, 0, nullptr, 0)) {
                throw WorldPackException("Failed to write zip entry: " + entryName);
            }
        };
        addEntry(kManifest, manifestBytes);
        for (const auto& [rel, bytes] : files) addEntry(rel, bytes);
        if (!mz_zip_writer_finalize_archive(&zip)) {
            throw WorldPackException("Failed to finalize zip archive: " + out.string());
        }
        mz_zip_writer_end(&zip);
        guard.finalized = true;
    } else {
        if (std::filesystem::exists(out)) {
            if (!std::filesystem::is_directory(out) || !std::filesystem::is_empty(out)) {
                throw WorldPackException("Output '" + out.string() + "' exists and is not an empty folder");
            }
        }
        writeBytes(out / kManifest, manifestBytes);
        for (const auto& [rel, bytes] : files) writeBytes(out / rel, bytes);
    }
    return manifest;
}

WorldPackManifest WorldPack::inspect(const std::filesystem::path& pack) {
    return readPack(pack).first;
}

PackImportResult WorldPack::importPack(
    const std::filesystem::path& pack,
    const std::filesystem::path& targetWorldDir,
    PackImportMode mode
) {
    auto [manifest, files] = readPack(pack);
    const bool targetHasContent = std::filesystem::is_directory(targetWorldDir) && !collectWorldFiles(targetWorldDir).empty();
    if (mode == PackImportMode::NEW_ONLY && targetHasContent) {
        throw WorldPackException("Target world already has content; import with MERGE or REPLACE instead.");
    }

    const auto absTarget = std::filesystem::absolute(targetWorldDir);
    const auto parent = absTarget.parent_path();
    std::filesystem::create_directories(parent);
    const auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();
    const auto staging = parent / (absTarget.filename().string() + ".import-" + std::to_string(nowMs));
    std::filesystem::create_directories(staging);

    try {
        if (mode == PackImportMode::MERGE && std::filesystem::is_directory(targetWorldDir)) {
            for (const auto& [rel, bytes] : collectWorldFiles(targetWorldDir)) {
                writeBytes(staging / rel.substr(6), bytes);
            }
        }
        for (const auto& [rel, bytes] : files) {
            writeBytes(staging / rel.substr(6), bytes);
        }
        const auto report = ContentLoader::load(staging).fullReport();
        if (!report.isValid()) {
            throw WorldPackException("Pack failed validation with " + std::to_string(report.errors().size()) +
                                     " error(s); nothing was imported.", report);
        }

        std::optional<std::filesystem::path> backup;
        if (std::filesystem::exists(absTarget)) {
            if (targetHasContent) {
                backup = parent / (absTarget.filename().string() + ".bak-" + std::to_string(nowMs));
                std::filesystem::rename(absTarget, *backup);
            } else {
                std::filesystem::remove_all(absTarget);
            }
        }
        std::filesystem::rename(staging, absTarget);
        return PackImportResult{std::move(manifest), static_cast<int>(files.size()), std::move(backup), std::move(report)};
    } catch (...) {
        std::error_code ec;
        std::filesystem::remove_all(staging, ec);
        throw;
    }
}

} // namespace morgana::persistence
