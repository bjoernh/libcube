#include "OverlayHandle.h"

#include "ControlPlaneClient.h"
#include "OverlayRegistry.h"

#include <cube/Errors.h>

#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace cube::detail {

namespace {

constexpr int kSeals = F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL;
constexpr std::uint32_t kArgbBytesPerPixel = 4;

/// Monotonic allocator for overlay buffer ids in the SDK-owned namespace (R6.5).
[[nodiscard]] std::uint32_t nextOverlayBufferId() noexcept {
    static std::atomic<std::uint32_t> counter{kOverlayBufferIdBase};
    return counter.fetch_add(1);
}

}  // namespace

/// One process-registered ARGB8888 overlay buffer: a sealed memfd shared with
/// cubed plus our own writable mapping.
struct OverlayBuffer {
    int fd{-1};
    std::uint32_t* pixels{nullptr};
    std::uint32_t id{0};
};

/// Owns the acquired layer, its buffer pool, and the present bookkeeping. Held
/// behind cube::Overlay's unique_ptr, so cube::Overlay's move is a pointer move
/// and OverlayImpl itself is fixed-in-place (non-movable).
class OverlayImpl {
public:
    OverlayImpl(ControlPlaneClient& client, std::uint32_t layer, std::uint32_t width,
                std::uint32_t height, std::vector<OverlayBuffer> buffers)
        : client_(&client),
          layer_(layer),
          width_(width),
          height_(height),
          buffers_(std::move(buffers)) {}

    OverlayImpl(const OverlayImpl&) = delete;
    OverlayImpl& operator=(const OverlayImpl&) = delete;
    OverlayImpl(OverlayImpl&&) = delete;
    OverlayImpl& operator=(OverlayImpl&&) = delete;

    ~OverlayImpl() {
        // Release the layer (idempotent server-side) then drop every buffer.
        if (client_ != nullptr && layer_ != 0) {
            try {
                (void)client_->releaseOverlay(layer_);
            } catch (...) {  // NOLINT(bugprone-empty-catch) — best-effort teardown
            }
        }
        OverlayRegistry& reg = globalOverlayRegistry();
        reg.forget(layer_);
        for (auto& b : buffers_) {
            reg.forgetBuffer(b.id);
            if (b.pixels != nullptr) {
                ::munmap(b.pixels, bytes());
            }
            if (b.fd >= 0) {
                ::close(b.fd);
            }
        }
    }

    [[nodiscard]] std::uint32_t layer() const noexcept { return layer_; }
    [[nodiscard]] std::uint32_t width() const noexcept { return width_; }
    [[nodiscard]] std::uint32_t height() const noexcept { return height_; }

    [[nodiscard]] std::uint32_t* pixels() noexcept {
        if (dismissed()) {
            return nullptr;
        }
        OverlayRegistry& reg = globalOverlayRegistry();
        for (std::size_t i = 0; i < buffers_.size(); ++i) {
            if (reg.bufferFree(buffers_[i].id)) {
                lastHanded_ = static_cast<int>(i);
                return buffers_[i].pixels;
            }
        }
        lastHanded_ = -1;
        return nullptr;  // every buffer still in flight
    }

    bool present() noexcept {
        if (lastHanded_ < 0 || dismissed() || client_ == nullptr) {
            return false;
        }
        OverlayBuffer& b = buffers_[static_cast<std::size_t>(lastHanded_)];
        globalOverlayRegistry().markBufferInFlight(b.id);
        const bool sent = client_->sendPresent(seq_++, b.id, layer_);
        lastHanded_ = -1;
        return sent;
    }

    [[nodiscard]] bool dismissed() const noexcept {
        return globalOverlayRegistry().dismissed(layer_);
    }
    [[nodiscard]] OverlayDismissReason dismissReason() const noexcept {
        return globalOverlayRegistry().reason(layer_);
    }

private:
    [[nodiscard]] std::size_t bytes() const noexcept {
        return static_cast<std::size_t>(width_) * height_ * kArgbBytesPerPixel;
    }

    ControlPlaneClient* client_;
    std::uint32_t layer_;
    std::uint32_t width_;
    std::uint32_t height_;
    std::vector<OverlayBuffer> buffers_;
    std::uint64_t seq_{0};
    int lastHanded_{-1};
};

namespace {

/// A sealed ARGB8888 memfd of exactly `bytes`, mmap'd writable. Throws
/// ConfigError on failure. On success fills `out`.
void allocOverlayBuffer(std::size_t bytes, OverlayBuffer& out) {
    const int fd = ::memfd_create("cube-overlay", MFD_ALLOW_SEALING | MFD_CLOEXEC);
    if (fd < 0) {
        throw ConfigError{std::string{"memfd_create(overlay) failed: "} + std::strerror(errno)};
    }
    if (::ftruncate(fd, static_cast<off_t>(bytes)) != 0) {
        const std::string err = std::strerror(errno);
        ::close(fd);
        throw ConfigError{"ftruncate(overlay) failed: " + err};
    }
    void* map = ::mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) {
        const std::string err = std::strerror(errno);
        ::close(fd);
        throw ConfigError{"mmap(overlay) failed: " + err};
    }
    if (::fcntl(fd, F_ADD_SEALS, kSeals) != 0) {
        const std::string err = std::strerror(errno);
        ::munmap(map, bytes);
        ::close(fd);
        throw ConfigError{"F_ADD_SEALS(overlay) failed: " + err};
    }
    out.fd = fd;
    out.pixels = static_cast<std::uint32_t*>(map);
    out.id = nextOverlayBufferId();
}

void freeOverlayBuffers(std::vector<OverlayBuffer>& buffers, std::size_t bytes) {
    for (auto& b : buffers) {
        if (b.pixels != nullptr) {
            ::munmap(b.pixels, bytes);
        }
        if (b.fd >= 0) {
            ::close(b.fd);
        }
    }
    buffers.clear();
}

}  // namespace

cube::Overlay acquireOverlaySession(ControlPlaneClient& client, OverlayInputMode input,
                                    std::uint32_t width, std::uint32_t height,
                                    std::optional<std::int32_t> z, std::size_t bufferCount) {
    const std::optional<std::uint32_t> layer = client.acquireOverlay(input, z);
    // acquireOverlay throws on EPERM/EBUSY/EBADREQ/ETYPE and on a malformed OK,
    // so a nullopt here would be a contract break; guard defensively.
    if (!layer.has_value()) {
        throw OverlayRequestError{"overlay.acquire returned no layer"};
    }

    const std::size_t bytes = static_cast<std::size_t>(width) * height * kArgbBytesPerPixel;
    const std::uint32_t stride = width * kArgbBytesPerPixel;
    std::vector<OverlayBuffer> buffers;
    buffers.reserve(bufferCount == 0 ? 1 : bufferCount);
    try {
        for (std::size_t i = 0; i < (bufferCount == 0 ? 1 : bufferCount); ++i) {
            OverlayBuffer b;
            allocOverlayBuffer(bytes, b);
            buffers.push_back(b);
            // Register the fd with cubed (ARGB8888). A failure here (EBUSY,
            // EBADREQ, transport) must NOT leak the acquired layer (R6.6).
            client.registerBuffer(b.id, b.fd, width, height, stride,
                                  static_cast<std::uint32_t>(bytes), BufferFormat::Argb8888);
            globalOverlayRegistry().markBufferFree(b.id);
        }
    } catch (...) {
        // Roll back: release the acquired layer and drop every buffer, then
        // re-raise so the caller sees the original error.
        for (auto& b : buffers) {
            globalOverlayRegistry().forgetBuffer(b.id);
        }
        freeOverlayBuffers(buffers, bytes);
        try {
            (void)client.releaseOverlay(*layer);
        } catch (...) {  // NOLINT(bugprone-empty-catch) — rollback is best-effort
        }
        globalOverlayRegistry().forget(*layer);
        throw;
    }

    return cube::Overlay{std::make_unique<OverlayImpl>(client, *layer, width, height,
                                                       std::move(buffers))};
}

}  // namespace cube::detail

// ── Public cube::Overlay forwards ────────────────────────────────────────────
namespace cube {

Overlay::Overlay(std::unique_ptr<detail::OverlayImpl> impl) noexcept : impl_(std::move(impl)) {}
Overlay::Overlay(Overlay&&) noexcept = default;
Overlay& Overlay::operator=(Overlay&&) noexcept = default;
Overlay::~Overlay() = default;

std::uint32_t Overlay::layer() const noexcept { return impl_ ? impl_->layer() : 0; }
std::uint32_t Overlay::width() const noexcept { return impl_ ? impl_->width() : 0; }
std::uint32_t Overlay::height() const noexcept { return impl_ ? impl_->height() : 0; }
std::uint32_t* Overlay::pixels() noexcept { return impl_ ? impl_->pixels() : nullptr; }
bool Overlay::present() noexcept { return impl_ && impl_->present(); }
bool Overlay::dismissed() const noexcept { return impl_ && impl_->dismissed(); }
OverlayDismissReason Overlay::dismissReason() const noexcept {
    return impl_ ? impl_->dismissReason() : OverlayDismissReason::Unknown;
}

}  // namespace cube
