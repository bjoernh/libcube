#include "FrameSocket.h"

#include <cube/Errors.h>

#include <fcntl.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/uio.h>

#include <netinet/in.h>

#include <unistd.h>

#include <array>
#include <cstddef>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace cube::detail {

namespace {

/// Split "host:port" on the LAST colon (so IPv6 literals like "[::1]:2017"
/// and bare "host:port" both work; the host may itself contain colons only if
/// bracketed, which getaddrinfo handles via the trimmed brackets).
[[nodiscard]] std::pair<std::string, std::string> splitHostPort(std::string_view hostPort) {
    const auto colon = hostPort.rfind(':');
    if (colon == std::string_view::npos || colon == 0 || colon + 1 == hostPort.size()) {
        throw ConfigError{std::string{"CUBE_FRAME_HOST must be host:port, got: "} +
                          std::string{hostPort}};
    }
    std::string host{hostPort.substr(0, colon)};
    std::string port{hostPort.substr(colon + 1)};
    if (host.size() >= 2 && host.front() == '[' && host.back() == ']') {
        host = host.substr(1, host.size() - 2);
    }
    return {std::move(host), std::move(port)};
}

}  // namespace

FrameSocket::FrameSocket(FrameSocket&& other) noexcept : fd_(other.fd_) { other.fd_ = -1; }

FrameSocket& FrameSocket::operator=(FrameSocket&& other) noexcept {
    if (this != &other) {
        close();
        fd_ = other.fd_;
        other.fd_ = -1;
    }
    return *this;
}

FrameSocket::~FrameSocket() { close(); }

void FrameSocket::close() noexcept {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

FrameSocket FrameSocket::connect(std::string_view hostPort) {
    const auto [host, port] = splitHostPort(hostPort);

    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;

    addrinfo* res = nullptr;
    const int gai = ::getaddrinfo(host.c_str(), port.c_str(), &hints, &res);
    if (gai != 0) {
        throw ConfigError{std::string{"cannot resolve CUBE_FRAME_HOST '"} + std::string{hostPort} +
                          "': " + ::gai_strerror(gai)};
    }

    int sock = -1;
    for (addrinfo* ai = res; ai != nullptr; ai = ai->ai_next) {
        sock = ::socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (sock < 0) {
            continue;
        }
        ::fcntl(sock, F_SETFD, FD_CLOEXEC);
        ::fcntl(sock, F_SETFL, O_NONBLOCK);
#if defined(__linux__)
        if (ai->ai_family == AF_INET) {
            const int mode = IP_PMTUDISC_DONT;
            ::setsockopt(sock, IPPROTO_IP, IP_MTU_DISCOVER, &mode, sizeof(mode));
        } else if (ai->ai_family == AF_INET6) {
            const int mode = IPV6_PMTUDISC_DONT;
            ::setsockopt(sock, IPPROTO_IPV6, IPV6_MTU_DISCOVER, &mode, sizeof(mode));
        }
#endif
        if (::connect(sock, ai->ai_addr, ai->ai_addrlen) == 0) {
            break;
        }
        ::close(sock);
        sock = -1;
    }
    ::freeaddrinfo(res);

    if (sock < 0) {
        throw ConfigError{std::string{"cannot connect UDP frame socket to "} +
                          std::string{hostPort}};
    }
    return FrameSocket{sock};
}

long FrameSocket::sendFrame(std::span<const std::byte> header,
                            std::span<const std::byte> payload) const noexcept {
    std::array<iovec, 2> iov{};
    // const_cast: iovec is a read interface for sendmsg; the kernel does not
    // mutate the buffers. There is no const-correct iovec in POSIX.
    iov[0].iov_base = const_cast<std::byte*>(header.data());  // NOLINT(cppcoreguidelines-pro-type-const-cast)
    iov[0].iov_len = header.size();
    iov[1].iov_base = const_cast<std::byte*>(payload.data());  // NOLINT(cppcoreguidelines-pro-type-const-cast)
    iov[1].iov_len = payload.size();

    msghdr msg{};
    msg.msg_iov = iov.data();
    msg.msg_iovlen = iov.size();

    return ::sendmsg(fd_, &msg, MSG_DONTWAIT);
}

}  // namespace cube::detail
