#include "core/ClientLog.hpp"

#include <system_error>

namespace morgana::core {

bool ClientLog::open(const std::filesystem::path& filePath, std::size_t maxBytes) {
    close();
    std::error_code ec;
    if (filePath.has_parent_path()) {
        std::filesystem::create_directories(filePath.parent_path(), ec);
    }
    if (std::filesystem::exists(filePath, ec)) {
        const auto sz = std::filesystem::file_size(filePath, ec);
        if (!ec && sz >= maxBytes) {
            std::filesystem::path prevPath = filePath;
            prevPath += ".prev";
            std::filesystem::remove(prevPath, ec);
            std::filesystem::rename(filePath, prevPath, ec);
        }
    }
    stream_.open(filePath, std::ios::app);
    return stream_.is_open();
}

void ClientLog::write(const char* level, const std::string& msg) {
    if (!stream_.is_open()) return;
    stream_ << '[' << (level ? level : "INFO") << "] " << msg << '\n';
    if (!level || level[0] == 'W' || level[0] == 'E') {
        stream_.flush();
    }
}

void ClientLog::info(const std::string& msg) {
    write("INFO", msg);
}

void ClientLog::warn(const std::string& msg) {
    write("WARN", msg);
}

void ClientLog::error(const std::string& msg) {
    write("ERROR", msg);
}

void ClientLog::close() {
    if (stream_.is_open()) {
        stream_.flush();
        stream_.close();
    }
}

} // namespace morgana::core
