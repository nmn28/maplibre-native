#pragma once

#include <mln/shaders/layer_ubo.hpp>

namespace mln {
namespace shaders {

struct alignas(16) HeatmapDrawableUBO {
    /*  0 */ std::array<float, 4 * 4> matrix;
    /* 64 */ float extrude_scale;

    // Interpolations
    /* 68 */ float weight_t;
    /* 72 */ float radius_t;
    /* 76 */ float globe_extrude_scale;

    /* 80 */ float depth_enabled; // 1 when the terrain depth texture is bound (occlusion behind terrain)
    /* 84 */ float dem_dim;
    /* 88 */ float dem_exaggeration;
    /* 92 */ float dem_enabled;

    // 3D terrain elevation; see RenderTerrain::getTerrainData
    /*  96 */ std::array<float, 4> dem_coords; // scale, x offset, y offset into the DEM tile, unused
    /* 112 */ std::array<float, 4> dem_unpack; // DEM unpack vector for the source's encoding
    /* 128 */ float units_to_pixels_y; // GlobalPaintParamsUBO.units_to_pixels.y, scales the depth ramp
    /* 132 */ float pad1;
    /* 136 */ float pad2;
    /* 140 */ float pad3;
    /* 144 */
};
static_assert(sizeof(HeatmapDrawableUBO) == 9 * 16);

/// Evaluated properties that do not depend on the tile
struct alignas(16) HeatmapEvaluatedPropsUBO {
    /*  0 */ float weight;
    /*  4 */ float radius;
    /*  8 */ float intensity;
    /* 12 */ float padding;
    /* 16 */
};
static_assert(sizeof(HeatmapEvaluatedPropsUBO) == 16);

} // namespace shaders
} // namespace mln
