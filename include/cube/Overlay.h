#pragma once

#include <cube/Errors.h>

#include <cstdint>
#include <optional>
#include <string_view>

/// Public, app-facing overlay + transition types for the Cube 2.0 compositor
/// (SDS v7 §5.13, §5.7.1, §6.1). These mirror cube-proto's wire enums and are
/// kept feature-symmetric with the cubekit (Rust) SDK so the same overlay
/// lifecycle is available from both clients:
///
///   1. acquire an overlay over the app's own base layer  (`OverlayInputMode`)
///   2. present an ARGB8888 buffer into the returned layer id
///   3. release the layer
///   4. observe dismissal                                  (`OverlayDismissReason`)
///   5. read controller input while the overlay is `Modal` (the existing input
///      path — reserved keys Back/Home/Power are never delivered to the overlay)
///   6. attach a transition hint to a focus/launch change  (`TransitionSpec`)
///
/// A `layer` id (u32) is assigned by `cubed` at acquire time and is used both on
/// the subsequent present and on release. Acquiring without overlay capability
/// raises `cube::OverlayNotPermittedError` (cubed's `EPERM`).
namespace cube {

/// Input mode requested when acquiring an overlay (cube-proto
/// `OverlayInputMode`). `None` is purely visual — controller input keeps
/// flowing to the focused base app. `Modal` pushes an input grab so non-reserved
/// controller events route to the overlay owner while it is shown (§5.7.1).
enum class OverlayInputMode { None, Modal };

/// Why a held overlay was dismissed (cube-proto `OverlayDismissReason`). On any
/// of these the owner MUST stop presenting into the layer.
enum class OverlayDismissReason {
    /// The owner released it (`release`) or its connection closed.
    Released,
    /// The base app lost focus, taking its over-self overlay with it.
    FocusLost,
    /// The display blanked.
    Blanked,
    /// A wire token this build does not recognise (forward-compat).
    Unknown,
};

/// Map the snake_case wire token carried by an `overlay.dismissed` event to the
/// public enum. Unknown tokens map to `OverlayDismissReason::Unknown`.
[[nodiscard]] inline OverlayDismissReason overlayDismissReasonFromWire(std::string_view reason) {
    if (reason == "released") {
        return OverlayDismissReason::Released;
    }
    if (reason == "focus_lost") {
        return OverlayDismissReason::FocusLost;
    }
    if (reason == "blanked") {
        return OverlayDismissReason::Blanked;
    }
    return OverlayDismissReason::Unknown;
}

/// Transition kind requested on a focus change (cube-proto `TransitionKind`).
/// `Cut` (or `durationMs == 0`) is the hard-cut opt-out reproducing v6's abrupt
/// swap; `Crossfade` blends the outgoing and incoming images.
enum class TransitionKind { Cut, Crossfade };

/// Animated transition hint attached to a `launch` / `focus` request
/// (cube-proto `TransitionSpec`). `durationMs` is optional — absent ⇒ `cubed`'s
/// configured default (and `0` ≡ `Cut`); `cubed` clamps it to a sane range.
struct TransitionSpec {
    TransitionKind kind{TransitionKind::Cut};
    std::optional<std::uint32_t> durationMs{};
};

}  // namespace cube
