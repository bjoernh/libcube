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
                                               std::uint32_t stride, std::uint32_t size);
[[nodiscard]] std::string encodePresent(std::uint64_t id, std::uint64_t seq,
                                        std::uint32_t bufferId);
[[nodiscard]] std::string encodeDescribe(std::uint64_t id, std::string_view app);
[[nodiscard]] std::string encodeGetAll(std::uint64_t id, std::string_view app);

// ── Decode (cubed → client) ─────────────────────────────────────────────────

/// Parse one JSON message into a response or an event. Returns std::nullopt
/// if the input is not valid JSON or is neither a response nor an event.
[[nodiscard]] std::optional<Inbound> decode(std::string_view json);

}  // namespace cube::detail::codec
