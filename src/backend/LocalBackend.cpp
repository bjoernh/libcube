#include "LocalBackend.h"

#include "control/BufferPool.h"
#include "control/ControlPlaneClient.h"
#include "control/OverlayRegistry.h"
#include "control/SeqpacketConn.h"
#include "control/Journal.h"
#include "frontend/Frontend.h"
#include "frontend/Pack.h"
#include "sensors/InputState.h"

#include <cube/CubeApp.h>
#include <cube/Errors.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>

namespace cube::detail {

namespace {

/// State shared between the render thread (main) and the I/O thread.
struct Shared {
    std::mutex mutex;
    std::condition_variable cv;
    bool shutdown = false;
    BufferPool* pool = nullptr;
};

/// Scale for axis values. The upstream gamepad profile (cube-input) now reads
/// each device's EVIOCGABS range and rescales every axis to signed full-scale
/// before it reaches us, so a fixed divisor is correct here; hat→D-pad folding
/// likewise happens in the profile, not in this backend.
constexpr float kAbsNorm = 32767.0F;

/// Whether CUBE_INPUT_DEBUG is set to a truthy value. When on, the input path
/// traces every inbound connectivity event and decoded code to the journal
/// (LogLevel::debug, SYSLOG_IDENTIFIER=libcube) — the consumer-side mirror of
/// cubed's CUBED_INPUT_DEBUG, for diagnosing what cubed actually delivers (e.g.
/// raw `abs_x=255` vs a folded `right`, or a missing `input.player_connected`).
/// Read once and cached; an empty value or "0"/"false"/"off"/"no" means off.
[[nodiscard]] bool inputDebugEnabled() noexcept {
    static const bool enabled = [] {
        const char* v = std::getenv("CUBE_INPUT_DEBUG");
        if (v == nullptr || v[0] == '\0') {
            return false;
        }
        const std::string_view s{v};
        return s != "0" && s != "false" && s != "off" && s != "no";
    }();
    return enabled;
}

/// "p{player} {code}={value}" — the common prefix for a traced code. Only built
/// on the debug path, so the std::string allocation never happens in release.
[[nodiscard]] std::string traceCode(unsigned player, std::string_view code, std::int32_t value) {
    return "p" + std::to_string(player) + " " + std::string{code} + "=" + std::to_string(value);
}

/// Route one cubed input code ("btn_a", "abs_x", …) into the given player's
/// InputState. Buttons and axes are applied verbatim — per-model normalization
/// and hat→D-pad folding happen upstream in the profile. Unmapped codes (mouse
/// buttons, system keys, …) are ignored. With CUBE_INPUT_DEBUG set, the decode
/// outcome (which button/axis, or "ignored") is traced so a raw-axis vs folded-
/// D-pad mismatch (cube#9) is visible from libcube's side.
void applyInputCode(std::string_view code, std::int32_t value, unsigned player = 0) {
    InputState& in = globalInput(player);
    if (const auto btn = btnFromWireName(code)) {
        in.feedButton(*btn, value != 0);
        if (inputDebugEnabled()) {
            journalLog(LogLevel::debug, "input.code",
                       traceCode(player, code, value) + (value != 0 ? " -> btn down" : " -> btn up"));
        }
    } else if (const auto axis = axisFromWireName(code)) {
        const float norm = static_cast<float>(value) / kAbsNorm;
        in.feedAxis(*axis, norm);
        if (inputDebugEnabled()) {
            journalLog(LogLevel::debug, "input.code",
                       traceCode(player, code, value) + " -> axis norm=" + std::to_string(norm));
        }
    } else if (inputDebugEnabled()) {
        journalLog(LogLevel::debug, "input.code", traceCode(player, code, value) + " -> ignored (unmapped)");
    }
}

/// Dispatch one decoded event to the app-visible state (param store, global
/// input, buffer pool). Returns true iff this event means "tear down" — i.e. an
/// `app.stopped` naming *this* app — in which case `shared.shutdown` has been
/// set and the caller should stop. `self_name` is this app's registered name.
bool handleEvent(const WireEvent& ev, Shared& shared, ParamStore& store,
                 const std::string& self_name) {
    if (const auto* rel = std::get_if<EvBufferRelease>(&ev)) {
            // R6.5: route the release by buffer-id namespace. Overlay buffers
            // live in the SDK-owned high namespace; freeing one must NEVER touch
            // the base BufferPool (that would poison a base slot). Base ids go to
            // the pool; overlay ids go to the overlay registry so an OverlaySession
            // can recycle the buffer.
            if (isOverlayBufferId(rel->buffer_id)) {
                globalOverlayRegistry().markBufferFree(rel->buffer_id);
            } else {
                const std::lock_guard<std::mutex> lock(shared.mutex);
                const int slot = shared.pool->slotForBufferId(rel->buffer_id);
                if (slot >= 0) {
                    shared.pool->setState(static_cast<std::size_t>(slot), BufferState::free);
                    shared.cv.notify_all();
                }
            }
        } else if (const auto* dm = std::get_if<EvOverlayDismissed>(&ev)) {
            // R6.2: cubed took an overlay layer away (focus loss, blank, …).
            // Record it in the overlay registry so the owning OverlaySession /
            // cube::Overlay handle sees dismissed()==true and stops presenting.
            globalOverlayRegistry().markDismissed(
                dm->layer, overlayDismissReasonFromWire(dm->reason));
        } else if (const auto* pc = std::get_if<EvParamChanged>(&ev)) {
            store.set(pc->key, pc->value);
        } else if (const auto* psc = std::get_if<EvParamsChanged>(&ev)) {
            store.setMany(psc->values);
        } else if (const auto* ie = std::get_if<EvInputEvent>(&ev)) {
            applyInputCode(ie->code, ie->value, ie->player);
        } else if (const auto* is = std::get_if<EvInputSnapshot>(&ev)) {
            // cubed emits a snapshot on focus gain and on (re)connect, tagged
            // with the player slot it describes; a named device means that slot
            // has a controller, so treat it as connected. This is the focus-gain
            // path, where no fresh player_connected precedes the snapshot.
            if (inputDebugEnabled()) {
                journalLog(LogLevel::debug, "input.snapshot",
                           "p" + std::to_string(static_cast<unsigned>(is->player)) + " device='" +
                               is->device + "' keys=" + std::to_string(is->keys.size()) +
                               " abs=" + std::to_string(is->abs.size()) +
                               " -> connected=" + (is->device.empty() ? "false" : "true"));
            }
            if (!is->device.empty()) {
                globalInput(is->player).setConnected(true);
            }
            for (const auto& [code, val] : is->keys) {
                applyInputCode(code, val, is->player);
            }
            for (const auto& [code, val] : is->abs) {
                applyInputCode(code, val, is->player);
            }
        } else if (const auto* conn = std::get_if<EvInputPlayerConnected>(&ev)) {
            // Authoritative per-player connect (cube-gamepad "Wire-format
            // changes"). The multiplayer pump emits THIS — not device_state — so
            // without handling it every Joystick(slot).isConnected() is stuck
            // false on the cube and games gating input on it run all-AI.
            if (inputDebugEnabled()) {
                journalLog(LogLevel::debug, "input.player_connected",
                           "p" + std::to_string(static_cast<unsigned>(conn->player)) + " name='" +
                               conn->name + "' vid_pid='" + conn->vid_pid + "'");
            }
            globalInput(conn->player).setConnected(true);
        } else if (const auto* disc = std::get_if<EvInputPlayerDisconnected>(&ev)) {
            if (inputDebugEnabled()) {
                journalLog(LogLevel::debug, "input.player_disconnected",
                           "p" + std::to_string(static_cast<unsigned>(disc->player)));
            }
            globalInput(disc->player).setConnected(false);
            globalInput(disc->player).clearEdges();
        } else if (const auto* ds = std::get_if<EvInputDeviceState>(&ev)) {
            // Legacy single-controller connect/disconnect (SYS §5.7.1): the
            // pre-multiplayer / --input-device path that targets slot 0 only.
            if (inputDebugEnabled()) {
                journalLog(LogLevel::debug, "input.device_state",
                           "device='" + ds->device +
                               "' connected=" + (ds->connected ? "true" : "false"));
            }
            globalInput().setConnected(ds->connected);
            if (!ds->connected) {
                globalInput().clearEdges();
            }
        } else if (const auto* dr = std::get_if<EvInputDropped>(&ev)) {
            if (inputDebugEnabled()) {
                journalLog(LogLevel::debug, "input.dropped",
                           "p" + std::to_string(static_cast<unsigned>(dr->player)) +
                               " since_seq=" + std::to_string(dr->since_seq));
            }
            globalInput(dr->player).clearEdges();
        } else if (const auto* stopped = std::get_if<EvAppStopped>(&ev)) {
            // Only a stop targeting *this* app means "tear down". Broadcasts
            // about other apps stopping are informational and must be ignored
            // (otherwise the persistent launcher exits the moment any app it
            // launched is stopped — e.g. by single-foreground replacement).
            if (stopped->app == self_name) {
                const std::lock_guard<std::mutex> lock(shared.mutex);
                shared.shutdown = true;
                shared.cv.notify_all();
                return true;
            }
        }
    // present.displayed / power.state: ignored in Wave B (latency lands later).
    return false;
}

/// Drain inbound messages until EOF / app.stopped (for *this* app). Runs on
/// the I/O thread. First replays any events parked during the synchronous setup
/// phase (the cube#9 focus-gain payload that cubed re-delivers the moment this
/// app's name binds — see ControlPlaneClient::takePendingEvents) so a pad seated
/// before launch is not lost, then reads live events from the socket.
void ioLoop(ControlPlaneClient& client, Shared& shared, ParamStore& store,
            const std::string& self_name) {
    for (const auto& ev : client.takePendingEvents()) {
        if (handleEvent(ev, shared, store, self_name)) {
            return;  // stopped during setup (shutdown already signalled)
        }
    }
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
            // Steady-state responses (overlay.acquire/release, launch, focus from
            // the render thread) are handed back to the blocked request() (R6.1).
            client.deliverResponse(std::move(*resp));
            continue;
        }
        if (handleEvent(std::get<WireEvent>(*inbound), shared, store, self_name)) {
            return;
        }
    }
}

/// Snapshot the app's six faces and pack them into `dst` as RGB565.
void packInto(CubeApp& app, std::span<std::uint16_t> dst) {
    const std::array<Screen, 6> faces = {
        app.screen(ScreenNumber::left),  app.screen(ScreenNumber::front),
        app.screen(ScreenNumber::right), app.screen(ScreenNumber::back),
        app.screen(ScreenNumber::top),   app.screen(ScreenNumber::bottom),
    };
    packStripRGB565(faces, dst);
}

}  // namespace

LocalBackend::LocalBackend(std::string socketPath) : socketPath_(std::move(socketPath)) {}

int LocalBackend::run(CubeApp& app) {
    if (inputDebugEnabled()) {
        journalLog(LogLevel::debug, "input",
                   "CUBE_INPUT_DEBUG active: tracing input events for app '" +
                       std::string{app.name()} + "'");
    }
    // ── Setup phase (exceptions propagate to cube::run → caller's main) ──────
    ControlPlaneClient client{std::make_unique<SeqpacketConn>(SeqpacketConn::connect(socketPath_))};
    std::string mode = "local";
    const char* env_mode = std::getenv("CUBE_REGISTRATION_MODE");
    if (env_mode != nullptr && env_mode[0] != '\0') {
        mode = env_mode;
    } else if (app.name() == "launcher") {
        mode = "dev";
    }
    client.handshake(app.name(), mode);

    BufferPool pool = BufferPool::create();
    for (std::size_t i = 0; i < pool.count(); ++i) {
        client.registerBuffer(pool.bufferId(i), pool.fd(i), kStripWidth, kStripHeight,
                              kStripWidth * static_cast<std::uint32_t>(sizeof(std::uint16_t)),
                              static_cast<std::uint32_t>(BufferPool::kBytes));
    }

    Frontend& frontend = app.frontendInternal();
    client.fetchInitialParams(app.name(), *frontend.paramStore());

    app.onStart();  // setup-phase: exceptions propagate

    // ── Steady state ─────────────────────────────────────────────────────────
    Shared shared;
    shared.pool = &pool;

    std::string self_name{app.name()};
    // From here the I/O thread is the sole socket reader; steady-state request()
    // calls block on the condvar and are serviced by ioLoop (R6.1).
    client.enableAsyncMode();
    std::thread io([&] { ioLoop(client, shared, *frontend.paramStore(), self_name); });

    int exit_code = 0;
    std::uint64_t seq = 0;
    bool stop = false;
    while (!stop) {
        // Wall-clock frame start, captured before the back-pressure wait so a
        // cube that cannot keep up (the wait alone exceeds the period) adds no
        // extra sleep — back-pressure stays the ceiling. See the pacing sleep
        // at the end of the loop.
        const auto frame_start = std::chrono::steady_clock::now();
        int slot = -1;
        {
            std::unique_lock<std::mutex> lock(shared.mutex);
            shared.cv.wait(lock, [&] { return shared.shutdown || pool.firstFree() >= 0; });
            if (shared.shutdown) {
                break;
            }
            slot = pool.firstFree();
        }

        globalInput().latch();
        frontend.publishSnapshot();
        bool keep = true;
        try {
            keep = app.loop();
        } catch (const std::exception& e) {
            journalLog(LogLevel::error, "loop", std::string{"app loop threw: "} + e.what());
            exit_code = 3;
            stop = true;
            break;
        }
        if (!keep) {
            break;
        }

        packInto(app, std::span<std::uint16_t>{pool.pixels(static_cast<std::size_t>(slot)),
                                               kStripPixels});
        {
            const std::lock_guard<std::mutex> lock(shared.mutex);
            pool.setState(static_cast<std::size_t>(slot), BufferState::submitted);
        }
        if (!client.sendPresent(seq, pool.bufferId(static_cast<std::size_t>(slot)))) {
            journalLog(LogLevel::error, "present", "present send failed; tearing down");
            exit_code = 2;
            break;
        }
        ++seq;

        // Frame pacing — parity with SdlBackend (src/backend/SdlBackend.cpp).
        // The production path is otherwise paced *only* by buffer-release
        // back-pressure, which is not a stable cadence across a focus handoff:
        // cubed's latest-frame-wins ledger Replaced-releases a burst of frames
        // right after focus is gained, so without a wall-clock floor a
        // per-frame libcube animation fast-forwards for the ~1-2 s it takes the
        // pipeline back-pressure to settle. Sleeping out the remainder of the
        // app's frame period makes animation speed track getFps() regardless of
        // release cadence; when the cube cannot keep up, `elapsed` already
        // exceeds `period` and no sleep is added (back-pressure dominates).
        // Nanosecond period so the cadence is exact: integer-millisecond
        // rounding turned 60 fps into 1000/60 = 16 ms ⇒ 62.5 fps (R6.7). The
        // steady_clock tick is sub-ms, so subtracting an ns period paces true.
        const auto period =
            std::chrono::nanoseconds{1'000'000'000 / std::max(1, app.getFps())};
        const auto elapsed = std::chrono::steady_clock::now() - frame_start;
        if (elapsed < period) {
            std::this_thread::sleep_for(period - elapsed);
        }
    }

    // ── Shutdown ─────────────────────────────────────────────────────────────
    {
        const std::lock_guard<std::mutex> lock(shared.mutex);
        shared.shutdown = true;
    }
    client.shutdownConnection();
    if (io.joinable()) {
        io.join();
    }

    try {
        app.onStop();
    } catch (...) {  // NOLINT(bugprone-empty-catch) — onStop is best-effort
    }
    return exit_code;
}

}  // namespace cube::detail
