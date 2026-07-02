#include "RemoteBackend.h"

#include "FrameSocket.h"
#include "control/Codec.h"
#include "control/ControlPlaneClient.h"
#include "control/Journal.h"
#include "control/StreamConn.h"
#include "frontend/Frontend.h"
#include "frontend/Pack.h"
#include "proto/FrameHeader.h"
#include "proto/HandshakeDatagram.h"
#include "proto/SessionToken.h"
#include "schema/SchemaLoader.h"
#include "sensors/InputState.h"

#include <cube/CubeApp.h>
#include <cube/Errors.h>

#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <mutex>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <variant>

namespace cube::detail {

namespace {

using std::chrono::steady_clock;

/// State shared between the render thread (main) and the I/O thread.
struct Shared {
    std::mutex mutex;
    std::condition_variable cv;
    bool shutdown = false;
    bool bound = false;
    bool transportLost = false;
    std::uint32_t maxInflight = 0;
    std::chrono::milliseconds hardLiveness{std::chrono::seconds(30)};
    /// Bumped whenever cubed acks a frame (present.displayed); the render thread
    /// waits on this to honour the soft 250ms ack window.
    std::uint64_t ackSeq = 0;
    /// Last time any event arrived from cubed on the admin socket; drives the
    /// hard 30s liveness watchdog.
    steady_clock::time_point lastRemoteEvent = steady_clock::now();
    /// Soft-dropped frames (EAGAIN/ENOBUFS or send error) and the last seq sent;
    /// surfaced by the 1 Hz stats thread as client.stats.
    std::uint64_t droppedFrames = 0;
    std::uint64_t lastSeq = 0;
};

/// Process-global client.stats toggle (set by cube::publishStats via
/// setStatsEnabled). Read by the stats thread once per tick.
std::atomic<bool> g_statsEnabled{false};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

/// Snapshot the app's six faces and pack them into `dst` as RGB565.
void packInto(CubeApp& app, std::span<std::uint16_t> dst) {
    const std::array<Screen, 6> faces = {
        app.screen(ScreenNumber::left),  app.screen(ScreenNumber::front),
        app.screen(ScreenNumber::right), app.screen(ScreenNumber::back),
        app.screen(ScreenNumber::top),   app.screen(ScreenNumber::bottom),
    };
    packStripRGB565(faces, dst);
}

/// Build the 36-byte CUBH datagram for this session.
[[nodiscard]] proto::HandshakeDatagram makeHandshake(const proto::SessionTokenBytes& token) {
    proto::HandshakeDatagram h{};
    h.magic = proto::kHandshakeMagic;
    h.flags = 0;
    h.session_token = token;
    h.format_tag = proto::kFormatTagRgb565;
    h.width = static_cast<std::uint16_t>(kStripWidth);
    h.height = static_cast<std::uint16_t>(kStripHeight);
    h.expected_payload_bytes = static_cast<std::uint32_t>(kStripBytes);
    return h;
}

/// Drain inbound admin-socket messages until EOF / app.stopped. Runs on the
/// I/O thread (spawned only after the synchronous bound-wait completes, so the
/// admin socket stays single-reader during setup). Every received message
/// counts as remote liveness; present.displayed acks the render thread.
///
/// `self_name` is this app's registered name: `app.stopped` is a broadcast
/// cubed fans out to every connection, so we only tear down when *this* app
/// is the one being stopped (not when some other app stops).
void ioLoop(ControlPlaneClient& client, Shared& shared, ParamStore& store,
            const std::string& self_name) {
    while (true) {
        auto inbound = client.receive();
        if (!inbound.has_value()) {
            client.notifyConnectionClosed();  // wake any in-flight request() (R6.1)
            const std::lock_guard<std::mutex> lock(shared.mutex);
            shared.shutdown = true;
            shared.cv.notify_all();
            return;
        }
        if (auto* resp = std::get_if<WireResponse>(&*inbound)) {
            // Steady-state responses (launch/focus from the render thread) are
            // handed back to the blocked request(); still counts as liveness.
            client.deliverResponse(std::move(*resp));
            const std::lock_guard<std::mutex> lock(shared.mutex);
            shared.lastRemoteEvent = steady_clock::now();
            shared.cv.notify_all();
            continue;
        }
        const std::lock_guard<std::mutex> lock(shared.mutex);
        shared.lastRemoteEvent = steady_clock::now();
        const auto& ev = std::get<WireEvent>(*inbound);

        if (std::holds_alternative<EvPresentDisplayed>(ev)) {
            ++shared.ackSeq;  // a frame was displayed → ack the render thread
            shared.cv.notify_all();
        } else if (const auto* pc = std::get_if<EvParamChanged>(&ev)) {
            store.set(pc->key, pc->value);
        } else if (const auto* psc = std::get_if<EvParamsChanged>(&ev)) {
            store.setMany(psc->values);
        } else if (const auto* stopped = std::get_if<EvAppStopped>(&ev)) {
            // Only a stop targeting *this* app means "tear down"; broadcasts
            // about other apps stopping are informational (see LocalBackend).
            if (stopped->app == self_name) {
                shared.shutdown = true;
                shared.cv.notify_all();
                return;
            }
        }
        // Other events (input, power, …) still count as liveness above.
    }
}

/// Hard-liveness watchdog: if no remote-path message has arrived for
/// shared.hardLiveness, mark the transport lost so the render thread tears
/// down with FrameTransportLostError (spec §5.2, exit 2).
[[nodiscard]] bool stopRequested(const Shared& shared) {
    // shutdown / transportLost are mutated by other threads under shared.mutex;
    // cppcheck's single-threaded flow analysis cannot see that, so isolate the
    // read here where the caller already holds the lock.
    return shared.shutdown || shared.transportLost;  // cppcheck-suppress knownConditionTrueFalse
}

void watchdogLoop(Shared& shared) {
    std::unique_lock<std::mutex> lock(shared.mutex);
    while (!stopRequested(shared)) {
        const auto deadline = shared.lastRemoteEvent + shared.hardLiveness;
        if (shared.cv.wait_until(lock, deadline, [&] { return stopRequested(shared); })) {
            return;  // clean shutdown or already lost
        }
        // Timed out: re-check against the latest lastRemoteEvent (it may have
        // advanced while we waited).
        if (steady_clock::now() - shared.lastRemoteEvent >= shared.hardLiveness) {
            shared.transportLost = true;
            shared.cv.notify_all();
            return;
        }
    }
}

/// 1 Hz client.stats emitter (spec §5.11 / §6.2). Wakes once per second (or on
/// shutdown), and — when stats publishing is enabled via cube::publishStats —
/// sends a fire-and-forget client.stats event on the admin socket carrying the
/// soft-drop count and last seq. video_latency_us is omitted: present-to-display
/// latency is not yet measured on the remote path (see deliverable notes).
void statsLoop(ControlPlaneClient& client, Shared& shared, const std::string& appName) {
    std::unique_lock<std::mutex> lock(shared.mutex);
    while (!stopRequested(shared)) {
        if (shared.cv.wait_for(lock, std::chrono::seconds(1),
                               [&] { return stopRequested(shared); })) {
            return;  // shutdown / transport lost
        }
        if (!statsEnabled()) {
            continue;
        }
        const std::uint64_t dropped = shared.droppedFrames;
        const std::uint64_t lastSeq = shared.lastSeq;
        lock.unlock();
        const std::string msg = codec::encodeClientStats(appName, dropped, lastSeq, std::nullopt);
        (void)client.sendRaw(msg);  // fire-and-forget; transport loss handled elsewhere
        lock.lock();
    }
}

}  // namespace

void setStatsEnabled(bool enabled) noexcept { g_statsEnabled.store(enabled); }
[[nodiscard]] bool statsEnabled() noexcept { return g_statsEnabled.load(); }

RemoteBackend::RemoteBackend(std::string adminSocketPath, std::string frameHost)
    : adminSocketPath_(std::move(adminSocketPath)), frameHost_(std::move(frameHost)) {}

RemoteBackend::RemoteBackend(std::string adminSocketPath, std::string frameHost, Timeouts timeouts)
    : adminSocketPath_(std::move(adminSocketPath)),
      frameHost_(std::move(frameHost)),
      timeouts_(timeouts) {}

int RemoteBackend::run(CubeApp& app) {
    // ── Setup phase (exceptions propagate to cube::run → caller's main) ──────
    ControlPlaneClient client{std::make_unique<StreamConn>(StreamConn::connect(adminSocketPath_))};
    const FrameSocket frameSock = FrameSocket::connect(frameHost_);

    const proto::SessionTokenBytes token = proto::generateSessionToken();
    const std::string tokenB64 = proto::base64UrlNoPad(token);
    client.handshake(app.name(), "remote", tokenB64);

    // Send the CUBH handshake datagram on the UDP channel.
    const proto::HandshakeDatagram hd = makeHandshake(token);
    const auto hdBytes = std::bit_cast<std::array<std::byte, proto::kHandshakeBytes>>(hd);
    if (frameSock.sendFrame(std::span<const std::byte>{hdBytes}, std::span<const std::byte>{}) < 0) {
        throw HandshakeFailedError{"failed to send CUBH handshake datagram"};
    }

    // Synchronously await frame_stream.bound (single-reader: no I/O thread yet,
    // so this can't race fetchInitialParams below for admin-socket datagrams).
    const auto bound = client.awaitFrameStreamBound(timeouts_.bound);
    if (!bound.has_value()) {
        throw HandshakeFailedError{"timed out waiting for frame_stream.bound"};
    }

    Frontend& frontend = app.frontendInternal();
    // Seed schema defaults first so every param has a value even when cubed
    // doesn't know the app yet (ENOAPP — schema/manifest not installed on Pi).
    seedFromSchemaFile(*frontend.paramStore());
    // Override with live values from cubed if available.
    client.fetchInitialParams(app.name(), *frontend.paramStore());
    app.onStart();  // setup-phase: exceptions propagate

    // ── Steady state ─────────────────────────────────────────────────────────
    Shared shared;
    shared.bound = true;
    shared.maxInflight = bound->max_inflight;
    shared.hardLiveness = timeouts_.hardLiveness;
    shared.lastRemoteEvent = steady_clock::now();

    std::string self_name{app.name()};
    // From here the I/O thread is the sole admin-socket reader; steady-state
    // request() calls block on the condvar and are serviced by ioLoop (R6.1).
    client.enableAsyncMode();
    std::thread io([&] { ioLoop(client, shared, *frontend.paramStore(), self_name); });
    std::thread watchdog([&] { watchdogLoop(shared); });
    std::thread stats([&] { statsLoop(client, shared, self_name); });

    // We pace at effective inflight=1: send a frame, then wait up to 250ms for
    // a present.displayed ack before sending the next (the soft window keeps us
    // from stalling when cubed sends no ack — e.g. a headless remote session).
    // cubed's UDP receiver does drain-to-latest, so over-sending past
    // max_inflight is dropped harmlessly there; honouring a larger window for
    // throughput is a future optimisation. `bound->max_inflight` is recorded in
    // shared state for that and for diagnostics.
    int exit_code = 0;
    std::uint64_t seq = 0;
    std::uint64_t lastAckSeen = 0;
    std::array<std::uint16_t, kStripPixels> pixelBuf{};
    bool transportLost = false;

    while (true) {
        {
            const std::lock_guard<std::mutex> lock(shared.mutex);
            if (stopRequested(shared)) {
                transportLost = shared.transportLost;
                break;
            }
        }

        globalInput().latch();
        frontend.publishSnapshot();
        bool keep = true;
        try {
            keep = app.loop();
        } catch (const std::exception& e) {
            journalLog(LogLevel::error, "loop", std::string{"app loop threw: "} + e.what());
            exit_code = 3;
            break;
        }
        if (!keep) {
            break;
        }

        packInto(app, std::span<std::uint16_t>{pixelBuf});

        proto::FrameHeader hdr{};
        hdr.magic = proto::kFrameHeaderMagic;
        hdr.seq = static_cast<std::uint32_t>(seq);
        hdr.reserved2 = 0;
        hdr.reserved = 0;
        const auto hdrBytes = std::bit_cast<std::array<std::byte, proto::kFrameHeaderBytes>>(hdr);
        const std::span<const std::byte> payload{
            reinterpret_cast<const std::byte*>(pixelBuf.data()),  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
            pixelBuf.size() * sizeof(std::uint16_t)};

        const bool dropped =
            frameSock.sendFrame(std::span<const std::byte>{hdrBytes}, payload) < 0;
        {
            const std::lock_guard<std::mutex> lock(shared.mutex);
            if (dropped) {
                ++shared.droppedFrames;  // EAGAIN/ENOBUFS (or any send error): soft drop
            }
            shared.lastSeq = seq;
        }
        ++seq;

        // Soft ack wait: block up to 250ms for cubed to display a frame, but
        // never stall the loop. Also bail on shutdown / hard transport loss.
        {
            std::unique_lock<std::mutex> lock(shared.mutex);
            shared.cv.wait_for(lock, timeouts_.softAck, [&] {
                return shared.ackSeq > lastAckSeen || stopRequested(shared);
            });
            lastAckSeen = shared.ackSeq;
            if (stopRequested(shared)) {
                transportLost = shared.transportLost;
                break;
            }
        }
    }

    // ── Shutdown ─────────────────────────────────────────────────────────────
    {
        const std::lock_guard<std::mutex> lock(shared.mutex);
        shared.shutdown = true;
        shared.cv.notify_all();  // wake the watchdog
    }
    client.shutdownConnection();
    if (io.joinable()) {
        io.join();
    }
    if (watchdog.joinable()) {
        watchdog.join();
    }
    if (stats.joinable()) {
        stats.join();
    }

    try {
        app.onStop();
    } catch (...) {  // NOLINT(bugprone-empty-catch) — onStop is best-effort
    }

    if (transportLost) {
        throw FrameTransportLostError{"remote frame transport lost (no liveness for 30s)"};
    }
    return exit_code;
}

}  // namespace cube::detail
