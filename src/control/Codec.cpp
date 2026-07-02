#include "Codec.h"

#include <nlohmann/json.hpp>

#include <string>

namespace cube::detail::codec {

namespace {

using nlohmann::json;

/// Wire token for a buffer format (cube-proto value.rs Format).
[[nodiscard]] const char* formatToken(BufferFormat f) {
    return f == BufferFormat::Argb8888 ? "ARGB8888" : "RGB565";
}

/// Wire token for an overlay input mode (cube-proto request.rs OverlayInputMode).
[[nodiscard]] const char* inputModeToken(OverlayInputMode m) {
    return m == OverlayInputMode::Modal ? "modal" : "none";
}

/// Wire token for a transition kind (cube-proto request.rs TransitionKind).
/// Delegates to the public single-source-of-truth mapping (R6.3) so the codec
/// and the app-facing helper can never disagree on a token.
[[nodiscard]] std::string_view transitionKindToken(TransitionKind k) {
    return cube::transitionKindToWire(k);
}

/// Decode a cube-proto ParamValue object: {"type":"float","value":0.5}.
/// Color / vec2 / vec3 are stored as their string / best-effort form; the
/// app-facing types we support are bool / int / float / string / enum.
[[nodiscard]] std::optional<ParamValue> decodeParamValue(const json& j) {
    if (!j.is_object() || !j.contains("type") || !j.contains("value")) {
        return std::nullopt;
    }
    const std::string type = j.at("type").get<std::string>();
    const json& v = j.at("value");
    if (type == "bool" && v.is_boolean()) {
        return ParamValue{v.get<bool>()};
    }
    if (type == "int" && v.is_number_integer()) {
        return ParamValue{static_cast<int>(v.get<std::int64_t>())};
    }
    if (type == "float" && v.is_number()) {
        return ParamValue{static_cast<float>(v.get<double>())};
    }
    if ((type == "string" || type == "enum") && v.is_string()) {
        return ParamValue{v.get<std::string>()};
    }
    return std::nullopt;
}

[[nodiscard]] WireEvent decodeEvent(const std::string& name, const json& j) {
    const auto str = [&](const char* k) -> std::string {
        return j.contains(k) && j.at(k).is_string() ? j.at(k).get<std::string>() : std::string{};
    };
    const auto u64 = [&](const char* k) -> std::uint64_t {
        return j.contains(k) && j.at(k).is_number() ? j.at(k).get<std::uint64_t>() : 0ULL;
    };
    const auto u32 = [&](const char* k) -> std::uint32_t {
        return j.contains(k) && j.at(k).is_number() ? j.at(k).get<std::uint32_t>() : 0U;
    };
    const auto i32 = [&](const char* k) -> std::int32_t {
        return j.contains(k) && j.at(k).is_number() ? j.at(k).get<std::int32_t>() : 0;
    };
    const auto boolean = [&](const char* k) -> bool {
        return j.contains(k) && j.at(k).is_boolean() && j.at(k).get<bool>();
    };

    if (name == "present.displayed") {
        return EvPresentDisplayed{.seq = u64("seq"), .buffer_id = u32("buffer_id")};
    }
    if (name == "buffer.release") {
        return EvBufferRelease{
            .buffer_id = u32("buffer_id"), .seq = u64("seq"), .reason = str("reason")};
    }
    if (name == "param.changed") {
        EvParamChanged ev{.app = str("app"), .seq = u64("seq"), .key = str("key"), .value = {}};
        if (j.contains("value")) {
            if (auto pv = decodeParamValue(j.at("value"))) {
                ev.value = std::move(*pv);
            }
        }
        return ev;
    }
    if (name == "params.changed") {
        EvParamsChanged ev{.app = str("app"), .seq = u64("seq"), .values = {}};
        if (j.contains("values") && j.at("values").is_object()) {
            for (const auto& [k, vj] : j.at("values").items()) {
                if (auto pv = decodeParamValue(vj)) {
                    ev.values.emplace(k, std::move(*pv));
                }
            }
        }
        return ev;
    }
    if (name == "input.event") {
        return EvInputEvent{.input_seq = u64("input_seq"),
                            .t_us = j.contains("t_us") ? j.at("t_us").get<std::int64_t>() : 0,
                            .kind = str("type"),
                            .code = str("code"),
                            .value = i32("value"),
                            .player = static_cast<std::uint8_t>(u32("player"))};
    }
    if (name == "input.snapshot") {
        EvInputSnapshot ev{.input_seq = u64("input_seq"), .device = str("device"), .keys = {},
                           .abs = {}, .player = static_cast<std::uint8_t>(u32("player"))};
        if (j.contains("keys") && j.at("keys").is_object()) {
            for (const auto& [k, vj] : j.at("keys").items()) {
                ev.keys.emplace(k, vj.get<std::int32_t>());
            }
        }
        if (j.contains("abs") && j.at("abs").is_object()) {
            for (const auto& [k, vj] : j.at("abs").items()) {
                ev.abs.emplace(k, vj.get<std::int32_t>());
            }
        }
        return ev;
    }
    if (name == "input.dropped") {
        return EvInputDropped{.since_seq = u64("since_seq"),
                              .player = static_cast<std::uint8_t>(u32("player"))};
    }
    if (name == "input.device_state") {
        return EvInputDeviceState{.device = str("device"), .connected = boolean("connected")};
    }
    if (name == "input.player_connected") {
        return EvInputPlayerConnected{.player = static_cast<std::uint8_t>(u32("player")),
                                      .name = str("name"), .vid_pid = str("vid_pid")};
    }
    if (name == "input.player_disconnected") {
        return EvInputPlayerDisconnected{.player = static_cast<std::uint8_t>(u32("player"))};
    }
    if (name == "power.state") {
        return EvPowerState{.state = str("state")};
    }
    if (name == "app.stopped") {
        return EvAppStopped{.app = str("app")};
    }
    if (name == "overlay.dismissed") {
        return EvOverlayDismissed{.layer = u32("layer"), .reason = str("reason")};
    }
    if (name == "frame_stream.bound") {
        return EvFrameStreamBound{.max_inflight = u32("max_inflight"),
                                  .policy = str("policy"),
                                  .expected_payload_bytes = u32("expected_payload_bytes"),
                                  .mtu_hint = str("mtu_hint")};
    }
    return EvUnknown{.name = name};
}

}  // namespace

std::string encodeHello(std::uint64_t id, std::string_view protocolVersion) {
    const json j{{"cmd", "hello"}, {"id", id}, {"protocol_version", protocolVersion}};
    return j.dump();
}

std::string encodeRegister(std::uint64_t id, std::string_view name, std::string_view mode,
                           std::optional<std::string_view> sessionToken) {
    json j{{"cmd", "register"}, {"id", id}, {"name", name}, {"mode", mode}};
    if (sessionToken.has_value()) {
        j["session_token"] = *sessionToken;
    }
    return j.dump();
}

std::string encodeBufferRegister(std::uint64_t id, std::uint32_t bufferId, std::uint32_t width,
                                 std::uint32_t height, std::uint32_t stride, std::uint32_t size,
                                 BufferFormat format) {
    const json j{{"cmd", "buffer.register"}, {"id", id},          {"buffer_id", bufferId},
                 {"format", formatToken(format)}, {"width", width}, {"height", height},
                 {"stride", stride},          {"size", size}};
    return j.dump();
}

std::string encodePresent(std::uint64_t id, std::uint64_t seq, std::uint32_t bufferId,
                          std::optional<std::uint32_t> layer) {
    json j{{"cmd", "present"}, {"id", id}, {"seq", seq}, {"buffer_id", bufferId}};
    // Omit `layer` when targeting the base layer (absent or 0) so the legacy
    // present shape stays byte-identical (cube-proto skip_serializing_if).
    if (layer.has_value() && *layer != 0) {
        j["layer"] = *layer;
    }
    return j.dump();
}

std::string encodeOverlayAcquire(std::uint64_t id, std::optional<std::int32_t> z,
                                 std::optional<OverlayInputMode> input) {
    json j{{"cmd", "overlay.acquire"}, {"id", id}};
    if (z.has_value()) {
        j["z"] = *z;
    }
    if (input.has_value()) {
        j["input"] = inputModeToken(*input);
    }
    return j.dump();
}

std::string encodeOverlayRelease(std::uint64_t id, std::uint32_t layer) {
    const json j{{"cmd", "overlay.release"}, {"id", id}, {"layer", layer}};
    return j.dump();
}

namespace {
[[nodiscard]] json transitionObject(const TransitionSpec& t) {
    json spec{{"kind", transitionKindToken(t.kind)}};
    if (t.durationMs.has_value()) {
        spec["duration_ms"] = *t.durationMs;
    }
    return spec;
}
}  // namespace

std::string encodeLaunch(std::uint64_t id, std::string_view app,
                         std::optional<TransitionSpec> transition) {
    json j{{"cmd", "launch"}, {"id", id}, {"app", app}};
    if (transition.has_value()) {
        j["transition"] = transitionObject(*transition);
    }
    return j.dump();
}

std::string encodeFocus(std::uint64_t id, std::string_view app,
                        std::optional<TransitionSpec> transition) {
    json j{{"cmd", "focus"}, {"id", id}, {"app", app}};
    if (transition.has_value()) {
        j["transition"] = transitionObject(*transition);
    }
    return j.dump();
}

std::string encodeDescribe(std::uint64_t id, std::string_view app) {
    const json j{{"cmd", "describe"}, {"id", id}, {"app", app}};
    return j.dump();
}

std::string encodeGetAll(std::uint64_t id, std::string_view app) {
    const json j{{"cmd", "get-all"}, {"id", id}, {"app", app}};
    return j.dump();
}

std::string encodeClientStats(std::string_view client, std::uint64_t remoteSenderDropped,
                              std::uint64_t lastSeq,
                              std::optional<std::uint64_t> videoLatencyUs) {
    // cube-proto's ClientStats is an Event (event.rs §6.2): no id/cmd. cubed's
    // status surface ingests it to update remote-sender drop counters.
    json j{{"event", "client.stats"},
           {"client", client},
           {"remote_sender_dropped", remoteSenderDropped},
           {"last_seq", lastSeq}};
    if (videoLatencyUs.has_value()) {
        j["video_latency_us"] = *videoLatencyUs;  // omitted when None (skip_serializing_if)
    }
    return j.dump();
}

std::optional<Inbound> decode(std::string_view jsonText) {
    json j = json::parse(jsonText, nullptr, /*allow_exceptions=*/false);
    if (j.is_discarded() || !j.is_object()) {
        return std::nullopt;
    }

    if (j.contains("event") && j.at("event").is_string()) {
        return Inbound{decodeEvent(j.at("event").get<std::string>(), j)};
    }

    if (j.contains("ok") && j.contains("id")) {
        WireResponse r;
        r.id = j.at("id").get<std::uint64_t>();
        r.ok = j.at("ok").get<bool>();
        if (!r.ok && j.contains("error") && j.at("error").is_object()) {
            const json& err = j.at("error");
            if (err.contains("code") && err.at("code").is_string()) {
                r.error_code = err.at("code").get<std::string>();
            }
            if (err.contains("message") && err.at("message").is_string()) {
                r.error_message = err.at("message").get<std::string>();
            }
        }
        if (r.ok && j.contains("result") && !j.at("result").is_null()) {
            r.result_json = j.at("result").dump();
        }
        return Inbound{r};
    }

    return std::nullopt;
}

}  // namespace cube::detail::codec
