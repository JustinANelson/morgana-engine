#include "morgana/persistence/ContentLoader.hpp"
#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/persistence/DocumentStore.hpp"
#include "morgana/persistence/MapFileFormat.hpp"

#include <algorithm>
#include <charconv>
#include <string>
#include <vector>

namespace morgana::persistence {

namespace {

using namespace morgana::domain;
using nlohmann::json;

std::string firstLine(std::string_view s) {
    const size_t nl = s.find('\n');
    return std::string(nl == std::string_view::npos ? s : s.substr(0, nl));
}

int stemIdOf(std::string_view stem) noexcept {
    const size_t us = stem.rfind('_');
    std::string_view tail = (us == std::string_view::npos) ? stem : stem.substr(us + 1);
    int id = 0;
    const auto [ptr, ec] = std::from_chars(tail.data(), tail.data() + tail.size(), id);
    if (tail.empty() || ec != std::errc{} || ptr != tail.data() + tail.size()) return 0;
    return id;
}

template <typename T, typename DecodeStrict, typename DecodeLenient, typename IdFn>
std::map<int, T> readCollection(
    const std::filesystem::path& worldDir,
    validation::ContentCollection col,
    DecodeStrict decodeStrict,
    DecodeLenient decodeLenient,
    IdFn idOf,
    std::vector<validation::ContentIssue>& issues
) {
    const std::string dirName = validation::contentCollectionDirectory(col);
    const auto dir = worldDir / dirName;
    if (!std::filesystem::exists(dir) || !std::filesystem::is_directory(dir)) return {};

    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        if (entry.is_regular_file() && entry.path().extension() == ".json") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());

    std::map<int, T> result;
    for (const auto& path : files) {
        const std::string rel = dirName + "/" + path.filename().string();
        const std::string stem = path.stem().string();
        const int stemId = stemIdOf(stem);
        const std::string text = detail::readAllText(path);

        T doc{};
        try {
            doc = decodeStrict(text);
        } catch (const std::exception& strictErr) {
            try {
                doc = decodeLenient(text);
                issues.push_back(validation::ContentIssue{
                    validation::IssueSeverity::WARNING, col, stemId, "", "unknown_field",
                    firstLine(strictErr.what()), rel
                });
            } catch (const std::exception& failErr) {
                issues.push_back(validation::ContentIssue{
                    validation::IssueSeverity::ERROR, col, stemId, "", "parse_error",
                    firstLine(failErr.what()), rel
                });
                continue;
            }
        }

        const int id = idOf(doc);
        if (result.find(id) != result.end()) {
            issues.push_back(validation::ContentIssue{
                validation::IssueSeverity::ERROR, col, id, "/id", "duplicate_id",
                "Another file already defines " + dirName + " id " + std::to_string(id), rel
            });
            continue;
        }
        const std::string expectedStem = validation::contentCollectionFileStem(col, id);
        if (stem != expectedStem) {
            issues.push_back(validation::ContentIssue{
                validation::IssueSeverity::WARNING, col, id, "/id", "filename_mismatch",
                "File name should be " + expectedStem + ".json for id " + std::to_string(id), rel
            });
        }
        result.emplace(id, std::move(doc));
    }
    return result;
}

template <typename T>
std::map<int, T> readJsonCollection(
    const std::filesystem::path& worldDir,
    validation::ContentCollection col,
    std::vector<validation::ContentIssue>& issues
) {
    return readCollection<T>(
        worldDir, col,
        [](const std::string& text) { return schema::fromJsonStrict<T>(json::parse(text)); },
        [](const std::string& text) { return schema::fromJson<T>(json::parse(text)); },
        [](const T& d) { return d.id; },
        issues
    );
}

} // namespace

validation::ContentReport ContentLoadResult::fullReport(const game::GameDefinition& game) const {
    validation::ContentReport out;
    out.issues = fileIssues;
    auto validated = validation::ContentValidator::validate(catalog, game);
    out.issues.insert(out.issues.end(), validated.issues.begin(), validated.issues.end());
    return out;
}

ContentLoadResult ContentLoader::load(const std::filesystem::path& worldDir) {
    using C = validation::ContentCollection;
    std::vector<validation::ContentIssue> issues;
    validation::ContentCatalog cat;
    cat.maps = readCollection<map::MapDefinition>(
        worldDir, C::MAPS,
        [](const std::string& text) { return MapFileSerializer::decode(text, true); },
        [](const std::string& text) { return MapFileSerializer::decode(text, false); },
        [](const map::MapDefinition& m) { return m.id; },
        issues
    );
    cat.classes = readJsonCollection<content::ClassDefinition>(worldDir, C::CLASSES, issues);
    cat.items = readJsonCollection<item::ItemDefinition>(worldDir, C::ITEMS, issues);
    cat.npcs = readJsonCollection<content::NpcDefinition>(worldDir, C::NPCS, issues);
    cat.spells = readJsonCollection<content::SpellDefinition>(worldDir, C::SPELLS, issues);
    cat.shops = readJsonCollection<content::ShopDefinition>(worldDir, C::SHOPS, issues);
    cat.resources = readJsonCollection<content::ResourceDefinition>(worldDir, C::RESOURCES, issues);
    cat.recipes = readJsonCollection<content::RecipeDefinition>(worldDir, C::RECIPES, issues);
    cat.quests = readJsonCollection<event::QuestDefinition>(worldDir, C::QUESTS, issues);
    cat.events = readJsonCollection<event::EventDefinition>(worldDir, C::EVENTS, issues);
    cat.commonEvents = readJsonCollection<event::CommonEventDefinition>(worldDir, C::COMMON_EVENTS, issues);
    cat.animations = readJsonCollection<content::AnimationDefinition>(worldDir, C::ANIMATIONS, issues);
    cat.actionSkills = readJsonCollection<content::ActionSkillDefinition>(worldDir, C::ACTION_SKILLS, issues);
    cat.tilesets = readJsonCollection<map::TilesetDefinition>(worldDir, C::TILESETS, issues);
    cat.weaponSets = readJsonCollection<content::WeaponSetDefinition>(worldDir, C::WEAPON_SETS, issues);
    return ContentLoadResult{std::move(cat), std::move(issues)};
}

} // namespace morgana::persistence
