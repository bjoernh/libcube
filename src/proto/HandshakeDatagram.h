#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace cube::detail::proto {

/// Magic identifying a UDP handshake datagram (`CUBH`). Stored as a
/// little-endian u32 on the wire, so the bytes are `[0x48,0x42,0x55,0x43]`
/// ("HBUC"). Mirrors cube-proto `HANDSHAKE_MAGIC = 0x4355_4248`.
inline constexpr std::uint32_t kHandshakeMagic = 0x4355'4248U;

/// Total wire size of the handshake datagram.
inline constexpr std::size_t kHandshakeBytes = 36;

/// Frame format tag for RGB565 (the only format Cube 2.0 emits).
inline constexpr std::uint32_t kFormatTagRgb565 = 1;

/// 36-byte UDP handshake datagram (SDS §6.2). All fields little-endian; the
/// struct is packed so a byte-for-byte memcpy/bit_cast matches the wire layout
/// produced by cube-proto's `HandshakeDatagram::encode`.
#pragma pack(push, 1)
struct HandshakeDatagram {
    std::uint32_t magic;                       // [0..4)
    std::uint32_t flags;                       // [4..8)
    std::array<std::uint8_t, 16> session_token;  // [8..24)
    std::uint32_t format_tag;                  // [24..28)
    std::uint16_t width;                       // [28..30)
    std::uint16_t height;                      // [30..32)
    std::uint32_t expected_payload_bytes;      // [32..36)
};
#pragma pack(pop)

static_assert(sizeof(HandshakeDatagram) == kHandshakeBytes,
              "HandshakeDatagram must be exactly 36 bytes with no padding");

}  // namespace cube::detail::proto
