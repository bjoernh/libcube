#pragma once

namespace cube {

class CubeApp;

/// Blocking entry point. Picks a backend from `$CUBE_BACKEND` / `$CUBE_HOST`
/// / `$CUBE_FRAME_HOST` (spec §5) and drives the render loop until the app
/// or cubed asks for stop. Returns the exit code per spec §3.1:
///   0 — clean shutdown
///   1 — control connection lost
///   2 — frame transport unrecoverable error
///   3 — uncaught app-code exception in `loop` / `onPause` / `onResume`
///   4 — internal libcube bug
int run(CubeApp& app);

/// Opt-in: enable periodic `client.stats` emission to cubed so latency /
/// drop counters surface in `cubectl status`. No-op on SdlBackend.
void publishStats(bool enabled) noexcept;

}  // namespace cube
