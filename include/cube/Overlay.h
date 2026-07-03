#pragma once

#include <cube/Errors.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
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
    /// An involuntary teardown of a still-held layer — most notably the owner's
    /// connection closing (cubed's owner-disconnect sweep). NOTE: cubed does
    /// *not* emit a dismissal back to the releaser on its own `overlay.release`
    /// (the releaser already knows), so an owner never observes this reason as an
    /// ack of its own call — only when a layer it still holds is taken from it.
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
/// swap; the remaining kinds animate a blend between the outgoing and incoming
/// images. The full set mirrors cube-proto `request.rs` `TransitionKind::ALL`
/// (SDS v7 §5.13, D8 — the daemon advertises its supported set in the `hello`
/// response's `capabilities.transition_kinds`, decoding an unknown token to
/// `Cut`). Serialize to the snake_case tokens via `transitionKindToWire`.
enum class TransitionKind {
    /// Hard cut — zero intermediate frames (the v6 behaviour). Wire: "cut".
    Cut,
    /// Per-channel crossfade between the two images. Wire: "crossfade".
    Crossfade,
    /// Whole-pixel random fizzle reveal of the incoming image. Wire: "dissolve".
    Dissolve,
    /// Fade the outgoing image to black, then up to the incoming image.
    /// Wire: "dip_to_black".
    DipToBlack,
    /// Vertical particle curtain — the incoming image rains in from the top.
    /// Wire: "particle_dissolve".
    ParticleDissolve,
    /// Vertical slide — the incoming image pushes in from the top, displacing
    /// the outgoing image out the bottom. Wire: "push".
    Push,
};

/// The snake_case wire token for a `TransitionKind` (cube-proto request.rs).
/// The single source of truth shared by the codec and any diagnostics.
[[nodiscard]] inline std::string_view transitionKindToWire(TransitionKind kind) {
    switch (kind) {
        case TransitionKind::Crossfade:
            return "crossfade";
        case TransitionKind::Dissolve:
            return "dissolve";
        case TransitionKind::DipToBlack:
            return "dip_to_black";
        case TransitionKind::ParticleDissolve:
            return "particle_dissolve";
        case TransitionKind::Push:
            return "push";
        case TransitionKind::Cut:
            break;
    }
    return "cut";
}

/// Animated transition hint attached to a `launch` / `focus` request
/// (cube-proto `TransitionSpec`). `durationMs` is optional — absent ⇒ `cubed`'s
/// configured default (and `0` ≡ `Cut`); `cubed` clamps it to a sane range.
struct TransitionSpec {
    TransitionKind kind{TransitionKind::Cut};
    std::optional<std::uint32_t> durationMs{};
};

namespace detail {
class OverlayImpl;
}

/// RAII handle to a client overlay layer (SDS v7 §5.13/§6.1, plan R6.4) — the
/// public surface app authors were promised. Construction acquires a layer over
/// the owner's own base (via `cube::detail`'s control client) and registers a
/// small ARGB8888 double-buffer pool through the sealed-memfd path; destruction
/// releases the layer. The owner draws into `pixels()`, calls `present()`, and
/// polls `dismissed()` to learn when cubed took the layer away (focus loss,
/// blank, …) — on which it MUST stop presenting.
///
/// Move-only: ownership of the layer + buffers is unique. A moved-from handle is
/// inert (`layer() == 0`, `present()` a no-op).
class Overlay {
public:
    Overlay(Overlay&&) noexcept;
    Overlay& operator=(Overlay&&) noexcept;
    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;
    ~Overlay();

    /// The layer id cubed assigned (0 when moved-from).
    [[nodiscard]] std::uint32_t layer() const noexcept;
    /// Overlay buffer geometry (pixels).
    [[nodiscard]] std::uint32_t width() const noexcept;
    [[nodiscard]] std::uint32_t height() const noexcept;

    /// Writable ARGB8888 pixels (`width()*height()` u32, row-major, 0xAARRGGBB)
    /// of a buffer the daemon is not currently reading, or nullptr if every
    /// buffer is still in flight or the overlay has been dismissed. Straight
    /// (non-premultiplied) alpha (D5).
    [[nodiscard]] std::uint32_t* pixels() noexcept;

    /// Present the buffer last handed out by `pixels()` into the overlay layer.
    /// Returns false on transport error or once the overlay is dismissed
    /// (presenting into a gone layer is refused, not silently sent — R6.6).
    bool present() noexcept;

    /// True once cubed dismissed this overlay; the owner MUST stop presenting.
    [[nodiscard]] bool dismissed() const noexcept;
    /// Why it was dismissed (meaningful only when `dismissed()` is true).
    [[nodiscard]] OverlayDismissReason dismissReason() const noexcept;

    /// Internal factory hook — apps obtain an Overlay through the backend, not
    /// by constructing OverlayImpl directly.
    explicit Overlay(std::unique_ptr<detail::OverlayImpl> impl) noexcept;

private:
    std::unique_ptr<detail::OverlayImpl> impl_;
};

}  // namespace cube
