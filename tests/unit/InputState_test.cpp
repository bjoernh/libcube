// Wave A — joystick edge detection and cubed wire-name mapping, tested against
// the standalone InputState class (no SDL, no cubed, no global).

#include "sensors/InputState.h"

#include <cube/Joystick.h>

#include <gtest/gtest.h>

namespace {

using cube::Axis;
using cube::Btn;
using cube::detail::InputState;

TEST(InputState, defaultsAreSafe) {
    const InputState s;
    EXPECT_FALSE(s.connected());
    EXPECT_FALSE(s.held(Btn::A));
    EXPECT_FALSE(s.justPressed(Btn::A));
    EXPECT_FALSE(s.justReleased(Btn::A));
    EXPECT_FLOAT_EQ(s.axis(Axis::LeftX, 0.0F), 0.0F);
}

TEST(InputState, pressIsVisibleOnlyAfterLatchAndForOneFrame) {
    InputState s;
    s.feedButton(Btn::A, true);
    // Edges are not visible until the frame latch.
    EXPECT_FALSE(s.justPressed(Btn::A));
    EXPECT_TRUE(s.held(Btn::A));

    s.latch();
    EXPECT_TRUE(s.justPressed(Btn::A));
    EXPECT_TRUE(s.held(Btn::A));
    EXPECT_FALSE(s.justReleased(Btn::A));

    // justPressed lasts exactly one frame.
    s.latch();
    EXPECT_FALSE(s.justPressed(Btn::A));
    EXPECT_TRUE(s.held(Btn::A));  // still held until released
}

TEST(InputState, releaseLatchesJustReleased) {
    InputState s;
    s.feedButton(Btn::B, true);
    s.latch();
    s.feedButton(Btn::B, false);
    s.latch();
    EXPECT_TRUE(s.justReleased(Btn::B));
    EXPECT_FALSE(s.held(Btn::B));
    EXPECT_FALSE(s.justPressed(Btn::B));
}

TEST(InputState, subFramePressAndReleaseAreBothCaptured) {
    InputState s;
    s.feedButton(Btn::X, true);
    s.feedButton(Btn::X, false);  // pressed and released within one frame
    s.latch();
    EXPECT_TRUE(s.justPressed(Btn::X));
    EXPECT_TRUE(s.justReleased(Btn::X));
    EXPECT_FALSE(s.held(Btn::X));
}

TEST(InputState, repeatedDownDoesNotRelatchPress) {
    InputState s;
    s.feedButton(Btn::Y, true);
    s.latch();
    EXPECT_TRUE(s.justPressed(Btn::Y));
    s.feedButton(Btn::Y, true);  // autorepeat / duplicate down
    s.latch();
    EXPECT_FALSE(s.justPressed(Btn::Y));
    EXPECT_TRUE(s.held(Btn::Y));
}

TEST(InputState, clearEdgesDropsPendingButKeepsHeld) {
    InputState s;
    s.feedButton(Btn::A, true);
    s.clearEdges();  // cubed input.dropped
    s.latch();
    EXPECT_FALSE(s.justPressed(Btn::A));
    EXPECT_TRUE(s.held(Btn::A));  // held survives a dropped-edge window
}

TEST(InputState, hatXDrivesDpadLeftRight) {
    InputState s;
    s.feedHatX(-1);
    s.latch();
    EXPECT_TRUE(s.held(Btn::DPadLeft));
    EXPECT_TRUE(s.justPressed(Btn::DPadLeft));
    EXPECT_FALSE(s.held(Btn::DPadRight));

    s.feedHatX(+1);
    s.latch();
    EXPECT_TRUE(s.held(Btn::DPadRight));
    EXPECT_FALSE(s.held(Btn::DPadLeft));
    EXPECT_TRUE(s.justReleased(Btn::DPadLeft));

    s.feedHatX(0);
    s.latch();
    EXPECT_FALSE(s.held(Btn::DPadRight));
    EXPECT_FALSE(s.held(Btn::DPadLeft));
}

TEST(InputState, hatYDrivesDpadUpDown) {
    InputState s;
    s.feedHatY(-1);  // evdev: up is negative
    s.latch();
    EXPECT_TRUE(s.held(Btn::DPadUp));
    EXPECT_FALSE(s.held(Btn::DPadDown));
    s.feedHatY(+1);
    s.latch();
    EXPECT_TRUE(s.held(Btn::DPadDown));
    EXPECT_FALSE(s.held(Btn::DPadUp));
}

TEST(InputState, axisHonoursDeadZone) {
    InputState s;
    s.feedAxis(Axis::LeftX, 0.05F);
    EXPECT_FLOAT_EQ(s.axis(Axis::LeftX, 0.08F), 0.0F);  // inside dead zone
    s.feedAxis(Axis::LeftX, 0.5F);
    EXPECT_FLOAT_EQ(s.axis(Axis::LeftX, 0.08F), 0.5F);
    s.feedAxis(Axis::LeftX, -0.5F);
    EXPECT_FLOAT_EQ(s.axis(Axis::LeftX, 0.08F), -0.5F);
}

TEST(InputState, connectedFlag) {
    InputState s;
    s.setConnected(true);
    EXPECT_TRUE(s.connected());
    s.setConnected(false);
    EXPECT_FALSE(s.connected());
}

// ── wire-name mapping (cubed lowercased evdev names) ────────────────────────
TEST(InputMap, buttonNamesMatchCubed) {
    EXPECT_EQ(cube::detail::btnFromWireName("btn_a"), Btn::A);
    EXPECT_EQ(cube::detail::btnFromWireName("btn_b"), Btn::B);
    EXPECT_EQ(cube::detail::btnFromWireName("btn_x"), Btn::X);
    EXPECT_EQ(cube::detail::btnFromWireName("btn_y"), Btn::Y);
    EXPECT_EQ(cube::detail::btnFromWireName("btn_tl"), Btn::ShoulderLeft);
    EXPECT_EQ(cube::detail::btnFromWireName("btn_tr"), Btn::ShoulderRight);
    EXPECT_EQ(cube::detail::btnFromWireName("btn_tl2"), Btn::TriggerLeft);
    EXPECT_EQ(cube::detail::btnFromWireName("btn_tr2"), Btn::TriggerRight);
    EXPECT_EQ(cube::detail::btnFromWireName("btn_thumbl"), Btn::StickLeft);
    EXPECT_EQ(cube::detail::btnFromWireName("btn_thumbr"), Btn::StickRight);
    // The D-pad arrives as the canonical buttons up/down/left/right (cubed folds
    // the device's hat/stick axis upstream) — plus the btn_dpad_* aliases.
    EXPECT_EQ(cube::detail::btnFromWireName("up"), Btn::DPadUp);
    EXPECT_EQ(cube::detail::btnFromWireName("down"), Btn::DPadDown);
    EXPECT_EQ(cube::detail::btnFromWireName("left"), Btn::DPadLeft);
    EXPECT_EQ(cube::detail::btnFromWireName("right"), Btn::DPadRight);
    EXPECT_EQ(cube::detail::btnFromWireName("btn_dpad_up"), Btn::DPadUp);
    EXPECT_EQ(cube::detail::btnFromWireName("btn_dpad_down"), Btn::DPadDown);
    EXPECT_FALSE(cube::detail::btnFromWireName("btn_left").has_value());  // mouse
    EXPECT_FALSE(cube::detail::btnFromWireName("nonsense").has_value());
}

TEST(InputMap, axisNamesMatchCubed) {
    EXPECT_EQ(cube::detail::axisFromWireName("abs_x"), Axis::LeftX);
    EXPECT_EQ(cube::detail::axisFromWireName("abs_y"), Axis::LeftY);
    EXPECT_EQ(cube::detail::axisFromWireName("abs_rx"), Axis::RightX);
    EXPECT_EQ(cube::detail::axisFromWireName("abs_ry"), Axis::RightY);
    EXPECT_FALSE(cube::detail::axisFromWireName("abs_hat0x").has_value());  // dpad
    EXPECT_FALSE(cube::detail::axisFromWireName("abs_misc").has_value());
}

// ── cube-gamepad superset (§5.7.1): Start / Select / Guide ──────────────────
// The canonical button set gained Start/Select/Guide; the wire-name table maps
// btn_start/btn_select/btn_mode onto them (btn_mode = the centre/Guide button).
TEST(InputState, feedsStartSelectGuide) {
    InputState s;
    s.feedButton(Btn::Start, true);
    s.feedButton(Btn::Select, true);
    s.feedButton(Btn::Guide, true);
    s.latch();
    EXPECT_TRUE(s.held(Btn::Start));
    EXPECT_TRUE(s.held(Btn::Select));
    EXPECT_TRUE(s.held(Btn::Guide));
    EXPECT_TRUE(s.justPressed(Btn::Start));
    EXPECT_TRUE(s.justPressed(Btn::Select));
    EXPECT_TRUE(s.justPressed(Btn::Guide));
}

TEST(InputMap, wireBtnModeMapsToGuide) {
    EXPECT_EQ(cube::detail::btnFromWireName("btn_start"), Btn::Start);
    EXPECT_EQ(cube::detail::btnFromWireName("btn_select"), Btn::Select);
    EXPECT_EQ(cube::detail::btnFromWireName("btn_mode"), Btn::Guide);
}

// Per-player input state: a press on player 0 is invisible to player 1.
TEST(InputState, perPlayerInputStateIsolated) {
    cube::detail::globalInput(0).feedButton(Btn::Start, true);
    cube::detail::globalInput(0).latch();
    cube::detail::globalInput(1).latch();
    EXPECT_TRUE(cube::detail::globalInput(0).held(Btn::Start));
    EXPECT_TRUE(cube::detail::globalInput(0).justPressed(Btn::Start));
    EXPECT_FALSE(cube::detail::globalInput(1).held(Btn::Start));
    EXPECT_FALSE(cube::detail::globalInput(1).justPressed(Btn::Start));
}

}  // namespace
