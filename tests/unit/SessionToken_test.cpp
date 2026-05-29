// Unit tests for session-token generation + base64url encoding. The encoding
// must match cube-proto::session_token::validate (URL_SAFE_NO_PAD), since cubed
// base64url-encodes the raw CUBH bytes to correlate the UDP stream to the admin
// register that carried this string.

#include "proto/SessionToken.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <set>
#include <string>

namespace {

using cube::detail::proto::base64UrlNoPad;
using cube::detail::proto::generateSessionToken;
using cube::detail::proto::SessionTokenBytes;

TEST(SessionToken, GenerateIsSixteenBytesAndVaries) {
    const SessionTokenBytes a = generateSessionToken();
    const SessionTokenBytes b = generateSessionToken();
    EXPECT_EQ(a.size(), 16U);
    // Two independent draws being byte-identical is astronomically unlikely.
    EXPECT_NE(a, b);
}

TEST(SessionToken, Base64UrlNoPadKnownVector) {
    // 16 zero bytes → "AAAAAAAAAAAAAAAAAAAAAA" (22 base64url chars, no '=').
    // This is the exact token cubed's own tests use (client_stats.rs).
    const SessionTokenBytes zeros{};
    EXPECT_EQ(base64UrlNoPad(zeros), "AAAAAAAAAAAAAAAAAAAAAA");
}

TEST(SessionToken, Base64UrlUsesUrlSafeAlphabetNoPadding) {
    // 0xFB,0xFF,0xBF repeated picks the high glyphs: standard base64 would emit
    // '+' and '/', base64url must emit '-' and '_', and never '='.
    SessionTokenBytes bytes{};
    for (std::size_t i = 0; i + 2 < bytes.size(); i += 3) {
        bytes[i] = 0xFBU;
        bytes[i + 1] = 0xFFU;
        bytes[i + 2] = 0xBFU;
    }
    const std::string enc = base64UrlNoPad(bytes);
    EXPECT_EQ(enc.find('='), std::string::npos);
    EXPECT_EQ(enc.find('+'), std::string::npos);
    EXPECT_EQ(enc.find('/'), std::string::npos);
    EXPECT_NE(enc.find('-'), std::string::npos);
    EXPECT_NE(enc.find('_'), std::string::npos);
    EXPECT_EQ(enc.size(), 22U);  // 16 bytes → 22 base64 chars, no padding
}

}  // namespace
