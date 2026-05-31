#include "StreamConn.h"

#include <cube/Errors.h>

#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#include <array>
#include <chrono>
#include <cstring>
#include <string>
#include <utility>

namespace cube::detail {

StreamConn::StreamConn(int fd) noexcept : fd_(fd) {}

StreamConn::StreamConn(StreamConn&& other) noexcept
    : fd_(other.fd_), lineBuf_(std::move(other.lineBuf_)) {
    other.fd_ = -1;
}

StreamConn& StreamConn::operator=(StreamConn&& other) noexcept {
    if (this != &other) {
        close();
        fd_ = other.fd_;
        lineBuf_ = std::move(other.lineBuf_);
        other.fd_ = -1;
    }
    return *this;
}

StreamConn::~StreamConn() { close(); }

void StreamConn::close() noexcept {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
    lineBuf_.clear();
}

StreamConn StreamConn::connect(std::string_view path) {
    const int sock = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock < 0) {
        throw ConfigError{std::string{"socket(AF_UNIX, SOCK_STREAM) failed: "} +
                          std::strerror(errno)};
    }

    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (path.size() >= sizeof(addr.sun_path)) {
        ::close(sock);
        throw ConfigError{"admin socket path too long: " + std::string{path}};
    }
    std::memcpy(addr.sun_path, path.data(), path.size());

    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    if (::connect(sock, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
        const std::string err = std::strerror(errno);
        ::close(sock);
        throw ConfigError{"connect(" + std::string{path} + ") failed: " + err};
    }
    return StreamConn{sock};
}

bool StreamConn::send(std::string_view payload, std::optional<int> /*ancillaryFd*/) noexcept {
    if (fd_ < 0) {
        return false;
    }
    // JSON Lines: append '\n' so cubed's line reader sees a complete message.
    // Write the payload and the newline in two send() calls rather than copying
    // into a temporary string — MSG_MORE hints the kernel to coalesce them.
    const char* ptr = payload.data();
    std::size_t remaining = payload.size();
    while (remaining > 0) {
#if defined(MSG_MORE)
        const int flags = MSG_NOSIGNAL | MSG_MORE;  // NOLINT(hicpp-signed-bitwise)
#else
        const int flags = MSG_NOSIGNAL;
#endif
        const ssize_t n = ::send(fd_, ptr, remaining, flags);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        ptr += n;
        remaining -= static_cast<std::size_t>(n);
    }
    // Flush with the newline (no MSG_MORE).
    const char nl = '\n';
    ssize_t n = 0;
    do {
        n = ::send(fd_, &nl, 1, MSG_NOSIGNAL);
    } while (n < 0 && errno == EINTR);
    return n == 1;
}

std::optional<std::size_t> StreamConn::recv(std::span<char> buffer) noexcept {
    if (fd_ < 0) {
        return std::nullopt;
    }
    // Read from the socket until a '\n' appears in lineBuf_.
    while (true) {
        const auto pos = lineBuf_.find('\n');
        if (pos != std::string::npos) {
            // Complete line available: copy (without '\n') into caller's buffer.
            const std::size_t lineLen = pos;
            if (lineLen > buffer.size()) {
                // Line too large for the caller's buffer — discard and signal error.
                lineBuf_.erase(0, pos + 1);
                return std::nullopt;
            }
            std::memcpy(buffer.data(), lineBuf_.data(), lineLen);
            lineBuf_.erase(0, pos + 1);
            return lineLen;
        }

        std::array<char, 65536> tmp{};
        ssize_t n = 0;
        do {
            n = ::read(fd_, tmp.data(), tmp.size());
        } while (n < 0 && errno == EINTR);

        if (n == 0) {
            return std::size_t{0};  // orderly EOF
        }
        if (n < 0) {
            return std::nullopt;  // error or SO_RCVTIMEO timeout (EAGAIN)
        }
        lineBuf_.append(tmp.data(), static_cast<std::size_t>(n));
    }
}

bool StreamConn::setRecvTimeout(std::chrono::milliseconds timeout) noexcept {
    if (fd_ < 0) {
        return false;
    }
    const auto secs = std::chrono::duration_cast<std::chrono::seconds>(timeout);
    const auto usecs =
        std::chrono::duration_cast<std::chrono::microseconds>(timeout - secs);
    timeval tv{};
    tv.tv_sec = static_cast<time_t>(secs.count());
    tv.tv_usec = static_cast<suseconds_t>(usecs.count());
    return ::setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) == 0;
}

}  // namespace cube::detail
