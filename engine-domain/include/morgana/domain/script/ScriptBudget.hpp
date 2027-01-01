#pragma once

#include "morgana/domain/SchemaReflect.hpp"

#include <cstdint>
#include <tuple>

namespace morgana::domain::script {

struct ScriptBudget {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.script.ScriptBudget"; }

    int64_t formulaInstructions = 100'000LL;
    int64_t commandInstructions = 500'000LL;
    int64_t eventInstructions = 1'000'000LL;
    int64_t actionInstructions = 2'000'000LL;
    int64_t memoryCeilingBytes = 8LL * 1024 * 1024;

    bool operator==(const ScriptBudget&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("formulaInstructions", &ScriptBudget::formulaInstructions),
            schema::field("commandInstructions", &ScriptBudget::commandInstructions),
            schema::field("eventInstructions", &ScriptBudget::eventInstructions),
            schema::field("actionInstructions", &ScriptBudget::actionInstructions),
            schema::field("memoryCeilingBytes", &ScriptBudget::memoryCeilingBytes)
        );
    }
};

} // namespace morgana::domain::script
