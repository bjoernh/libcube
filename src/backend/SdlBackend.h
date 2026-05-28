#pragma once

#include "Backend.h"

namespace cube::detail {

/// SDL2-backed render loop. Spec §5.3: main thread is the render loop,
/// because macOS requires SDL video on the main thread.
class SdlBackend final : public Backend {
public:
    SdlBackend() = default;

    int run(CubeApp& app) override;
};

}  // namespace cube::detail
