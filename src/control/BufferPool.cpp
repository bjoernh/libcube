#include "BufferPool.h"

#include <cube/Errors.h>

#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <string>
#include <utility>

namespace cube::detail {

namespace {

constexpr int kSeals = F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL;

}  // namespace

BufferPool::BufferPool(BufferPool&& other) noexcept : slots_(other.slots_) {
    for (auto& s : other.slots_) {
        s = Slot{};
    }
}

BufferPool& BufferPool::operator=(BufferPool&& other) noexcept {
    if (this != &other) {
        destroy();
        slots_ = other.slots_;
        for (auto& s : other.slots_) {
            s = Slot{};
        }
    }
    return *this;
}

BufferPool::~BufferPool() { destroy(); }

void BufferPool::destroy() noexcept {
    for (auto& s : slots_) {
        if (s.pixels != nullptr) {
            ::munmap(s.pixels, kBytes);
            s.pixels = nullptr;
        }
        if (s.fd >= 0) {
            ::close(s.fd);
            s.fd = -1;
        }
    }
}

BufferPool BufferPool::create() {
    BufferPool pool;
    for (std::size_t i = 0; i < kCount; ++i) {
        const int memfd = ::memfd_create("cube-fb", MFD_ALLOW_SEALING | MFD_CLOEXEC);
        if (memfd < 0) {
            throw ConfigError{std::string{"memfd_create failed: "} + std::strerror(errno)};
        }
        if (::ftruncate(memfd, static_cast<off_t>(kBytes)) != 0) {
            const std::string err = std::strerror(errno);
            ::close(memfd);
            throw ConfigError{"ftruncate(cube-fb) failed: " + err};
        }
        void* map = ::mmap(nullptr, kBytes, PROT_READ | PROT_WRITE, MAP_SHARED, memfd, 0);
        if (map == MAP_FAILED) {
            const std::string err = std::strerror(errno);
            ::close(memfd);
            throw ConfigError{"mmap(cube-fb) failed: " + err};
        }
        if (::fcntl(memfd, F_ADD_SEALS, kSeals) != 0) {
            const std::string err = std::strerror(errno);
            ::munmap(map, kBytes);
            ::close(memfd);
            throw ConfigError{"F_ADD_SEALS(cube-fb) failed: " + err};
        }
        pool.slots_[i].fd = memfd;
        pool.slots_[i].pixels = static_cast<std::uint16_t*>(map);
        pool.slots_[i].id = static_cast<std::uint32_t>(i + 1);  // buffer ids start at 1
        pool.slots_[i].state = BufferState::free;
    }
    return pool;
}

int BufferPool::firstFree() const noexcept {
    for (std::size_t i = 0; i < kCount; ++i) {
        if (slots_[i].state == BufferState::free) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int BufferPool::slotForBufferId(std::uint32_t bufferId) const noexcept {
    for (std::size_t i = 0; i < kCount; ++i) {
        if (slots_[i].id == bufferId) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

}  // namespace cube::detail
