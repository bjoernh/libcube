#pragma once

#include "Backend.h"

#include <string>
#include <string_view>

namespace cube::detail {

/// Pi system-service backend (spec §5.1). Connects to cubed over an AF_UNIX
/// SEQPACKET socket, registers three sealed memfd framebuffers via SCM_RIGHTS,
/// and submits frames with `present`, gated by `buffer.release` backpressure.
class LocalBackend final : public Backend {
public:
    explicit LocalBackend(std::string socketPath);

    int run(CubeApp& app) override;

private:
    std::string socketPath_;
};

}  // namespace cube::detail
