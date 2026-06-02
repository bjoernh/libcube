#include "LocalBackend.h"

#include "control/BufferPool.h"
#include "control/ControlPlaneClient.h"
#include "control/SeqpacketConn.h"
#include "control/Journal.h"
#include "frontend/Frontend.h"
#include "frontend/Pack.h"
#include "sensors/InputState.h"

#include <cube/CubeApp.h>
#include <cube/Errors.h>

#include <algorithm>
#include <array>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <mutex>
#include <span>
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

/// Best-effort normaliser for raw evdev abs values. cubed forwards raw values
/// without per-axis ranges, so we assume the common signed-16 stick range; the
/// D-pad arrives as a hat and is exact. Analog triggers over LocalBackend are
/// therefore approximate (no Wave D app relies on them).
constexpr float kAbsNorm = 32767.0F;

/// Route one cubed input code ("btn_a", "abs_x", "abs_hat0x", …) into the
/// global InputState. Unmapped codes (mouse buttons, system keys) are ignored.
void applyInputCode(std::string_view code, std::int32_t value) {
    InputState& in = globalInput();
    if (code == "abs_hat0x") {
        in.feedHatX(value);
    } else if (code == "abs_hat0y") {
        in.feedHatY(value);
    } else if (code == "abs_x") {
        float val = 0.0F;
        if (value >= 0 && value <= 255) {
            val = static_cast<float>(value - 127) / 127.0F;
        } else {
            val = static_cast<float>(value) / kAbsNorm;
        }
        in.feedAxis(Axis::LeftX, val);
        in.feedButton(Btn::DPadLeft, val < -0.5F);
        in.feedButton(Btn::DPadRight, val > 0.5F);
    } else if (code == "abs_y") {
        float val = 0.0F;
        if (value >= 0 && value <= 255) {
            val = static_cast<float>(value - 127) / 127.0F;
        } else {
            val = static_cast<float>(value) / kAbsNorm;
        }
        in.feedAxis(Axis::LeftY, val);
        in.feedButton(Btn::DPadUp, val < -0.5F);
        in.feedButton(Btn::DPadDown, val > 0.5F);
    } else if (const auto btn = btnFromWireName(code)) {
        in.feedButton(*btn, value != 0);
    } else if (const auto axis = axisFromWireName(code)) {
        in.feedAxis(*axis, static_cast<float>(value) / kAbsNorm);
    }
}

/// Drain inbound messages until EOF / app.stopped (for *this* app). Runs on
/// the I/O thread. `self_name` is this app's registered name: `app.stopped`
/// is a broadcast lifecycle notification cubed fans out to every connection,
/// so a persistent app (e.g. the launcher) must ignore stops for *other*
/// apps and only tear down when it is itself the one being stopped.
void ioLoop(ControlPlaneClient& client, Shared& shared, ParamStore& store,
            const std::string& self_name) {
    while (true) {
        auto inbound = client.receive();
        if (!inbound.has_value()) {
            const std::lock_guard<std::mutex> lock(shared.mutex);
            shared.shutdown = true;
            shared.cv.notify_all();
            return;
        }
        if (std::holds_alternative<WireResponse>(*inbound)) {
            continue;  // no outstanding synchronous requests after setup
        }
        const auto& ev = std::get<WireEvent>(*inbound);

        if (const auto* rel = std::get_if<EvBufferRelease>(&ev)) {
            const std::lock_guard<std::mutex> lock(shared.mutex);
            const int slot = shared.pool->slotForBufferId(rel->buffer_id);
            if (slot >= 0) {
                shared.pool->setState(static_cast<std::size_t>(slot), BufferState::free);
                shared.cv.notify_all();
            }
        } else if (const auto* pc = std::get_if<EvParamChanged>(&ev)) {
            store.set(pc->key, pc->value);
        } else if (const auto* psc = std::get_if<EvParamsChanged>(&ev)) {
            store.setMany(psc->values);
        } else if (const auto* ie = std::get_if<EvInputEvent>(&ev)) {
            applyInputCode(ie->code, ie->value);
        } else if (const auto* is = std::get_if<EvInputSnapshot>(&ev)) {
            // cubed emits a snapshot on focus gain and on (re)connect; a named
            // device means a controller is present, so treat it as connected.
            // This is the focus-gain path, where no fresh device_state precedes
            // the snapshot.
            if (!is->device.empty()) {
                globalInput().setConnected(true);
            }
            for (const auto& [code, val] : is->keys) {
                applyInputCode(code, val);
            }
            for (const auto& [code, val] : is->abs) {
                applyInputCode(code, val);
            }
        } else if (const auto* ds = std::get_if<EvInputDeviceState>(&ev)) {
            // Authoritative controller connect/disconnect (SYS §5.7.1). Without
            // this, connected_ is stuck at its disconnected default under cubed
            // and every Joystick::isConnected() returns false on the cube even
            // with a pad attached.
            globalInput().setConnected(ds->connected);
            if (!ds->connected) {
                globalInput().clearEdges();
            }
        } else if (std::holds_alternative<EvInputDropped>(ev)) {
            globalInput().clearEdges();
        } else if (const auto* stopped = std::get_if<EvAppStopped>(&ev)) {
            // Only a stop targeting *this* app means "tear down". Broadcasts
            // about other apps stopping are informational and must be ignored
            // (otherwise the persistent launcher exits the moment any app it
            // launched is stopped — e.g. by single-foreground replacement).
            if (stopped->app == self_name) {
                const std::lock_guard<std::mutex> lock(shared.mutex);
                shared.shutdown = true;
                shared.cv.notify_all();
                return;
            }
        }
        // present.displayed / power.state: ignored in Wave B (latency lands later).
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
    std::thread io([&] { ioLoop(client, shared, *frontend.paramStore(), self_name); });

    int exit_code = 0;
    std::uint64_t seq = 0;
    bool stop = false;
    while (!stop) {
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
