#include "backend/SdlBackend.h"

#if defined(__linux__)
#include "backend/LocalBackend.h"
#include "backend/RemoteBackend.h"
#endif

#include <cube/CubeApp.h>
#include <cube/Errors.h>
#include <cube/Run.h>

#include <cstdlib>
#include <cstring>
#include <exception>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>

namespace cube {

namespace {

constexpr int kExitClean = 0;
constexpr int kExitConnectionLost = 1;
constexpr int kExitFrameLost = 2;
constexpr int kExitAppException = 3;
constexpr int kExitInternalBug = 4;

[[nodiscard]] const char* envOrNull(const char* name) noexcept {
    const char* v = std::getenv(name);
    if (v == nullptr || v[0] == '\0') {
        return nullptr;
    }
    return v;
}

enum class BackendKind : std::uint8_t { sdl, local, remote };

[[nodiscard]] BackendKind selectBackend() {
    const char* explicitChoice = envOrNull("CUBE_BACKEND");
    const char* host = envOrNull("CUBE_HOST");
    const char* frameHost = envOrNull("CUBE_FRAME_HOST");

    if (explicitChoice != nullptr) {
        const std::string_view choice{explicitChoice};
        if (choice == "sdl") {
            return BackendKind::sdl;
        }
        if (choice == "local") {
            return BackendKind::local;
        }
        if (choice == "remote") {
            if (host == nullptr) {
                throw ConfigError{"CUBE_BACKEND=remote requires CUBE_HOST"};
            }
            if (frameHost == nullptr) {
                throw ConfigError{"CUBE_BACKEND=remote requires CUBE_FRAME_HOST"};
            }
            return BackendKind::remote;
        }
        throw ConfigError{std::string{"unknown CUBE_BACKEND: "} + explicitChoice};
    }

    if (host == nullptr && frameHost == nullptr) {
        return BackendKind::sdl;
    }
    if (host != nullptr && std::string_view{host} == "/run/cube/ctl") {
        return BackendKind::local;
    }
    if (host != nullptr && std::string_view{host}.starts_with("tcp://")) {
        throw ConfigError{"tcp:// URIs are not supported; use CUBE_BACKEND=remote with "
                          "CUBE_HOST=<unix-path> and CUBE_FRAME_HOST=<host:port>"};
    }
    if (host != nullptr && frameHost != nullptr) {
        return BackendKind::remote;
    }
    if (host != nullptr) {
        return BackendKind::local;
    }
    throw ConfigError{"unsupported CUBE_HOST / CUBE_FRAME_HOST combination"};
}

[[nodiscard]] std::string localSocketPath() {
    const char* host = envOrNull("CUBE_HOST");
    return host != nullptr ? std::string{host} : std::string{"/run/cube/ctl"};
}

[[nodiscard]] std::string remoteFrameHost() {
    const char* frameHost = envOrNull("CUBE_FRAME_HOST");
    return frameHost != nullptr ? std::string{frameHost} : std::string{};
}

[[nodiscard]] std::unique_ptr<detail::Backend> makeBackend(BackendKind kind) {
    switch (kind) {
    case BackendKind::sdl:
        return std::make_unique<detail::SdlBackend>();
    case BackendKind::local:
#if defined(__linux__)
        return std::make_unique<detail::LocalBackend>(localSocketPath());
#else
        throw ConfigError{"LocalBackend is Linux-only"};
#endif
    case BackendKind::remote:
#if defined(__linux__)
        return std::make_unique<detail::RemoteBackend>(localSocketPath(), remoteFrameHost());
#else
        throw ConfigError{"RemoteBackend is Linux-only"};
#endif
    }
    throw ConfigError{"internal: unreachable backend kind"};
}

}  // namespace

int run(CubeApp& app) {
    std::unique_ptr<detail::Backend> backend;
    try {
        backend = makeBackend(selectBackend());
    } catch (...) {
        throw;  // setup-phase exceptions escape to the caller's main()
    }

    try {
        return backend->run(app);
    } catch (const ConnectionLostError& e) {
        std::cerr << "libcube: control connection lost: " << e.what() << '\n';
        return kExitConnectionLost;
    } catch (const FrameTransportLostError& e) {
        std::cerr << "libcube: frame transport lost: " << e.what() << '\n';
        return kExitFrameLost;
    } catch (const std::exception& e) {
        std::cerr << "libcube: uncaught exception in render loop: " << e.what() << '\n';
        return kExitAppException;
    } catch (...) {
        std::cerr << "libcube: unknown internal error\n";
        return kExitInternalBug;
    }
}

void publishStats(bool enabled) noexcept {
#if defined(__linux__)
    // Toggles the RemoteBackend's 1 Hz client.stats emitter. The other backends
    // ignore the flag (no remote stats channel).
    detail::setStatsEnabled(enabled);
#else
    (void)enabled;
#endif
}

// Suppress unused-constant warnings if these get optimized away.
[[maybe_unused]] constexpr int kCleanExitCode = kExitClean;

}  // namespace cube
