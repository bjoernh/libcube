#pragma once

#include "Backend.h"

#include <string>

namespace cube::detail {

/// Remote-render backend (spec §5.2). Connects to cubed's admin socket over an
/// AF_UNIX SEQPACKET path (`$CUBE_HOST`, typically SSH-forwarded) for the
/// control plane, and streams packed RGB565 frames over UDP to
/// `$CUBE_FRAME_HOST` (host:port). The admin register and the UDP CUBH
/// handshake share a session token so cubed can correlate the two channels.
class RemoteBackend final : public Backend {
public:
    /// `adminSocketPath` is the AF_UNIX path from $CUBE_HOST. `frameHost` is
    /// the "host:port" UDP destination from $CUBE_FRAME_HOST.
    RemoteBackend(std::string adminSocketPath, std::string frameHost);

    int run(CubeApp& app) override;

private:
    std::string adminSocketPath_;
    std::string frameHost_;
};

}  // namespace cube::detail
