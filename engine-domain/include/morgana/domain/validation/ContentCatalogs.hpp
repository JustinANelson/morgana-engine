#pragma once

#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/domain/validation/ContentValidation.hpp"

namespace morgana::domain::validation {

// Snapshot of the simulation's live content definitions as a validatable ContentCatalog.
ContentCatalog toContentCatalog(const sim::WorldSimulation& sim);

} // namespace morgana::domain::validation
