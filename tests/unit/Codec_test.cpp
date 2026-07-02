#include "control/Codec.h"

#include <cube/Overlay.h>

#include <nlohmann/json.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <fstream>
#include <optional>
#include <string>
#include <variant>

namespace {

using nlohmann::json;
namespace codec = cube::detail::codec;

// ── Request encoders ────────────────────────────────────────────────────────

TEST(Codec, encodeHelloMatchesProto) {
    const json j = json::parse(codec::encodeHello(1, "1.0"));
    EXPECT_EQ(j.at("cmd"), "hello");
    EXPECT_EQ(j.at("id"), 1U);
    EXPECT_EQ(j.at("protocol_version"), "1.0");
}

TEST(Codec, encodeRegisterLocalOmitsToken) {
    const json j = json::parse(codec::encodeRegister(2, "snake", "local", std::nullopt));
    EXPECT_EQ(j.at("cmd"), "register");
    EXPECT_EQ(j.at("id"), 2U);
    EXPECT_EQ(j.at("name"), "snake");
    EXPECT_EQ(j.at("mode"), "local");
    EXPECT_FALSE(j.contains("session_token"));
}

TEST(Codec, encodeRegisterRemoteCarriesToken) {
    const json j = json::parse(codec::encodeRegister(3, "snake", "remote", "deadbeef"));
    EXPECT_EQ(j.at("mode"), "remote");
    EXPECT_EQ(j.at("session_token"), "deadbeef");
}

TEST(Codec, encodeBufferRegisterMatchesProto) {
    const json j = json::parse(codec::encodeBufferRegister(4, 7, 384, 64, 768, 49152));
    EXPECT_EQ(j.at("cmd"), "buffer.register");
    EXPECT_EQ(j.at("id"), 4U);
    EXPECT_EQ(j.at("buffer_id"), 7U);
    EXPECT_EQ(j.at("format"), "RGB565");
    EXPECT_EQ(j.at("width"), 384U);
    EXPECT_EQ(j.at("height"), 64U);
    EXPECT_EQ(j.at("stride"), 768U);
    EXPECT_EQ(j.at("size"), 49152U);
}

TEST(Codec, encodePresentMatchesProto) {
    const json j = json::parse(codec::encodePresent(5, 1234, 2));
    EXPECT_EQ(j.at("cmd"), "present");
    EXPECT_EQ(j.at("id"), 5U);
    EXPECT_EQ(j.at("seq"), 1234U);
    EXPECT_EQ(j.at("buffer_id"), 2U);
    EXPECT_FALSE(j.contains("damage"));  // v1 always full-frame
}

TEST(Codec, encodeDescribeAndGetAll) {
    const json d = json::parse(codec::encodeDescribe(6, "rainbow"));
    EXPECT_EQ(d.at("cmd"), "describe");
    EXPECT_EQ(d.at("app"), "rainbow");
    const json g = json::parse(codec::encodeGetAll(7, "rainbow"));
    EXPECT_EQ(g.at("cmd"), "get-all");
    EXPECT_EQ(g.at("app"), "rainbow");
}

TEST(Codec, encodeClientStatsMatchesEventShape) {
    // cube-proto models client.stats as an Event (event.rs), not a Request:
    // {"event":"client.stats","client",...,"remote_sender_dropped","last_seq"}.
    const json j = json::parse(codec::encodeClientStats("rainbow", 4, 999, std::nullopt));
    EXPECT_EQ(j.at("event"), "client.stats");
    EXPECT_EQ(j.at("client"), "rainbow");
    EXPECT_EQ(j.at("remote_sender_dropped"), 4U);
    EXPECT_EQ(j.at("last_seq"), 999U);
    EXPECT_FALSE(j.contains("video_latency_us"));  // omitted when nullopt
    EXPECT_FALSE(j.contains("cmd"));
    EXPECT_FALSE(j.contains("id"));
}

TEST(Codec, encodeClientStatsIncludesLatencyWhenPresent) {
    const json j = json::parse(codec::encodeClientStats("rainbow", 0, 1, 18500));
    EXPECT_EQ(j.at("video_latency_us"), 18500U);
}

// ── Response decode ─────────────────────────────────────────────────────────

TEST(Codec, decodeOkResponse) {
    auto in = codec::decode(R"({"id":2,"ok":true})");
    ASSERT_TRUE(in.has_value());
    ASSERT_TRUE(std::holds_alternative<cube::detail::WireResponse>(in.value()));
    const auto& r = std::get<cube::detail::WireResponse>(in.value());
    EXPECT_EQ(r.id, 2U);
    EXPECT_TRUE(r.ok);
}

TEST(Codec, decodeErrorResponseCarriesCode) {
    auto in = codec::decode(
        R"({"id":6,"ok":false,"error":{"code":"EUNKNOWN","message":"not impl"}})");
    ASSERT_TRUE(in.has_value());
    const auto& r = std::get<cube::detail::WireResponse>(in.value());
    EXPECT_FALSE(r.ok);
    EXPECT_EQ(r.error_code, "EUNKNOWN");
    EXPECT_EQ(r.error_message, "not impl");
}

TEST(Codec, decodeOkResponseWithResult) {
    auto in = codec::decode(R"({"id":7,"ok":true,"result":{"apps":["a","b"]}})");
    ASSERT_TRUE(in.has_value());
    const auto& r = std::get<cube::detail::WireResponse>(in.value());
    EXPECT_TRUE(r.ok);
    const json result = json::parse(r.result_json);
    EXPECT_EQ(result.at("apps").size(), 2U);
}

// ── Event decode ────────────────────────────────────────────────────────────

cube::detail::WireEvent decodeEventOrFail(std::string_view jsonText) {
    auto in = codec::decode(jsonText);
    EXPECT_TRUE(in.has_value());
    return std::get<cube::detail::WireEvent>(in.value());
}

TEST(Codec, decodePresentDisplayed) {
    const auto ev = decodeEventOrFail(
        R"({"event":"present.displayed","seq":42,"buffer_id":1})");
    ASSERT_TRUE(std::holds_alternative<cube::detail::EvPresentDisplayed>(ev));
    const auto& p = std::get<cube::detail::EvPresentDisplayed>(ev);
    EXPECT_EQ(p.seq, 42U);
    EXPECT_EQ(p.buffer_id, 1U);
}

TEST(Codec, decodeBufferRelease) {
    const auto ev = decodeEventOrFail(
        R"({"event":"buffer.release","buffer_id":2,"seq":10,"reason":"displayed"})");
    const auto& b = std::get<cube::detail::EvBufferRelease>(ev);
    EXPECT_EQ(b.buffer_id, 2U);
    EXPECT_EQ(b.seq, 10U);
    EXPECT_EQ(b.reason, "displayed");
}

TEST(Codec, decodeParamChangedFloat) {
    const auto ev = decodeEventOrFail(
        R"({"event":"param.changed","app":"rainbow","seq":3,"key":"speed",
            "value":{"type":"float","value":0.75}})");
    const auto& p = std::get<cube::detail::EvParamChanged>(ev);
    EXPECT_EQ(p.app, "rainbow");
    EXPECT_EQ(p.seq, 3U);
    EXPECT_EQ(p.key, "speed");
    ASSERT_TRUE(std::holds_alternative<float>(p.value));
    EXPECT_FLOAT_EQ(std::get<float>(p.value), 0.75F);
}

TEST(Codec, decodeParamsChangedBatch) {
    const auto ev = decodeEventOrFail(
        R"({"event":"params.changed","app":"snake","seq":9,"values":{
            "speed":{"type":"int","value":5},
            "wrap":{"type":"bool","value":true},
            "title":{"type":"string","value":"hi"}}})");
    const auto& p = std::get<cube::detail::EvParamsChanged>(ev);
    EXPECT_EQ(p.values.size(), 3U);
    EXPECT_EQ(std::get<int>(p.values.at("speed")), 5);
    EXPECT_TRUE(std::get<bool>(p.values.at("wrap")));
    EXPECT_EQ(std::get<std::string>(p.values.at("title")), "hi");
}

TEST(Codec, decodeInputEvent) {
    const auto ev = decodeEventOrFail(
        R"({"event":"input.event","input_seq":120,"t_us":99,"type":"key","code":"BTN_A","value":1})");
    const auto& i = std::get<cube::detail::EvInputEvent>(ev);
    EXPECT_EQ(i.input_seq, 120U);
    EXPECT_EQ(i.code, "BTN_A");
    EXPECT_EQ(i.value, 1);
}

TEST(Codec, decodeInputEventCarriesPlayer) {
    const auto ev = decodeEventOrFail(
        R"({"event":"input.event","input_seq":7,"type":"btn","code":"btn_a","value":1,"player":1})");
    const auto& i = std::get<cube::detail::EvInputEvent>(ev);
    EXPECT_EQ(static_cast<int>(i.player), 1);
    EXPECT_EQ(i.code, "btn_a");

    // Legacy events omit `player`; the additive field defaults to player 0.
    const auto legacy = decodeEventOrFail(
        R"({"event":"input.event","input_seq":8,"type":"btn","code":"btn_a","value":1})");
    EXPECT_EQ(static_cast<int>(std::get<cube::detail::EvInputEvent>(legacy).player), 0);
}

TEST(Codec, decodeInputSnapshot) {
    const auto ev = decodeEventOrFail(
        R"({"event":"input.snapshot","input_seq":5,"device":"pad",
            "keys":{"BTN_A":1},"abs":{"ABS_X":-100}})");
    const auto& s = std::get<cube::detail::EvInputSnapshot>(ev);
    EXPECT_EQ(s.keys.at("BTN_A"), 1);
    EXPECT_EQ(s.abs.at("ABS_X"), -100);
}

TEST(Codec, decodeInputDeviceState) {
    const auto on = decodeEventOrFail(
        R"({"event":"input.device_state","device":"8BitDo SN30 Pro","connected":true})");
    const auto& s = std::get<cube::detail::EvInputDeviceState>(on);
    EXPECT_EQ(s.device, "8BitDo SN30 Pro");
    EXPECT_TRUE(s.connected);

    const auto off = decodeEventOrFail(
        R"({"event":"input.device_state","device":"8BitDo SN30 Pro","connected":false})");
    EXPECT_FALSE(std::get<cube::detail::EvInputDeviceState>(off).connected);
}

TEST(Codec, decodeInputSnapshotCarriesPlayer) {
    const auto ev = decodeEventOrFail(
        R"({"event":"input.snapshot","input_seq":5,"device":"pad","player":2,
            "keys":{"btn_a":1},"abs":{}})");
    const auto& s = std::get<cube::detail::EvInputSnapshot>(ev);
    EXPECT_EQ(static_cast<int>(s.player), 2);
    // Legacy snapshots omit `player`; the additive field defaults to player 0.
    const auto legacy = decodeEventOrFail(
        R"({"event":"input.snapshot","input_seq":6,"device":"pad","keys":{},"abs":{}})");
    EXPECT_EQ(static_cast<int>(std::get<cube::detail::EvInputSnapshot>(legacy).player), 0);
}

TEST(Codec, decodeInputPlayerConnected) {
    const auto ev = decodeEventOrFail(
        R"({"event":"input.player_connected","player":1,"name":"8BitDo SN30 Pro",
            "vid_pid":"2dc8:6101"})");
    const auto& c = std::get<cube::detail::EvInputPlayerConnected>(ev);
    EXPECT_EQ(static_cast<int>(c.player), 1);
    EXPECT_EQ(c.name, "8BitDo SN30 Pro");
    EXPECT_EQ(c.vid_pid, "2dc8:6101");

    // vid_pid is omitted for pads with no USB identity (some BT pads).
    const auto noVid = decodeEventOrFail(
        R"({"event":"input.player_connected","player":0,"name":"Wireless Pad"})");
    EXPECT_TRUE(std::get<cube::detail::EvInputPlayerConnected>(noVid).vid_pid.empty());
}

TEST(Codec, decodeInputPlayerDisconnected) {
    const auto ev = decodeEventOrFail(R"({"event":"input.player_disconnected","player":3})");
    EXPECT_EQ(static_cast<int>(std::get<cube::detail::EvInputPlayerDisconnected>(ev).player), 3);
}

TEST(Codec, decodePowerStateAndAppStopped) {
    const auto p = decodeEventOrFail(R"({"event":"power.state","state":"blanked"})");
    EXPECT_EQ(std::get<cube::detail::EvPowerState>(p).state, "blanked");
    const auto a = decodeEventOrFail(R"({"event":"app.stopped","app":"snake"})");
    EXPECT_EQ(std::get<cube::detail::EvAppStopped>(a).app, "snake");
}

TEST(Codec, decodeFrameStreamBound) {
    const auto ev = decodeEventOrFail(
        R"({"event":"frame_stream.bound","max_inflight":3,"policy":"latest",
            "expected_payload_bytes":49152,"mtu_hint":"1500"})");
    const auto& f = std::get<cube::detail::EvFrameStreamBound>(ev);
    EXPECT_EQ(f.max_inflight, 3U);
    EXPECT_EQ(f.expected_payload_bytes, 49152U);
}

TEST(Codec, decodeUnknownEventIsCaptured) {
    const auto ev = decodeEventOrFail(R"({"event":"config.reloaded"})");
    ASSERT_TRUE(std::holds_alternative<cube::detail::EvUnknown>(ev));
    EXPECT_EQ(std::get<cube::detail::EvUnknown>(ev).name, "config.reloaded");
}

TEST(Codec, decodeGarbageReturnsNullopt) {
    EXPECT_FALSE(codec::decode("not json").has_value());
    EXPECT_FALSE(codec::decode("[]").has_value());
    EXPECT_FALSE(codec::decode("{}").has_value());
}

// ── Compositor request encoders (R6.8: previously zero coverage) ─────────────

using cube::TransitionKind;
using cube::TransitionSpec;
using cube::detail::OverlayInputMode;

TEST(Codec, transitionKindWireTokensCoverAllSixKinds) {
    // The public single-source-of-truth mapping must match cube-proto request.rs
    // TransitionKind snake_case tokens exactly (R6.3).
    EXPECT_EQ(cube::transitionKindToWire(TransitionKind::Cut), "cut");
    EXPECT_EQ(cube::transitionKindToWire(TransitionKind::Crossfade), "crossfade");
    EXPECT_EQ(cube::transitionKindToWire(TransitionKind::Dissolve), "dissolve");
    EXPECT_EQ(cube::transitionKindToWire(TransitionKind::DipToBlack), "dip_to_black");
    EXPECT_EQ(cube::transitionKindToWire(TransitionKind::ParticleDissolve), "particle_dissolve");
    EXPECT_EQ(cube::transitionKindToWire(TransitionKind::Push), "push");
}

TEST(Codec, encodeLaunchWithoutTransitionOmitsField) {
    const json j = json::parse(codec::encodeLaunch(31, "pixelflow"));
    EXPECT_EQ(j.at("cmd"), "launch");
    EXPECT_EQ(j.at("app"), "pixelflow");
    EXPECT_FALSE(j.contains("transition"));  // absent ⇒ daemon default
}

TEST(Codec, encodeFocusWithoutTransitionOmitsField) {
    const json j = json::parse(codec::encodeFocus(30, "snake"));
    EXPECT_EQ(j.at("cmd"), "focus");
    EXPECT_EQ(j.at("app"), "snake");
    EXPECT_FALSE(j.contains("transition"));
}

TEST(Codec, encodeTransitionOmitsDurationWhenUnset) {
    // TransitionSpec with no durationMs must not emit a duration_ms key
    // (cube-proto skip_serializing_if) — matches transition_on_launch.json.
    const json j = json::parse(codec::encodeLaunch(31, "pixelflow", TransitionSpec{}));
    ASSERT_TRUE(j.contains("transition"));
    EXPECT_EQ(j.at("transition").at("kind"), "cut");
    EXPECT_FALSE(j.at("transition").contains("duration_ms"));
}

TEST(Codec, encodeTransitionCarriesKindAndDuration) {
    const json j = json::parse(
        codec::encodeFocus(30, "snake", TransitionSpec{TransitionKind::Crossfade, 250U}));
    ASSERT_TRUE(j.contains("transition"));
    EXPECT_EQ(j.at("transition").at("kind"), "crossfade");
    EXPECT_EQ(j.at("transition").at("duration_ms"), 250U);
}

TEST(Codec, encodeOverlayAcquireMatchesFixtureShape) {
    // overlay_acquire.json: {"cmd":"overlay.acquire","id":40,"input":"modal","z":1}
    const json j =
        json::parse(codec::encodeOverlayAcquire(40, /*z=*/1, OverlayInputMode::Modal));
    EXPECT_EQ(j.at("cmd"), "overlay.acquire");
    EXPECT_EQ(j.at("id"), 40U);
    EXPECT_EQ(j.at("input"), "modal");
    EXPECT_EQ(j.at("z"), 1);
}

TEST(Codec, encodeOverlayAcquireOmitsOptionalFields) {
    const json j = json::parse(codec::encodeOverlayAcquire(40, std::nullopt, std::nullopt));
    EXPECT_FALSE(j.contains("z"));      // daemon default z=1
    EXPECT_FALSE(j.contains("input"));  // daemon default input="none"
}

TEST(Codec, encodeOverlayReleaseMatchesFixtureShape) {
    const json j = json::parse(codec::encodeOverlayRelease(42, 7));
    EXPECT_EQ(j.at("cmd"), "overlay.release");
    EXPECT_EQ(j.at("id"), 42U);
    EXPECT_EQ(j.at("layer"), 7U);
}

TEST(Codec, encodeBufferRegisterArgb8888Token) {
    const json j = json::parse(codec::encodeBufferRegister(
        4, 7, 384, 64, 1536, 98304, cube::detail::BufferFormat::Argb8888));
    EXPECT_EQ(j.at("format"), "ARGB8888");  // overlay layers use real alpha
}

// ── Golden wire fixtures (R4.3/R7.1): the cross-SDK contract artifact ────────
// The core repo's cube-proto writes canonical JSON to tests/fixtures/wire/*.json.
// libcube's encoders must reproduce those shapes byte-for-byte (semantically —
// key order aside) or the SDKs have drifted from the daemon. The directory is
// baked in by CMake; when it is absent (e.g. a standalone libcube checkout) the
// fixture assertions self-skip rather than fail.
#ifdef CUBE_WIRE_FIXTURES_DIR
namespace {
[[nodiscard]] std::optional<json> loadFixture(const std::string& name) {
    std::ifstream f{std::string{CUBE_WIRE_FIXTURES_DIR} + "/" + name};
    if (!f) {
        return std::nullopt;
    }
    json j = json::parse(f, nullptr, false);
    return j.is_discarded() ? std::nullopt : std::optional<json>{std::move(j)};
}
}  // namespace

TEST(CodecFixtures, transitionOnFocusMatchesGolden) {
    const auto fx = loadFixture("transition_on_focus.json");
    if (!fx.has_value()) {
        GTEST_SKIP() << "wire fixtures not present";
    }
    const std::uint32_t id = fx->at("id").get<std::uint32_t>();
    const std::uint32_t dur = fx->at("transition").at("duration_ms").get<std::uint32_t>();
    const json got = json::parse(codec::encodeFocus(
        id, fx->at("app").get<std::string>(), TransitionSpec{TransitionKind::Crossfade, dur}));
    EXPECT_EQ(got, *fx) << "libcube focus+transition encoding drifted from cube-proto golden";
}

TEST(CodecFixtures, transitionOnLaunchMatchesGolden) {
    const auto fx = loadFixture("transition_on_launch.json");
    if (!fx.has_value()) {
        GTEST_SKIP() << "wire fixtures not present";
    }
    const std::uint32_t id = fx->at("id").get<std::uint32_t>();
    const json got = json::parse(
        codec::encodeLaunch(id, fx->at("app").get<std::string>(), TransitionSpec{}));
    EXPECT_EQ(got, *fx) << "libcube launch+transition encoding drifted from cube-proto golden";
}

TEST(CodecFixtures, overlayAcquireMatchesGolden) {
    const auto fx = loadFixture("overlay_acquire.json");
    if (!fx.has_value()) {
        GTEST_SKIP() << "wire fixtures not present";
    }
    const json got = json::parse(codec::encodeOverlayAcquire(
        fx->at("id").get<std::uint32_t>(), fx->at("z").get<std::int32_t>(),
        OverlayInputMode::Modal));
    EXPECT_EQ(got, *fx);
}

TEST(CodecFixtures, overlayReleaseMatchesGolden) {
    const auto fx = loadFixture("overlay_release.json");
    if (!fx.has_value()) {
        GTEST_SKIP() << "wire fixtures not present";
    }
    const json got = json::parse(codec::encodeOverlayRelease(
        fx->at("id").get<std::uint32_t>(), fx->at("layer").get<std::uint32_t>()));
    EXPECT_EQ(got, *fx);
}

TEST(CodecFixtures, presentWithLayerMatchesGolden) {
    const auto fx = loadFixture("present_with_layer.json");
    if (!fx.has_value()) {
        GTEST_SKIP() << "wire fixtures not present";
    }
    const json got = json::parse(codec::encodePresent(
        fx->at("id").get<std::uint32_t>(), fx->at("seq").get<std::uint64_t>(),
        fx->at("buffer_id").get<std::uint32_t>(), fx->at("layer").get<std::uint32_t>()));
    EXPECT_EQ(got, *fx);
}
#endif  // CUBE_WIRE_FIXTURES_DIR

}  // namespace
