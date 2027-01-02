#include "morgana/persistence/GameDefinitionLoader.hpp"
#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/persistence/DocumentStore.hpp"

#include <sstream>

namespace morgana::persistence {

namespace {

using namespace morgana::domain;

std::string firstLine(std::string_view s) {
    const size_t nl = s.find('\n');
    return std::string(nl == std::string_view::npos ? s : s.substr(0, nl));
}

} // namespace

std::filesystem::path GameDefinitionLoader::fileIn(const std::filesystem::path& dataDir) {
    return dataDir / kFileName;
}

LoadedGame GameDefinitionLoader::load(const std::filesystem::path& dataDir) {
    const auto file = fileIn(dataDir);
    if (!std::filesystem::exists(file)) {
        return LoadedGame{game::CompiledGame::compile(game::BlankGame::definition()), std::nullopt};
    }
    return LoadedGame{compile(file, detail::readAllText(file)), file};
}

game::CompiledGame GameDefinitionLoader::loadFor(
    const std::filesystem::path& gameDir,
    const std::filesystem::path& rootDir
) {
    if (std::filesystem::exists(fileIn(gameDir))) return load(gameDir).game;
    if (std::filesystem::exists(fileIn(rootDir))) return load(rootDir).game;
    return game::CompiledGame::compile(game::BlankGame::definition());
}

game::CompiledGame GameDefinitionLoader::compile(const std::filesystem::path& file, std::string_view text) {
    game::GameDefinition def;
    try {
        def = schema::fromJsonStrict<game::GameDefinition>(nlohmann::json::parse(text));
    } catch (const std::exception& e) {
        throw GameDefinitionFileException("Invalid " + file.string() + ": cannot be read: " + firstLine(e.what()));
    }
    try {
        return game::CompiledGame::compile(def);
    } catch (const game::GameDefinitionException& e) {
        std::ostringstream oss;
        oss << "Invalid " << file.string() << ":";
        for (const auto& issue : e.issues()) {
            oss << "\n  " << issue.toString();
        }
        throw GameDefinitionFileException(oss.str());
    }
}

std::vector<game::GameIssue> GameDefinitionLoader::issues(const game::GameDefinition& definition) {
    return game::GameDefinitionValidator::validate(definition);
}

std::string GameDefinitionLoader::encode(const game::GameDefinition& definition) {
    return schema::toJson(definition).dump(2) + "\n";
}

bool GameDefinitionLoader::writeBuiltInIfMissing(const std::filesystem::path& dataDir) {
    const auto file = fileIn(dataDir);
    if (std::filesystem::exists(file)) return false;
    std::filesystem::create_directories(dataDir);
    detail::atomicWriteText(file, encode(game::BlankGame::definition()));
    return true;
}

} // namespace morgana::persistence
