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

// A line that turns by 20 degrees at (1000, 1000): it comes in 10 degrees to one side of the
// y axis and leaves 10 degrees to the other. Layout allows a label across that bend at any
// text-max-angle of 20 degrees or more.
PlacedSymbol labelAcrossTheBend() {
    PlacedSymbol symbol(Point<float>{998.3f, 990.2f}, // 10 units before the bend
                        0,
                        24.0f,
                        24.0f,
                        {{0.0f, 0.0f}},
                        WritingModeType::Horizontal,
                        GeometryCoordinates{{653, -970}, {1000, 1000}, {653, 2970}},
                        {},
                        std::nullopt);
    symbol.glyphOffsets = {-77.0f, -55.0f, -33.0f, -11.0f, 11.0f, 33.0f, 55.0f, 77.0f};
    return symbol;
}

// Build a TransformState centred on the tile that the test label lives in, pitched to
// produce the given y-shrink factor in the label plane. The label is at ~(1000,1000) in
// tile coordinates of tile 0/0/0, which covers the whole world.
TransformState cameraWithShrink(const double shrink) {
    Transform transform;
    transform.resize({512, 512});
    // Pitch that gives the desired shrink: cos(pitch) ≈ shrink for the y axis.
    // This isn't exact (perspective adds nonlinearity), but the test assertions
    // are about the qualitative behaviour (OK vs Folded), not exact pixel values.
    const double pitch = std::acos(std::clamp(shrink, 0.0, 1.0)) * 180.0 / M_PI;
    transform.jumpTo(CameraOptions().withCenter(LatLng{0.0, 0.0}).withZoom(0.0).withPitch(pitch));
    return transform.getState();
}

PlacementResult place(const TransformState& state, const float turnLimit, std::size_t* vertices = nullptr) {
    const PlacedSymbol symbol = labelAcrossTheBend();
    const UnwrappedTileID tileID(0, 0, 0);
    const TileProjector tileProjector(state, tileID);
    const float pixelsToTileUnits = tileID.canonical.pixelsToTileUnits(1.0f, static_cast<float>(state.getZoom()));
    const LabelPlaneProjector labelPlane(tileProjector, true /*pitchWithMap*/, false /*rotateWithMap*/, pixelsToTileUnits);
    LineProjectionCache projections;
    projections.reset(symbol.line.size());
    const auto projectedAnchor = labelPlane.project(symbol.anchorPoint);
    const Point<float> anchorPoint{static_cast<float>(projectedAnchor.point.x),
                                   static_cast<float>(projectedAnchor.point.y)};
    SymbolBucket::DynamicAttributeVector dynamicVertexArray;
    const PlacementResult result = placeGlyphsAlongLine(symbol,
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
    if (vertices) *vertices = dynamicVertexArray.elements();
    return result;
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
    const float maxAngle = util::deg2radf(45.0f);
    const float limit = labelPlaneTurnLimit(maxAngle, false);
    EXPECT_FLOAT_EQ(2.0f * maxAngle, limit);

    // From straight above the 20 degree bend is a 20 degree bend: the label is placed.
    const auto flat = cameraWithShrink(1.0);
    std::size_t vertices = 0;
    EXPECT_EQ(PlacementResult::OK, place(flat, limit, &vertices));
    EXPECT_GT(vertices, 0u);

    // At a pitch of ~60 degrees (shrink ≈ 0.5), the bend is exaggerated on screen but
    // still within the 2×45 = 90 degree limit: the label is still placed.
    const auto pitched60 = cameraWithShrink(0.5);
    EXPECT_EQ(PlacementResult::OK, place(pitched60, limit, &vertices));
    EXPECT_GT(vertices, 0u);

    // At a steep pitch (shrink ≈ 0.1), the same bend exceeds the limit: the label folds.
    const auto pitched84 = cameraWithShrink(0.1);
    EXPECT_EQ(PlacementResult::Folded, place(pitched84, limit, &vertices));
    EXPECT_EQ(0u, vertices);

    // Without a limit (a label that pitches with the map) it is placed as before.
    EXPECT_EQ(PlacementResult::OK, place(pitched84, std::numeric_limits<float>::infinity(), &vertices));
    EXPECT_GT(vertices, 0u);
}

TEST(SymbolProjection, ALabelLeftOutComesBackOnlyWithinTheMaxAngle) {
    const float maxAngle = util::deg2radf(45.0f);
    const float leftOutLimit = labelPlaneTurnLimit(maxAngle, true);
    EXPECT_FLOAT_EQ(maxAngle, leftOutLimit);

    // At a moderate pitch the bend is visible but within the initial 2× limit.
    // A label that was left out uses the stricter 1× limit and stays out.
    const auto pitched73 = cameraWithShrink(0.3);
    EXPECT_EQ(PlacementResult::OK, place(pitched73, labelPlaneTurnLimit(maxAngle, false)));
    EXPECT_EQ(PlacementResult::Folded, place(pitched73, leftOutLimit));

    // Back at a gentler pitch the bend is small enough for even the 1× limit.
    const auto pitched60 = cameraWithShrink(0.5);
    EXPECT_EQ(PlacementResult::OK, place(pitched60, leftOutLimit));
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
