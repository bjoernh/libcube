#include "control/BufferPool.h"

#include <gtest/gtest.h>

#include <fcntl.h>
#include <sys/stat.h>

namespace {

using cube::detail::BufferPool;
using cube::detail::BufferState;

TEST(BufferPool, allocatesThreeBuffers) {
    BufferPool pool = BufferPool::create();
    EXPECT_EQ(pool.count(), 3U);
    EXPECT_EQ(BufferPool::kBytes, 49152U);
    for (std::size_t i = 0; i < pool.count(); ++i) {
        EXPECT_GE(pool.fd(i), 0);
        EXPECT_NE(pool.pixels(i), nullptr);
        EXPECT_EQ(pool.bufferId(i), static_cast<std::uint32_t>(i + 1));
        EXPECT_EQ(pool.state(i), BufferState::free);
    }
}

TEST(BufferPool, buffersAreSealed) {
    const BufferPool pool = BufferPool::create();
    for (std::size_t i = 0; i < pool.count(); ++i) {
        const int seals = ::fcntl(pool.fd(i), F_GET_SEALS);
        ASSERT_GE(seals, 0);
        EXPECT_TRUE((seals & F_SEAL_SHRINK) != 0);
        EXPECT_TRUE((seals & F_SEAL_GROW) != 0);
        EXPECT_TRUE((seals & F_SEAL_SEAL) != 0);
        // Must NOT be write-sealed — the app renders into the buffer.
        EXPECT_TRUE((seals & F_SEAL_WRITE) == 0);
    }
}

TEST(BufferPool, fdsAreCorrectlySized) {
    const BufferPool pool = BufferPool::create();
    struct stat st {};
    ASSERT_EQ(::fstat(pool.fd(0), &st), 0);
    EXPECT_EQ(static_cast<std::size_t>(st.st_size), BufferPool::kBytes);
}

TEST(BufferPool, pixelsAreWritable) {
    BufferPool pool = BufferPool::create();
    pool.pixels(0)[0] = 0xBEEF;
    pool.pixels(0)[100] = 0x1234;
    EXPECT_EQ(pool.pixels(0)[0], 0xBEEF);
    EXPECT_EQ(pool.pixels(0)[100], 0x1234);
}

TEST(BufferPool, firstFreeAndSlotLookup) {
    BufferPool pool = BufferPool::create();
    EXPECT_EQ(pool.firstFree(), 0);
    pool.setState(0, BufferState::submitted);
    EXPECT_EQ(pool.firstFree(), 1);
    pool.setState(1, BufferState::submitted);
    pool.setState(2, BufferState::submitted);
    EXPECT_EQ(pool.firstFree(), -1);

    EXPECT_EQ(pool.slotForBufferId(pool.bufferId(1)), 1);
    EXPECT_EQ(pool.slotForBufferId(9999), -1);

    pool.setState(1, BufferState::free);
    EXPECT_EQ(pool.firstFree(), 1);
}

TEST(BufferPool, moveTransfersOwnership) {
    BufferPool a = BufferPool::create();
    const int fd0 = a.fd(0);
    const BufferPool b = std::move(a);
    EXPECT_EQ(b.fd(0), fd0);
    // Deliberately inspecting the moved-from object's documented state.
    // NOLINTNEXTLINE(bugprone-use-after-move,hicpp-invalid-access-moved,clang-analyzer-cplusplus.Move)
    EXPECT_EQ(a.fd(0), -1);
}

}  // namespace
