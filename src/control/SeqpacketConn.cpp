#include "SeqpacketConn.h"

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

namespace {

constexpr std::size_t kControlBufSize = CMSG_SPACE(sizeof(int));

}  // namespace

SeqpacketConn::SeqpacketConn(int fd) noexcept : fd_(fd) {}

SeqpacketConn::SeqpacketConn(SeqpacketConn&& other) noexcept : fd_(other.fd_) { other.fd_ = -1; }

SeqpacketConn& SeqpacketConn::operator=(SeqpacketConn&& other) noexcept {
    if (this != &other) {
        close();
        fd_ = other.fd_;
        other.fd_ = -1;
    }
    return *this;
}

SeqpacketConn::~SeqpacketConn() { close(); }

void SeqpacketConn::close() noexcept {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

SeqpacketConn SeqpacketConn::connect(std::string_view path) {
    const int sock = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (sock < 0) {
        throw ConfigError{std::string{"socket(AF_UNIX, SOCK_SEQPACKET) failed: "} +
                          std::strerror(errno)};
    }

    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (path.size() >= sizeof(addr.sun_path)) {
        ::close(sock);
        throw ConfigError{"control socket path too long: " + std::string{path}};
    }
    std::memcpy(addr.sun_path, path.data(), path.size());

    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast) — POSIX sockaddr punning
    if (::connect(sock, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0) {
        const std::string err = std::strerror(errno);
        ::close(sock);
        throw ConfigError{"connect(" + std::string{path} + ") failed: " + err};
    }
    return SeqpacketConn{sock};
}

bool SeqpacketConn::send(std::string_view payload, std::optional<int> ancillaryFd) noexcept {
    if (fd_ < 0) {
        return false;
    }
    iovec iov{};
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast) — iovec base is void*; send does not write
    iov.iov_base = const_cast<char*>(payload.data());
    iov.iov_len = payload.size();

    msghdr msg{};
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;

    std::array<char, kControlBufSize> control{};
    if (ancillaryFd.has_value()) {
        msg.msg_control = control.data();
        msg.msg_controllen = control.size();
        cmsghdr* cmsg = CMSG_FIRSTHDR(&msg);
        cmsg->cmsg_level = SOL_SOCKET;
        cmsg->cmsg_type = SCM_RIGHTS;
        cmsg->cmsg_len = CMSG_LEN(sizeof(int));
        const int passedFd = *ancillaryFd;
        std::memcpy(CMSG_DATA(cmsg), &passedFd, sizeof(int));
    }

    ssize_t n = 0;
    do {
        n = ::sendmsg(fd_, &msg, MSG_NOSIGNAL);
    } while (n < 0 && errno == EINTR);
    return n == static_cast<ssize_t>(payload.size());
}

std::optional<std::size_t> SeqpacketConn::recv(std::span<char> buffer) noexcept {
    if (fd_ < 0) {
        return std::nullopt;
    }
    iovec iov{};
    iov.iov_base = buffer.data();
    iov.iov_len = buffer.size();

    msghdr msg{};
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;

    ssize_t n = 0;
    do {
        n = ::recvmsg(fd_, &msg, 0);
    } while (n < 0 && errno == EINTR);

    if (n < 0) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(n);
}

bool SeqpacketConn::setRecvTimeout(std::chrono::milliseconds timeout) noexcept {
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
