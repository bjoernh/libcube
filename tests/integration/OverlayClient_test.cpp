// R6.8 — SDK-boundary overlay tests driven against a fake cubed over a
// SOCK_SEQPACKET socketpair. Covers the reachability/safety fixes the 2026-07-02
// review flagged:
//
//   • R6.1  thread-safe request path: a concurrency hammer that issues
//           acquire/release/focus/launch/present from many threads at once while
//           a reader thread services responses — the old read-until-my-id
//           request() would deadlock (two readers) or misattribute a response.
//   • R6.6  error taxonomy: EPERM→OverlayNotPermittedError, EBUSY→OverlayBusyError,
//           EBADREQ/ETYPE→OverlayRequestError, malformed-OK→OverlayRequestError;
//           a buffer.register failure after acquire RELEASES the layer (no leak).
//   • R6.2  dismissal handoff: an overlay.dismissed routed into the registry makes
//           the RAII cube::Overlay handle report dismissed()/dismissReason().
//   • R6.4  RAII handle: acquireOverlaySession registers ARGB8888 buffers, hands
//           out double-buffered pixels, presents into the layer, and releases the
//           layer on destruction.
//   • R6.5  release routing: overlay buffer ids live in the SDK-owned namespace
//           and are recycled through the overlay registry, never the base pool.

#include "control/ControlPlaneClient.h"
#include "control/OverlayHandle.h"
#include "control/OverlayRegistry.h"
#include "control/SeqpacketConn.h"

#include <cube/Errors.h>
#include <cube/Overlay.h>

#include <sys/socket.h>

#include <unistd.h>

#include <nlohmann/json.hpp>

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <variant>
#include <vector>

namespace {

using nlohmann::json;
using cube::detail::ControlPlaneClient;
using cube::detail::EvBufferRelease;
using cube::detail::EvOverlayDismissed;
using cube::detail::globalOverlayRegistry;
using cube::detail::isOverlayBufferId;
using cube::detail::SeqpacketConn;
using cube::detail::WireEvent;
using cube::detail::WireResponse;

// Receive one SEQPACKET message + any SCM_RIGHTS fd (see ClientOverlay_test).
ssize_t recvWithFd(int connFd, char* buf, std::size_t len, int* outFd) {
    iovec iov{.iov_base = buf, .iov_len = len};
    msghdr msg{};
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    std::array<char, CMSG_SPACE(sizeof(int))> control{};
    msg.msg_control = control.data();
    msg.msg_controllen = control.size();
    const ssize_t n = ::recvmsg(connFd, &msg, 0);
    *outFd = -1;
    if (n > 0) {
        for (cmsghdr* c = CMSG_FIRSTHDR(&msg); c != nullptr; c = CMSG_NXTHDR(&msg, c)) {
            if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS) {
                std::memcpy(outFd, CMSG_DATA(c), sizeof(int));
            }
        }
    }
    return n;
}

void sendJson(int connFd, const json& j) {
    const std::string s = j.dump();
    (void)::send(connFd, s.data(), s.size(), MSG_NOSIGNAL);
}

// A fake-cubed reply policy for overlay.acquire, letting each test choose the
// failure mode. On ok, the assigned layer is `layer`.
struct AcquirePolicy {
    bool ok{true};
    std::string errorCode;  // EPERM / EBUSY / EBADREQ / ETYPE …
    std::uint32_t layer{7};
    bool omitLayerInResult{false};  // ok but malformed: no usable layer id
};

// Reader loop mirroring LocalBackend::ioLoop / handleEvent (R6.1/R6.2/R6.5): it
// is the SOLE socket reader once the client is in async mode. Responses go back
// to the blocked request(); overlay.dismissed and overlay buffer.release route
// into the global overlay registry exactly as the production backend does.
void readerLoop(ControlPlaneClient& client) {
    while (true) {
        auto inbound = client.receive();
        if (!inbound.has_value()) {
            client.notifyConnectionClosed();
            return;
        }
        if (auto* resp = std::get_if<WireResponse>(&*inbound)) {
            client.deliverResponse(std::move(*resp));
            continue;
        }
        const auto& ev = std::get<WireEvent>(*inbound);
        if (const auto* rel = std::get_if<EvBufferRelease>(&ev)) {
            if (isOverlayBufferId(rel->buffer_id)) {
                globalOverlayRegistry().markBufferFree(rel->buffer_id);
            }
        } else if (const auto* dm = std::get_if<EvOverlayDismissed>(&ev)) {
            globalOverlayRegistry().markDismissed(
                dm->layer, cube::overlayDismissReasonFromWire(dm->reason));
        }
    }
}

// ── R6.6 error taxonomy (setup-phase, single-reader) ─────────────────────────

// Drive one overlay.acquire against a fake that always answers `policy`, and
// return the exception type via the callback the caller supplies.
template <typename Fn>
void withAcquirePolicy(AcquirePolicy policy, Fn&& drive) {
    std::array<int, 2> sv{-1, -1};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv.data()), 0);
    const int serverFd = sv[1];
    std::thread server([serverFd, policy] {
        while (true) {
            std::array<char, 65536> buf{};
            int fd = -1;
            const ssize_t n = recvWithFd(serverFd, buf.data(), buf.size(), &fd);
            if (n <= 0) {
                break;
            }
            if (fd >= 0) {
                ::close(fd);
            }
            const json j = json::parse(
                std::string_view{buf.data(), static_cast<std::size_t>(n)}, nullptr, false);
            if (j.is_discarded() || !j.contains("cmd")) {
                continue;
            }
            const std::string cmd = j.value("cmd", "");
            const std::uint64_t id = j.value("id", 0ULL);
            if (cmd == "hello" || cmd == "register" || cmd == "buffer.register") {
                sendJson(serverFd, json{{"id", id}, {"ok", true}});
            } else if (cmd == "overlay.acquire") {
                if (policy.ok) {
                    json result = json::object();
                    if (!policy.omitLayerInResult) {
                        result["layer"] = policy.layer;
                    }
                    sendJson(serverFd, json{{"id", id}, {"ok", true}, {"result", result}});
                } else {
                    sendJson(serverFd,
                             json{{"id", id},
                                  {"ok", false},
                                  {"error", {{"code", policy.errorCode}, {"message", "no"}}}});
                }
            } else if (cmd == "overlay.release") {
                sendJson(serverFd, json{{"id", id}, {"ok", true}});
            }
        }
    });

    auto conn = std::make_unique<SeqpacketConn>(sv[0]);
    ControlPlaneClient client{std::move(conn)};
    client.handshake("overlaytest", "local");
    drive(client);
    client.shutdownConnection();
    server.join();
}

TEST(OverlayClientErrors, EpermThrowsNotPermitted) {
    withAcquirePolicy(AcquirePolicy{.ok = false, .errorCode = "EPERM"}, [](ControlPlaneClient& c) {
        EXPECT_THROW((void)c.acquireOverlay(cube::OverlayInputMode::Modal),
                     cube::OverlayNotPermittedError);
    });
}

TEST(OverlayClientErrors, EbusyThrowsOverlayBusyNotHandshakeFailure) {
    withAcquirePolicy(AcquirePolicy{.ok = false, .errorCode = "EBUSY"}, [](ControlPlaneClient& c) {
        EXPECT_THROW((void)c.acquireOverlay(cube::OverlayInputMode::Modal),
                     cube::OverlayBusyError);
    });
}

TEST(OverlayClientErrors, EbadreqThrowsOverlayRequestError) {
    withAcquirePolicy(AcquirePolicy{.ok = false, .errorCode = "EBADREQ"},
                      [](ControlPlaneClient& c) {
                          EXPECT_THROW((void)c.acquireOverlay(cube::OverlayInputMode::Modal),
                                       cube::OverlayRequestError);
                      });
}

TEST(OverlayClientErrors, MalformedOkThrowsOverlayRequestError) {
    withAcquirePolicy(AcquirePolicy{.ok = true,
                                    .errorCode = {},
                                    .layer = 7,
                                    .omitLayerInResult = true},
                      [](ControlPlaneClient& c) {
                          EXPECT_THROW((void)c.acquireOverlay(cube::OverlayInputMode::Modal),
                                       cube::OverlayRequestError);
                      });
}

// ── R6.2/R6.4/R6.5 RAII handle end-to-end (async, reader-serviced) ───────────

constexpr std::uint32_t kW = 8;
constexpr std::uint32_t kH = 4;

TEST(OverlayHandle, AcquirePresentDismissReleaseLifecycle) {
    std::array<int, 2> sv{-1, -1};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv.data()), 0);

    std::atomic<int> argbBufferRegs{0};
    std::atomic<int> presentsWithLayer{0};
    std::atomic<bool> sawOverlayNamespaceId{false};
    std::atomic<bool> sawRelease{false};
    constexpr std::uint32_t kLayer = 11;

    const int serverFd = sv[1];
    std::thread server([&] {
        while (true) {
            std::array<char, 65536> buf{};
            int fd = -1;
            const ssize_t n = recvWithFd(serverFd, buf.data(), buf.size(), &fd);
            if (n <= 0) {
                break;
            }
            const json j = json::parse(
                std::string_view{buf.data(), static_cast<std::size_t>(n)}, nullptr, false);
            if (j.is_discarded() || !j.contains("cmd")) {
                if (fd >= 0) {
                    ::close(fd);
                }
                continue;
            }
            const std::string cmd = j.value("cmd", "");
            const std::uint64_t id = j.value("id", 0ULL);
            if (cmd == "hello" || cmd == "register") {
                sendJson(serverFd, json{{"id", id}, {"ok", true}});
            } else if (cmd == "buffer.register") {
                if (j.value("format", "") == "ARGB8888") {
                    ++argbBufferRegs;
                }
                if (isOverlayBufferId(j.value("buffer_id", 0U))) {
                    sawOverlayNamespaceId = true;
                }
                if (fd >= 0) {
                    ::close(fd);
                }
                sendJson(serverFd, json{{"id", id}, {"ok", true}});
            } else if (cmd == "overlay.acquire") {
                sendJson(serverFd,
                         json{{"id", id}, {"ok", true}, {"result", {{"layer", kLayer}}}});
            } else if (cmd == "present") {
                if (j.value("layer", 0U) == kLayer) {
                    ++presentsWithLayer;
                    // Release the overlay buffer so the double-buffer recycles.
                    sendJson(serverFd, json{{"event", "buffer.release"},
                                            {"buffer_id", j.value("buffer_id", 0U)},
                                            {"layer", kLayer},
                                            {"seq", 0},
                                            {"reason", "displayed"}});
                }
            } else if (cmd == "overlay.release") {
                if (j.value("layer", 0U) == kLayer) {
                    sawRelease = true;
                }
                sendJson(serverFd, json{{"id", id}, {"ok", true}});
            }
        }
    });

    auto conn = std::make_unique<SeqpacketConn>(sv[0]);
    ControlPlaneClient client{std::move(conn)};
    client.handshake("overlaytest", "local");
    client.enableAsyncMode();
    std::thread reader([&] { readerLoop(client); });

    {
        cube::Overlay overlay = cube::detail::acquireOverlaySession(
            client, cube::OverlayInputMode::Modal, kW, kH, /*z=*/std::nullopt,
            /*bufferCount=*/2);
        EXPECT_EQ(overlay.layer(), kLayer);
        EXPECT_EQ(overlay.width(), kW);
        EXPECT_EQ(overlay.height(), kH);
        EXPECT_FALSE(overlay.dismissed());

        // Two ARGB8888 buffers registered in the overlay namespace (R6.4/R6.5).
        EXPECT_EQ(argbBufferRegs.load(), 2);
        EXPECT_TRUE(sawOverlayNamespaceId.load());

        // Draw + present into the layer, twice (exercises the double-buffer).
        for (int frame = 0; frame < 2; ++frame) {
            std::uint32_t* px = nullptr;
            for (int spin = 0; spin < 200 && px == nullptr; ++spin) {
                px = overlay.pixels();
                if (px == nullptr) {
                    std::this_thread::sleep_for(std::chrono::milliseconds{1});
                }
            }
            ASSERT_NE(px, nullptr) << "a free overlay buffer must be available";
            px[0] = 0xFF00FF00U;  // opaque green (straight alpha)
            EXPECT_TRUE(overlay.present());
        }
        // Give the release events time to route back.
        std::this_thread::sleep_for(std::chrono::milliseconds{20});
        EXPECT_GE(presentsWithLayer.load(), 2);

        // R6.2: a server-initiated dismissal reaches the handle.
        sendJson(serverFd, json{{"event", "overlay.dismissed"},
                                {"layer", kLayer},
                                {"reason", "blanked"}});
        for (int spin = 0; spin < 500 && !overlay.dismissed(); ++spin) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        EXPECT_TRUE(overlay.dismissed());
        EXPECT_EQ(overlay.dismissReason(), cube::OverlayDismissReason::Blanked);
        // Presenting into a dismissed overlay is refused, not silently sent.
        EXPECT_EQ(overlay.pixels(), nullptr);
        EXPECT_FALSE(overlay.present());
    }  // ← destructor releases the layer

    // Release reaches cubed after the handle drops.
    for (int spin = 0; spin < 500 && !sawRelease.load(); ++spin) {
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    EXPECT_TRUE(sawRelease.load()) << "the RAII handle must release the layer on destruction";

    client.shutdownConnection();
    reader.join();
    server.join();
}

// R6.6: a buffer.register failure AFTER the layer is acquired must release the
// acquired layer, never leak it.
TEST(OverlayHandle, BufferRegisterFailureReleasesAcquiredLayer) {
    std::array<int, 2> sv{-1, -1};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv.data()), 0);
    std::atomic<bool> sawRelease{false};
    constexpr std::uint32_t kLayer = 21;

    const int serverFd = sv[1];
    std::thread server([&] {
        while (true) {
            std::array<char, 65536> buf{};
            int fd = -1;
            const ssize_t n = recvWithFd(serverFd, buf.data(), buf.size(), &fd);
            if (n <= 0) {
                break;
            }
            if (fd >= 0) {
                ::close(fd);
            }
            const json j = json::parse(
                std::string_view{buf.data(), static_cast<std::size_t>(n)}, nullptr, false);
            if (j.is_discarded() || !j.contains("cmd")) {
                continue;
            }
            const std::string cmd = j.value("cmd", "");
            const std::uint64_t id = j.value("id", 0ULL);
            if (cmd == "hello" || cmd == "register") {
                sendJson(serverFd, json{{"id", id}, {"ok", true}});
            } else if (cmd == "overlay.acquire") {
                sendJson(serverFd,
                         json{{"id", id}, {"ok", true}, {"result", {{"layer", kLayer}}}});
            } else if (cmd == "buffer.register") {
                sendJson(serverFd, json{{"id", id},
                                        {"ok", false},
                                        {"error", {{"code", "EBUSY"}, {"message", "full"}}}});
            } else if (cmd == "overlay.release") {
                if (j.value("layer", 0U) == kLayer) {
                    sawRelease = true;
                }
                sendJson(serverFd, json{{"id", id}, {"ok", true}});
            }
        }
    });

    auto conn = std::make_unique<SeqpacketConn>(sv[0]);
    ControlPlaneClient client{std::move(conn)};
    client.handshake("overlaytest", "local");
    client.enableAsyncMode();
    std::thread reader([&] { readerLoop(client); });

    EXPECT_THROW((void)cube::detail::acquireOverlaySession(client, cube::OverlayInputMode::None,
                                                           kW, kH),
                 cube::OverlayBusyError);
    for (int spin = 0; spin < 500 && !sawRelease.load(); ++spin) {
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    EXPECT_TRUE(sawRelease.load())
        << "a failed buffer.register must release the acquired layer (no leak)";

    client.shutdownConnection();
    reader.join();
    server.join();
}

// ── R6.1 concurrency hammer ──────────────────────────────────────────────────
// Many threads issue acquire/release/focus/launch/present at once while the
// reader thread services responses by id. The old read-until-my-id request()
// would deadlock (render thread + reader both reading) or hand back the wrong
// response; the pending-map path must correlate every reply to its caller.
TEST(OverlayClientConcurrency, HammerRequestsAndPresentsAreRaceFree) {
    std::array<int, 2> sv{-1, -1};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv.data()), 0);

    const int serverFd = sv[1];
    std::thread server([&] {
        while (true) {
            std::array<char, 65536> buf{};
            int fd = -1;
            const ssize_t n = recvWithFd(serverFd, buf.data(), buf.size(), &fd);
            if (n <= 0) {
                break;
            }
            if (fd >= 0) {
                ::close(fd);
            }
            const json j = json::parse(
                std::string_view{buf.data(), static_cast<std::size_t>(n)}, nullptr, false);
            if (j.is_discarded() || !j.contains("cmd")) {
                continue;
            }
            const std::string cmd = j.value("cmd", "");
            const std::uint64_t id = j.value("id", 0ULL);
            if (cmd == "present") {
                continue;  // fire-and-forget, no response
            }
            if (cmd == "overlay.acquire") {
                // Echo the request id as the layer so callers can cross-check.
                sendJson(serverFd, json{{"id", id},
                                        {"ok", true},
                                        {"result", {{"layer", static_cast<std::uint32_t>(id)}}}});
            } else {
                sendJson(serverFd, json{{"id", id}, {"ok", true}});
            }
        }
    });

    auto conn = std::make_unique<SeqpacketConn>(sv[0]);
    ControlPlaneClient client{std::move(conn)};
    client.handshake("hammer", "local");
    client.enableAsyncMode();
    std::thread reader([&] { readerLoop(client); });

    constexpr int kThreads = 8;
    constexpr int kIters = 40;
    std::atomic<int> acquired{0};
    std::atomic<int> released{0};
    std::atomic<int> focused{0};
    std::vector<std::thread> workers;
    workers.reserve(kThreads);
    for (int t = 0; t < kThreads; ++t) {
        workers.emplace_back([&, t] {
            for (int i = 0; i < kIters; ++i) {
                if (const auto layer = client.acquireOverlay(cube::OverlayInputMode::Modal)) {
                    ++acquired;
                    (void)client.sendPresent(static_cast<std::uint64_t>(i), 1, *layer);
                    if (client.releaseOverlay(*layer)) {
                        ++released;
                    }
                }
                if ((t % 2) == 0) {
                    if (client.focusApp("launcher")) {
                        ++focused;
                    }
                } else if (client.launchApp("snake")) {
                    ++focused;
                }
            }
        });
    }
    for (auto& w : workers) {
        w.join();
    }

    EXPECT_EQ(acquired.load(), kThreads * kIters);
    EXPECT_EQ(released.load(), kThreads * kIters);
    EXPECT_EQ(focused.load(), kThreads * kIters);

    client.shutdownConnection();
    reader.join();
    server.join();
}

}  // namespace
