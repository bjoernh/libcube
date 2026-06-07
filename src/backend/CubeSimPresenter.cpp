#include "backend/CubeSimPresenter.h"

#include "backend/cube_sim/CubeGeometry.h"
#include "backend/cube_sim/LedGrid.h"
#include "backend/cube_sim/SdlMode.h"

#include <cube/Color.h>
#include <cube/Errors.h>
#include <cube/Geometry.h>
#include <cube/Screen.h>

#include <SDL.h>
#include <SDL_opengl.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <vector>

namespace cube::detail {

namespace {

// A Screen row is a tightly packed run of RGB888 pixels, so the whole buffer
// can be uploaded straight to GL as a 64×64 GL_RGB image with no conversion.
static_assert(sizeof(Color) == 3, "Screen pixels must be tightly packed RGB888 for GL upload");

constexpr float kInset = 0.97F;        // face fill fraction → narrow seams between faces
constexpr float kGlowScale = 1.06F;    // additive halo slightly larger than the face
constexpr float kGlowAlpha = 0.22F;    // faint approximate glow (real bloom needs shaders)
constexpr float kFrameColor = 0.08F;   // dark opaque frame filling the inter-panel gap
constexpr int kGridCellPx = 8;         // grid-overlay texels per LED cell
constexpr int kGridLinePx = 1;         // grid-line thickness in texels

constexpr double kFovYDeg = 45.0;
constexpr double kNearPlane = 0.1;
constexpr double kFarPlane = 100.0;

Vec3f faceCenter(const FaceQuad& q) noexcept {
    return (q.pos[0] + q.pos[1] + q.pos[2] + q.pos[3]) * 0.25F;
}

// Draw one face quad, scaled toward its own center by `scale` (inset for the
// LED gap, or slightly enlarged for the glow halo).
void drawQuad(const FaceQuad& q, float scale) noexcept {
    const Vec3f c = faceCenter(q);
    glBegin(GL_QUADS);
    for (std::size_t i = 0; i < 4; ++i) {
        const Vec3f p = c + (q.pos[i] - c) * scale;
        glTexCoord2f(q.uv[i].x, q.uv[i].y);
        glVertex3f(p.x, p.y, p.z);
    }
    glEnd();
}

void configureTexture(unsigned int tex, GLint filter) noexcept {
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

}  // namespace

CubeSimPresenter::CubeSimPresenter() {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    const int size = readSimSize(std::getenv("CUBE_SIM_SIZE"));
    window_ = SDL_CreateWindow("cube simulator", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                               size, size, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE |
                                               SDL_WINDOW_SHOWN);
    if (window_ == nullptr) {
        throw ConfigError{std::string{"cube-sim SDL_CreateWindow failed: "} + SDL_GetError()};
    }
    glContext_ = SDL_GL_CreateContext(window_);
    if (glContext_ == nullptr) {
        SDL_DestroyWindow(window_);
        window_ = nullptr;
        throw ConfigError{std::string{"cube-sim SDL_GL_CreateContext failed: "} + SDL_GetError()};
    }
    SDL_GL_MakeCurrent(window_, glContext_);
    SDL_GL_SetSwapInterval(1);
    SDL_GL_GetDrawableSize(window_, &width_, &height_);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_TEXTURE_2D);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glClearColor(0.35F, 0.35F, 0.35F, 1.0F);

    glGenTextures(static_cast<GLsizei>(faceTex_.size()), faceTex_.data());
    for (const unsigned int tex : faceTex_) {
        configureTexture(tex, GL_NEAREST);  // crisp LED pixels
    }

    glGenTextures(1, &gridTex_);
    const int gridEdge = Screen::kSize * kGridCellPx;
    const std::vector<std::uint8_t> grid =
        makeLedGridTexture(Screen::kSize, kGridCellPx, kGridLinePx);
    configureTexture(gridTex_, GL_LINEAR);  // soften the grid lines
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, gridEdge, gridEdge, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 grid.data());
}

CubeSimPresenter::~CubeSimPresenter() {
    if (gridTex_ != 0) {
        glDeleteTextures(1, &gridTex_);
    }
    glDeleteTextures(static_cast<GLsizei>(faceTex_.size()), faceTex_.data());
    if (glContext_ != nullptr) {
        SDL_GL_DeleteContext(glContext_);
    }
    if (window_ != nullptr) {
        SDL_DestroyWindow(window_);
    }
}

void CubeSimPresenter::onEvent(const SDL_Event& ev) {
    switch (ev.type) {
    case SDL_MOUSEBUTTONDOWN:
        if (ev.button.button == SDL_BUTTON_LEFT) {
            dragging_ = true;
        }
        break;
    case SDL_MOUSEBUTTONUP:
        if (ev.button.button == SDL_BUTTON_LEFT) {
            dragging_ = false;
        }
        break;
    case SDL_MOUSEMOTION:
        if (dragging_) {
            camera_.drag(static_cast<float>(ev.motion.xrel), static_cast<float>(ev.motion.yrel));
        }
        break;
    case SDL_MOUSEWHEEL:
        camera_.zoom(static_cast<float>(ev.wheel.y));
        break;
    case SDL_KEYDOWN:
        if (ev.key.keysym.sym == SDLK_r) {
            camera_.reset();
        }
        break;
    case SDL_WINDOWEVENT:
        if (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
            ev.window.event == SDL_WINDOWEVENT_RESIZED) {
            SDL_GL_GetDrawableSize(window_, &width_, &height_);
        }
        break;
    default:
        break;
    }
}

void CubeSimPresenter::uploadFaces(const std::array<Screen, 6>& faces) noexcept {
    for (std::size_t f = 0; f < faces.size(); ++f) {
        glBindTexture(GL_TEXTURE_2D, faceTex_[f]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, Screen::kSize, Screen::kSize, 0, GL_RGB,
                     GL_UNSIGNED_BYTE, reinterpret_cast<const GLvoid*>(faces[f].row(0)));
    }
}

void CubeSimPresenter::drawScene() noexcept {
    glViewport(0, 0, width_, height_);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    const double aspect =
        height_ > 0 ? static_cast<double>(width_) / static_cast<double>(height_) : 1.0;
    const double top = kNearPlane * std::tan(kFovYDeg * 0.5 * std::numbers::pi / 180.0);
    const double right = top * aspect;
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustum(-right, right, -top, top, kNearPlane, kFarPlane);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTranslatef(0.0F, 0.0F, -camera_.distance());
    glRotatef(camera_.pitch(), 1.0F, 0.0F, 0.0F);
    glRotatef(camera_.yaw(), 0.0F, 1.0F, 0.0F);

    const std::array<ScreenNumber, 6> order = {
        ScreenNumber::front, ScreenNumber::right, ScreenNumber::back,
        ScreenNumber::left,  ScreenNumber::top,   ScreenNumber::bottom,
    };

    // Content pass: opaque, crisp LED pixels; writes depth so the cube is solid.
    glDisable(GL_BLEND);
    glColor4f(1.0F, 1.0F, 1.0F, 1.0F);
    for (std::size_t f = 0; f < order.size(); ++f) {
        glBindTexture(GL_TEXTURE_2D, faceTex_[f]);
        drawQuad(cubeFaceQuad(order[f]), kInset);
    }

    // Frame pass: opaque dark panel surround filling the inter-panel gap so the
    // camera can never see through to the background. Drawn at full face size,
    // coplanar with the (smaller) content quad already drawn; a polygon offset
    // deterministically biases it behind the content so the depth test confines
    // it to the gap without per-pixel z-fighting flicker at grazing angles.
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.0F, 1.0F);
    glColor4f(kFrameColor, kFrameColor, kFrameColor, 1.0F);
    for (const ScreenNumber face : order) {
        drawQuad(cubeFaceQuad(face), 1.0F);
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_TEXTURE_2D);

    // Grid pass: dark per-LED seams, blended over the content (no depth write).
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindTexture(GL_TEXTURE_2D, gridTex_);
    glColor4f(1.0F, 1.0F, 1.0F, 1.0F);
    for (const ScreenNumber face : order) {
        drawQuad(cubeFaceQuad(face), kInset);
    }

    // Glow pass: faint additive halo around bright pixels (approximate bloom).
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glColor4f(1.0F, 1.0F, 1.0F, kGlowAlpha);
    for (std::size_t f = 0; f < order.size(); ++f) {
        glBindTexture(GL_TEXTURE_2D, faceTex_[f]);
        drawQuad(cubeFaceQuad(order[f]), kInset * kGlowScale);
    }

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void CubeSimPresenter::present(const std::array<Screen, 6>& faces) {
    uploadFaces(faces);
    drawScene();
    SDL_GL_SwapWindow(window_);
}

}  // namespace cube::detail
