#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace cube::detail::proto {

/// Size of a raw session token in bytes (SDS §6.2 requires ≥16).
inline constexpr std::size_t kSessionTokenBytes = 16;

using SessionTokenBytes = std::array<std::uint8_t, kSessionTokenBytes>;

/// Generate 16 bytes of cryptographically-random session-token material.
/// Linux-only (uses getrandom(2)). Throws std::runtime_error on failure.
[[nodiscard]] SessionTokenBytes generateSessionToken();

/// Encode raw token bytes as base64url without padding, matching cubed's
/// `URL_SAFE_NO_PAD` decode in cube-proto::session_token::validate. The
/// admin-socket register carries this string; the UDP CUBH datagram carries
/// the same bytes raw, and cubed re-encodes them to correlate the two.
[[nodiscard]] std::string base64UrlNoPad(const SessionTokenBytes& bytes);

}  // namespace cube::detail::proto
