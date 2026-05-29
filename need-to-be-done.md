# libcube — remaining work (Wave C and Wave D)

Handover for a fresh session. Read this + the plan
`~/.claude/plans/read-redesign-docs-cube-2-0-snug-boole.md` + spec
`redesign-docs/Cube 2.0 — libcube Specification-v4.md`.

## Status (done)
- Wave 0/A/B: committed `632cbf4`.
- Wave C2 (param alignment vs real cubed): `89ac46a`.
- Wave A sensors — Joystick `7a4c35c`, Microphone `ae99e28`, Imu `6001a57`
  (Speaker/Midi stay stubs; no app needs them).
- SdlBackend schema.toml param seeding + vendored tomlplusplus + Vec3 `+=/-=`:
  `7f87ae0`.
- Wave D: MatrixRain + Snake ported — apps repo
  `/home/bjoern/working/LED_Cube-Example_Applications`, branch `port-to-libcube`,
  commit `2228672`. **Rainbow not yet ported.**
- All 141 libcube tests pass; `bash scripts/lint.sh` (clang-tidy -Werror '*' +
  cppcheck) green. Build: `cmake -S . -B build && cmake --build build`; test:
  `SDL_VIDEODRIVER=dummy ctest --test-dir build`.

## Method
TDD by the main agent directly (no subagents). Per slice: write failing test →
minimal impl → refactor → `scripts/lint.sh` must be green → commit. The lint
background-task "exit 0" notification is unreliable — always grep the log for
the real result. clang-tidy needs all statements braced; methods reading a
global (not `this`) need `// NOLINT(readability-convert-member-functions-to-static)`.

---

## Wave D — finish Rainbow (do this first, it's small)

Port `LED_Cube-Example_Applications/Rainbow/` exactly like MatrixRain/Snake
(use them as templates — same CMake, same patterns).

Mechanical edits (spec §10 cheat sheet):
- `CubeApplication(40, uri, "Rainbow")` → `cube::CubeApp("rainbow", 40)`.
- `Vector3f/Vector3i` → `cube::Vec3f/Vec3i` (operators incl. `+=/-=` exist; no
  Eigen `.cast()/.norm()` — Rainbow uses none; for int↔float add local
  `toF/toI` helpers like Snake does).
- `Mpu6050 Imu; Imu.getAcceleration()` → `cube::Imu imu_; imu_.acceleration()`.
  Returns `cube::Vec3f`. `imuPointOld != imuPoint` works (Vec3 has `!=`).
- `joysticks.at(0)->...` → one `cube::Joystick joystick_;`, drop the 4-joystick
  vector and `clearAllButtonPresses()` (edge detection is built in).
- Button map (legacy index → cube::Btn): **0→A, 3→Y** are from §10. Rainbow also
  uses 4, 6, 7 and getAxis(0)/(1). §10 gives getAxis(0)→`Axis::LeftX`. The rest
  are NOT in §10 — use this table and mark each `// VERIFY ON HARDWARE`:
  `4→Btn::?` (legacy comment says Y/Mode but 3 is already Y; likely a 2nd face
  button — pick B or X, flag it), `6→Btn::ShoulderLeft`, `7→Btn::ShoulderRight`,
  getAxis(1)→`Axis::LeftY`. `getButton(n)`→`isHeld`, `getButtonPress(n)`→
  `justPressed`. Note: legacy compares `getAxis(0)==1`/`==-1` (digital); new
  `axis()` is float — compare `> 0.5f` / `< -0.5f`.
- params: move the 5 `registerInt/Float` calls into `Rainbow/schema.toml`
  (key/type/default/min/max/step/group; see MatrixRain/schema.toml). Keys:
  colorMode int 0..5 d1, colorChangeSpeed float 0..2 d1 step .05, rainbowSpeed
  int 1..10 d2, pulseInterval int 100..50000 d2000, pulseLength int 100..5000
  d100. `params.getInt(k)` → `params().getInt(k)`.
- Remove `render()` calls (backend presents after `loop()` returns).
- Remove `std::cout` debug lines and `<<` on Color/Vec (no `operator<<`).
- `VIRTUALCUBEMAXINDEX`/`VIRTUALCUBECENTER` → `cube::VIRTUAL_CUBE_MAX_INDEX`
  (65) / `cube::VIRTUAL_CUBE_CENTER` (33). `DEFAULTFPS` → `getFps()` or 40.
- `main.cpp`: `App.start(); while(1) sleep(2);` → `return cube::run(app);`.
- Add `Rainbow/CMakeLists.txt` (copy MatrixRain's), `manifest.toml`
  (name="rainbow", category="visualizer").

Validate (the staging recipe — reuse for all apps):
```
# build/install libcube to a staging prefix (pc file bakes prefix at configure):
cmake -S libcube -B libcube/build -DCMAKE_INSTALL_PREFIX=/tmp/cube-stage
cmake --build libcube/build && cmake --install libcube/build --prefix /tmp/cube-stage
# build the app against it:
cd LED_Cube-Example_Applications/Rainbow
PKG_CONFIG_PATH=/tmp/cube-stage/lib/pkgconfig cmake -S . -B build -DCMAKE_PREFIX_PATH=/tmp/cube-stage
cmake --build build
# headless smoke (exit 124 = ran without crashing = PASS):
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy CUBE_BACKEND=sdl CUBE_SCHEMA_PATH=./schema.toml \
  LD_LIBRARY_PATH=/tmp/cube-stage/lib timeout 3 ./build/rainbow; echo $?
```
The automatable bar is compile + link + survives `timeout` (exit 124).
**Visual correctness and physical-button identity are MANUAL/hardware checks —
hand them to the user; don't claim them from a headless run.**

Then commit Rainbow to the apps repo `port-to-libcube` branch.

---

## Wave C — RemoteBackend (UDP)

Spec §5.2. Source of truth for binary layout is the Rust structs (match
byte-for-byte, the spec prose is secondary):
`cube/crates/cube-proto/src/handshake_datagram.rs` (CUBH, 36 bytes) and
`frame_header.rs` (CUBF, 16 bytes). Read them first.

Already in place: `ControlPlaneClient::handshake(app, mode)` accepts `"remote"`;
`codec::encodeRegister` takes an optional `session_token`. `cube::run` already
routes `CUBE_BACKEND=remote` (needs `CUBE_HOST` + `CUBE_FRAME_HOST`) but
currently throws "not yet implemented" in `src/Run.cpp` `makeBackend()` — wire
the new backend there.

Build (each = red→green→refactor + commit):
1. `src/proto/` CUBH (36B) + CUBF (16B) pack/unpack structs. Unit test: byte
   layout golden vs the Rust field order/endianness.
2. `src/backend/RemoteBackend.{h,cpp}` (Linux): two sockets — admin
   `SOCK_STREAM` to `$CUBE_HOST` (SSH-forwarded admin socket), frame
   `SOCK_DGRAM` to `$CUBE_FRAME_HOST`. `IP_PMTUDISC_DONT` on Linux.
3. Handshake: `hello` + `register{mode:"remote", session_token:<16-byte hex>}`
   on admin, then CUBH on UDP, then wait for `frame_stream.bound`
   (Codec already decodes `EvFrameStreamBound`) with 5 s timeout →
   `HandshakeFailedError`.
4. Per-frame `sendmsg` with two iovecs (16B CUBF header + 49152B payload). Drop
   on `EAGAIN`/`ENOBUFS`, bump `remote_sender_dropped`.
5. Two ack timeouts: soft 250 ms (unblock render thread), hard 30 s (any
   remote-path event resets it; absence → `FrameTransportLostError`, exit 2).
6. `cube::publishStats(true)` → 1 Hz `client.stats` on admin (currently a no-op
   in Run.cpp).

Tests: CUBH/CUBF byte golden (unit); handshake + first-frame round-trip and
soft/hard timeout fault injection (integration). Full daemon validation needs a
real Pi or instrumented cubed — gate/skip integration when unavailable, like
`tests/integration/CubedProtocol_test.cpp` does (it spawns real cubed headless;
see `memory/cubed-headless-test-recipe.md`).

## Wave E (after C+D): packaging
`debian/` for libcube2 + libcube-dev; cross-compile mirroring
`cube/build-deploy-rpi.sh`; README with the §5 env-var matrix.
