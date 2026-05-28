#include "LocalBackend.h"

#include "control/BufferPool.h"
#include "control/ControlPlaneClient.h"
#include "control/Journal.h"
#include "frontend/Frontend.h"
#include "frontend/Pack.h"

#include <cube/CubeApp.h>
#include <cube/Errors.h>

#include <algorithm>
#include <array>
#include <condition_variable>
#include <cstdint>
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

/// Drain inbound messages until EOF / app.stopped. Runs on the I/O thread.
void ioLoop(ControlPlaneClient& client, Shared& shared, ParamStore& store) {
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
        } else if (std::holds_alternative<EvAppStopped>(ev)) {
            const std::lock_guard<std::mutex> lock(shared.mutex);
            shared.shutdown = true;
            shared.cv.notify_all();
            return;
        }
        // present.displayed / input.* / power.state: ignored in Wave B
        // (input wiring + latency land in later cycles).
    }
}

/// Snapshot the app's six faces and pack them into `dst` as RGB565.
void packInto(CubeApp& app, std::span<std::uint16_t> dst) {
    const std::array<Screen, 6> faces = {
        app.screen(ScreenNumber::front), app.screen(ScreenNumber::right),
        app.screen(ScreenNumber::back),  app.screen(ScreenNumber::left),
        app.screen(ScreenNumber::top),   app.screen(ScreenNumber::bottom),
    };
    packStripRGB565(faces, dst);
}

}  // namespace

LocalBackend::LocalBackend(std::string socketPath) : socketPath_(std::move(socketPath)) {}

int LocalBackend::run(CubeApp& app) {
    // ── Setup phase (exceptions propagate to cube::run → caller's main) ──────
    ControlPlaneClient client{SeqpacketConn::connect(socketPath_)};
    client.handshake(app.name());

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

    std::thread io([&] { ioLoop(client, shared, *frontend.paramStore()); });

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
