#pragma once

#include <chrono>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace cube::detail {

/// Abstract Unix-socket connection used by ControlPlaneClient.
///
/// Two concrete implementations:
///   SeqpacketConn — AF_UNIX SOCK_SEQPACKET; message boundaries == JSON object
///                   boundaries; used for /run/cube/ctl (local supervised apps).
///   StreamConn    — AF_UNIX SOCK_STREAM; newline-delimited JSON Lines;
///                   used for /run/cube/admin and SSH-forwarded sockets
///                   (remote dev clients, cubectl).
class ConnIface {
public:
    ConnIface() = default;
    ConnIface(const ConnIface&) = delete;
    ConnIface& operator=(const ConnIface&) = delete;
    ConnIface(ConnIface&&) = delete;
    ConnIface& operator=(ConnIface&&) = delete;
    virtual ~ConnIface() = default;

    /// Send one logical message. SEQPACKET: one datagram. STREAM: payload + '\n'.
    /// `ancillaryFd` carries SCM_RIGHTS on SEQPACKET; ignored on STREAM.
    virtual bool send(std::string_view payload,
                      std::optional<int> ancillaryFd = std::nullopt) noexcept = 0;

    /// Receive one logical message into `buffer`. SEQPACKET: one recvmsg.
    /// STREAM: reads until '\n', returns the line without the newline.
    /// Returns the byte count, 0 on EOF, or std::nullopt on error / timeout.
    virtual std::optional<std::size_t> recv(std::span<char> buffer) noexcept = 0;

    /// Bound the next blocking recv via SO_RCVTIMEO. Zero clears the timeout.
    virtual bool setRecvTimeout(std::chrono::milliseconds timeout) noexcept = 0;

    /// Underlying file descriptor (for ::shutdown).
    [[nodiscard]] virtual int fd() const noexcept = 0;

    virtual void close() noexcept = 0;
};

}  // namespace cube::detail
