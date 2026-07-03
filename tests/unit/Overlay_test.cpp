// Unit tests for the `overlay.dismissed` reason vocabulary
// (`cube::overlayDismissReasonFromWire`, include/cube/Overlay.h).
//
// The authoritative source is cube-proto's `OverlayDismissReason`
// (cube/crates/cube-proto/src/event.rs), which gained a `#[serde(other)]`
// `Unknown` catch-all so an unrecognized reason token decodes rather than
// hard-failing (LEDCube/cube#33). libcube mirrors that contract: known tokens
// map to their variant, and any other token maps to `Unknown` — the app
// contract is identical (stop presenting into the layer) regardless of reason.

#include <cube/Overlay.h>

#include <gtest/gtest.h>

namespace {

using cube::OverlayDismissReason;
using cube::overlayDismissReasonFromWire;

TEST(OverlayDismissReason, KnownWireTokensMapToTheirVariant) {
    EXPECT_EQ(overlayDismissReasonFromWire("released"), OverlayDismissReason::Released);
    EXPECT_EQ(overlayDismissReasonFromWire("focus_lost"), OverlayDismissReason::FocusLost);
    EXPECT_EQ(overlayDismissReasonFromWire("blanked"), OverlayDismissReason::Blanked);
}

TEST(OverlayDismissReason, UnknownWireTokenMapsToUnknown) {
    // A reason token this build does not recognize — a future cubed reason (the
    // cube-proto golden fixture uses "evicted"), an SDK drift, or garbage —
    // folds to `Unknown`, matching cube-proto's `#[serde(other)]` catch-all.
    EXPECT_EQ(overlayDismissReasonFromWire("evicted"), OverlayDismissReason::Unknown);
    EXPECT_EQ(overlayDismissReasonFromWire("supernova"), OverlayDismissReason::Unknown);
    EXPECT_EQ(overlayDismissReasonFromWire(""), OverlayDismissReason::Unknown);
    // The `unknown` token itself (what cube-proto serializes `Unknown` back to)
    // round-trips into `Unknown`.
    EXPECT_EQ(overlayDismissReasonFromWire("unknown"), OverlayDismissReason::Unknown);
}

}  // namespace
