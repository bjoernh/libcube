// GameStartMenu: a startup "HOW MANY PLAYERS?" menu the game ticks from loop()
// until the user confirms. These tests drive the process-global InputState the
// menu's Joystick reads, then assert the selection / confirm / cancel logic.

#include "sensors/InputState.h"

#include <cube/CubeApp.h>
#include <cube/GameStartMenu.h>
#include <cube/Joystick.h>

#include <gtest/gtest.h>

namespace {

using cube::Btn;

// Minimal app so the menu has real face buffers to draw into.
class MenuTestApp final : public cube::CubeApp {
public:
    MenuTestApp() : cube::CubeApp("menutest", 40) {}
    bool loop() override { return false; }
};

// Produce one clean press edge for `b` regardless of prior global state: the
// release+latch clears any held/edge left by an earlier test, then the
// press+latch latches `justPressed(b)` for the next read inside tick().
void tap(Btn b) {
    auto& in = cube::detail::globalInput();
    in.feedButton(b, false);
    in.latch();
    in.feedButton(b, true);
    in.latch();
}

// The Joystick handle reads a single process-global InputState shared with
// every other test in this binary. These tests press buttons on it, so they
// must release them again or a leftover "held" button breaks later input tests
// (e.g. LocalBackendIntegration.inputEventReachesRunningApp). The fixture
// scrubs the global button state before and after each test.
class GameStartMenuTest : public ::testing::Test {
protected:
    static void scrub() {
        auto& in = cube::detail::globalInput();
        for (const Btn b : {Btn::A, Btn::B, Btn::X, Btn::Y, Btn::DPadUp, Btn::DPadDown,
                            Btn::DPadLeft, Btn::DPadRight}) {
            in.feedButton(b, false);
        }
        in.latch();  // pending release -> justReleased
        in.latch();  // clear justReleased
    }
    void SetUp() override { scrub(); }
    void TearDown() override { scrub(); }
};

TEST_F(GameStartMenuTest, startsAtMinWithConfiguredFlags) {
    const cube::GameStartMenu menu(1, 8, true);
    EXPECT_TRUE(menu.active());
    EXPECT_FALSE(menu.cancelled());
    EXPECT_TRUE(menu.aiFill());
    EXPECT_EQ(menu.playerCount(), 1);
}

TEST_F(GameStartMenuTest, minIsClampedToOneAndMaxAboveMin) {
    cube::GameStartMenu menu(0, -3, false);  // nonsense range
    EXPECT_EQ(menu.playerCount(), 1);        // min clamped to 1
    EXPECT_FALSE(menu.aiFill());
    MenuTestApp app;
    tap(Btn::DPadRight);  // max clamped to >= min, so cannot go below 1
    menu.tick(app);
    EXPECT_EQ(menu.playerCount(), 1);
}

TEST_F(GameStartMenuTest, dpadRightIncrementsAndClampsAtMax) {
    cube::GameStartMenu menu(2, 4, true);
    MenuTestApp app;
    EXPECT_EQ(menu.playerCount(), 2);
    tap(Btn::DPadRight);
    menu.tick(app);
    EXPECT_EQ(menu.playerCount(), 3);
    tap(Btn::DPadRight);
    menu.tick(app);
    EXPECT_EQ(menu.playerCount(), 4);
    tap(Btn::DPadRight);  // already at max
    menu.tick(app);
    EXPECT_EQ(menu.playerCount(), 4);
}

TEST_F(GameStartMenuTest, dpadLeftDecrementsAndClampsAtMin) {
    cube::GameStartMenu menu(1, 8, true);
    MenuTestApp app;
    tap(Btn::DPadRight);
    menu.tick(app);
    tap(Btn::DPadRight);
    menu.tick(app);
    EXPECT_EQ(menu.playerCount(), 3);
    tap(Btn::DPadLeft);
    menu.tick(app);
    EXPECT_EQ(menu.playerCount(), 2);
    tap(Btn::DPadLeft);
    menu.tick(app);
    tap(Btn::DPadLeft);  // already at min
    menu.tick(app);
    EXPECT_EQ(menu.playerCount(), 1);
}

TEST_F(GameStartMenuTest, aConfirmsAndHoldsCount) {
    cube::GameStartMenu menu(1, 8, true);
    MenuTestApp app;
    tap(Btn::DPadRight);
    menu.tick(app);
    EXPECT_EQ(menu.playerCount(), 2);
    tap(Btn::A);
    menu.tick(app);
    EXPECT_FALSE(menu.active());
    EXPECT_FALSE(menu.cancelled());
    EXPECT_EQ(menu.playerCount(), 2);  // held after confirm

    // Further input is ignored once finished.
    tap(Btn::DPadRight);
    menu.tick(app);
    EXPECT_EQ(menu.playerCount(), 2);
}

TEST_F(GameStartMenuTest, bCancels) {
    cube::GameStartMenu menu(1, 8, true);
    MenuTestApp app;
    tap(Btn::B);
    menu.tick(app);
    EXPECT_FALSE(menu.active());
    EXPECT_TRUE(menu.cancelled());
}

}  // namespace
