#pragma once

#include "ParamStore.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <variant>

namespace cube::detail {

// ── Decoded inbound messages ────────────────────────────────────────────────
// cubed sends two kinds of message on the control connection: responses to
// our requests (carry `"ok"`) and unsolicited events (carry `"event"`).

/// A response to a request we sent, correlated by `id`.
struct WireResponse {
    std::uint64_t id{0};
    bool ok{false};
    /// Error code string (e.g. "EUNKNOWN") when `ok == false`.
    std::string error_code;
    std::string error_message;
    /// Raw JSON of the `result` object when `ok == true` (may be empty).
    std::string result_json;
};

// ── Events ──────────────────────────────────────────────────────────────────
struct EvPresentDisplayed {
    std::uint64_t seq{0};
    std::uint32_t buffer_id{0};
};
struct EvBufferRelease {
    std::uint32_t buffer_id{0};
    std::uint64_t seq{0};
    std::string reason;
};
struct EvParamChanged {
    std::string app;
    std::uint64_t seq{0};
    std::string key;
    ParamValue value;
};
struct EvParamsChanged {
    std::string app;
    std::uint64_t seq{0};
    std::map<std::string, ParamValue> values;
};
struct EvInputEvent {
    std::uint64_t input_seq{0};
    std::int64_t t_us{0};
    std::string kind;  // "key" / "abs" / evdev EV_* string
    std::string code;  // "BTN_A" / "ABS_X"
    std::int32_t value{0};
    std::uint8_t player{0};  // player slot (additive; defaults to 0 when absent)
};
struct EvInputSnapshot {
    std::uint64_t input_seq{0};
    std::string device;
    std::map<std::string, std::int32_t> keys;
    std::map<std::string, std::int32_t> abs;
    std::uint8_t player{0};  // player slot whose state this is (additive; defaults to 0)
};
struct EvInputDropped {
    std::uint64_t since_seq{0};
    std::uint8_t player{0};  // player slot whose stream dropped (additive; defaults to 0)
};
/// Controller connect/disconnect notification (SYS §5.7.1). `connected:false`
/// on physical removal; `connected:true` on (re)connect, followed by an
/// `input.snapshot` of the current button/axis state. Legacy single-controller
/// path only (slot 0); the multiplayer pump emits `input.player_connected`
/// instead — see EvInputPlayerConnected.
struct EvInputDeviceState {
    std::string device;
    bool connected{false};
};
/// A pad was assigned to player `player` (cube-gamepad "Wire-format changes").
/// `name` is the controller's human-readable name; `vid_pid` is its
/// lower-case "vvvv:pppp" identity (empty when the pad reports none). The
/// multiplayer input pump emits this — NOT `input.device_state` — so it is the
/// event that marks a player slot connected on the cube. Without handling it,
/// every Joystick::isConnected() is stuck false and games that gate on it run
/// all-AI even with pads attached.
struct EvInputPlayerConnected {
    std::uint8_t player{0};
    std::string name;
    std::string vid_pid;
};
/// A pad left player `player` (cube-gamepad "Wire-format changes").
struct EvInputPlayerDisconnected {
    std::uint8_t player{0};
};
struct EvPowerState {
    std::string state;  // "active" / "blanked"
};
struct EvAppStopped {
    std::string app;
};
struct EvFrameStreamBound {
    std::uint32_t max_inflight{0};
    std::string policy;
    std::uint32_t expected_payload_bytes{0};
    std::string mtu_hint;
};
/// Any event we don't model explicitly.
struct EvUnknown {
    std::string name;
};

using WireEvent =
    std::variant<EvPresentDisplayed, EvBufferRelease, EvParamChanged, EvParamsChanged,
                 EvInputEvent, EvInputSnapshot, EvInputDropped, EvInputDeviceState,
                 EvInputPlayerConnected, EvInputPlayerDisconnected, EvPowerState, EvAppStopped,
                 EvFrameStreamBound, EvUnknown>;

/// A decoded inbound message is either a response or an event.
using Inbound = std::variant<WireResponse, WireEvent>;

}  // namespace cube::detail
