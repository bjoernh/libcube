#pragma once

#include "ConnIface.h"

#include <chrono>
#include <optional>
#include <span>
#include <string_view>

namespace cube::detail {

/// AF_UNIX SOCK_SEQPACKET connection to cubed's /run/cube/ctl socket.
/// Datagram boundaries are message boundaries; one send == one JSON message.
class SeqpacketConn final : public ConnIface {
public:
    SeqpacketConn() = default;
    explicit SeqpacketConn(int fd) noexcept;  // takes ownership
    SeqpacketConn(const SeqpacketConn&) = delete;
    SeqpacketConn& operator=(const SeqpacketConn&) = delete;
    SeqpacketConn(SeqpacketConn&& other) noexcept;
    SeqpacketConn& operator=(SeqpacketConn&& other) noexcept;
    ~SeqpacketConn() override;

    /// Connect to a unix socket path. Throws ConfigError on failure.
    static SeqpacketConn connect(std::string_view path);

    [[nodiscard]] bool valid() const noexcept { return fd_ >= 0; }
    [[nodiscard]] int fd() const noexcept override { return fd_; }

    bool send(std::string_view payload,
              std::optional<int> ancillaryFd = std::nullopt) noexcept override;
    [[nodiscard]] std::optional<std::size_t> recv(std::span<char> buffer) noexcept override;
    bool setRecvTimeout(std::chrono::milliseconds timeout) noexcept override;
    void close() noexcept override;

private:
    int fd_{-1};
};

}  // namespace cube::detail
