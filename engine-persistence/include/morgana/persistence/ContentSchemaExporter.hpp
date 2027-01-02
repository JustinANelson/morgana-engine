#pragma once

#include "morgana/domain/validation/ContentValidation.hpp"

#include <map>
#include <nlohmann/json.hpp>

namespace morgana::persistence {

// Exact port of server-persistence/.../ContentSchemaExporter.kt.
struct ContentSchemaExporter {
    static constexpr const char* kDiscriminator = "_type";

    static nlohmann::json schemaFor(domain::validation::ContentCollection col);
    static nlohmann::json gameDefinitionSchema();
    static std::map<domain::validation::ContentCollection, nlohmann::json> allSchemas();
};

} // namespace morgana::persistence
