#pragma once

#include "morgana/domain/SchemaReflect.hpp"

#include <nlohmann/json.hpp>

namespace morgana::domain::script {

struct ScriptContentTree {
    static void stripNullObjectEntries(nlohmann::json& node);

    template <typename T>
    static nlohmann::json of(const T& value) {
        nlohmann::json j = schema::toJson(value);
        stripNullObjectEntries(j);
        return j;
    }
};

} // namespace morgana::domain::script
