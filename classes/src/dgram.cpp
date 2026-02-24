#include "dgram.hpp"

// --- Constant Definitions ---
const std::string GO_IRISH = "GOIRISH!";  // 8 bytes
const uint64_t MAGIC_NUMBER =
    *reinterpret_cast<const uint64_t*>(GO_IRISH.c_str());

const std::string SNAPSHOT = "SNAPSHOT"; // 8 bytes
const uint64_t SNAPSHOT_MAGIC_NUMBER =
    *reinterpret_cast<const uint64_t*>(SNAPSHOT.c_str());