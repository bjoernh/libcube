#pragma once

#include <cube/Color.h>
#include <cube/Font.h>
#include <cube/Geometry.h>
#include <cube/Params.h>
#include <cube/Screen.h>

#include <memory>
#include <string>
#include <string_view>

namespace cube {

namespace detail {
class Frontend;
}  // namespace detail

/// Base class for Cube 2.0 applications. Owns the six 64×64 RGB888 face
/// buffers and provides the legacy-compatible drawing surface; the lifecycle
/// hooks (`loop`, `onStart`, etc.) are driven by `cube::run` (added in the
/// runtime deliverable).
class CubeApp {
public:
    explicit CubeApp(std::string appName, int fps = 40);
    CubeApp(const CubeApp&) = delete;
    CubeApp& operator=(const CubeApp&) = delete;
    CubeApp(CubeApp&&) noexcept = delete;
    CubeApp& operator=(CubeApp&&) noexcept = delete;
    virtual ~CubeApp();

    /// One frame's worth of rendering. Return false to request shutdown.
    virtual bool loop() = 0;

    virtual void onStart() {}
    virtual void onPause() {}
    virtual void onResume() {}
    virtual void onStop() {}

    [[nodiscard]] std::string_view name() const noexcept;
    [[nodiscard]] int getFps() const noexcept;
    void setFps(int fps) noexcept;

    // ── 3D drawing ─────────────────────────────────────────────────────────
    void setPixel3D(int x, int y, int z, Color c, float intensity = 1.0F,
                    bool add = false) noexcept;
    void setPixel3D(Vec3i p, Color c, float intensity = 1.0F, bool add = false) noexcept;
    void setPixelSmooth3D(float x, float y, float z, Color c) noexcept;
    void setPixelSmooth3D(Vec3f p, Color c) noexcept;
    [[nodiscard]] Color getPixel3D(int x, int y, int z) const noexcept;
    [[nodiscard]] Color getPixel3D(Vec3i p) const noexcept;
    [[nodiscard]] bool  isActivePixel3D(int x, int y, int z) const noexcept;
    [[nodiscard]] bool  isActivePixel3D(Vec3i p) const noexcept;
    void drawLine3D(Vec3i start, Vec3i end, Color c) noexcept;
    void drawLine3D(int x1, int y1, int z1, int x2, int y2, int z2, Color c) noexcept;

    // ── 2D drawing (per face) ──────────────────────────────────────────────
    void drawLine2D(ScreenNumber face, Vec2i a, Vec2i b, Color c) noexcept;
    void drawCircle2D(ScreenNumber face, int x0, int y0, int r, Color c) noexcept;
    void drawRect2D(ScreenNumber face, int x0, int y0, int x1, int y1, Color c,
                    bool filled = false, Color fillColor = Color::black()) noexcept;
    void drawRectCentered2D(ScreenNumber face, int x0, int y0, int w, int h, Color c,
                            bool filled = false, Color fillColor = Color::black()) noexcept;
    void drawText(ScreenNumber face, Vec2i topLeft, Color c, std::string_view text);
    void drawBitmap1bpp(ScreenNumber face, Vec2i topLeft, Color c, const Bitmap1bpp& bitmap);

    // ── Buffer ops ─────────────────────────────────────────────────────────
    void fillAll(Color c) noexcept;
    void clear() noexcept;
    void fade(float factor) noexcept;

    // ── Geometry helpers ───────────────────────────────────────────────────
    [[nodiscard]] static bool         isOnSurface(Vec3i p) noexcept;
    [[nodiscard]] static ScreenNumber getScreenNumber(Vec3i p) noexcept;
    [[nodiscard]] static bool         isOnEdge(Vec3i p) noexcept;
    [[nodiscard]] static EdgeNumber   getEdgeNumber(Vec3i p) noexcept;
    [[nodiscard]] static bool         isOnCorner(Vec3i p) noexcept;
    [[nodiscard]] static CornerNumber getCornerNumber(Vec3i p) noexcept;
    [[nodiscard]] static Vec3i        getRandomPointOnScreen(ScreenNumber face) noexcept;
    [[nodiscard]] static Vec3i        getPointOnScreen(ScreenNumber face, Vec2i facePoint) noexcept;
    [[nodiscard]] static Vec3f        getPointOnScreen(ScreenNumber face, Vec2f facePoint) noexcept;

    /// Read-only access to the per-frame parameter snapshot.
    [[nodiscard]] const Params& params() const noexcept;

    /// Internal: the backend reads these to pack the frame. Not for app use.
    [[nodiscard]] Screen&       screen(ScreenNumber face) noexcept;
    [[nodiscard]] const Screen& screen(ScreenNumber face) const noexcept;

    /// Internal: backends reach the frontend to publish param snapshots and
    /// seed the live store. Not part of the app-facing API.
    [[nodiscard]] detail::Frontend& frontendInternal() noexcept;

private:
    std::unique_ptr<detail::Frontend> impl_;
    std::string name_;
    int fps_;
};

}  // namespace cube
