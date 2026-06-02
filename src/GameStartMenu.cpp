#include <cube/GameStartMenu.h>

#include <cube/CubeApp.h>
#include <cube/Font.h>

#include <algorithm>
#include <array>
#include <string>

namespace cube {

namespace {
// A face is 64×64 (face-local coords 0..63); centre the two text rows around
// the vertical midline.
constexpr int kFaceSize = 64;
constexpr std::array<ScreenNumber, 6> kAllFaces = {
    ScreenNumber::top,   ScreenNumber::bottom, ScreenNumber::left,
    ScreenNumber::right, ScreenNumber::front,  ScreenNumber::back};
}  // namespace

GameStartMenu::GameStartMenu(int minPlayers, int maxPlayers, bool aiAvailable) noexcept
    : minPlayers_(std::max(1, minPlayers)),
      maxPlayers_(std::max(std::max(1, minPlayers), maxPlayers)),
      aiAvailable_(aiAvailable),
      selected_(minPlayers_) {}

void GameStartMenu::tick(CubeApp& app) {
    if (!active_) {
        return;
    }

    // ── Navigate ─────────────────────────────────────────────────────────
    // The D-pad and the left stick both drive selection: the input layer maps
    // the analog stick onto the D-pad buttons, so this one code path covers
    // both. Up/Right increments, Down/Left decrements; A confirms, B cancels.
    // `justPressed` is edge-latched per frame by the backend before `loop()`,
    // so reading it here (inside the game's loop) yields one step per press.
    if (joystick_.justPressed(Btn::DPadRight) || joystick_.justPressed(Btn::DPadUp)) {
        selected_ = std::min(selected_ + 1, maxPlayers_);
    }
    if (joystick_.justPressed(Btn::DPadLeft) || joystick_.justPressed(Btn::DPadDown)) {
        selected_ = std::max(selected_ - 1, minPlayers_);
    }
    if (joystick_.justPressed(Btn::A)) {
        active_ = false;
    } else if (joystick_.justPressed(Btn::B)) {
        active_ = false;
        cancelled_ = true;
    }

    // ── Render the same centred prompt on all six faces ────────────────────
    app.clear();
    const int fh = Font::fontHeight();
    const int titleY = (kFaceSize / 2) - fh - 1;
    const int numberY = (kFaceSize / 2) + 1;
    const Color dim = highlight_ * 0.4F;
    const std::string number = std::to_string(selected_);
    for (const auto face : kAllFaces) {
        app.drawText(face, Vec2i{Font::centered, titleY}, dim, "PLAYERS");
        app.drawText(face, Vec2i{Font::centered, numberY}, highlight_, number);
    }
}

}  // namespace cube
