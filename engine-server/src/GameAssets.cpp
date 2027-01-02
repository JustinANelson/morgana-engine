#include "morgana/server/GameAssets.hpp"
#include "morgana/protocol/CryptoSha256.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <nlohmann/json.hpp>
#include <regex>
#include <set>

namespace morgana::server {

namespace {

using protocol::realms::AssetKind;
using protocol::realms::AssetManifest;
using protocol::realms::AssetManifestEntry;

constexpr std::array<uint8_t, 8> kPngSig = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
constexpr std::array<uint8_t, 4> kOggSig = {0x4F, 0x67, 0x67, 0x53};
constexpr std::array<uint8_t, 4> kTtfSig = {0x00, 0x01, 0x00, 0x00};
constexpr std::array<uint8_t, 4> kTtfTrueSig = {0x74, 0x72, 0x75, 0x65};
constexpr std::array<uint8_t, 4> kOtfSig = {0x4F, 0x54, 0x54, 0x4F};
constexpr std::array<uint8_t, 4> kTtcSig = {0x74, 0x74, 0x63, 0x66};

struct FolderKind {
    const char* folder;
    AssetKind kind;
};

constexpr std::array<FolderKind, 11> kKinds = {{
    {"tilesets", AssetKind::TILESET},
    {"sprites", AssetKind::SPRITE},
    {"icons", AssetKind::ICON},
    {"paperdolls", AssetKind::PAPERDOLL},
    {"projectiles", AssetKind::PROJECTILE},
    {"animations", AssetKind::ANIMATION},
    {"pictures", AssetKind::MISC},
    {"music", AssetKind::MUSIC},
    {"sounds", AssetKind::SOUND},
    {"lang", AssetKind::MISC},
    {"fonts", AssetKind::FONT},
}};

std::vector<uint8_t> readAllBytes(const std::filesystem::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(ifs), std::istreambuf_iterator<char>());
}

uint32_t readBe32(const uint8_t* p) noexcept {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

bool endsWith(std::string_view s, std::string_view suffix) noexcept {
    return s.size() >= suffix.size() &&
           s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::string toLower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return std::string(s);
}

std::optional<int> parsePositiveCanonicalInt(std::string_view stem) {
    if (stem.empty() || stem.front() == '0') return std::nullopt;
    int64_t val = 0;
    for (char c : stem) {
        if (c < '0' || c > '9') return std::nullopt;
        val = val * 10 + (c - '0');
        if (val > 2'147'483'647LL) return std::nullopt;
    }
    return static_cast<int>(val);
}

std::string joinKnownFolders() {
    std::string out;
    for (size_t i = 0; i < kKinds.size(); ++i) {
        if (i) out += ", ";
        out += kKinds[i].folder;
        out += '/';
    }
    return out;
}

bool startsWith4(const std::vector<uint8_t>& b, const std::array<uint8_t, 4>& sig) noexcept {
    return b.size() >= 4 && std::equal(sig.begin(), sig.end(), b.begin());
}

void writeAtomicBytes(const std::filesystem::path& target, const std::vector<uint8_t>& bytes) {
    std::filesystem::create_directories(target.parent_path());
    const auto tmp = target.parent_path() / (".upload-" + target.filename().string() + ".tmp");
    {
        std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
        ofs.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    std::error_code ec;
    std::filesystem::rename(tmp, target, ec);
    if (ec) {
        std::filesystem::remove(target, ec);
        ec.clear();
        std::filesystem::rename(tmp, target, ec);
    }
}

} // namespace

std::optional<std::filesystem::path> GameAssets::fileFor(const std::string& path) const {
    auto it = files_.find(path);
    return (it == files_.end()) ? std::nullopt : std::optional<std::filesystem::path>(it->second);
}

AssetManifest GameAssets::manifestFor(bool artV2) const {
    if (artV2) return manifest;
    AssetManifest filtered = manifest;
    filtered.assets.clear();
    for (const auto& [k, v] : manifest.assets) {
        if (v.kind == AssetKind::TILESET || v.kind == AssetKind::SPRITE) {
            filtered.assets.emplace(k, v);
        }
    }
    return filtered;
}

GameAssets GameAssets::empty() {
    return GameAssets(AssetManifest{}, {}, {});
}

std::optional<std::pair<int, int>> GameAssets::pngSize(const std::vector<uint8_t>& bytes) {
    if (bytes.size() < 24) return std::nullopt;
    if (!std::equal(kPngSig.begin(), kPngSig.end(), bytes.begin())) return std::nullopt;
    if (bytes[12] != 'I' || bytes[13] != 'H' || bytes[14] != 'D' || bytes[15] != 'R') return std::nullopt;
    const uint32_t w = readBe32(bytes.data() + 16);
    const uint32_t h = readBe32(bytes.data() + 20);
    if (w > 2'147'483'647u || h > 2'147'483'647u) return std::nullopt;
    return std::make_pair(static_cast<int>(w), static_cast<int>(h));
}

bool GameAssets::hasValidPngChunks(const std::vector<uint8_t>& bytes) {
    if (!pngSize(bytes).has_value()) return false;
    size_t pos = 8;
    bool sawIhdr = false;
    bool sawIdat = false;
    bool sawIend = false;
    while (pos + 12 <= bytes.size()) {
        const uint32_t len = readBe32(bytes.data() + pos);
        const char* type = reinterpret_cast<const char*>(bytes.data() + pos + 4);
        if (static_cast<uint64_t>(pos) + 12ULL + len > bytes.size()) return false;
        if (std::string_view(type, 4) == "IHDR") {
            if (sawIhdr || len != 13) return false;
            sawIhdr = true;
        } else if (std::string_view(type, 4) == "IDAT") {
            sawIdat = true;
        } else if (std::string_view(type, 4) == "IEND") {
            if (len != 0) return false;
            sawIend = true;
            pos += 12ULL + len;
            break;
        }
        pos += 12ULL + len;
    }
    return sawIhdr && sawIdat && sawIend;
}

std::string GameAssets::sha256Hex(const std::vector<uint8_t>& bytes) {
    return protocol::CryptoSha256::sha256Hex(bytes);
}

std::optional<std::string> GameAssets::shapeProblem(
    AssetKind kind,
    int width,
    int height,
    const std::optional<domain::game::SpriteProfile>& sprites,
    int tileArtSize
) {
    if (width <= 0 || height <= 0) return "has no pixels";
    if (width > kMaxDimension || height > kMaxDimension) {
        return "is larger than " + std::to_string(kMaxDimension) + "x" + std::to_string(kMaxDimension);
    }
    switch (kind) {
        case AssetKind::TILESET:
            if (tileArtSize <= 0 || width % tileArtSize != 0 || height % tileArtSize != 0) {
                return "tileset sides must be multiples of " + std::to_string(tileArtSize) + " (the game's tileArtSize)";
            }
            return std::nullopt;
        case AssetKind::SPRITE:
            if (sprites.has_value()) {
                if (width != sprites->sheetWidth() || height != sprites->sheetHeight()) {
                    return "sprite sheet must be " + std::to_string(sprites->cellWidth) + "x" +
                           std::to_string(sprites->cellHeight) + " x " + std::to_string(sprites->totalFrames()) +
                           " frames x " + std::to_string(sprites->directions) + " directions (" +
                           std::to_string(sprites->sheetWidth()) + "x" + std::to_string(sprites->sheetHeight()) + ")";
                }
            } else if (width % 3 != 0 || height % 4 != 0) {
                return "sprite sheet must be 3 frame columns x 4 direction rows (width divisible by 3, height by 4)";
            }
            return std::nullopt;
        case AssetKind::ICON:
        case AssetKind::PROJECTILE:
            if (width != height || width < kMinSingle || width > kMaxSingle) {
                return "image must be square, from " + std::to_string(kMinSingle) + " to " +
                       std::to_string(kMaxSingle) + " pixels a side";
            }
            return std::nullopt;
        case AssetKind::PAPERDOLL: {
            const bool legacySquare = (width == height && width >= kMinSingle && width <= kMaxSingle);
            const bool dirSheet = sprites.has_value() && width == sprites->sheetWidth() && height == sprites->sheetHeight();
            if (legacySquare || dirSheet) return std::nullopt;
            if (sprites.has_value()) {
                return "paperdoll must be a square (" + std::to_string(kMinSingle) + ".." +
                       std::to_string(kMaxSingle) + " px) or a " + std::to_string(sprites->sheetWidth()) + "x" +
                       std::to_string(sprites->sheetHeight()) + " directional sheet matching sprites";
            }
            return "image must be square, from " + std::to_string(kMinSingle) + " to " +
                   std::to_string(kMaxSingle) + " pixels a side";
        }
        case AssetKind::ANIMATION: {
            const int frames = (height > 0 && width % height == 0) ? (width / height) : 0;
            if (height < kMinSingle || height > kMaxSingle || frames < 1 || frames > kMaxAnimationFrames) {
                return "animation strip must be 1 to " + std::to_string(kMaxAnimationFrames) +
                       " square frames wide, each from " + std::to_string(kMinSingle) + " to " +
                       std::to_string(kMaxSingle) + " pixels";
            }
            return std::nullopt;
        }
        default:
            return std::nullopt;
    }
}

GameAssets GameAssets::scan(
    const std::filesystem::path& gameDir,
    std::string_view gameId,
    std::string_view version,
    const std::optional<domain::game::SpriteProfile>& sprites,
    int tileArtSize
) {
    static const std::regex kGlowName(R"(^[1-9][0-9]*_glow\.png$)");
    static const std::regex kBodyVariantName(R"(^([1-9][0-9]*)_b([1-9][0-9]*)\.png$)");
    static const std::regex kMusicName(R"(^[a-z0-9_]{1,48}$)");
    static const std::regex kLangName(R"(^[a-zA-Z]{2,3}(-[a-zA-Z0-9]{2,8})*$)");
    static const std::regex kFontName(R"(^[a-zA-Z0-9._-]{1,64}$)");
    static const std::set<std::string> kFontExts = {"ttf", "otf", "ttc"};

    AssetManifest manifest;
    manifest.gameId = std::string(gameId);
    manifest.version = std::string(version);

    const auto root = gameDir / kFolder;
    std::error_code ec;
    if (!std::filesystem::is_directory(root, ec)) {
        return GameAssets(std::move(manifest), {}, {});
    }

    std::vector<std::string> errors;
    std::map<std::string, std::filesystem::path> files;
    uintmax_t total = 0;

    std::set<std::string> known;
    for (const auto& fk : kKinds) known.insert(fk.folder);

    std::vector<std::filesystem::path> topEntries;
    for (const auto& e : std::filesystem::directory_iterator(root, ec)) {
        topEntries.push_back(e.path());
    }
    std::sort(topEntries.begin(), topEntries.end());
    for (const auto& child : topEntries) {
        const std::string name = child.filename().string();
        if (!known.contains(name)) {
            errors.push_back(std::string(kFolder) + "/" + name + ": unknown entry; expected " + joinKnownFolders());
        }
    }

    for (const auto& fk : kKinds) {
        const std::string folder = fk.folder;
        const AssetKind kind = fk.kind;
        const auto dir = root / folder;
        if (!std::filesystem::is_directory(dir, ec)) continue;

        std::map<int, std::string> ids;
        std::vector<std::filesystem::path> children;
        for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
            children.push_back(e.path());
        }
        std::sort(children.begin(), children.end());

        for (const auto& file : children) {
            const std::string name = file.filename().string();
            const std::string rel = folder + "/" + name;
            const std::string label = std::string(kFolder) + "/" + rel;
            if (!std::filesystem::is_regular_file(file, ec)) {
                errors.push_back(label + ": not a file");
                continue;
            }

            if (folder == "lang") {
                if (name == "template.json") continue;
                if (!endsWith(name, ".json") || !std::regex_match(name.substr(0, name.size() - 5), kLangName)) {
                    errors.push_back(label + ": name must be <BCP 47 tag>.json, for example lang/fr.json or lang/pt-BR.json");
                    continue;
                }
                const uintmax_t size = std::filesystem::file_size(file, ec);
                if (size > kMaxFileBytes) {
                    errors.push_back(label + ": " + std::to_string(size) + " bytes exceeds the " + std::to_string(kMaxFileBytes) + " byte limit");
                    continue;
                }
                const auto bytes = readAllBytes(file);
                try {
                    const auto parsed = nlohmann::json::parse(bytes.begin(), bytes.end());
                    if (!parsed.is_object() || !parsed.contains("language") || !parsed["language"].is_string() ||
                        trim(parsed["language"].get<std::string>()).empty()) {
                        errors.push_back(label + ": language catalog must be a JSON object with a non-empty \"language\" string");
                        continue;
                    }
                } catch (const std::exception& ex) {
                    errors.push_back(label + ": invalid JSON (" + ex.what() + ")");
                    continue;
                }
                total += size;
                manifest.assets[rel] = AssetManifestEntry{rel, sha256Hex(bytes), static_cast<int64_t>(size), kind};
                files[rel] = file;
                continue;
            }

            if (folder == "fonts") {
                const size_t dot = name.rfind('.');
                const std::string stem = (dot != std::string::npos && dot > 0) ? name.substr(0, dot) : "";
                const std::string ext = (dot != std::string::npos && dot > 0) ? toLower(name.substr(dot + 1)) : "";
                if (!kFontExts.contains(ext) || !std::regex_match(stem, kFontName)) {
                    errors.push_back(label + ": name must be <name>.ttf, <name>.otf, or <name>.ttc");
                    continue;
                }
                const uintmax_t size = std::filesystem::file_size(file, ec);
                if (size <= 4) { errors.push_back(label + ": font file is empty or truncated"); continue; }
                if (size > kMaxFontBytes) {
                    errors.push_back(label + ": " + std::to_string(size) + " bytes exceeds the " + std::to_string(kMaxFontBytes) + " byte limit");
                    continue;
                }
                const auto bytes = readAllBytes(file);
                const bool validFont = startsWith4(bytes, kTtfSig) || startsWith4(bytes, kTtfTrueSig) ||
                                       startsWith4(bytes, kOtfSig) || startsWith4(bytes, kTtcSig);
                if (!validFont) { errors.push_back(label + ": not a valid TrueType/OpenType font file"); continue; }
                total += size;
                manifest.assets[rel] = AssetManifestEntry{rel, sha256Hex(bytes), static_cast<int64_t>(size), kind};
                files[rel] = file;
                continue;
            }

            if (kind == AssetKind::MUSIC || kind == AssetKind::SOUND) {
                if (!endsWith(name, ".ogg") || !std::regex_match(name.substr(0, name.size() - 4), kMusicName)) {
                    errors.push_back(label + ": name must be <id>.ogg (lower-case letters, digits, '_'), for example " + folder + "/swing.ogg");
                    continue;
                }
                const uintmax_t size = std::filesystem::file_size(file, ec);
                if (size > kMaxFileBytes) {
                    errors.push_back(label + ": " + std::to_string(size) + " bytes exceeds the " + std::to_string(kMaxFileBytes) + " byte limit");
                    continue;
                }
                const auto bytes = readAllBytes(file);
                if (!startsWith4(bytes, kOggSig)) { errors.push_back(label + ": not an OGG Vorbis file"); continue; }
                total += size;
                manifest.assets[rel] = AssetManifestEntry{rel, sha256Hex(bytes), static_cast<int64_t>(size), kind};
                files[rel] = file;
                continue;
            }

            if (kind == AssetKind::TILESET && std::regex_match(name, kGlowName)) {
                const auto sheet = dir / (name.substr(0, name.size() - 9) + ".png");
                if (!std::filesystem::is_regular_file(sheet, ec)) {
                    errors.push_back(label + ": glow mask without its sheet " + folder + "/" + sheet.filename().string());
                    continue;
                }
                const uintmax_t size = std::filesystem::file_size(file, ec);
                if (size > kMaxFileBytes) {
                    errors.push_back(label + ": " + std::to_string(size) + " bytes exceeds the " + std::to_string(kMaxFileBytes) + " byte limit");
                    continue;
                }
                const auto bytes = readAllBytes(file);
                const auto dims = pngSize(bytes);
                if (!dims.has_value()) { errors.push_back(label + ": not a valid PNG"); continue; }
                const auto sheetDims = pngSize(readAllBytes(sheet));
                if (sheetDims.has_value() && *sheetDims != *dims) {
                    errors.push_back(label + ": must be the same size as its sheet (" +
                                     std::to_string(sheetDims->first) + "x" + std::to_string(sheetDims->second) +
                                     ", is " + std::to_string(dims->first) + "x" + std::to_string(dims->second) + ")");
                    continue;
                }
                total += size;
                manifest.assets[rel] = AssetManifestEntry{rel, sha256Hex(bytes), static_cast<int64_t>(size), kind};
                files[rel] = file;
                continue;
            }

            if (kind == AssetKind::PAPERDOLL && std::regex_match(name, kBodyVariantName)) {
                const uintmax_t size = std::filesystem::file_size(file, ec);
                if (size > kMaxFileBytes) {
                    errors.push_back(label + ": " + std::to_string(size) + " bytes exceeds the " + std::to_string(kMaxFileBytes) + " byte limit");
                    continue;
                }
                const auto bytes = readAllBytes(file);
                const auto dims = pngSize(bytes);
                if (!dims.has_value()) { errors.push_back(label + ": not a valid PNG"); continue; }
                if (auto prob = shapeProblem(kind, dims->first, dims->second, sprites, tileArtSize); prob.has_value()) {
                    errors.push_back(label + ": " + *prob + " (is " + std::to_string(dims->first) + "x" + std::to_string(dims->second) + ")");
                    continue;
                }
                total += size;
                manifest.assets[rel] = AssetManifestEntry{rel, sha256Hex(bytes), static_cast<int64_t>(size), kind};
                files[rel] = file;
                continue;
            }

            if (kind != AssetKind::MISC) {
                const std::optional<int> id = endsWith(name, ".png")
                    ? parsePositiveCanonicalInt(std::string_view(name).substr(0, name.size() - 4))
                    : std::nullopt;
                if (!id.has_value()) {
                    errors.push_back(label + ": name must be <positive id>.png, for example " + folder + "/1.png");
                    continue;
                }
                if (auto dup = ids.find(*id); dup != ids.end()) {
                    errors.push_back(label + ": duplicates id " + std::to_string(*id) + " already used by " + folder + "/" + dup->second);
                } else {
                    ids.emplace(*id, name);
                }
            } else if (!endsWith(name, ".png") || name.size() <= 4) {
                errors.push_back(label + ": name must end with .png");
                continue;
            }

            const uintmax_t size = std::filesystem::file_size(file, ec);
            if (size > kMaxFileBytes) {
                errors.push_back(label + ": " + std::to_string(size) + " bytes exceeds the " + std::to_string(kMaxFileBytes) + " byte limit");
                continue;
            }
            const auto bytes = readAllBytes(file);
            const auto dims = pngSize(bytes);
            if (!dims.has_value()) { errors.push_back(label + ": not a valid PNG"); continue; }
            if (auto prob = shapeProblem(kind, dims->first, dims->second, sprites, tileArtSize); prob.has_value()) {
                errors.push_back(label + ": " + *prob + " (is " + std::to_string(dims->first) + "x" + std::to_string(dims->second) + ")");
                continue;
            }
            total += size;
            manifest.assets[rel] = AssetManifestEntry{rel, sha256Hex(bytes), static_cast<int64_t>(size), kind};
            files[rel] = file;
        }
    }

    if (total > kMaxTotalBytes) {
        errors.push_back(std::string(kFolder) + ": " + std::to_string(total) + " bytes in total exceeds the " + std::to_string(kMaxTotalBytes) + " byte limit");
    }

    return GameAssets(std::move(manifest), std::move(files), std::move(errors));
}

GameAssets::ImportOutcome GameAssets::importPng(
    const std::filesystem::path& gameDir,
    std::string_view gameId,
    AssetKind kind,
    std::string_view assetId,
    const std::vector<uint8_t>& bytes,
    const std::optional<domain::game::SpriteProfile>& sprites,
    int tileArtSize
) {
    static const std::regex kPictureName(R"(^[a-zA-Z0-9_-]{1,48}$)");

    std::string folder;
    for (const auto& fk : kKinds) {
        if (fk.kind == kind && kind != AssetKind::MUSIC && kind != AssetKind::SOUND && kind != AssetKind::FONT) {
            folder = fk.folder;
            break;
        }
    }
    if (folder.empty()) return ImportRejected{"Unsupported asset kind"};

    std::string trimmed = trim(assetId);
    if (endsWith(trimmed, ".png")) trimmed.resize(trimmed.size() - 4);
    std::string fileName;
    if (kind == AssetKind::MISC) {
        if (!std::regex_match(trimmed, kPictureName)) {
            return ImportRejected{"Picture name must be 1..48 letters, digits, '-' or '_'"};
        }
        fileName = trimmed + ".png";
    } else {
        auto parsed = parsePositiveCanonicalInt(trimmed);
        if (!parsed.has_value()) {
            return ImportRejected{"Asset id must be a positive whole number"};
        }
        fileName = std::to_string(*parsed) + ".png";
    }

    if (bytes.empty()) return ImportRejected{"PNG file is empty"};
    if (bytes.size() > kMaxUploadBytes) {
        return ImportRejected{"PNG size (" + std::to_string(bytes.size()) + " bytes) exceeds the " +
                              std::to_string(kMaxUploadBytes / 1024) + " KB live import limit"};
    }
    const auto dims = pngSize(bytes);
    if (!dims.has_value()) return ImportRejected{"File is not a valid PNG"};
    if (auto prob = shapeProblem(kind, dims->first, dims->second, sprites, tileArtSize); prob.has_value()) {
        return ImportRejected{*prob + " (is " + std::to_string(dims->first) + "x" + std::to_string(dims->second) + ")"};
    }
    if (!hasValidPngChunks(bytes)) {
        return ImportRejected{"PNG image data could not be decoded"};
    }

    const std::string rel = folder + "/" + fileName;
    const auto target = gameDir / kFolder / folder / fileName;
    std::error_code ec;
    const uintmax_t existingSize = std::filesystem::exists(target, ec) ? std::filesystem::file_size(target, ec) : 0;
    uintmax_t currentTotal = 0;
    if (std::filesystem::is_directory(gameDir / kFolder, ec)) {
        const auto cur = scan(gameDir, gameId, "1.0.0", sprites, tileArtSize);
        for (const auto& [_, e] : cur.manifest.assets) currentTotal += static_cast<uintmax_t>(std::max<int64_t>(0, e.sizeBytes));
    }
    if (currentTotal - existingSize + bytes.size() > kMaxTotalBytes) {
        return ImportRejected{"Total assets would exceed the " + std::to_string(kMaxTotalBytes / (1024 * 1024)) + " MB game limit"};
    }

    writeAtomicBytes(target, bytes);
    auto rescanned = std::make_shared<GameAssets>(scan(gameDir, gameId, "1.0.0", sprites, tileArtSize));
    AssetManifestEntry entry{rel, sha256Hex(bytes), static_cast<int64_t>(bytes.size()), kind};
    if (auto it = rescanned->manifest.assets.find(rel); it != rescanned->manifest.assets.end()) {
        entry = it->second;
    }
    return ImportAccepted{std::move(entry), std::move(rescanned)};
}

} // namespace morgana::server
