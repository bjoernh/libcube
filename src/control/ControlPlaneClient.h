#pragma once

#include "Codec.h"
#include "ConnIface.h"
#include "Messages.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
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
    /// nullopt). Returns the assigned layer id. Throws OverlayNotPermittedError
    /// (EPERM), OverlayBusyError (EBUSY — overlay cap reached), or
    /// OverlayRequestError (EBADREQ/ETYPE, or an OK carrying no usable layer id).
    /// Thread-safe once the I/O thread owns the socket (R6.1): callable from the
    /// render thread at any time.
    [[nodiscard]] std::optional<std::uint32_t>
    acquireOverlay(OverlayInputMode input, std::optional<std::int32_t> z = std::nullopt);

    /// Release an overlay layer acquired with `acquireOverlay`
    /// (`overlay.release`). Returns true on an OK response. Thread-safe (R6.1).
    /// NOTE: cubed does NOT emit an `overlay.dismissed` back to the releaser on
    /// its own release — the releaser already knows (the only dismissal emitter
    /// is the focus-loss / blank path in cubed's input_wiring/focus.rs). A
    /// dismissal with reason `released` reaches an owner only on an involuntary
    /// teardown of a still-held layer (e.g. owner-disconnect sweep), never as an
    /// ack of this call.
    bool releaseOverlay(std::uint32_t layer);

    /// Request a focus change to `app`, optionally carrying a transition hint
    /// (`launch` / `focus`, SDS v7 §5.13/§6.1). Absent transition ⇒ daemon
    /// default. Returns true on an OK response. Thread-safe (R6.1); intended for
    /// launcher-style clients driving focus from the render thread.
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

    // ── R6.1: steady-state request correlation ──────────────────────────────
    // During setup a single thread both sends requests and reads the socket, so
    // `request()` reads its own reply inline. Once steady state begins the I/O
    // thread is the sole socket reader; a `request()` issued from the render
    // thread then must NOT read the socket (that would race the I/O thread).
    // Instead it parks a pending slot keyed by id and blocks on a condvar; the
    // I/O thread hands the matching response back via `deliverResponse`. This
    // makes acquireOverlay/releaseOverlay/launchApp/focusApp safe from any
    // thread at any time.

    /// Flip into steady state: the caller guarantees a single background reader
    /// (the I/O thread) now owns the socket and will feed `deliverResponse` /
    /// `notifyConnectionClosed`. Call once, before spawning that thread.
    void enableAsyncMode() noexcept { asyncMode_.store(true); }

    /// Hand a decoded response to a waiting `request()` (I/O thread). A response
    /// with no waiter (none outstanding) is dropped.
    void deliverResponse(WireResponse resp);

    /// Wake every in-flight `request()` with a connection-closed error (I/O
    /// thread, on EOF/transport loss) so no caller blocks until its timeout.
    void notifyConnectionClosed() noexcept;

private:
    /// Send a request and await its response by id. During setup this reads the
    /// socket inline; in steady state (`asyncMode_`) it blocks on the condvar
    /// until the I/O thread delivers, bounded by `timeout`. Throws
    /// HandshakeFailedError on EOF and ControlRequestTimeoutError on deadline.
    WireResponse request(std::uint64_t id, std::string_view payload,
                         std::optional<int> ancillaryFd, std::string_view what,
                         std::chrono::milliseconds timeout = kDefaultRequestTimeout);

    /// Steady-state request deadline: long enough to absorb a busy daemon, short
    /// enough that the render loop cannot wedge past systemd's stop window.
    static constexpr std::chrono::milliseconds kDefaultRequestTimeout{5000};

    /// One pending steady-state request. `response` is set by the I/O thread
    /// when the matching id arrives; `closed` is set if the connection dies
    /// first. Either wakes the blocked caller.
    struct PendingRequest {
        std::optional<WireResponse> response;
        bool closed{false};
    };

    std::unique_ptr<ConnIface> conn_;
    std::atomic<std::uint64_t> nextId_{1};
    std::atomic<bool> asyncMode_{false};
    bool loggedDescribeFallback_{false};
    /// One-shot events read by `request()` during setup, awaiting replay by the
    /// I/O thread (see `takePendingEvents`). Param events are excluded — the
    /// get-all in `fetchInitialParams` is their authority.
    std::vector<WireEvent> pendingEvents_;
    /// In-flight steady-state requests, keyed by id (R6.1).
    std::mutex reqMutex_;
    std::condition_variable reqCv_;
    std::map<std::uint64_t, PendingRequest> pending_;
};

}  // namespace cube::detail
