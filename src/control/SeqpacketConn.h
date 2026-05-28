#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace cube::detail {

/// Thin RAII wrapper over an AF_UNIX SOCK_SEQPACKET connection to cubed.
/// Datagram boundaries are message boundaries; one send == one JSON message.
class SeqpacketConn {
public:
    SeqpacketConn() = default;
    explicit SeqpacketConn(int fd) noexcept;  // takes ownership
    SeqpacketConn(const SeqpacketConn&) = delete;
    SeqpacketConn& operator=(const SeqpacketConn&) = delete;
    SeqpacketConn(SeqpacketConn&& other) noexcept;
    SeqpacketConn& operator=(SeqpacketConn&& other) noexcept;
    ~SeqpacketConn();

    /// Connect to a unix socket path. Throws ConfigError on failure.
    static SeqpacketConn connect(std::string_view path);

    [[nodiscard]] bool valid() const noexcept { return fd_ >= 0; }
    [[nodiscard]] int fd() const noexcept { return fd_; }

    /// Send one message, optionally carrying a single fd via SCM_RIGHTS.
    /// Returns false on error.
    bool send(std::string_view payload, std::optional<int> ancillaryFd = std::nullopt) noexcept;

    /// Receive one message into `buffer`. Returns the number of bytes read,
    /// 0 on orderly shutdown (EOF), or std::nullopt on error.
    [[nodiscard]] std::optional<std::size_t> recv(std::span<char> buffer) noexcept;

    void close() noexcept;

private:
    int fd_{-1};
};

}  // namespace cube::detail
