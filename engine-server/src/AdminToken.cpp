#include "morgana/server/AdminToken.hpp"

#include <array>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>
#endif

namespace morgana::server::admin {

namespace {

std::string trim(std::string_view s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return std::string(s.substr(start, end - start));
}

std::string toHex(const uint8_t* data, size_t n) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) {
        out.push_back(kHex[(data[i] >> 4) & 0x0F]);
        out.push_back(kHex[data[i] & 0x0F]);
    }
    return out;
}

} // namespace

std::filesystem::path AdminToken::fileIn(const std::filesystem::path& dataDir) {
    return dataDir / kFileName;
}

std::string AdminToken::generate() {
    std::array<uint8_t, 32> bytes{};
#ifdef _WIN32
    if (BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        throw std::runtime_error("BCryptGenRandom failed while generating admin token");
    }
#else
    std::ifstream urandom("/dev/urandom", std::ios::binary);
    if (!urandom || !urandom.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
        throw std::runtime_error("Failed to read random bytes from /dev/urandom");
    }
#endif
    return toHex(bytes.data(), bytes.size());
}

std::string AdminToken::loadOrCreate(
    const std::filesystem::path& dataDir,
    const std::optional<std::string>& envOverride,
    bool readProcessEnv
) {
    std::optional<std::string> envVal = envOverride;
    if (!envVal.has_value() && readProcessEnv) {
        if (const char* raw = std::getenv(kEnv)) {
            envVal = std::string(raw);
        }
    }
    if (envVal.has_value()) {
        const std::string t = trim(*envVal);
        if (!t.empty()) {
            if (t.size() < kMinLength) {
                throw std::invalid_argument(std::string(kEnv) + " must be at least " +
                                            std::to_string(kMinLength) + " characters");
            }
            return t;
        }
    }

    const auto file = fileIn(dataDir);
    std::error_code ec;
    if (std::filesystem::exists(file, ec)) {
        std::ifstream ifs(file, std::ios::binary);
        std::ostringstream oss;
        oss << ifs.rdbuf();
        const std::string existing = trim(oss.str());
        if (existing.size() < kMinLength) {
            throw std::invalid_argument(file.string() + " holds a token shorter than " +
                                        std::to_string(kMinLength) + " characters; delete it to get a new one");
        }
        return existing;
    }

    std::filesystem::create_directories(dataDir);
    const std::string created = generate();
    {
        std::ofstream ofs(file, std::ios::binary | std::ios::trunc);
        if (!ofs) {
            throw std::runtime_error("Failed to write admin token file: " + file.string());
        }
        ofs << created << '\n';
    }
#ifndef _WIN32
    std::filesystem::permissions(
        file,
        std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
        std::filesystem::perm_options::replace,
        ec
    );
#endif
    return created;
}

} // namespace morgana::server::admin
