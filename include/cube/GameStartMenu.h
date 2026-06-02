#pragma once

#include <cube/Color.h>
#include <cube/Joystick.h>

namespace cube {

class CubeApp;

/// Startup "HOW MANY PLAYERS?" menu, run as a `loop()` mode before gameplay.
///
/// A game owns a `GameStartMenu` as a member, configures the selectable player
/// range once (min/max, and whether AI may fill the unused slots), then ticks
/// it from `loop()` each frame until the user confirms (A) or cancels (B). The
/// chosen count is held here afterwards and read back by the game — there is no
/// blocking call, because the backend owns the render loop (spec libcube §3.10:
/// "it is just a loop() mode the helper drives until the user picks").
///
/// Typical use:
/// ```
/// bool MyGame::loop() {
///     if (menu_.active()) {
///         menu_.tick(*this);                       // navigate + draw this frame
///         if (!menu_.active() && !menu_.cancelled())
///             startGame(menu_.playerCount(), menu_.aiFill());
///         return !menu_.cancelled();               // B backs out of the game
///     }
///     // ... gameplay using the chosen player count ...
/// }
/// ```
class GameStartMenu {
public:
    /// \param minPlayers  smallest selectable count (clamped to >= 1).
    /// \param maxPlayers  largest selectable count (clamped to >= minPlayers).
    /// \param aiAvailable whether the game may fill the slots the user did not
    ///                    pick with AI; surfaced unchanged via `aiFill()`.
    GameStartMenu(int minPlayers, int maxPlayers, bool aiAvailable) noexcept;

    /// True while the menu is still on screen (before confirm/cancel).
    [[nodiscard]] bool active() const noexcept { return active_; }

    /// Advance one frame: read the controller and render the menu onto `app`.
    /// No-op once the menu has finished.
    void tick(CubeApp& app);

    /// The chosen player count — the held attribute the game reads. Equals
    /// `minPlayers` until the user confirms.
    [[nodiscard]] int playerCount() const noexcept { return selected_; }

    /// True if the user backed out with B instead of confirming with A.
    [[nodiscard]] bool cancelled() const noexcept { return cancelled_; }

    /// Whether the game should fill the unused slots with AI (== aiAvailable).
    [[nodiscard]] bool aiFill() const noexcept { return aiAvailable_; }

    /// Override the highlight colour used for the selected number.
    void setHighlight(Color c) noexcept { highlight_ = c; }

private:
    int minPlayers_;
    int maxPlayers_;
    bool aiAvailable_;
    int selected_;
    bool active_{true};
    bool cancelled_{false};
    Color highlight_{Color::white()};
    Joystick joystick_;
};

}  // namespace cube
