#include "morgana/persistence/WorldObjectRepository.hpp"
#include "morgana/persistence/DocumentStore.hpp"

#include <algorithm>
#include <charconv>
#include <string>

namespace morgana::persistence {

namespace {

bool isMapObjectFileName(const std::string& name) {
    // Matches regex: map_-?\d+\.json
    if (name.size() < 10) return false;
    if (name.rfind("map_", 0) != 0) return false;
    if (name.substr(name.size() - 5) != ".json") return false;
    std::string_view mid(name.data() + 4, name.size() - 9);
    if (mid.empty()) return false;
    if (mid.front() == '-') {
        mid.remove_prefix(1);
        if (mid.empty()) return false;
    }
    for (char c : mid) if (c < '0' || c > '9') return false;
    return true;
}

} // namespace

std::vector<domain::entity::WorldObject> WorldObjectRepository::loadAll(
    const std::function<void(const std::string&)>& onProblem
) const {
    if (!std::filesystem::is_directory(dir_)) return {};
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator(dir_)) {
        if (entry.is_regular_file() && isMapObjectFileName(entry.path().filename().string())) {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());

    std::vector<domain::entity::WorldObject> out;
    for (const auto& file : files) {
        try {
            const auto doc = domain::schema::fromJson<WorldObjectsDocument>(
                nlohmann::json::parse(detail::readAllText(file))
            );
            out.insert(out.end(), doc.objects.begin(), doc.objects.end());
        } catch (const std::exception& e) {
            if (onProblem) {
                onProblem("Could not read " + file.filename().string() + ": " + e.what());
            }
        }
    }
    return out;
}

void WorldObjectRepository::save(int mapId, const std::vector<domain::entity::WorldObject>& objects) const {
    const auto file = fileFor(mapId);
    if (objects.empty()) {
        std::error_code ec;
        std::filesystem::remove(file, ec);
        return;
    }
    std::filesystem::create_directories(dir_);
    WorldObjectsDocument doc;
    doc.mapId = mapId;
    doc.objects = objects;
    detail::atomicWriteText(file, domain::schema::toJson(doc).dump());
}

} // namespace morgana::persistence
