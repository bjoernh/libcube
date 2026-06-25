#pragma once

#include "Codec.h"
#include "ConnIface.h"
#include "Messages.h"

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace cube::detail {

/// Owns a control connection to cubed and the request/response correlation.
/// The connection is type-erased via ConnIface so the same client works over
/// SeqpacketConn (/run/cube/ctl, local apps) and StreamConn (/run/cube/admin,
/// remote dev clients via SSH-forwarded Unix socket).
/// Setup-phase calls are synchronous; after setup the backend drives
/// `receive()` from the I/O thread.
class ControlPlaneClient {
public:
    static constexpr std::string_view kProtocolVersion = "1.0";

    explicit ControlPlaneClient(std::unique_ptr<ConnIface> conn) noexcept;

    /// Full setup handshake: hello + register{mode}. `mode` is "local" for the
    /// LocalBackend (the production Pi path), "remote" for the RemoteBackend
    /// (Wave C), or "dev" for a developer/test connection that registers
    /// without an app-supervisor focus. `sessionToken` (base64url, no padding,
    /// ≥16 bytes decoded) is required by cubed when mode == "remote": it parks
    /// the token so the UDP handshake datagram (which carries the same token,
    /// raw) can be correlated to this admin session. Throws
    /// HandshakeFailedError / IncompatibleVersionError on rejection.
    void handshake(std::string_view appName, std::string_view mode = "local",
                   std::optional<std::string_view> sessionToken = std::nullopt);

    /// Register one framebuffer, passing its fd over SCM_RIGHTS. Throws on
    /// rejection. `format` is RGB565 for base/app layers (the default) and
    /// ARGB8888 for overlay layers (SDS v7 §5.13 — real alpha for `over`).
    void registerBuffer(std::uint32_t bufferId, int fd, std::uint32_t width,
                        std::uint32_t height, std::uint32_t stride, std::uint32_t size,
                        BufferFormat format = BufferFormat::Rgb565);

    /// Send describe + get-all and seed `store`. On EUNKNOWN (cubed has not
    /// implemented them yet) logs once and returns false — the caller runs
    /// with an empty store (graceful degradation, spec D13 / plan Wave C2).
    bool fetchInitialParams(std::string_view appName, class ParamStore& store);

    /// Send a present request (no fd). Returns false on transport error.
    /// `layer` targets a compositor overlay layer (the id returned by
    /// `acquireOverlay`); omitted or 0 presents into this connection's base
    /// layer (the v6 behaviour). SDS v7 §5.13, §6.1.
    bool sendPresent(std::uint64_t seq, std::uint32_t bufferId,
                     std::optional<std::uint32_t> layer = std::nullopt) noexcept;

    /// Acquire a client overlay layer over this connection's own base
    /// (`overlay.acquire`, SDS v7 §5.13/§6.1). `input` selects the input mode —
    /// `Modal` grabs non-reserved controller input to the overlay owner while
    /// shown (§5.7.1). `z` is the optional stacking order (daemon default 1 when
    /// nullopt). Returns the assigned layer id, or std::nullopt on a non-EPERM
    /// failure. Throws OverlayNotPermittedError if the client lacks overlay
    /// capability (EPERM). Setup/single-reader phase only (uses request()).
    [[nodiscard]] std::optional<std::uint32_t>
    acquireOverlay(OverlayInputMode input, std::optional<std::int32_t> z = std::nullopt);

    /// Release an overlay layer acquired with `acquireOverlay`
    /// (`overlay.release`). Returns true on an OK response. The owner also
    /// receives an `overlay.dismissed {reason:"released"}` event.
    bool releaseOverlay(std::uint32_t layer);

    /// Request a focus change to `app`, optionally carrying a transition hint
    /// (`launch` / `focus`, SDS v7 §5.13/§6.1). Absent transition ⇒ daemon
    /// default. Returns true on an OK response. Throws HandshakeFailedError on a
    /// closed connection (uses request()); intended for launcher-style clients.
    bool launchApp(std::string_view app, std::optional<TransitionSpec> transition = std::nullopt);
    bool focusApp(std::string_view app, std::optional<TransitionSpec> transition = std::nullopt);

    /// RemoteBackend setup: synchronously read inbound messages (dropping
    /// responses and non-bound events) until a frame_stream.bound event
    /// arrives or `timeout` elapses / the connection closes. Single-reader:
    /// call before the I/O thread is spawned. Returns the bound event, or
    /// std::nullopt on timeout / EOF.
    [[nodiscard]] std::optional<EvFrameStreamBound>
    awaitFrameStreamBound(std::chrono::milliseconds timeout) noexcept;

    /// Send a raw pre-encoded JSON message on the admin socket (no response
    /// awaited here). Returns false on transport error. Used for the
    /// fire-and-forget client.stats event.
    bool sendRaw(std::string_view payload) noexcept;

    /// Blocking receive of one inbound message (for the I/O thread). Returns
    /// std::nullopt on EOF or transport error.
    [[nodiscard]] std::optional<Inbound> receive() noexcept;

    /// Hand off the events that arrived during the synchronous setup phase
    /// (between register and the I/O thread starting). The setup request loop
    /// cannot dispatch events itself, so it parks the one-shot ones here for the
    /// I/O thread to replay before it begins reading the socket — otherwise a
    /// focus-gain payload re-delivered the instant the app's name binds (the
    /// cube#9 cold-path) is lost. Single-reader: call once from the I/O thread
    /// after setup completes; leaves the internal buffer empty.
    [[nodiscard]] std::vector<WireEvent> takePendingEvents() noexcept {
        return std::move(pendingEvents_);
    }

    [[nodiscard]] int fd() const noexcept { return conn_ ? conn_->fd() : -1; }

    /// Half-close the socket so a blocked `receive()` on the I/O thread
    /// returns EOF, allowing a clean shutdown.
    void shutdownConnection() noexcept;

private:
    /// Send a request and await the response with matching id, dropping any
    /// events that arrive in between. Throws HandshakeFailedError on EOF.
    WireResponse request(std::uint64_t id, std::string_view payload,
                         std::optional<int> ancillaryFd, std::string_view what);

    std::unique_ptr<ConnIface> conn_;
    std::uint64_t nextId_{1};
    bool loggedDescribeFallback_{false};
    /// One-shot events read by `request()` during setup, awaiting replay by the
    /// I/O thread (see `takePendingEvents`). Param events are excluded — the
    /// get-all in `fetchInitialParams` is their authority.
    std::vector<WireEvent> pendingEvents_;
};

}  // namespace cube::detail
