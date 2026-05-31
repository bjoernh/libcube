#include "SessionToken.h"

#if defined(__linux__)
#  include <sys/random.h>
#else
#  include <fcntl.h>
#  include <unistd.h>
#endif

#include <cerrno>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <string>

namespace cube::detail::proto {

SessionTokenBytes generateSessionToken() {
    SessionTokenBytes out{};
#if defined(__linux__)
    std::size_t filled = 0;
    while (filled < out.size()) {
        const ssize_t n = ::getrandom(out.data() + filled, out.size() - filled, 0);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            throw std::runtime_error{std::string{"getrandom failed: "} + std::strerror(errno)};
        }
        filled += static_cast<std::size_t>(n);
    }
#else
    // macOS / BSD: /dev/urandom is always non-blocking and cryptographically
    // suitable for session tokens.
    const int fd = ::open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        throw std::runtime_error{std::string{"open(/dev/urandom) failed: "} + std::strerror(errno)};
    }
    std::size_t filled = 0;
    while (filled < out.size()) {
        const ssize_t n = ::read(fd, out.data() + filled, out.size() - filled);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            ::close(fd);
            throw std::runtime_error{std::string{"read(/dev/urandom) failed: "} + std::strerror(errno)};
        }
        filled += static_cast<std::size_t>(n);
    }
    ::close(fd);
#endif
    return out;
}

std::string base64UrlNoPad(const SessionTokenBytes& bytes) {
    static constexpr std::array<char, 64> kAlphabet = {
        'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O', 'P',
        'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z', 'a', 'b', 'c', 'd', 'e', 'f',
        'g', 'h', 'i', 'j', 'k', 'l', 'm', 'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v',
        'w', 'x', 'y', 'z', '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', '-', '_'};
    std::string out;
    out.reserve(((bytes.size() + 2) / 3) * 4);
    std::size_t i = 0;
    for (; i + 3 <= bytes.size(); i += 3) {
        const std::uint32_t triple = (static_cast<std::uint32_t>(bytes[i]) << 16) |
                                     (static_cast<std::uint32_t>(bytes[i + 1]) << 8) |
                                     static_cast<std::uint32_t>(bytes[i + 2]);
        out.push_back(kAlphabet[(triple >> 18) & 0x3FU]);
        out.push_back(kAlphabet[(triple >> 12) & 0x3FU]);
        out.push_back(kAlphabet[(triple >> 6) & 0x3FU]);
        out.push_back(kAlphabet[triple & 0x3FU]);
    }
    const std::size_t rem = bytes.size() - i;
    if (rem == 1) {
        const std::uint32_t triple = static_cast<std::uint32_t>(bytes[i]) << 16;
        out.push_back(kAlphabet[(triple >> 18) & 0x3FU]);
        out.push_back(kAlphabet[(triple >> 12) & 0x3FU]);
    } else if (rem == 2) {
        const std::uint32_t triple = (static_cast<std::uint32_t>(bytes[i]) << 16) |
                                     (static_cast<std::uint32_t>(bytes[i + 1]) << 8);
        out.push_back(kAlphabet[(triple >> 18) & 0x3FU]);
        out.push_back(kAlphabet[(triple >> 12) & 0x3FU]);
        out.push_back(kAlphabet[(triple >> 6) & 0x3FU]);
    }
    return out;
}

}  // namespace cube::detail::proto
