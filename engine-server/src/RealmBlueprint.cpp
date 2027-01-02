#include "morgana/server/RealmBlueprint.hpp"

#include <cctype>

namespace morgana::server {

namespace {

std::string trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return std::string(s);
}

bool isBlank(std::string_view s) noexcept {
    for (char c : s) {
        if (!std::isspace(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

} // namespace

const RealmTemplate& RealmTemplate::blank() {
    static const RealmTemplate kBlank{
        "blank",
        "Blank Game",
        "A tiny custom game project (own rules file, one map, one class, one script) to build from scratch.",
        std::nullopt
    };
    return kBlank;
}

const RealmTemplate& RealmTemplate::pack() {
    static const RealmTemplate kPack{
        "pack",
        "Import a World Pack",
        "Start from a world pack (.zip or folder) someone shared.",
        std::nullopt
    };
    return kPack;
}

const std::vector<RealmTemplate>& RealmTemplate::entries() {
    static const std::vector<RealmTemplate> kEntries = {blank(), pack()};
    return kEntries;
}

std::optional<RealmTemplate> RealmTemplate::fromId(
    std::string_view id,
    const std::vector<RealmTemplate>& extra
) {
    for (const auto& t : entries()) {
        if (t.id == id || t.gameFolder == id) return t;
    }
    for (const auto& t : extra) {
        if (t.id == id || t.gameFolder == id) return t;
    }
    return std::nullopt;
}

std::vector<std::string> RealmBlueprint::problems() const {
    std::vector<std::string> out;
    if (isBlank(name)) out.emplace_back("Give the realm a name.");
    if (trim(name).size() > kMaxName) {
        out.emplace_back("The name can be at most " + std::to_string(kMaxName) + " characters.");
    }
    if (tmpl == RealmTemplate::pack() && !pack.has_value()) {
        out.emplace_back("Choose a world pack to import.");
    }
    return out;
}

} // namespace morgana::server
