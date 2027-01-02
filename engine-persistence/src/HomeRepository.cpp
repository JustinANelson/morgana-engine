#include "morgana/persistence/HomeRepository.hpp"
#include "morgana/persistence/DocumentStore.hpp"

#include <algorithm>

namespace morgana::persistence {

std::filesystem::path HomeRepository::fileFor(const std::string& ownerId) const {
    return dir_ / (detail::sanitizeFileStem(ownerId) + ".json");
}

std::vector<domain::entity::OwnedHome> HomeRepository::loadAll(
    const std::function<void(const std::string&)>& onProblem
) const {
    if (!std::filesystem::is_directory(dir_)) return {};
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator(dir_)) {
        if (entry.is_regular_file() && entry.path().extension() == ".json") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());

    std::vector<domain::entity::OwnedHome> out;
    for (const auto& file : files) {
        try {
            const auto doc = domain::schema::fromJson<HomeDocument>(
                nlohmann::json::parse(detail::readAllText(file))
            );
            out.push_back(doc.home);
        } catch (const std::exception& e) {
            if (onProblem) {
                onProblem("Could not read " + file.filename().string() + ": " + e.what());
            }
        }
    }
    return out;
}

void HomeRepository::save(const domain::entity::OwnedHome& home) const {
    std::filesystem::create_directories(dir_);
    HomeDocument doc;
    doc.home = home;
    detail::atomicWriteText(fileFor(home.ownerId), domain::schema::toJson(doc).dump());
}

} // namespace morgana::persistence
