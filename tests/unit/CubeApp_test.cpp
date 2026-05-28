#include <cube/CubeApp.h>

#include <gtest/gtest.h>

namespace {

class TestApp : public cube::CubeApp {
public:
    TestApp() : cube::CubeApp("test", 40) {}
    bool loop() override { return true; }
    using cube::CubeApp::screen;
};

TEST(CubeApp, constructorStoresNameAndFps) {
    const TestApp app;
    EXPECT_EQ(app.name(), "test");
    EXPECT_EQ(app.getFps(), 40);
}

TEST(CubeApp, setFpsClampsToValidRange) {
    TestApp app;
    app.setFps(0);
    EXPECT_EQ(app.getFps(), 1);
    app.setFps(500);
    EXPECT_EQ(app.getFps(), 200);
    app.setFps(60);
    EXPECT_EQ(app.getFps(), 60);
}

TEST(CubeApp, clearLeavesAllFacesBlack) {
    TestApp app;
    app.fillAll(cube::Color::red());
    app.clear();
    using SN = cube::ScreenNumber;
    for (auto face : {SN::front, SN::right, SN::back, SN::left, SN::top, SN::bottom}) {
        EXPECT_EQ(app.screen(face).getPixel(0, 0), cube::Color::black());
    }
}

TEST(CubeApp, fillAllSetsAllFaces) {
    TestApp app;
    app.fillAll(cube::Color::green());
    using SN = cube::ScreenNumber;
    for (auto face : {SN::front, SN::right, SN::back, SN::left, SN::top, SN::bottom}) {
        EXPECT_EQ(app.screen(face).getPixel(10, 20), cube::Color::green());
    }
}

TEST(CubeApp, fadeReducesIntensity) {
    TestApp app;
    app.fillAll(cube::Color(200, 200, 200));
    app.fade(0.5F);
    EXPECT_EQ(app.screen(cube::ScreenNumber::front).getPixel(0, 0), cube::Color(100, 100, 100));
}

TEST(CubeApp, setPixel3DAddAccumulates) {
    TestApp app;
    app.setPixel3D(10, 0, 10, cube::Color(100, 0, 0));
    app.setPixel3D(10, 0, 10, cube::Color(50, 0, 0), 1.0F, true);
    EXPECT_EQ(app.getPixel3D(10, 0, 10), cube::Color(150, 0, 0));
}

TEST(CubeApp, setPixel3DIntensityScales) {
    TestApp app;
    app.setPixel3D(10, 0, 10, cube::Color::white(), 0.5F);
    EXPECT_EQ(app.getPixel3D(10, 0, 10), cube::Color(127, 127, 127));
}

TEST(CubeApp, setPixel3DClampsCoordinates) {
    TestApp app;
    // x = -10 clamps to 0 → left face per the priority order: x == 0 → left.
    app.setPixel3D(-10, 30, 30, cube::Color::red());
    EXPECT_EQ(app.getPixel3D(0, 30, 30), cube::Color::red());
    // x = 200 clamps to 65 → right face (y!=0).
    app.setPixel3D(200, 30, 30, cube::Color::blue());
    EXPECT_EQ(app.getPixel3D(65, 30, 30), cube::Color::blue());
}

TEST(CubeApp, isActivePixel3D) {
    TestApp app;
    EXPECT_FALSE(app.isActivePixel3D(10, 0, 10));
    app.setPixel3D(10, 0, 10, cube::Color::red());
    EXPECT_TRUE(app.isActivePixel3D(10, 0, 10));
}

TEST(CubeApp, drawLine3DPlotsEndpoints) {
    TestApp app;
    app.drawLine3D({10, 0, 10}, {20, 0, 10}, cube::Color::red());
    EXPECT_EQ(app.getPixel3D(10, 0, 10), cube::Color::red());
    EXPECT_EQ(app.getPixel3D(20, 0, 10), cube::Color::red());
}

TEST(CubeApp, drawLine2DSinglePixel) {
    TestApp app;
    app.drawLine2D(cube::ScreenNumber::front, {10, 10}, {10, 10}, cube::Color::red());
    EXPECT_EQ(app.screen(cube::ScreenNumber::front).getPixel(10, 10), cube::Color::red());
}

TEST(CubeApp, drawLine2DAnyScreenIsNoOp) {
    TestApp app;
    app.fillAll(cube::Color::white());
    app.drawLine2D(cube::ScreenNumber::anyScreen, {10, 10}, {20, 20}, cube::Color::black());
    // No-op: surface unchanged.
    EXPECT_EQ(app.screen(cube::ScreenNumber::front).getPixel(15, 15), cube::Color::white());
}

TEST(CubeApp, drawRect2DOutlineOnly) {
    TestApp app;
    app.drawRect2D(cube::ScreenNumber::front, 10, 10, 14, 14, cube::Color::red());
    const auto& s = app.screen(cube::ScreenNumber::front);
    EXPECT_EQ(s.getPixel(10, 10), cube::Color::red());     // corner
    EXPECT_EQ(s.getPixel(14, 14), cube::Color::red());     // opposite corner
    EXPECT_EQ(s.getPixel(12, 12), cube::Color::black());   // interior remains
}

TEST(CubeApp, drawRect2DFilled) {
    TestApp app;
    app.drawRect2D(cube::ScreenNumber::front, 10, 10, 14, 14, cube::Color::red(), true,
                   cube::Color::blue());
    const auto& s = app.screen(cube::ScreenNumber::front);
    EXPECT_EQ(s.getPixel(10, 10), cube::Color::red());
    EXPECT_EQ(s.getPixel(12, 12), cube::Color::blue());
}

TEST(CubeApp, drawCircle2DPlotsOnAllOctants) {
    TestApp app;
    app.drawCircle2D(cube::ScreenNumber::front, 32, 32, 5, cube::Color::red());
    const auto& s = app.screen(cube::ScreenNumber::front);
    EXPECT_EQ(s.getPixel(37, 32), cube::Color::red());
    EXPECT_EQ(s.getPixel(27, 32), cube::Color::red());
    EXPECT_EQ(s.getPixel(32, 37), cube::Color::red());
    EXPECT_EQ(s.getPixel(32, 27), cube::Color::red());
}

TEST(CubeApp, drawTextRendersTopLeft) {
    TestApp app;
    app.drawText(cube::ScreenNumber::front, {0, 0}, cube::Color::white(), "A");
    // 'A' has on-pixels including (1,0) per the legacy bitmap.
    EXPECT_EQ(app.screen(cube::ScreenNumber::front).getPixel(1, 0), cube::Color::white());
}

TEST(CubeApp, drawTextCenteredHorizontally) {
    TestApp app;
    app.drawText(cube::ScreenNumber::front, {cube::Font::centered, 0}, cube::Color::white(), "A");
    // "A" is 4 wide, so it should start around x = (64 - 4) / 2 = 30.
    EXPECT_EQ(app.screen(cube::ScreenNumber::front).getPixel(31, 0), cube::Color::white());
}

TEST(CubeApp, drawBitmap1bppPlotsEachPoint) {
    TestApp app;
    const cube::Bitmap1bpp pts{cube::Vec2i{5, 5}, cube::Vec2i{6, 5}, cube::Vec2i{5, 6}};
    app.drawBitmap1bpp(cube::ScreenNumber::front, {0, 0}, cube::Color::red(), pts);
    const auto& s = app.screen(cube::ScreenNumber::front);
    EXPECT_EQ(s.getPixel(5, 5), cube::Color::red());
    EXPECT_EQ(s.getPixel(6, 5), cube::Color::red());
    EXPECT_EQ(s.getPixel(5, 6), cube::Color::red());
}

TEST(CubeApp, setPixelSmooth3DAccumulatesAcross8Voxels) {
    TestApp app;
    // (10.5, 0.0, 10.5) sits between (10,0,10), (11,0,10), (10,0,11), (11,0,11)
    // with equal weights 0.25 each — but rY=0 zeroes the back-half terms.
    // The y-on-floor terms (rY=0) are *kept*; the y-on-ceil terms (rY=0) are
    // dropped. So 4 voxels at y=0 with weight 0.25 each (=> 25% of white = ~63).
    app.setPixelSmooth3D(10.5F, 0.0F, 10.5F, cube::Color::white());
    using cube::Color;
    EXPECT_EQ(app.getPixel3D(10, 0, 10).r(),  63U);
    EXPECT_EQ(app.getPixel3D(11, 0, 10).r(),  63U);
    EXPECT_EQ(app.getPixel3D(10, 0, 11).r(),  63U);
    EXPECT_EQ(app.getPixel3D(11, 0, 11).r(),  63U);
}

}  // namespace
