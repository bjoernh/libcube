// Integration tests for FrameSocket against a real loopback UDP receiver.
// Covers Slice 2 (connect/resolve) and Slice 4 (gather-send of header+payload
// as one datagram with correct magic and seq bytes on the wire).

#include "backend/FrameSocket.h"
#include "proto/FrameHeader.h"

#include <cube/Errors.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include <unistd.h>

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace {

using cube::detail::FrameSocket;
using cube::detail::proto::FrameHeader;
using cube::detail::proto::kFrameHeaderBytes;
using cube::detail::proto::kFrameHeaderMagic;

// A bound UDP receiver on 127.0.0.1; exposes its ephemeral port.
class UdpReceiver {
public:
    UdpReceiver() : fd_(::socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0)) {
        EXPECT_GE(fd_, 0);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = ::htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;
        EXPECT_EQ(::bind(fd_, std::bit_cast<sockaddr*>(&addr), sizeof(addr)), 0);
        socklen_t len = sizeof(addr);
        EXPECT_EQ(::getsockname(fd_, std::bit_cast<sockaddr*>(&addr), &len), 0);
        port_ = ::ntohs(addr.sin_port);
        timeval tv{.tv_sec = 2, .tv_usec = 0};
        ::setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    }
    UdpReceiver(const UdpReceiver&) = delete;
    UdpReceiver& operator=(const UdpReceiver&) = delete;
    UdpReceiver(UdpReceiver&&) = delete;
    UdpReceiver& operator=(UdpReceiver&&) = delete;
    ~UdpReceiver() {
        if (fd_ >= 0) {
            ::close(fd_);
        }
    }

    [[nodiscard]] std::string hostPort() const {
        return "127.0.0.1:" + std::to_string(port_);
    }

    [[nodiscard]] long recv(std::span<std::byte> buf) const {
        return ::recv(fd_, buf.data(), buf.size(), 0);
    }

private:
    int fd_{-1};
    std::uint16_t port_{0};
};

TEST(FrameSocket, RejectsMalformedHostPort) {
    EXPECT_THROW((void)FrameSocket::connect("no-colon-here"), cube::ConfigError);
    EXPECT_THROW((void)FrameSocket::connect(":2017"), cube::ConfigError);
    EXPECT_THROW((void)FrameSocket::connect("host:"), cube::ConfigError);
}

TEST(FrameSocket, ConnectsToLoopbackReceiver) {
    const UdpReceiver rx;
    const FrameSocket sock = FrameSocket::connect(rx.hostPort());
    EXPECT_TRUE(sock.valid());
}

TEST(FrameSocket, SendsHeaderAndPayloadAsOneDatagram) {
    const UdpReceiver rx;
    const FrameSocket sock = FrameSocket::connect(rx.hostPort());

    FrameHeader hdr{};
    hdr.magic = kFrameHeaderMagic;
    hdr.seq = 0x11223344U;
    hdr.reserved2 = 0;
    hdr.reserved = 0;
    const auto hdrBytes = std::bit_cast<std::array<std::byte, kFrameHeaderBytes>>(hdr);

    std::array<std::byte, 8> payload{};
    for (std::size_t i = 0; i < payload.size(); ++i) {
        payload[i] = static_cast<std::byte>(0xE0U + i);
    }

    const long sent = sock.sendFrame(std::span<const std::byte>{hdrBytes},
                                     std::span<const std::byte>{payload});
    ASSERT_EQ(sent, static_cast<long>(hdrBytes.size() + payload.size()));

    std::array<std::byte, 64> buf{};
    const long n = rx.recv(std::span<std::byte>{buf});
    ASSERT_EQ(n, static_cast<long>(hdrBytes.size() + payload.size()));

    // Magic 'F' 'B' 'U' 'C' little-endian.
    EXPECT_EQ(buf[0], std::byte{0x46});
    EXPECT_EQ(buf[1], std::byte{0x42});
    EXPECT_EQ(buf[2], std::byte{0x55});
    EXPECT_EQ(buf[3], std::byte{0x43});
    // seq 0x11223344 little-endian.
    EXPECT_EQ(buf[4], std::byte{0x44});
    EXPECT_EQ(buf[5], std::byte{0x33});
    EXPECT_EQ(buf[6], std::byte{0x22});
    EXPECT_EQ(buf[7], std::byte{0x11});
    // payload follows the 16-byte header.
    for (std::size_t i = 0; i < payload.size(); ++i) {
        EXPECT_EQ(buf[kFrameHeaderBytes + i], static_cast<std::byte>(0xE0U + i))
            << "payload byte " << i;
    }
}

}  // namespace
