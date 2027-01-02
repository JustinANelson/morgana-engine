#pragma once

#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/game/GameDefinitionValidator.hpp"

#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::persistence {

class GameDefinitionFileException : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct LoadedGame {
    domain::game::CompiledGame game;
    std::optional<std::filesystem::path> source;
};

// Exact port of server-persistence/.../GameDefinitionLoader.kt.
struct GameDefinitionLoader {
    static constexpr const char* kFileName = "game.json";

    static std::filesystem::path fileIn(const std::filesystem::path& dataDir);
    static LoadedGame load(const std::filesystem::path& dataDir);
    static domain::game::CompiledGame loadFor(const std::filesystem::path& gameDir, const std::filesystem::path& rootDir);
    static domain::game::CompiledGame compile(const std::filesystem::path& file, std::string_view text);
    static std::vector<domain::game::GameIssue> issues(const domain::game::GameDefinition& definition);
    static std::string encode(const domain::game::GameDefinition& definition);
    static bool writeBuiltInIfMissing(const std::filesystem::path& dataDir);
};

} // namespace morgana::persistence
