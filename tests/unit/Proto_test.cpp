// Golden byte-layout tests for the UDP wire structs. The authoritative source
// is cube/crates/cube-proto/src/{handshake_datagram.rs,frame_header.rs}; these
// tests pin the exact little-endian byte sequence that cubed decodes so any
// drift in field order, size, or endianness fails here.

#include "proto/FrameHeader.h"
#include "proto/HandshakeDatagram.h"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstdint>

namespace {

using cube::detail::proto::FrameHeader;
using cube::detail::proto::HandshakeDatagram;
using cube::detail::proto::kFormatTagRgb565;
using cube::detail::proto::kFrameHeaderBytes;
using cube::detail::proto::kFrameHeaderMagic;
using cube::detail::proto::kHandshakeBytes;
using cube::detail::proto::kHandshakeMagic;

TEST(Proto, HandshakeMagicLittleEndianBytes) {
    // 0x43554248 LE → H B U C
    EXPECT_EQ(kHandshakeMagic, 0x43554248U);
    const auto bytes = std::bit_cast<std::array<std::uint8_t, 4>>(kHandshakeMagic);
    EXPECT_EQ(bytes[0], 0x48U);  // 'H'
    EXPECT_EQ(bytes[1], 0x42U);  // 'B'
    EXPECT_EQ(bytes[2], 0x55U);  // 'U'
    EXPECT_EQ(bytes[3], 0x43U);  // 'C'
}

TEST(Proto, FrameHeaderMagicLittleEndianBytes) {
    // 0x43554246 LE → F B U C
    EXPECT_EQ(kFrameHeaderMagic, 0x43554246U);
    const auto bytes = std::bit_cast<std::array<std::uint8_t, 4>>(kFrameHeaderMagic);
    EXPECT_EQ(bytes[0], 0x46U);  // 'F'
    EXPECT_EQ(bytes[1], 0x42U);  // 'B'
    EXPECT_EQ(bytes[2], 0x55U);  // 'U'
    EXPECT_EQ(bytes[3], 0x43U);  // 'C'
}

TEST(Proto, HandshakeDatagramGoldenBytes) {
    HandshakeDatagram h{};
    h.magic = kHandshakeMagic;
    h.flags = 0;
    for (std::uint8_t i = 0; i < 16; ++i) {
        h.session_token.at(i) = static_cast<std::uint8_t>(0xA0U + i);
    }
    h.format_tag = kFormatTagRgb565;
    h.width = 384;
    h.height = 64;
    h.expected_payload_bytes = 49152;

    const auto bytes = std::bit_cast<std::array<std::uint8_t, kHandshakeBytes>>(h);

    // magic [0..4) LE
    EXPECT_EQ(bytes[0], 0x48U);
    EXPECT_EQ(bytes[1], 0x42U);
    EXPECT_EQ(bytes[2], 0x55U);
    EXPECT_EQ(bytes[3], 0x43U);
    // flags [4..8)
    for (std::size_t i = 4; i < 8; ++i) {
        EXPECT_EQ(bytes.at(i), 0x00U) << "flags byte " << i;
    }
    // session_token [8..24)
    for (std::size_t i = 0; i < 16; ++i) {
        EXPECT_EQ(bytes.at(8 + i), static_cast<std::uint8_t>(0xA0U + i)) << "token byte " << i;
    }
    // format_tag [24..28) = 1 LE
    EXPECT_EQ(bytes[24], 0x01U);
    EXPECT_EQ(bytes[25], 0x00U);
    EXPECT_EQ(bytes[26], 0x00U);
    EXPECT_EQ(bytes[27], 0x00U);
    // width [28..30) = 384 = 0x0180 LE
    EXPECT_EQ(bytes[28], 0x80U);
    EXPECT_EQ(bytes[29], 0x01U);
    // height [30..32) = 64 = 0x0040 LE
    EXPECT_EQ(bytes[30], 0x40U);
    EXPECT_EQ(bytes[31], 0x00U);
    // expected_payload_bytes [32..36) = 49152 = 0x0000C000 LE
    EXPECT_EQ(bytes[32], 0x00U);
    EXPECT_EQ(bytes[33], 0xC0U);
    EXPECT_EQ(bytes[34], 0x00U);
    EXPECT_EQ(bytes[35], 0x00U);
}

TEST(Proto, FrameHeaderGoldenBytes) {
    FrameHeader hdr{};
    hdr.magic = kFrameHeaderMagic;
    hdr.seq = 0x04030201U;
    hdr.reserved2 = 0;
    hdr.reserved = 0;

    const auto bytes = std::bit_cast<std::array<std::uint8_t, kFrameHeaderBytes>>(hdr);

    // magic [0..4) LE
    EXPECT_EQ(bytes[0], 0x46U);
    EXPECT_EQ(bytes[1], 0x42U);
    EXPECT_EQ(bytes[2], 0x55U);
    EXPECT_EQ(bytes[3], 0x43U);
    // seq [4..8) = 0x04030201 LE
    EXPECT_EQ(bytes[4], 0x01U);
    EXPECT_EQ(bytes[5], 0x02U);
    EXPECT_EQ(bytes[6], 0x03U);
    EXPECT_EQ(bytes[7], 0x04U);
    // reserved2 [8..12) and reserved [12..16) = 0
    for (std::size_t i = 8; i < 16; ++i) {
        EXPECT_EQ(bytes.at(i), 0x00U) << "reserved byte " << i;
    }
}

}  // namespace
