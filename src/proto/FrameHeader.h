#pragma once

#include <cstddef>
#include <cstdint>

namespace cube::detail::proto {

/// Magic identifying a per-frame header (`CUBF`). Stored as a little-endian
/// u32 on the wire, so the bytes are `[0x46,0x42,0x55,0x43]` ("FBUC").
/// Mirrors cube-proto `FRAME_HEADER_MAGIC = 0x4355_4246`.
inline constexpr std::uint32_t kFrameHeaderMagic = 0x4355'4246U;

/// Total wire size of the per-frame header.
inline constexpr std::size_t kFrameHeaderBytes = 16;

/// 16-byte binary frame header (SDS §6.2). All fields little-endian, packed so
/// the in-memory layout matches the wire output of cube-proto's
/// `FrameHeader::encode`. Layout: [magic u32][seq u32][reserved2 u32][reserved u32].
#pragma pack(push, 1)
struct FrameHeader {
    std::uint32_t magic;      // [0..4)
    std::uint32_t seq;        // [4..8)
    std::uint32_t reserved2;  // [8..12)
    std::uint32_t reserved;   // [12..16)
};
#pragma pack(pop)

static_assert(sizeof(FrameHeader) == kFrameHeaderBytes,
              "FrameHeader must be exactly 16 bytes with no padding");

}  // namespace cube::detail::proto
