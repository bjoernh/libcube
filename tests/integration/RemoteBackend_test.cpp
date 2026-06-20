// Integration tests for RemoteBackend against a fake cubed: a SEQPACKET admin
// listener + a UDP frame receiver, both standing in for the daemon. This is the
// inverse of CubedProtocol_test (we play server). It exercises the full run()
// path — the setup ordering, the register↔CUBH session-token correlation, the
// per-frame sendmsg, and the soft/hard timeout teardown — without needing DRM
// (the real cubed only starts its UDP receiver when DRM is present).
//
// The spine assertion is token correlation: the fake server base64url-decodes
// the token from the register JSON and asserts it equals the raw 16 bytes in
// the CUBH datagram, exactly as cubed correlates the two channels.

#include "backend/RemoteBackend.h"
#include "proto/FrameHeader.h"
#include "proto/HandshakeDatagram.h"

#include <cube/CubeApp.h>
#include <cube/Errors.h>
#include <cube/Run.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/un.h>

#include <unistd.h>

#include <nlohmann/json.hpp>

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace {

namespace fs = std::filesystem;
using nlohmann::json;
using cube::detail::RemoteBackend;
using cube::detail::proto::FrameHeader;
using cube::detail::proto::HandshakeDatagram;
using cube::detail::proto::kFrameHeaderBytes;
using cube::detail::proto::kFrameHeaderMagic;
using cube::detail::proto::kHandshakeBytes;
using cube::detail::proto::kHandshakeMagic;

// Decode base64url (no padding) into raw bytes; std::nullopt on bad input.
[[nodiscard]] std::optional<std::vector<std::uint8_t>> base64UrlDecode(const std::string& s) {
    auto val = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') {
            return c - 'A';
        }
        if (c >= 'a' && c <= 'z') {
            return c - 'a' + 26;
        }
        if (c >= '0' && c <= '9') {
            return c - '0' + 52;
        }
        if (c == '-') {
            return 62;
        }
        if (c == '_') {
            return 63;
        }
        return -1;
    };
    std::vector<std::uint8_t> out;
    std::uint32_t acc = 0;
    int bits = 0;
    for (const char c : s) {
        const int v = val(c);
        if (v < 0) {
            return std::nullopt;
        }
        acc = (acc << 6) | static_cast<std::uint32_t>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<std::uint8_t>((acc >> bits) & 0xFFU));
        }
    }
    return out;
}

// A test app that renders `frames` frames and then requests shutdown.
class CountingApp final : public cube::CubeApp {
public:
    explicit CountingApp(int frames) : cube::CubeApp("remote-test", 60), frames_(frames) {}
    bool loop() override { return ++count_ <= frames_; }
    [[nodiscard]] int rendered() const { return count_ - 1; }

private:
    int frames_;
    int count_{0};
};

// A SEQPACKET admin listener bound to a temp path; one connection at a time.
class AdminListener {
public:
    AdminListener() {
        std::array<char, 40> tmpl{};
        const std::string pattern = "/tmp/cube-rb-XXXXXX";
        std::memcpy(tmpl.data(), pattern.c_str(), pattern.size() + 1);
        const char* d = ::mkdtemp(tmpl.data());
        EXPECT_NE(d, nullptr);
        dir_ = d;
        path_ = (fs::path{dir_} / "admin").string();

        // RemoteBackend connects with StreamConn (AF_UNIX SOCK_STREAM) — the
        // admin channel is an SSH-tunnellable byte stream, not a SEQPACKET
        // socket. The listener must use the same type: on Linux a STREAM
        // connect() to a SEQPACKET listener fails with EPROTOTYPE (macOS is
        // lenient, which is why this only surfaced under CI).
        fd_ = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        EXPECT_GE(fd_, 0);
        sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        std::memcpy(addr.sun_path, path_.c_str(), path_.size());
        EXPECT_EQ(::bind(fd_, std::bit_cast<sockaddr*>(&addr), sizeof(addr)), 0);
        EXPECT_EQ(::listen(fd_, 1), 0);
    }
    AdminListener(const AdminListener&) = delete;
    AdminListener& operator=(const AdminListener&) = delete;
    AdminListener(AdminListener&&) = delete;
    AdminListener& operator=(AdminListener&&) = delete;
    ~AdminListener() {
        if (fd_ >= 0) {
            ::close(fd_);
        }
        std::error_code ec;
        fs::remove_all(dir_, ec);
    }

    [[nodiscard]] const std::string& path() const { return path_; }

    // Accept one client (5s timeout via the listener being ready quickly).
    [[nodiscard]] int accept() const { return ::accept(fd_, nullptr, nullptr); }

private:
    std::string dir_;
    std::string path_;
    int fd_{-1};
};

// A UDP receiver on 127.0.0.1.
class UdpServer {
public:
    UdpServer() : fd_(::socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0)) {
        EXPECT_GE(fd_, 0);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = ::htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;
        EXPECT_EQ(::bind(fd_, std::bit_cast<sockaddr*>(&addr), sizeof(addr)), 0);
        socklen_t len = sizeof(addr);
        EXPECT_EQ(::getsockname(fd_, std::bit_cast<sockaddr*>(&addr), &len), 0);
        port_ = ::ntohs(addr.sin_port);
        timeval tv{.tv_sec = 5, .tv_usec = 0};
        ::setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    }
    UdpServer(const UdpServer&) = delete;
    UdpServer& operator=(const UdpServer&) = delete;
    UdpServer(UdpServer&&) = delete;
    UdpServer& operator=(UdpServer&&) = delete;
    ~UdpServer() {
        if (fd_ >= 0) {
            ::close(fd_);
        }
    }
    [[nodiscard]] std::string hostPort() const { return "127.0.0.1:" + std::to_string(port_); }
    [[nodiscard]] long recv(std::span<std::byte> buf) const {
        return ::recv(fd_, buf.data(), buf.size(), 0);
    }

private:
    int fd_{-1};
    std::uint16_t port_{0};
};

// Read one newline-framed admin message (JSON Line) as a string, without the
// trailing '\n'. Returns empty on EOF/error.
//
// StreamConn frames messages as `<json>\n` and may emit the payload and the
// newline in separate send() calls — AF_UNIX SOCK_STREAM does not honour the
// MSG_MORE corking the client requests, so the two halves can arrive in
// separate recv()s. A naive single-recv reader therefore races: it may return a
// payload without its newline, or read a lone trailing '\n' as a spurious
// "message". Buffering until a complete line is available mirrors the client's
// own line reader and makes the fake server stream-correct. The connection is
// served by one thread at a time, so a function-local buffer (reset when the fd
// changes) is sufficient.
[[nodiscard]] std::string recvMsg(int fd) {
    static int bufferedFd = -1;
    static std::string lineBuf;
    if (fd != bufferedFd) {
        bufferedFd = fd;
        lineBuf.clear();
    }
    for (;;) {
        const auto nl = lineBuf.find('\n');
        if (nl != std::string::npos) {
            std::string line = lineBuf.substr(0, nl);
            lineBuf.erase(0, nl + 1);
            return line;
        }
        std::array<char, 65536> buf{};
        const ssize_t n = ::recv(fd, buf.data(), buf.size(), 0);
        if (n <= 0) {
            return {};  // EOF or error
        }
        lineBuf.append(buf.data(), static_cast<std::size_t>(n));
    }
}

bool sendMsg(int fd, const std::string& s) {
    // StreamConn frames admin messages as JSON Lines: the client's line-reader
    // blocks until it sees a '\n', so every fake-cubed reply must terminate with
    // one. (Over the old SEQPACKET socket each send was a discrete datagram, so
    // the newline was implicit; on a byte stream it is mandatory.)
    const std::string framed = s + '\n';
    return ::send(fd, framed.data(), framed.size(), MSG_NOSIGNAL) ==
           static_cast<ssize_t>(framed.size());
}

// Perform the fake-cubed admin handshake on `conn`: hello→ok, register→ok,
// then emit frame_stream.bound. Returns the captured session_token string.
[[nodiscard]] std::string serveHandshake(int conn) {
    const std::string hello = recvMsg(conn);
    EXPECT_FALSE(hello.empty());
    const json hj = json::parse(hello, nullptr, false);
    EXPECT_EQ(hj.value("cmd", ""), "hello");
    sendMsg(conn, json{{"id", hj.value("id", 0)}, {"ok", true}}.dump());

    const std::string reg = recvMsg(conn);
    const json rj = json::parse(reg, nullptr, false);
    EXPECT_EQ(rj.value("cmd", ""), "register");
    EXPECT_EQ(rj.value("mode", ""), "remote");
    const std::string token = rj.value("session_token", std::string{});
    EXPECT_FALSE(token.empty()) << "register{mode:remote} must carry a session_token";
    sendMsg(conn, json{{"id", rj.value("id", 0)}, {"ok", true}}.dump());

    sendMsg(conn, json{{"event", "frame_stream.bound"},
                       {"max_inflight", 3},
                       {"policy", "drop_oldest"},
                       {"expected_payload_bytes", 49152},
                       {"mtu_hint", "jumbo_recommended"}}
                      .dump());
    return token;
}

// After bound, the client runs fetchInitialParams, which sends `describe` first
// and — on an EUNKNOWN error — takes its documented graceful-degradation path
// (empty param store) WITHOUT sending get-all. So answer the single `describe`
// with EUNKNOWN; the client then proceeds straight to steady state.
void serveParamFallback(int conn) {
    const std::string req = recvMsg(conn);
    if (req.empty()) {
        return;
    }
    const json rj = json::parse(req, nullptr, false);
    EXPECT_EQ(rj.value("cmd", ""), "describe");
    sendMsg(conn, json{{"id", rj.value("id", 0)},
                       {"ok", false},
                       {"error", {{"code", "EUNKNOWN"}, {"message", "not implemented"}}}}
                      .dump());
}

TEST(RemoteBackend, HandshakeCorrelatesTokenAndStreamsFrame) {
    const AdminListener admin;
    const UdpServer udp;

    std::atomic<bool> tokensMatch{false};
    std::atomic<bool> frameOk{false};

    std::thread server([&] {
        // Note: ASSERT_* macros must not be used inside std::thread lambdas —
        // they raise GTest exceptions that propagate out of the thread and call
        // std::terminate().  Use EXPECT_* + explicit return guards instead.
        const int conn = admin.accept();
        EXPECT_GE(conn, 0);
        if (conn < 0) { return; }
        const std::string token = serveHandshake(conn);

        // ── CUBH on UDP: decode and correlate against the register token ─────
        std::array<std::byte, 128> hbuf{};
        const long hn = udp.recv(std::span<std::byte>{hbuf});
        EXPECT_EQ(hn, static_cast<long>(kHandshakeBytes));
        if (hn != static_cast<long>(kHandshakeBytes)) { ::close(conn); return; }
        const auto hd =
            std::bit_cast<HandshakeDatagram>(std::array<std::byte, kHandshakeBytes>{
                *std::bit_cast<std::array<std::byte, kHandshakeBytes>*>(hbuf.data())});
        EXPECT_EQ(hd.magic, kHandshakeMagic);
        EXPECT_EQ(hd.format_tag, 1U);
        EXPECT_EQ(hd.width, 384U);
        EXPECT_EQ(hd.height, 64U);
        EXPECT_EQ(hd.expected_payload_bytes, 49152U);

        const auto decoded = base64UrlDecode(token);
        EXPECT_TRUE(decoded.has_value());
        if (!decoded.has_value()) { ::close(conn); return; }
        EXPECT_EQ(decoded->size(), hd.session_token.size());
        if (decoded->size() != hd.session_token.size()) { ::close(conn); return; }
        bool match = true;
        for (std::size_t i = 0; i < hd.session_token.size(); ++i) {
            match = match && ((*decoded)[i] == hd.session_token[i]);
        }
        tokensMatch = match;

        // After bound, the client seeds params (describe + get-all) on admin.
        serveParamFallback(conn);

        // ── First frame datagram: 16-byte CUBF header + 49152-byte payload ───
        std::vector<std::byte> fbuf(kFrameHeaderBytes + 49152 + 64);
        const long fn = udp.recv(std::span<std::byte>{fbuf});
        if (fn == static_cast<long>(kFrameHeaderBytes + 49152)) {
            FrameHeader fh{};
            std::memcpy(&fh, fbuf.data(), sizeof(fh));
            frameOk = (fh.magic == kFrameHeaderMagic) && (fh.seq == 0U);
        }
        // Keep the admin connection open until the client tears it down (the app
        // runs its frames and exits cleanly), so we don't race it into an early
        // shutdown. recvMsg blocks until the client half-closes (EOF).
        (void)recvMsg(conn);
        ::close(conn);
    });

    RemoteBackend::Timeouts to;
    to.bound = std::chrono::seconds(5);
    to.softAck = std::chrono::milliseconds(20);  // keep the test snappy
    to.hardLiveness = std::chrono::seconds(30);
    RemoteBackend backend{admin.path(), udp.hostPort(), to};

    CountingApp app{2};
    const int rc = backend.run(app);

    server.join();
    EXPECT_EQ(rc, 0);
    EXPECT_TRUE(tokensMatch) << "register token (base64url) must decode to the CUBH raw bytes";
    EXPECT_TRUE(frameOk) << "first frame must carry CUBF magic and seq 0";
    EXPECT_GE(app.rendered(), 1);
}

TEST(RemoteBackend, BoundTimeoutThrowsHandshakeFailed) {
    const AdminListener admin;
    const UdpServer udp;

    // Server: complete hello+register but NEVER send frame_stream.bound.
    std::thread server([&] {
        const int conn = admin.accept();
        ASSERT_GE(conn, 0);
        const std::string hello = recvMsg(conn);
        const json hj = json::parse(hello, nullptr, false);
        sendMsg(conn, json{{"id", hj.value("id", 0)}, {"ok", true}}.dump());
        const std::string reg = recvMsg(conn);
        const json rj = json::parse(reg, nullptr, false);
        sendMsg(conn, json{{"id", rj.value("id", 0)}, {"ok", true}}.dump());
        // Drain the CUBH then sit idle until the client gives up.
        std::array<std::byte, 128> hbuf{};
        (void)udp.recv(std::span<std::byte>{hbuf});
        // Block on the admin socket until the client half-closes.
        (void)recvMsg(conn);
        ::close(conn);
    });

    RemoteBackend::Timeouts to;
    to.bound = std::chrono::milliseconds(300);  // short → fail fast
    RemoteBackend backend{admin.path(), udp.hostPort(), to};

    CountingApp app{1};
    EXPECT_THROW((void)backend.run(app), cube::HandshakeFailedError);
    server.join();
}

TEST(RemoteBackend, HardLivenessTimeoutThrowsFrameTransportLost) {
    const AdminListener admin;
    const UdpServer udp;

    // Server: full handshake, then go silent (no events, no acks) so the hard
    // liveness watchdog fires.
    std::thread server([&] {
        const int conn = admin.accept();
        ASSERT_GE(conn, 0);
        (void)serveHandshake(conn);
        serveParamFallback(conn);  // let the client reach steady state
        std::array<std::byte, 128> hbuf{};
        (void)udp.recv(std::span<std::byte>{hbuf});
        (void)recvMsg(conn);  // block until client tears down
        ::close(conn);
    });

    RemoteBackend::Timeouts to;
    to.bound = std::chrono::seconds(5);
    to.softAck = std::chrono::milliseconds(10);
    to.hardLiveness = std::chrono::milliseconds(150);  // fire fast
    RemoteBackend backend{admin.path(), udp.hostPort(), to};

    CountingApp app{100000};  // would run forever; watchdog must stop it
    EXPECT_THROW((void)backend.run(app), cube::FrameTransportLostError);
    server.join();
}

// Runs until a wall-clock deadline, then asks to stop. Used to keep the backend
// alive long enough (>1s) for the 1 Hz stats thread to fire.
class TimedApp final : public cube::CubeApp {
public:
    explicit TimedApp(std::chrono::milliseconds dur)
        : cube::CubeApp("remote-test", 60), deadline_(std::chrono::steady_clock::now() + dur) {}
    bool loop() override { return std::chrono::steady_clock::now() < deadline_; }

private:
    std::chrono::steady_clock::time_point deadline_;
};

TEST(RemoteBackend, PublishStatsEmitsClientStatsEvent) {
    const AdminListener admin;
    const UdpServer udp;

    std::atomic<bool> sawStats{false};

    std::thread server([&] {
        const int conn = admin.accept();
        ASSERT_GE(conn, 0);
        (void)serveHandshake(conn);
        serveParamFallback(conn);
        std::array<std::byte, 128> hbuf{};
        (void)udp.recv(std::span<std::byte>{hbuf});
        // Drain admin messages; look for a client.stats event (it has no id/cmd
        // and carries our remote-render counters).
        timeval tv{.tv_sec = 4, .tv_usec = 0};
        ::setsockopt(conn, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        for (int i = 0; i < 40 && !sawStats; ++i) {
            const std::string m = recvMsg(conn);
            if (m.empty()) {
                break;
            }
            const json mj = json::parse(m, nullptr, false);
            if (mj.is_object() && mj.value("event", "") == "client.stats") {
                EXPECT_EQ(mj.value("client", ""), "remote-test");
                EXPECT_TRUE(mj.contains("remote_sender_dropped"));
                EXPECT_TRUE(mj.contains("last_seq"));
                EXPECT_FALSE(mj.contains("video_latency_us"));  // not measured yet
                sawStats = true;
            }
        }
        ::close(conn);
    });

    RemoteBackend::Timeouts to;
    to.bound = std::chrono::seconds(5);
    to.softAck = std::chrono::milliseconds(20);
    to.hardLiveness = std::chrono::seconds(30);
    RemoteBackend backend{admin.path(), udp.hostPort(), to};

    cube::publishStats(true);
    TimedApp app{std::chrono::milliseconds(1500)};  // > one 1 Hz stats tick
    const int rc = backend.run(app);
    cube::publishStats(false);  // restore the process-global toggle

    server.join();
    EXPECT_EQ(rc, 0);
    EXPECT_TRUE(sawStats) << "publishStats(true) must emit a client.stats event within ~1s";
}

}  // namespace
