#pragma once

#include <string>

#include "common/random_engine.h"
#include "common/types/uuid.h"

namespace koredb::processor {

// Operator IDs and counters can repeat across processes sharing a temp directory.
// Allocate a private name lazily so in-memory queries pay no randomness cost.
inline std::string makeSpillFilePath(const std::string& prefix) {
    common::RandomEngine engine;
    return prefix + "." + common::UUID::toString(common::UUID::generateRandomUUID(&engine));
}

} // namespace koredb::processor
