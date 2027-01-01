#include "morgana/domain/script/ScriptContentTree.hpp"

#include <vector>

namespace morgana::domain::script {

void ScriptContentTree::stripNullObjectEntries(nlohmann::json& node) {
    if (node.is_object()) {
        std::vector<std::string> toErase;
        for (auto it = node.begin(); it != node.end(); ++it) {
            if (it.value().is_null()) {
                toErase.push_back(it.key());
            } else {
                stripNullObjectEntries(it.value());
            }
        }
        for (const auto& k : toErase) node.erase(k);
    } else if (node.is_array()) {
        for (auto& el : node) {
            stripNullObjectEntries(el);
        }
    }
}

} // namespace morgana::domain::script
