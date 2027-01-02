#include "morgana/server/ReloadStatusFile.hpp"
#include "morgana/persistence/DocumentStore.hpp"

namespace morgana::server {

void ReloadStatusFile::write(const std::filesystem::path& gameDir, const ReloadStatus& status) {
    try {
        std::filesystem::create_directories(gameDir);
        persistence::detail::atomicWriteText(gameDir / kName, domain::schema::toJson(status).dump(2));
    } catch (...) {
        // Convenience file; a read-only folder must not break a reload.
    }
}

} // namespace morgana::server
