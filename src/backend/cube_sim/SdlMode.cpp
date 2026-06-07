#include "backend/cube_sim/SdlMode.h"

#include <algorithm>
#include <cstdlib>
#include <string_view>

namespace cube::detail {

SdlMode chooseSdlMode(const char* env, bool glAvailable) noexcept {
    // Unset/empty and any unrecognized token default to Cube; only the exact
    // token "strip" selects the legacy flat view.
    SdlMode requested = SdlMode::Cube;
    if (env != nullptr && std::string_view{env} == "strip") {
        requested = SdlMode::Strip;
    }

    if (requested == SdlMode::Cube && !glAvailable) {
        return SdlMode::Strip;
    }
    return requested;
}

int readSimSize(const char* env) noexcept {
    if (env == nullptr || *env == '\0') {
        return kDefaultSimSize;
    }

    char* end = nullptr;
    const long parsed = std::strtol(env, &end, 10);
    if (end == env || *end != '\0' || parsed <= 0) {
        return kDefaultSimSize;
    }

    const long clamped = std::clamp(parsed, static_cast<long>(kMinSimSize), static_cast<long>(kMaxSimSize));
    return static_cast<int>(clamped);
}

}  // namespace cube::detail
