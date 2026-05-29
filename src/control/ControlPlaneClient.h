#pragma once

#include "Codec.h"
#include "Messages.h"
#include "SeqpacketConn.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace cube::detail {

/// Owns the SEQPACKET control connection to cubed and the request/response
/// correlation. Setup-phase calls are synchronous; after setup the LocalBackend
/// drives `receive()` from the I/O thread.
class ControlPlaneClient {
public:
    static constexpr std::string_view kProtocolVersion = "1.0";

    explicit ControlPlaneClient(SeqpacketConn conn) noexcept;

    /// Full setup handshake: hello + register{mode}. `mode` is "local" for the
    /// LocalBackend (the production Pi path), "remote" for the RemoteBackend
    /// (Wave C), or "dev" for a developer/test connection that registers
    /// without an app-supervisor focus. Throws HandshakeFailedError /
    /// IncompatibleVersionError on rejection.
    void handshake(std::string_view appName, std::string_view mode = "local");

    /// Register one framebuffer, passing its fd over SCM_RIGHTS. Throws on
    /// rejection.
    void registerBuffer(std::uint32_t bufferId, int fd, std::uint32_t width,
                        std::uint32_t height, std::uint32_t stride, std::uint32_t size);

    /// Send describe + get-all and seed `store`. On EUNKNOWN (cubed has not
    /// implemented them yet) logs once and returns false — the caller runs
    /// with an empty store (graceful degradation, spec D13 / plan Wave C2).
    bool fetchInitialParams(std::string_view appName, class ParamStore& store);

    /// Send a present request (no fd). Returns false on transport error.
    bool sendPresent(std::uint64_t seq, std::uint32_t bufferId) noexcept;

    /// Blocking receive of one inbound message (for the I/O thread). Returns
    /// std::nullopt on EOF or transport error.
    [[nodiscard]] std::optional<Inbound> receive() noexcept;

    [[nodiscard]] int fd() const noexcept { return conn_.fd(); }

    /// Half-close the socket so a blocked `receive()` on the I/O thread
    /// returns EOF, allowing a clean shutdown.
    void shutdownConnection() noexcept;

private:
    /// Send a request and await the response with matching id, dropping any
    /// events that arrive in between. Throws HandshakeFailedError on EOF.
    WireResponse request(std::uint64_t id, std::string_view payload,
                         std::optional<int> ancillaryFd, std::string_view what);

    SeqpacketConn conn_;
    std::uint64_t nextId_{1};
    bool loggedDescribeFallback_{false};
};

}  // namespace cube::detail
