#pragma once

#include "frontend/Pack.h"

#include <cstdint>
#include <memory>
#include <span>

namespace cube {
class CubeApp;
namespace detail {

/// Internal backend interface. Backends present packed RGB565 frames; how
/// (window blit, shared-memory submit, UDP sendmsg) is the concrete
/// implementation's business.
class Backend {
public:
    Backend() = default;
    Backend(const Backend&) = delete;
    Backend& operator=(const Backend&) = delete;
    Backend(Backend&&) noexcept = delete;
    Backend& operator=(Backend&&) noexcept = delete;
    virtual ~Backend() = default;

    /// Run the render loop until the app or the user requests shutdown.
    /// Returns the exit code (see spec §3.1).
    virtual int run(CubeApp& app) = 0;
};

}  // namespace detail
}  // namespace cube
