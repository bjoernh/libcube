#pragma once

#include "Backend.h"

#include <chrono>
#include <string>

namespace cube::detail {

/// Remote-render backend (spec §5.2). Connects to cubed's admin socket over an
/// AF_UNIX SEQPACKET path (`$CUBE_HOST`, typically SSH-forwarded) for the
/// control plane, and streams packed RGB565 frames over UDP to
/// `$CUBE_FRAME_HOST` (host:port). The admin register and the UDP CUBH
/// handshake share a session token so cubed can correlate the two channels.
/// Process-global toggle for 1 Hz `client.stats` emission, set by
/// cube::publishStats(). A running RemoteBackend's stats thread polls this and
/// starts/stops sending accordingly. No-op for the other backends.
void setStatsEnabled(bool enabled) noexcept;
[[nodiscard]] bool statsEnabled() noexcept;

class RemoteBackend final : public Backend {
public:
    /// Tunable timeouts (spec §5.2). Production uses the defaults; tests inject
    /// short values to exercise the soft/hard timeout paths quickly.
    struct Timeouts {
        /// Wait for frame_stream.bound after CUBH before failing setup.
        std::chrono::milliseconds bound{std::chrono::seconds(5)};
        /// Per-frame ack window: the render thread unblocks after this even if
        /// no present.displayed arrives (soft pacing, never a hard stall).
        std::chrono::milliseconds softAck{std::chrono::milliseconds(250)};
        /// Liveness deadline: no remote-path message for this long → transport
        /// lost (FrameTransportLostError, exit 2).
        std::chrono::milliseconds hardLiveness{std::chrono::seconds(30)};
    };

    /// `adminSocketPath` is the AF_UNIX path from $CUBE_HOST. `frameHost` is
    /// the "host:port" UDP destination from $CUBE_FRAME_HOST.
    RemoteBackend(std::string adminSocketPath, std::string frameHost);
    /// Test-only overload with injectable timeouts.
    RemoteBackend(std::string adminSocketPath, std::string frameHost, Timeouts timeouts);

    int run(CubeApp& app) override;

private:
    std::string adminSocketPath_;
    std::string frameHost_;
    Timeouts timeouts_;
};

}  // namespace cube::detail
