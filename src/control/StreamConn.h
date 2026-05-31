#pragma once

#include "ConnIface.h"

#include <chrono>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace cube::detail {

/// AF_UNIX SOCK_STREAM connection to cubed's /run/cube/admin socket, or to an
/// SSH-forwarded Unix socket that proxies to it on the developer's machine.
///
/// Wire protocol: JSON Lines — each logical message is one line terminated by
/// '\n'. send() appends '\n' automatically; recv() returns one complete line
/// (without the '\n') from an internal line buffer, blocking until a newline
/// arrives or SO_RCVTIMEO fires. SCM_RIGHTS is not supported on STREAM sockets
/// and any ancillaryFd argument to send() is silently ignored.
class StreamConn final : public ConnIface {
public:
    StreamConn() = default;
    explicit StreamConn(int fd) noexcept;
    StreamConn(const StreamConn&) = delete;
    StreamConn& operator=(const StreamConn&) = delete;
    StreamConn(StreamConn&& other) noexcept;
    StreamConn& operator=(StreamConn&& other) noexcept;
    ~StreamConn() override;

    /// Connect to a Unix socket path. Throws ConfigError on failure.
    static StreamConn connect(std::string_view path);

    [[nodiscard]] bool valid() const noexcept { return fd_ >= 0; }
    [[nodiscard]] int fd() const noexcept override { return fd_; }

    /// Send payload + '\n'. ancillaryFd is ignored (STREAM has no SCM_RIGHTS).
    bool send(std::string_view payload,
              std::optional<int> ancillaryFd = std::nullopt) noexcept override;

    /// Block until one complete '\n'-terminated line is available, copy it
    /// (without the newline) into buffer, and return its length. Returns 0 on
    /// orderly EOF, std::nullopt on error or SO_RCVTIMEO timeout.
    [[nodiscard]] std::optional<std::size_t> recv(std::span<char> buffer) noexcept override;

    bool setRecvTimeout(std::chrono::milliseconds timeout) noexcept override;
    void close() noexcept override;

private:
    int fd_{-1};
    std::string lineBuf_;  ///< Accumulates partial reads until '\n' is found.
};

}  // namespace cube::detail
