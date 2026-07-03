#include "OverlayRegistry.h"

namespace cube::detail {

void OverlayRegistry::markDismissed(std::uint32_t layer, OverlayDismissReason reason) noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    DismissState& s = dismiss_[layer];
    if (!s.dismissed) {  // first reason wins
        s.dismissed = true;
        s.reason = reason;
    }
    cv_.notify_all();
}

bool OverlayRegistry::dismissed(std::uint32_t layer) const noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto it = dismiss_.find(layer);
    return it != dismiss_.end() && it->second.dismissed;
}

OverlayDismissReason OverlayRegistry::reason(std::uint32_t layer) const noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto it = dismiss_.find(layer);
    return it != dismiss_.end() ? it->second.reason : OverlayDismissReason::Unknown;
}

void OverlayRegistry::markBufferFree(std::uint32_t bufferId) noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    bufferFree_[bufferId] = true;
    cv_.notify_all();
}

bool OverlayRegistry::bufferFree(std::uint32_t bufferId) const noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto it = bufferFree_.find(bufferId);
    return it == bufferFree_.end() || it->second;  // unknown ⇒ never submitted ⇒ free
}

void OverlayRegistry::markBufferInFlight(std::uint32_t bufferId) noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    bufferFree_[bufferId] = false;
}

void OverlayRegistry::forget(std::uint32_t layer) noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    dismiss_.erase(layer);
}

void OverlayRegistry::forgetBuffer(std::uint32_t bufferId) noexcept {
    const std::lock_guard<std::mutex> lock(mutex_);
    bufferFree_.erase(bufferId);
}

OverlayRegistry& globalOverlayRegistry() noexcept {
    static OverlayRegistry registry;
    return registry;
}

}  // namespace cube::detail
