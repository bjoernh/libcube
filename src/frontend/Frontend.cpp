#include "Frontend.h"

#include <algorithm>
#include <cstddef>

namespace cube::detail {

Frontend::Frontend()
    : paramStore_(std::make_shared<ParamStore>()),
      params_(std::make_shared<const ParamSnapshot>(paramStore_->snapshot())) {}

void Frontend::publishSnapshot() {
    params_ = cube::Params{std::make_shared<const ParamSnapshot>(paramStore_->snapshot())};
}

namespace {

std::size_t faceSlot(ScreenNumber face) noexcept {
    const auto idx = static_cast<int>(face);
    if (idx < 0 || idx >= FACE_COUNT) {
        return 0;
    }
    return static_cast<std::size_t>(idx);
}

}  // namespace

Screen& Frontend::screen(ScreenNumber face) noexcept { return screens_[faceSlot(face)]; }

const Screen& Frontend::screen(ScreenNumber face) const noexcept {
    return screens_[faceSlot(face)];
}

void Frontend::setPixel3D(int x, int y, int z, Color c, float intensity, bool add) noexcept {
    x = std::clamp(x, VIRTUAL_CUBE_MIN_INDEX, VIRTUAL_CUBE_MAX_INDEX);
    y = std::clamp(y, VIRTUAL_CUBE_MIN_INDEX, VIRTUAL_CUBE_MAX_INDEX);
    z = std::clamp(z, VIRTUAL_CUBE_MIN_INDEX, VIRTUAL_CUBE_MAX_INDEX);

    if (intensity != 1.0F) {
        c *= intensity;
    }

    const auto writePixel = [&](Screen& s, int fx, int fy) noexcept {
        if (add) {
            s.setPixel(fx, fy, s.getPixel(fx, fy) + c);
        } else {
            s.setPixel(fx, fy, c);
        }
    };

    constexpr int kMax = VIRTUAL_CUBE_MAX_INDEX;
    constexpr int kInteriorMax = VIRTUAL_INTERIOR_MAX;

    if (y == 0) {
        writePixel(screens_[0], x - 1, z - 1);
    } else if (x == kMax) {
        writePixel(screens_[1], y - 1, z - 1);
    } else if (y == kMax) {
        writePixel(screens_[2], kInteriorMax - x, z - 1);
    } else if (x == 0) {
        writePixel(screens_[3], kInteriorMax - y, z - 1);
    } else if (z == 0) {
        writePixel(screens_[4], x - 1, kInteriorMax - y);
    } else if (z == kMax) {
        writePixel(screens_[5], x - 1, y - 1);
    }
}

Color Frontend::getPixel3D(int x, int y, int z) const noexcept {
    constexpr int kMax = VIRTUAL_CUBE_MAX_INDEX;
    constexpr int kInteriorMax = VIRTUAL_INTERIOR_MAX;

    if (y == 0) {
        return screens_[0].getPixel(x - 1, z - 1);
    }
    if (x == kMax) {
        return screens_[1].getPixel(y - 1, z - 1);
    }
    if (y == kMax) {
        return screens_[2].getPixel(kInteriorMax - x, z - 1);
    }
    if (x == 0) {
        return screens_[3].getPixel(kInteriorMax - y, z - 1);
    }
    if (z == 0) {
        return screens_[4].getPixel(x - 1, kInteriorMax - y);
    }
    if (z == kMax) {
        return screens_[5].getPixel(x - 1, y - 1);
    }
    return Color::black();
}

}  // namespace cube::detail
