#pragma once

#include <cube/Overlay.h>

#include <condition_variable>
#include <cstdint>
#include <map>
#include <mutex>

namespace cube::detail {

/// Overlay buffer ids live in a high, SDK-owned namespace so a base-layer
/// `buffer.release` can never be mistaken for an overlay-buffer release and vice
/// versa (R6.5, D7 interim). Base pool ids start at 1 and never approach this
/// base; the routing in LocalBackend::handleEvent keys off it until cube-proto's
/// additive `layer` field on `buffer.release` (R4.1) makes the split explicit.
inline constexpr std::uint32_t kOverlayBufferIdBase = 0x4000'0000U;

/// True when `id` belongs to the overlay buffer-id namespace.
[[nodiscard]] inline bool isOverlayBufferId(std::uint32_t id) noexcept {
    return id >= kOverlayBufferIdBase;
}

/// Process-global overlay lifecycle state the I/O thread feeds and an
/// OverlaySession / cube::Overlay handle polls — the overlay analogue of
/// globalInput() (R6.2). It carries two things per overlay:
///   • the dismissal flag+reason set on an `overlay.dismissed` event, so the
///     owner learns cubed took the layer away (focus_lost / blanked / …); and
///   • per-buffer "released" edges routed from overlay `buffer.release` events
///     (R6.5), so present() can recycle a buffer the daemon has finished with
///     without ever touching the base BufferPool.
class OverlayRegistry {
public:
    // ── Dismissal (I/O thread → owner) ───────────────────────────────────────
    /// Record that `layer` was dismissed. First reason wins (a later blank after
    /// a focus_lost does not overwrite the cause the owner first observed).
    void markDismissed(std::uint32_t layer, OverlayDismissReason reason) noexcept;
    [[nodiscard]] bool dismissed(std::uint32_t layer) const noexcept;
    [[nodiscard]] OverlayDismissReason reason(std::uint32_t layer) const noexcept;

    // ── Buffer-release routing (I/O thread → present pacing) ─────────────────
    /// Mark `bufferId` free (an overlay `buffer.release` arrived). Idempotent.
    void markBufferFree(std::uint32_t bufferId) noexcept;
    /// Whether `bufferId` is currently free (the daemon released it or it was
    /// never in flight).
    [[nodiscard]] bool bufferFree(std::uint32_t bufferId) const noexcept;
    /// Mark `bufferId` in flight (submitted via present, awaiting release).
    void markBufferInFlight(std::uint32_t bufferId) noexcept;

    /// Drop all state for `layer` and `bufferIds` — called when an OverlaySession
    /// releases/destructs so a re-used layer id starts clean.
    void forget(std::uint32_t layer) noexcept;
    void forgetBuffer(std::uint32_t bufferId) noexcept;

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    struct DismissState {
        bool dismissed{false};
        OverlayDismissReason reason{OverlayDismissReason::Unknown};
    };
    std::map<std::uint32_t, DismissState> dismiss_;
    std::map<std::uint32_t, bool> bufferFree_;  // buffer id → free
};

/// The process-global overlay registry (mirrors globalInput()).
[[nodiscard]] OverlayRegistry& globalOverlayRegistry() noexcept;

}  // namespace cube::detail
