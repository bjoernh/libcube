#pragma once

#include "Messages.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace cube::detail::codec {

// ── Request encoders (client → cubed) ───────────────────────────────────────
// Each produces a single JSON object string matching cube-proto's Request
// enum (internally tagged on "cmd").

[[nodiscard]] std::string encodeHello(std::uint64_t id, std::string_view protocolVersion);
[[nodiscard]] std::string encodeRegister(std::uint64_t id, std::string_view name,
                                         std::string_view mode,
                                         std::optional<std::string_view> sessionToken);
[[nodiscard]] std::string encodeBufferRegister(std::uint64_t id, std::uint32_t bufferId,
                                               std::uint32_t width, std::uint32_t height,
                                               std::uint32_t stride, std::uint32_t size,
                                               BufferFormat format = BufferFormat::Rgb565);
/// `present`. `layer` is omitted on the wire when nullopt or 0 (the connection's
/// base layer — the v6 behaviour); a non-zero `layer` returned by
/// `overlay.acquire` targets that overlay layer (cube-proto request.rs).
[[nodiscard]] std::string encodePresent(std::uint64_t id, std::uint64_t seq,
                                        std::uint32_t bufferId,
                                        std::optional<std::uint32_t> layer = std::nullopt);
[[nodiscard]] std::string encodeDescribe(std::uint64_t id, std::string_view app);
[[nodiscard]] std::string encodeGetAll(std::uint64_t id, std::string_view app);

// ── Compositor request encoders (SDS v7 §5.13, §6.1) ────────────────────────
/// `overlay.acquire`. `z` (stacking order) and `input` (mode) are each omitted
/// on the wire when nullopt (serde skip_serializing_if; daemon defaults z=1,
/// input="none"). The OK response carries the assigned `result.layer`.
[[nodiscard]] std::string encodeOverlayAcquire(std::uint64_t id, std::optional<std::int32_t> z,
                                              std::optional<OverlayInputMode> input);
/// `overlay.release`. `layer` is the id returned by `overlay.acquire`.
[[nodiscard]] std::string encodeOverlayRelease(std::uint64_t id, std::uint32_t layer);
/// `launch` with an optional `transition` (omitted on the wire when nullopt).
[[nodiscard]] std::string encodeLaunch(std::uint64_t id, std::string_view app,
                                      std::optional<TransitionSpec> transition = std::nullopt);
/// `focus` with an optional `transition` (omitted on the wire when nullopt).
[[nodiscard]] std::string encodeFocus(std::uint64_t id, std::string_view app,
                                     std::optional<TransitionSpec> transition = std::nullopt);

// ── Event encoder (client → cubed) ──────────────────────────────────────────
// client.stats is the one client→cubed *event* (cube-proto event.rs §6.2): it
// carries no id/cmd and is fire-and-forget. `videoLatencyUs` is omitted when
// nullopt to match the proto's skip_serializing_if.
[[nodiscard]] std::string encodeClientStats(std::string_view client,
                                            std::uint64_t remoteSenderDropped,
                                            std::uint64_t lastSeq,
                                            std::optional<std::uint64_t> videoLatencyUs);

// ── Decode (cubed → client) ─────────────────────────────────────────────────

/// Parse one JSON message into a response or an event. Returns std::nullopt
/// if the input is not valid JSON or is neither a response nor an event.
[[nodiscard]] std::optional<Inbound> decode(std::string_view json);

}  // namespace cube::detail::codec
