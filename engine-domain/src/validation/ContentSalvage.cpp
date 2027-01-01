#include "morgana/domain/validation/ContentValidation.hpp"
#include "morgana/domain/validation/ValidationInternal.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace morgana::domain::validation {

namespace {

constexpr int kMaxRounds = 25;

bool hasDoc(const ContentCatalog& cat, ContentCollection col, int id) noexcept {
    switch (col) {
        case ContentCollection::MAPS: return cat.maps.contains(id);
        case ContentCollection::CLASSES: return cat.classes.contains(id);
        case ContentCollection::ITEMS: return cat.items.contains(id);
        case ContentCollection::NPCS: return cat.npcs.contains(id);
        case ContentCollection::SPELLS: return cat.spells.contains(id);
        case ContentCollection::SHOPS: return cat.shops.contains(id);
        case ContentCollection::RESOURCES: return cat.resources.contains(id);
        case ContentCollection::RECIPES: return cat.recipes.contains(id);
        case ContentCollection::QUESTS: return cat.quests.contains(id);
        case ContentCollection::EVENTS: return cat.events.contains(id);
        case ContentCollection::COMMON_EVENTS: return cat.commonEvents.contains(id);
        case ContentCollection::ANIMATIONS: return cat.animations.contains(id);
        case ContentCollection::ACTION_SKILLS: return cat.actionSkills.contains(id);
        case ContentCollection::WEAPON_SETS: return cat.weaponSets.contains(id);
        case ContentCollection::TILESETS: return cat.tilesets.contains(id);
    }
    return false;
}

template <typename MapT>
bool restoreOrErase(MapT& dst, const MapT& src, int id) {
    auto dit = dst.find(id);
    auto sit = src.find(id);
    if (sit != src.end()) {
        if (dit != dst.end() && schema::toJson(dit->second) == schema::toJson(sit->second)) {
            return false;
        }
        dst[id] = sit->second;
        return true;
    }
    return dst.erase(id) > 0;
}

bool restoreOrRemove(ContentCatalog& cat, const ContentCatalog& live, ContentCollection col, int id) {
    switch (col) {
        case ContentCollection::MAPS: return restoreOrErase(cat.maps, live.maps, id);
        case ContentCollection::CLASSES: return restoreOrErase(cat.classes, live.classes, id);
        case ContentCollection::ITEMS: return restoreOrErase(cat.items, live.items, id);
        case ContentCollection::NPCS: return restoreOrErase(cat.npcs, live.npcs, id);
        case ContentCollection::SPELLS: return restoreOrErase(cat.spells, live.spells, id);
        case ContentCollection::SHOPS: return restoreOrErase(cat.shops, live.shops, id);
        case ContentCollection::RESOURCES: return restoreOrErase(cat.resources, live.resources, id);
        case ContentCollection::RECIPES: return restoreOrErase(cat.recipes, live.recipes, id);
        case ContentCollection::QUESTS: return restoreOrErase(cat.quests, live.quests, id);
        case ContentCollection::EVENTS: return restoreOrErase(cat.events, live.events, id);
        case ContentCollection::COMMON_EVENTS: return restoreOrErase(cat.commonEvents, live.commonEvents, id);
        case ContentCollection::ANIMATIONS: return restoreOrErase(cat.animations, live.animations, id);
        case ContentCollection::ACTION_SKILLS: return restoreOrErase(cat.actionSkills, live.actionSkills, id);
        case ContentCollection::WEAPON_SETS: return restoreOrErase(cat.weaponSets, live.weaponSets, id);
        case ContentCollection::TILESETS: return restoreOrErase(cat.tilesets, live.tilesets, id);
    }
    return false;
}

void copyFromLiveIfPresent(ContentCatalog& cat, const ContentCatalog& live, ContentCollection col, int id) {
    if (!hasDoc(cat, col, id) && hasDoc(live, col, id)) {
        restoreOrRemove(cat, live, col, id);
    }
}

void pushUnique(std::vector<ContentIssue>& dst, const ContentIssue& issue) {
    if (std::find(dst.begin(), dst.end(), issue) == dst.end()) {
        dst.push_back(issue);
    }
}

} // namespace

SalvageResult ContentSalvage::salvage(const ContentCatalog& incoming,
                                      const std::vector<ContentIssue>& fileIssues,
                                      const ContentCatalog& live,
                                      const game::GameDefinition& game) {
    ContentCatalog catalog = incoming;
    using Key = std::pair<ContentCollection, int>;
    std::vector<Key> keyOrder;
    std::map<Key, std::vector<ContentIssue>> rejected;
    std::map<Key, std::string> files;

    auto note = [&](const ContentIssue& issue) {
        const Key key{issue.collection, issue.id};
        if (!rejected.contains(key)) keyOrder.push_back(key);
        pushUnique(rejected[key], issue);
        if (!detail::isBlank(issue.file) && !files.contains(key)) {
            files[key] = issue.file;
        }
    };

    for (const auto& issue : fileIssues) {
        if (issue.severity != IssueSeverity::ERROR) continue;
        note(issue);
        if (issue.code == "parse_error") {
            copyFromLiveIfPresent(catalog, live, issue.collection, issue.id);
        }
    }

    auto blocking = [&]() {
        return ContentValidator::validate(catalog, game).errors();
    };

    auto errors = blocking();
    int rounds = 0;
    while (!errors.empty() && rounds++ < kMaxRounds) {
        bool changed = false;
        for (const auto& issue : errors) {
            note(issue);
            if (restoreOrRemove(catalog, live, issue.collection, issue.id)) {
                changed = true;
            }
        }
        if (!changed) break;
        errors = blocking();
    }

    const auto finalIssues = ContentValidator::validate(catalog, game).issues;
    std::vector<RejectedDocument> rejectedList;
    rejectedList.reserve(keyOrder.size());
    std::vector<ContentIssue> everything = fileIssues;

    for (const auto& key : keyOrder) {
        std::string fpath;
        if (auto fit = files.find(key); fit != files.end()) {
            fpath = fit->second;
        } else {
            fpath = std::string(contentCollectionDirectory(key.first)) + "/" +
                    contentCollectionFileStem(key.first, key.second) + ".json";
        }
        const auto& errs = rejected[key];
        for (const auto& e : errs) pushUnique(everything, e);
        rejectedList.push_back(RejectedDocument{
            key.first, key.second, std::move(fpath), hasDoc(live, key.first, key.second), errs
        });
    }
    for (const auto& fi : finalIssues) pushUnique(everything, fi);

    return SalvageResult{
        std::move(catalog),
        ContentReport{std::move(everything)},
        std::move(rejectedList),
        errors.empty()
    };
}

} // namespace morgana::domain::validation
