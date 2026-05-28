#pragma once

#include "frontend/Pack.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace cube::detail {

/// State of one framebuffer in the SYS §5.1 lifecycle, collapsed to the three
/// states libcube needs to track locally.
enum class BufferState : std::uint8_t {
    free,       // available for the render thread to acquire
    submitted,  // handed to cubed via present, awaiting buffer.release
};

/// Owns three sealed memfd-backed RGB565 framebuffers (spec §4.3, §5.1).
/// RAII: unmaps and closes all fds on destruction. Synchronisation of the
/// per-buffer state is the caller's responsibility (LocalBackend holds a
/// mutex); this class only owns the resources and the raw state array.
class BufferPool {
public:
    static constexpr std::size_t kCount = 3;
    static constexpr std::size_t kBytes = kStripBytes;  // 49152

    BufferPool(const BufferPool&) = delete;
    BufferPool& operator=(const BufferPool&) = delete;
    BufferPool(BufferPool&& other) noexcept;
    BufferPool& operator=(BufferPool&& other) noexcept;
    ~BufferPool();

    /// Allocate and seal three buffers. Throws ConfigError on failure.
    static BufferPool create();

    [[nodiscard]] std::size_t count() const noexcept { return kCount; }
    [[nodiscard]] int fd(std::size_t i) const noexcept { return slots_[i].fd; }
    [[nodiscard]] std::uint32_t bufferId(std::size_t i) const noexcept { return slots_[i].id; }
    [[nodiscard]] std::uint16_t* pixels(std::size_t i) noexcept { return slots_[i].pixels; }
    [[nodiscard]] BufferState state(std::size_t i) const noexcept { return slots_[i].state; }
    void setState(std::size_t i, BufferState s) noexcept { slots_[i].state = s; }

    /// Index of the first free slot, or -1 if all are submitted.
    [[nodiscard]] int firstFree() const noexcept;
    /// Index of the slot whose buffer_id matches, or -1.
    [[nodiscard]] int slotForBufferId(std::uint32_t bufferId) const noexcept;

private:
    struct Slot {
        int fd{-1};
        std::uint16_t* pixels{nullptr};
        std::uint32_t id{0};
        BufferState state{BufferState::free};
    };

    BufferPool() = default;
    void destroy() noexcept;

    std::array<Slot, kCount> slots_{};
};

}  // namespace cube::detail
