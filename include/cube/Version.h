#pragma once

#include <cstdint>

namespace cube {

struct Version {
    std::uint32_t major{};
    std::uint32_t minor{};
    std::uint32_t patch{};
};

Version libraryVersion() noexcept;

}  // namespace cube
