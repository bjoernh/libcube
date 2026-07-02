#pragma once

#include "Messages.h"

#include <cube/Overlay.h>

#include <cstdint>
#include <optional>

namespace cube::detail {

class ControlPlaneClient;

/// Acquire a client overlay and wrap it in an RAII `cube::Overlay` (plan R6.4).
/// Acquires a layer of mode `input` over the client's own base, then registers
/// `bufferCount` ARGB8888 buffers of `width`×`height` through the sealed-memfd
/// path. On any failure AFTER the layer is acquired the layer is released before
/// the exception propagates, so a malformed/again-failed setup never leaks a
/// server-side layer (R6.6). `client` must outlive the returned handle.
///
/// Throws OverlayNotPermittedError / OverlayBusyError / OverlayRequestError from
/// the acquire, or a buffer-registration error, exactly as ControlPlaneClient
/// surfaces them.
[[nodiscard]] cube::Overlay acquireOverlaySession(ControlPlaneClient& client,
                                                  OverlayInputMode input, std::uint32_t width,
                                                  std::uint32_t height,
                                                  std::optional<std::int32_t> z = std::nullopt,
                                                  std::size_t bufferCount = 2);

}  // namespace cube::detail
