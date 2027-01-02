#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::server::tools {

// Exact port of server-app/.../tools/ContentTool.kt.
using TlsCommandFn = std::function<int(
    const std::filesystem::path& dataDir,
    const std::string& publicHost,
    int port,
    std::ostream& out,
    std::ostream& err
)>;

std::map<std::string, std::string> parseOptions(const std::vector<std::string>& args);

int runContentTool(
    const std::vector<std::string>& args,
    std::ostream& out,
    std::ostream& err,
    const TlsCommandFn& tlsHandler = {}
);

// Individual commands exposed for unit/differential tests
int cmdValidate(const std::filesystem::path& worldDir, bool asJson, std::ostream& out, std::ostream& err);
int cmdExportSchemas(const std::filesystem::path& outDir, std::ostream& out);
int cmdSeed(const std::filesystem::path& dataDir, std::ostream& out);
int cmdReplay(const std::filesystem::path& dataDir, const std::string& file, std::ostream& out, std::ostream& err);
int cmdReplayDiff(
    const std::filesystem::path& dataDir,
    const std::string& file,
    const std::optional<std::string>& other,
    bool jsonOut,
    std::ostream& out,
    std::ostream& err
);
int cmdPackExport(
    const std::filesystem::path& worldDir,
    const std::string& outPath,
    const std::string& name,
    const std::string& description,
    const std::string& author,
    std::ostream& out,
    std::ostream& err
);
int cmdPackImport(
    const std::filesystem::path& worldDir,
    const std::string& file,
    const std::string& mode,
    std::ostream& out,
    std::ostream& err
);
int cmdListWorlds(const std::filesystem::path& root, std::ostream& out);
int cmdNewWorld(
    const std::filesystem::path& root,
    const std::string& name,
    const std::optional<std::string>& pack,
    const std::string& templateId,
    const std::string& disableCsv,
    const std::string& enableCsv,
    const std::string& genre,
    std::ostream& out,
    std::ostream& err
);
int cmdModules(
    const std::filesystem::path& dataDir,
    const std::string& enableCsv,
    const std::string& disableCsv,
    std::ostream& out,
    std::ostream& err
);
int cmdPlugins(const std::filesystem::path& pluginsDir, std::ostream& out);
int cmdStorage(
    const std::filesystem::path& dataDir,
    const std::string& migrateTo,
    std::ostream& out,
    std::ostream& err
);
int cmdDevTicket(
    const std::filesystem::path& dataDir,
    const std::string& username,
    int64_t ttlSeconds,
    std::ostream& out,
    std::ostream& err
);
int cmdGrantOwner(
    const std::filesystem::path& dataDir,
    const std::string& username,
    std::ostream& out,
    std::ostream& err
);
int cmdGame(const std::filesystem::path& dataDir, bool write, std::ostream& out, std::ostream& err);
int cmdNewGame(
    const std::string& name,
    const std::optional<std::string>& dirArg,
    const std::optional<std::string>& idArg,
    std::ostream& out,
    std::ostream& err
);
int cmdGameWiki(
    const std::filesystem::path& gameDir,
    const std::optional<std::string>& outDir,
    std::ostream& out,
    std::ostream& err
);
int cmdMapPatch(
    const std::filesystem::path& gameDir,
    const std::filesystem::path& patchFile,
    bool apply,
    const std::optional<std::string>& undoOut,
    std::ostream& out,
    std::ostream& err
);
int cmdPlayability(
    const std::vector<std::filesystem::path>& games,
    bool asJson,
    bool showInfo,
    std::ostream& out,
    std::ostream& err
);
int cmdMigrateMaps(const std::filesystem::path& worldDir, bool dryRun, std::ostream& out, std::ostream& err);
int cmdValidateArt(const std::vector<std::filesystem::path>& games, std::ostream& out);
int cmdValidateScripts(const std::filesystem::path& scriptsDir, std::ostream& out, std::ostream& err);

} // namespace morgana::server::tools
