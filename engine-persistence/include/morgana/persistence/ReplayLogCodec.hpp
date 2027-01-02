#pragma once

#include "morgana/domain/replay/ReplayModels.hpp"

#include <filesystem>
#include <string>
#include <string_view>

namespace morgana::persistence {

// Exact port of server-persistence/.../ReplayLogCodec.kt.
struct ReplayLogCodec {
    static std::string encode(const domain::replay::ReplayLog& log);
    static domain::replay::ReplayLog decode(std::string_view text);
    static void write(const std::filesystem::path& path, const domain::replay::ReplayLog& log);
    static domain::replay::ReplayLog read(const std::filesystem::path& path);
};

} // namespace morgana::persistence
