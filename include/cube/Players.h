#pragma once

#include <cube/Color.h>

namespace cube {

class CubeApp;

namespace players {

struct SelectResult {
    int count{1};
    bool cancelled{false};
};

/// Runs an in-loop multi-screen "HOW MANY PLAYERS?" menu. Returns the count
/// the user picked, or `cancelled=true` on B.
SelectResult selectMenu(CubeApp& app, int min = 1, int max = 4,
                        Color highlight = Color::white());

}  // namespace players
}  // namespace cube
