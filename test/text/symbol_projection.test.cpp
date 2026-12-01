#include <mln/test/util.hpp>

#include <mln/layout/symbol_projection.hpp>
#include <mln/map/tile_projector.hpp>
#include <mln/map/transform.hpp>
#include <mln/math/angles.hpp>
#include <mln/renderer/buckets/symbol_bucket.hpp>
#include <mln/util/mat4.hpp>

#include <initializer_list>
#include <limits>
#include <numbers>
#include <vector>

using namespace mln;

namespace {

// A line that turns by 60 degrees at (4096, 4096) — the tile centre, which maps to LatLng(0, 0)
// at z=0. The bend is 30 degrees to each side of the y axis. At pitch 0 the on-screen bend is
// ~60°; with foreshortening from camera pitch, it grows past 90° and triggers Folded.
// The segments are 200 tile units long so they stay in front of the camera at high pitch.
PlacedSymbol labelAcrossTheBend() {
    // Each segment: dx = 200*sin(30°) = 100, dy = 200*cos(30°) ≈ 173.
    // line: (3996, 3923) → (4096, 4096) → (3996, 4269)
    // Anchor 10 units before the bend along the incoming segment.
    PlacedSymbol symbol(Point<float>{4091.0f, 4087.3f}, // 10 units before the bend
                        0,
                        24.0f,
                        24.0f,
                        {{0.0f, 0.0f}},
                        WritingModeType::Horizontal,
                        GeometryCoordinates{{3996, 3923}, {4096, 4096}, {3996, 4269}},
                        {},
                        std::nullopt);
    symbol.glyphOffsets = {-77.0f, -55.0f, -33.0f, -11.0f, 11.0f, 33.0f, 55.0f, 77.0f};
    return symbol;
}

// Build a TransformState centred on the label anchor at LatLng(0, 0) — tile centre of 0/0/0.
// With pitchWithMap=false (viewport-facing labels), perspective foreshortening amplifies bends.
TransformState cameraAtPitch(double pitchDeg) {
    Transform transform;
    transform.resize({512, 512});
    // Zoom 4 gives ~2 pixels per tile unit so the glyph spacing (~22 tile units) is well-resolved.
    transform.jumpTo(CameraOptions().withCenter(LatLng{0.0, 0.0}).withZoom(4.0).withPitch(pitchDeg));
    return transform.getState();
}

struct PlaceResult {
    PlacementResult result;
    float maxBendDeg; // the measured on-screen bend in degrees (from labelPlaneTurn)
    std::size_t vertices;
};

PlaceResult place(const TransformState& state, const float turnLimit) {
    const PlacedSymbol symbol = labelAcrossTheBend();
    const UnwrappedTileID tileID(0, 0, 0);
    const TileProjector tileProjector(state, tileID);
    const float pixelsToTileUnits = tileID.pixelsToTileUnits(1.0f, static_cast<float>(state.getZoom()));
    // pitchWithMap = false: viewport-facing labels feel perspective foreshortening.
    const LabelPlaneProjector labelPlane(tileProjector, false /*pitchWithMap*/, false /*rotateWithMap*/, pixelsToTileUnits);
    LineProjectionCache projections;
    projections.reset(symbol.line.size());
    const auto projectedAnchor = labelPlane.project(symbol.anchorPoint);
    const Point<float> anchorPoint{static_cast<float>(projectedAnchor.point.x),
                                   static_cast<float>(projectedAnchor.point.y)};
    SymbolBucket::DynamicAttributeVector dynamicVertexArray;
    const PlacementResult pr = placeGlyphsAlongLine(symbol,
                                                     24.0f,
                                                     false,
                                                     false,
                                                     labelPlane,
                                                     projections,
                                                     dynamicVertexArray,
                                                     anchorPoint,
                                                     1.0f,
                                                     nullptr,
                                                     turnLimit);

    // Measure the on-screen bend if glyphs were placed.
    float maxBendDeg = 0.0f;
    if (pr == PlacementResult::OK && dynamicVertexArray.elements() > 0) {
        std::vector<PlacedGlyph> placed;
        for (std::size_t i = 0; i < dynamicVertexArray.elements(); ++i) {
            const auto& v = dynamicVertexArray.at(i);
            placed.emplace_back(Point<float>{v.a1[0], v.a1[1]},
                                v.a1[2], std::nullopt);
        }
        maxBendDeg = labelPlaneTurn(placed) * 180.0f / std::numbers::pi_v<float>;
    }

    return {pr, maxBendDeg, dynamicVertexArray.elements()};
}

} // namespace

TEST(SymbolProjection, TheTurnOfALabelIsItsLargestOverThreeGlyphsInARow) {
    const auto turn = [](std::initializer_list<float> degrees) {
        std::vector<PlacedGlyph> placed;
        float x = 0.0f;
        for (const float angle : degrees) {
            placed.emplace_back(Point<float>{x, 0.0f}, util::deg2radf(angle), std::nullopt);
            x += 10.0f;
        }
        return labelPlaneTurn(placed) * 180.0f / std::numbers::pi_v<float>;
    };

    EXPECT_NEAR(10.0f, turn({5.0f, 10.0f, 15.0f, 20.0f}), 0.01f);
    // One kink.
    EXPECT_NEAR(70.0f, turn({0.0f, 0.0f, 70.0f, 70.0f}), 0.01f);
    // A turn spread over three glyphs.
    EXPECT_NEAR(100.0f, turn({0.0f, 50.0f, 100.0f, 100.0f}), 0.01f);
    // Left then right counts both turns.
    EXPECT_NEAR(120.0f, turn({0.0f, 60.0f, 0.0f}), 0.01f);
    // The same turns with a straight glyph between them do not add up.
    EXPECT_NEAR(50.0f, turn({0.0f, 50.0f, 50.0f, 100.0f}), 0.01f);
    // The turn is the shorter way round: 350 degrees to 10 degrees is 20 degrees.
    EXPECT_NEAR(20.0f, turn({350.0f, 10.0f}), 0.01f);

    // A glyph with no place on the line carries no angle and is skipped.
    const float nowhere = -std::numeric_limits<float>::infinity();
    const std::vector<PlacedGlyph> withAGap = {{Point<float>{0, 0}, 0.0f, std::nullopt},
                                               {Point<float>{nowhere, nowhere}, 3.0f, std::nullopt},
                                               {Point<float>{20, 0}, 0.1f, std::nullopt}};
    EXPECT_NEAR(0.1f, labelPlaneTurn(withAGap), 0.0001f);
}

TEST(SymbolProjection, ALabelThatFoldsOnThePitchedScreenIsLeftOut) {
    // The 60° geometric bend grows with camera pitch (y-foreshortening).
    // maxAngle = 45° → 2× fold limit = 90°. The bend passes 90° at pitch ~55°.
    const float maxAngle = util::deg2radf(45.0f);
    const float limit = labelPlaneTurnLimit(maxAngle, false);
    EXPECT_FLOAT_EQ(2.0f * maxAngle, limit);

    // From straight above, the 60° geometric bend is ~60° on screen: well within limit.
    const auto flat = cameraAtPitch(0.0);
    auto r = place(flat, limit);
    EXPECT_EQ(PlacementResult::OK, r.result);
    EXPECT_GT(r.vertices, 0u);
    EXPECT_NEAR(60.0f, r.maxBendDeg, 2.0f);

    // At moderate pitch (45°), the bend is amplified to ~79° but stays within the 90° limit.
    const auto pitched45 = cameraAtPitch(45.0);
    r = place(pitched45, limit);
    EXPECT_EQ(PlacementResult::OK, r.result);
    EXPECT_GT(r.vertices, 0u);
    EXPECT_NEAR(79.0f, r.maxBendDeg, 2.0f);

    // At steep pitch (60°), foreshortening amplifies the bend to ~98° — past the 90° limit.
    const auto pitched60 = cameraAtPitch(60.0);
    r = place(pitched60, limit);
    EXPECT_EQ(PlacementResult::Folded, r.result);
    EXPECT_EQ(0u, r.vertices);

    // Without a limit (infinite) it is placed regardless of pitch.
    r = place(pitched60, std::numeric_limits<float>::infinity());
    EXPECT_EQ(PlacementResult::OK, r.result);
    EXPECT_GT(r.vertices, 0u);
    EXPECT_NEAR(98.0f, r.maxBendDeg, 2.0f);
}

TEST(SymbolProjection, ALabelLeftOutComesBackOnlyWithinTheMaxAngle) {
    // maxAngle = 85° → 2× initial limit = 170°, 1× left-out limit = 85°.
    // At pitch 55° the bend is ~90° — exceeds 1× but not 2×.
    const float maxAngle = util::deg2radf(85.0f);
    const float leftOutLimit = labelPlaneTurnLimit(maxAngle, true);
    EXPECT_FLOAT_EQ(maxAngle, leftOutLimit);

    // At pitch 55°, the bend (~90°) exceeds the stricter 1× = 85° limit but not 2× = 170°.
    const auto pitched55 = cameraAtPitch(55.0);
    auto r2x = place(pitched55, labelPlaneTurnLimit(maxAngle, false));
    auto r1x = place(pitched55, leftOutLimit);
    EXPECT_EQ(PlacementResult::OK, r2x.result);
    EXPECT_EQ(PlacementResult::Folded, r1x.result);

    // Back at gentle pitch (30°), the bend (~67°) is within even the 1× = 85° limit.
    const auto pitched30 = cameraAtPitch(30.0);
    r1x = place(pitched30, leftOutLimit);
    EXPECT_EQ(PlacementResult::OK, r1x.result);
    EXPECT_NEAR(67.0f, r1x.maxBendDeg, 2.0f);
}

TEST(SymbolProjection, TheCameraIsAtRestAfterSeveralUpdatesWithTheSameMatrix) {
    std::optional<mat4> lastMatrix;
    uint8_t updatesAtRest = 0;
    mat4 here;
    matrix::identity(here);
    mat4 there = here;
    matrix::translate(there, there, 1.0, 0.0, 0.0);

    // The first update has nothing to compare with, and one or two repeated frames are not rest.
    EXPECT_FALSE(lineLabelCameraAtRest(lastMatrix, updatesAtRest, here));
    EXPECT_FALSE(lineLabelCameraAtRest(lastMatrix, updatesAtRest, here));
    EXPECT_FALSE(lineLabelCameraAtRest(lastMatrix, updatesAtRest, here));
    // The same matrix three more times in a row.
    EXPECT_TRUE(lineLabelCameraAtRest(lastMatrix, updatesAtRest, here));
    EXPECT_TRUE(lineLabelCameraAtRest(lastMatrix, updatesAtRest, here));
    // A move starts the count again.
    EXPECT_FALSE(lineLabelCameraAtRest(lastMatrix, updatesAtRest, there));
    EXPECT_FALSE(lineLabelCameraAtRest(lastMatrix, updatesAtRest, here));
}
