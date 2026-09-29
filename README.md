# libcube — C++ Application Library for Cube 2.0

`libcube` is the C++20 user-space library for the **Cube 2.0** system. It is the modern successor to `libmatrixapplication`, providing a clean, source-compatible drawing API, robust system sensor wrappers, and an advanced transport-agnostic rendering engine.

With `libcube`, a single application binary can seamlessly adapt to three completely different execution environments—running as an sandboxed systemd service on target hardware, rendering over network UDP streams from a development machine, or launching a local graphical simulator window.

---

## Key Features

*   **Modern C++20 API:** Fully structured drawing surface with virtual CPU-based 3D voxel space maps (`setPixel3D`, `drawLine3D`, `setPixelSmooth3D`) and 2D per-face buffers (`drawLine2D`, `drawCircle2D`, `drawText`).
*   **Unified Drawing Buffers:** Triple-buffered rendering surface targeting a single 384×64 display canvas mapped to 6 physical 64×64 LED panels.
*   **Virtual 2D Surfaces (`cube::Surface2D`):** Maps a flat canvas onto the faces — six faces side by side (384×64), or a 256×128 canvas whose rows 0–63 form the seamless horizontal ring around the four side faces (canvas x wraps front→right→back→left with no visible seam) with the top/bottom caps as plain squares or polar-remapped (azimuth×radius) regions. `resolve()` for coordinate math, `blit()` for full-canvas copies.
*   **Zero-Copy Local Backend:** Inter-process communication using `memfd_create` sealed shared memory passed via `SCM_RIGHTS` ancillary control messages onto `AF_UNIX SOCK_SEQPACKET` sockets, yielding extremely low-overhead page flips.
*   **Dev-Friendly Remote Backend:** Network-agnostic rendering utilizing high-efficiency, non-blocking UDP datagram streams (port 2017) and SSH-tunnel-forwarded Unix admin control sockets.
*   **Local Simulation Fallback (`SdlBackend`):** If no system daemon is present, the library boots a local visualizer window and automatically seeds application parameter default values from the local `schema.toml` config using a built-in `tomlplusplus` parser.
*   **Complete Sensor Suite:**
    *   **IMU (`cube::Imu`):** Directly reads Linux industrial I/O (`/dev/iio:device*`) accelerometers, performing built-in 45° XZ plane coordinate orientation rotation and voxel face-intersection mapping.
    *   **Joystick (`cube::Joystick`):** Latches thread-safe edge detection of system controller buttons (`isHeld`, `justPressed`, `justReleased`) and analog stick axis mappings forwarded over the control plane.
    *   **Microphone (`cube::Microphone`):** Multi-threaded SDL2 capture backend incorporating pure Goertzel frequency band analysis and real-time RMS volume calculations.
    *   **Audio Analysis (`cube::AudioAnalysis`):** WLED-compatible feature extractor over a mono S16 window — a Hann-windowed radix-2 FFT drives a 16-channel log-spaced graphic-EQ (~43 Hz–10 kHz), raw/smoothed volume, dominant-frequency + magnitude, and a refractory beat flag, with an optional simple auto-gain. Pure DSP (SDL-free, deterministic) so it unit-tests against synthetic waveforms; field names mirror WLED's audioreactive `um_data` for straight bridging.

---

## Compilation & Installation

### Install from the apt repository (Debian / Raspberry Pi OS, arm64)

The released `libcube2` (runtime) and `libcube-dev` (headers, `cube.pc`) packages are published in the
LED Cube apt repository. On the cube itself, or any arm64 Debian trixie machine:

```bash
sudo install -d -m 0755 /etc/apt/keyrings
curl -fsSL https://apt.64b.de/matrixserver.gpg | sudo gpg --dearmor -o /etc/apt/keyrings/apt-64b.gpg
echo "deb [signed-by=/etc/apt/keyrings/apt-64b.gpg] https://apt.64b.de stable main" \
  | sudo tee /etc/apt/sources.list.d/led-cube.list
sudo apt update
sudo apt install libcube-dev        # pulls in libcube2
```

The packages are built for **arm64** only. On x86-64 or macOS, build from source (below) and use the
SDL simulator backend.

### Requirements
*   **C++20 Compiler:** GCC 11+ or Clang 13+
*   **Build System:** CMake 3.20+
*   **Dependencies:**
    *   `libsdl2-dev` (REQUIRED, resolved via `pkg-config`)
    *   `libsystemd-dev` (Linux systemd journal logging integration, optional)

Third-party dependencies (`tomlplusplus` and `nlohmann-json`) are fully vendored in the `third_party/` directory and compiled automatically as system headers to suppress compiler diagnostics.

### Build Instructions

```bash
# 1. Configure the build directory
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

# 2. Compile the library
cmake --build build

# 3. (Optional) Run the full C++ test suite (157 unit/integration tests)
SDL_VIDEODRIVER=dummy ctest --test-dir build

# 4. Install the library and pkg-config configuration
sudo cmake --install build --prefix /usr/local
```

Building outputs a shared object library `libcube.so` (Unix) and bakes a standard `cube.pc` file, enabling other applications to easily locate `libcube` via standard `pkg-config` queries:
```bash
pkg-config --cflags --libs cube
```

---

## Backend Selection & Environment Variables

`libcube` evaluates three environment variables once at `cube::run` entry to select the active rendering and communication backend:

| `$CUBE_BACKEND` | `$CUBE_HOST` | `$CUBE_FRAME_HOST` | Active Backend | Communication / Socket Type |
| :--- | :--- | :--- | :--- | :--- |
| `local` | *Optional* | *Ignored* | **`LocalBackend`** | Connects to `/run/cube/ctl` (or `$CUBE_HOST`) over `SOCK_SEQPACKET` using sealed memfd sharing. |
| `remote` | **Required** | **Required** | **`RemoteBackend`** | Control: `$CUBE_HOST` (forwarded admin path) over `SOCK_STREAM`. Frame stream: `$CUBE_FRAME_HOST` (`ip:port`) over UDP. |
| `sdl` | *Ignored* | *Ignored* | **`SdlBackend`** | Local simulation window using seeded `schema.toml` parameter defaults. |
| *Unset* | *Unset* | *Unset* | **`SdlBackend`** | Standard local visualizer fallback (default desktop behavior). |
| *Unset* | `/run/cube/ctl` | *Ignored* | **`LocalBackend`** | Automatically targets local daemon if standard socket exists. |
| *Unset* | *Any Unix path* | *Set* | **`RemoteBackend`** | Heuristic match for network developer setups. |

### Configuration Examples

*   **Production Launch (on the Pi - systemd):**
    ```toml
    [Service]
    Environment=CUBE_BACKEND=local
    # CUBE_HOST omitted — defaults to /run/cube/ctl
    ```
*   **Mac Network Rendering (Dev Workflow):**
    ```bash
    export CUBE_BACKEND=remote
    export CUBE_HOST=/tmp/cube-admin.sock       # Land target for local SSH tunnel
    export CUBE_FRAME_HOST=<cube-ip>:2017   # Direct UDP LAN socket to the Pi
    ./my_app
    ```
*   **Local Sandbox Run:**
    ```bash
    ./my_app # automatically spins up local SDL rendering
    ```

---

## Code Example: Writing a C++ Application

Applications subclass `cube::CubeApp` and override the core lifecycle callbacks. The main render routine goes into `loop()`.

```cpp
#include <cube/cube.h>
#include <cmath>

class RainbowStrip final : public cube::CubeApp {
public:
    // Name: "rainbow_strip", Target FPS: 40
    RainbowStrip() : cube::CubeApp("rainbow_strip", 40) {}

    // Executed once at application startup
    void onStart() override {
        frame_ = 0;
    }

    // Core render loop. Executed once per frame. 
    // Return true to continue running, false to request clean shutdown.
    bool loop() override {
        ++frame_;
        const float t = static_cast<float>(frame_) * 3.0F;

        // Draw a sweeping color wave onto the front face of the cube
        for (int z = 0; z < cube::CUBE_SIZE; ++z) {
            for (int x = 0; x < cube::CUBE_SIZE; ++x) {
                const float hue = std::fmod(t + static_cast<float>(x + z) * 4.0F, 360.0F);
                
                // Get a handle to the front screen and set pixel color
                screen(cube::ScreenNumber::front)
                    .setPixel(x, z, cube::Color::fromHSV(hue, 1.0F, 1.0F));
            }
        }

        // Exit gracefully after 5 seconds of rendering
        return frame_ < 200;
    }

private:
    int frame_{0};
};

int main() {
    RainbowStrip app;
    
    // Blocking call that handles backend negotiation, handshake, and runtime execution
    return cube::run(app);
}
```

---

## Parameter Snapshot & Thread Safety

Applications own a declarative `schema.toml` configuration that lists all adjustable properties (ints, floats, bools, colors, vectors, etc.).

Inside the application, parameter values reside in a read-only **atomic snapshot** refreshed by the runtime thread at the top of every `loop()` invocation. A separate control thread handles inbound parameter updates and validates changes without locking the main thread. This completely prevents mid-frame tearing and race conditions:

```cpp
bool loop() override {
    // Read speed atomically at the top of the frame. 
    // Never blocks, never tears, and remains constant throughout this frame iteration.
    const float currentSpeed = params().getFloat("movement_speed");
    
    // (Render logic using currentSpeed...)
    return true;
}
```

---

## Exit Code Specification

When `cube::run()` returns, the exit code integrates directly with target process supervisors (like systemd) to cleanly communicate run status:

*   **`0` (Clean Shutdown):** Application finished rendering or was cleanly stopped by a supervisor or reserved Back button press.
*   **`1` (Control Connection Lost):** The UNIX socket control connection to `cubed` was abruptly broken or closed.
*   **`2` (Frame Transport Failure):** Unrecoverable network or UDP buffer error (typically on the remote backend path).
*   **`3` (Uncaught Application Exception):** A crash, abort, or uncaught exception inside the application's `loop`, `onStart`, or other lifecycle callback.
*   **`4` (Internal libcube Bug):** A critical failure inside `libcube`'s own event-loop or socket reactor.

---

## License

libcube is released under the [MIT License](LICENSE). It vendors `nlohmann/json` and `toml++`, both MIT
(see `third_party/`). Applications you build against libcube are free to use any license.

The canonical repository is hosted on Forgejo (`git.64b.de`); the GitHub repository is a mirror of `main` and tags.

