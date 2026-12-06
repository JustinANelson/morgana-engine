#pragma once

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>

namespace morgana::core {

/**
 * Lightweight rotating diagnostics log writer for the Morgana C++ client.
 * Zero SDL dependency so it can be unit-tested in morgana_core_tests.
 */
class ClientLog {
public:
    bool open(const std::filesystem::path& filePath, std::size_t maxBytes = 512 * 1024);
    void write(const char* level, const std::string& msg);
    void info(const std::string& msg);
    void warn(const std::string& msg);
    void error(const std::string& msg);
    void close();
    bool isOpen() const { return stream_.is_open(); }

private:
    std::ofstream stream_;
};

} // namespace morgana::core
