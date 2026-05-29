#pragma once

#include <cstddef>
#include <span>
#include <string_view>

namespace cube::detail {

/// RAII wrapper over a connected, non-blocking UDP socket used to stream frame
/// datagrams to cubed's remote-render receiver. Resolves a "host:port"
/// destination, connects so subsequent sends need no address, and (on Linux)
/// disables PMTU discovery so large jumbo-frame payloads are not refused with
/// EMSGSIZE before the kernel even tries.
class FrameSocket {
public:
    FrameSocket() = default;
    FrameSocket(const FrameSocket&) = delete;
    FrameSocket& operator=(const FrameSocket&) = delete;
    FrameSocket(FrameSocket&& other) noexcept;
    FrameSocket& operator=(FrameSocket&& other) noexcept;
    ~FrameSocket();

    /// Resolve and connect a UDP socket to `hostPort` ("host:port"). Throws
    /// ConfigError on a malformed destination or resolution/connect failure.
    [[nodiscard]] static FrameSocket connect(std::string_view hostPort);

    [[nodiscard]] bool valid() const noexcept { return fd_ >= 0; }
    [[nodiscard]] int fd() const noexcept { return fd_; }

    /// Gather-send a header + payload as one datagram via sendmsg(MSG_DONTWAIT).
    /// Returns the byte count on success, or -1 with errno preserved (callers
    /// treat EAGAIN/ENOBUFS as a soft drop).
    [[nodiscard]] long sendFrame(std::span<const std::byte> header,
                                 std::span<const std::byte> payload) const noexcept;

    void close() noexcept;

private:
    explicit FrameSocket(int fd) noexcept : fd_(fd) {}
    int fd_{-1};
};

}  // namespace cube::detail
