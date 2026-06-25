// Integration test for the libcube CLIENT side of the v7 compositor overlay
// protocol (SDS v7 §5.13, §5.7.1, §6.1), driven against a fake cubed.
//
// cubed is the wire authority; this test pins libcube to the frozen cube-proto
// shapes (core rev b2d9dc4):
//   • client → cubed  overlay.acquire { input:"modal" }  → OK { layer:<id> }
//   • client → cubed  present { layer:<id> } over an ARGB8888 overlay buffer
//   • client → cubed  overlay.release { layer:<id> }     → OK
//   • cubed  → client overlay.dismissed { layer, reason } event (surfaced)
//   • cubed  → client input.event while modal (input routes to the overlay)
//
// Modeled on RemoteBackend_test.cpp / LocalBackend_test.cpp's fake-cubed server:
// the test owns one end of a SOCK_SEQPACKET socketpair and plays the daemon on a
// background thread while the main thread drives ControlPlaneClient's overlay API.
//
// RED: the overlay client API (ControlPlaneClient::acquireOverlay / releaseOverlay,
// the layer arg on sendPresent, the ARGB8888 buffer format, OverlayInputMode, and
// the EvOverlayDismissed event) does not exist yet — this fails to compile until
// the GREEN wave adds it. Once it compiles, the assertions enforce the wire shapes.

#include "control/ControlPlaneClient.h"
#include "control/Codec.h"
#include "control/Messages.h"
#include "control/SeqpacketConn.h"

#include <sys/eventfd.h>
#include <sys/socket.h>

#include <unistd.h>

#include <nlohmann/json.hpp>

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <variant>

namespace {

using nlohmann::json;
using cube::detail::ControlPlaneClient;
using cube::detail::EvInputEvent;
using cube::detail::EvOverlayDismissed;
using cube::detail::Inbound;
using cube::detail::SeqpacketConn;
using cube::detail::WireEvent;

// The layer id the fake daemon assigns to the acquired overlay.
constexpr std::uint32_t kOverlayLayer = 7;
constexpr std::uint32_t kOverlayBufferId = 1;
constexpr std::uint32_t kOverlayDim = 64;

// Receive one SEQPACKET message + any SCM_RIGHTS fd. Returns the byte count
// (0 on EOF / error); the passed fd, if any, lands in *outFd (-1 otherwise).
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

TEST(ClientOverlay, AcquireModalPresentReleaseAndDismiss) {
    std::array<int, 2> sv{-1, -1};
    ASSERT_EQ(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv.data()), 0);

    // ── Observations the fake-cubed server records for the main thread ────────
    std::atomic<bool> sawAcquireModal{false};   // overlay.acquire carried input:"modal"
    std::atomic<bool> sawArgb8888Buffer{false};  // overlay buffer registered as ARGB8888
    std::atomic<bool> sawPresentLayer{false};    // present carried layer == kOverlayLayer
    std::atomic<bool> sawReleaseLayer{false};    // overlay.release carried layer == kOverlayLayer

    const int serverFd = sv[1];
    std::thread server([&] {
        // ASSERT_* must not be used inside a std::thread lambda (it throws and
        // terminates the process). Use EXPECT_* with explicit guards.
        while (true) {
            std::array<char, 65536> buf{};
            int fd = -1;
            const ssize_t n = recvWithFd(serverFd, buf.data(), buf.size(), &fd);
            if (n <= 0) {
                break;  // client closed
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
            } else if (cmd == "buffer.register") {
                if (j.value("buffer_id", 0U) == kOverlayBufferId &&
                    j.value("format", "") == "ARGB8888") {
                    sawArgb8888Buffer = true;
                }
                if (fd >= 0) {
                    ::close(fd);
                }
                sendJson(serverFd, json{{"id", id}, {"ok", true}});
            } else if (cmd == "overlay.acquire") {
                if (j.value("input", "") == "modal") {
                    sawAcquireModal = true;
                }
                // OK result carries the assigned layer id (cube-proto request.rs).
                sendJson(serverFd,
                         json{{"id", id}, {"ok", true}, {"result", {{"layer", kOverlayLayer}}}});
            } else if (cmd == "present") {
                if (j.contains("layer") && j.at("layer").get<std::uint32_t>() == kOverlayLayer) {
                    sawPresentLayer = true;
                }
                // While the overlay is modal, controller input routes to its
                // owner: push an input.event, then dismiss the overlay.
                sendJson(serverFd, json{{"event", "input.event"},
                                        {"input_seq", 1},
                                        {"t_us", 0},
                                        {"type", "btn"},
                                        {"code", "btn_a"},
                                        {"value", 1}});
                sendJson(serverFd, json{{"event", "overlay.dismissed"},
                                        {"layer", kOverlayLayer},
                                        {"reason", "focus_lost"}});
            } else if (cmd == "overlay.release") {
                if (j.value("layer", 0U) == kOverlayLayer) {
                    sawReleaseLayer = true;
                }
                sendJson(serverFd, json{{"id", id}, {"ok", true}});
            }
        }
    });

    // ── Client: drive the overlay lifecycle over the other socketpair end ─────
    auto conn = std::make_unique<SeqpacketConn>(sv[0]);
    ControlPlaneClient client{std::move(conn)};

    client.handshake("overlaytest", "local");

    // Register an ARGB8888 overlay buffer (overlay layers use real alpha —
    // cube-proto value.rs Format::Argb8888; base/app layers stay RGB565).
    const int bufFd = ::eventfd(0, EFD_CLOEXEC);
    ASSERT_GE(bufFd, 0);
    client.registerBuffer(kOverlayBufferId, bufFd, kOverlayDim, kOverlayDim,
                          kOverlayDim * 4, kOverlayDim * kOverlayDim * 4,
                          cube::detail::BufferFormat::Argb8888);
    ::close(bufFd);

    // Acquire a modal overlay; cubed returns the assigned layer id.
    const std::optional<std::uint32_t> layer =
        client.acquireOverlay(cube::detail::OverlayInputMode::Modal);
    ASSERT_TRUE(layer.has_value()) << "overlay.acquire must yield the assigned layer id";
    EXPECT_EQ(*layer, kOverlayLayer);

    // Present into the overlay layer (fire-and-forget; no response).
    EXPECT_TRUE(client.sendPresent(/*seq=*/0, kOverlayBufferId, *layer));

    // The client must surface input while modal, then the dismissal event.
    const std::optional<Inbound> first = client.receive();
    ASSERT_TRUE(first.has_value());
    const auto* firstEv = std::get_if<WireEvent>(&*first);
    ASSERT_NE(firstEv, nullptr);
    EXPECT_TRUE(std::holds_alternative<EvInputEvent>(*firstEv))
        << "a modal overlay owner must receive input.event while shown";

    const std::optional<Inbound> second = client.receive();
    ASSERT_TRUE(second.has_value());
    const auto* secondEv = std::get_if<WireEvent>(&*second);
    ASSERT_NE(secondEv, nullptr);
    const auto* dismissed = std::get_if<EvOverlayDismissed>(secondEv);
    ASSERT_NE(dismissed, nullptr) << "client must surface overlay.dismissed";
    EXPECT_EQ(dismissed->layer, kOverlayLayer);
    EXPECT_EQ(dismissed->reason, "focus_lost");

    // Release the overlay layer.
    EXPECT_TRUE(client.releaseOverlay(*layer));

    client.shutdownConnection();
    server.join();

    EXPECT_TRUE(sawAcquireModal) << "client must emit overlay.acquire { input:\"modal\" }";
    EXPECT_TRUE(sawArgb8888Buffer) << "overlay buffer must be registered as ARGB8888";
    EXPECT_TRUE(sawPresentLayer) << "present must carry the acquired layer id";
    EXPECT_TRUE(sawReleaseLayer) << "client must emit overlay.release { layer }";
}

}  // namespace
