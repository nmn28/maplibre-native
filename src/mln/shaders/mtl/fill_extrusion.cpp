#include <mln/shaders/mtl/fill_extrusion.hpp>
#include <mln/shaders/shader_defines.hpp>

namespace mln {
namespace shaders {

//
// Fill extrusion

using FillExtrusionShaderSource = ShaderSource<BuiltIn::FillExtrusionShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 6> FillExtrusionShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Short2, fillExtrusionUBOCount + 0, idFillExtrusionPosVertexAttribute},
    AttributeInfo{1, gfx::AttributeDataType::UShort2, fillExtrusionUBOCount + 0, idFillExtrusionDecimalsEdAttribute},

    // Data driven
    AttributeInfo{2, gfx::AttributeDataType::Float4, fillExtrusionUBOCount + 1, idFillExtrusionColorVertexAttribute},
    AttributeInfo{3, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 1, idFillExtrusionBaseVertexAttribute},
    AttributeInfo{4, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 1, idFillExtrusionHeightVertexAttribute},

    // Polygon centroid for the terrain elevation lookup. Interleaved in the same
    // shared vertex buffer as pos/decimals_ed, so it shares their buffer index.
    AttributeInfo{5, gfx::AttributeDataType::Short2, fillExtrusionUBOCount + 0, idFillExtrusionCentroidVertexAttribute},
};
// DEM for terrain elevation, sampled in the vertex stage (Metal binds textures to
// both stages). The index is the MSL texture/sampler slot.
const std::array<TextureInfo, 1> FillExtrusionShaderSource::textures = {
    TextureInfo{0, idFillExtrusionDEMTexture},
};

//
// Fill extrusion walls (vertex pulling by vertex_id — no static quad instancing)

using FillExtrusionInstancedShaderSource =
    ShaderSource<BuiltIn::FillExtrusionInstancedShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 4> FillExtrusionInstancedShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Short2, fillExtrusionUBOCount + 0, idFillExtrusionPosVertexAttribute},

    // Data driven (pulled from device const DataVertex* in vertexMain)
    AttributeInfo{1, gfx::AttributeDataType::Float4, fillExtrusionUBOCount + 1, idFillExtrusionColorVertexAttribute},
    AttributeInfo{2, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 1, idFillExtrusionBaseVertexAttribute},
    AttributeInfo{3, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 1, idFillExtrusionHeightVertexAttribute},
};
const std::array<TextureInfo, 1> FillExtrusionInstancedShaderSource::textures = {
    TextureInfo{0, idFillExtrusionDEMTexture},
};

//
// Fill extrusion pattern

using FillExtrusionPatternShaderSource = ShaderSource<BuiltIn::FillExtrusionPatternShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 7> FillExtrusionPatternShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Short2, fillExtrusionUBOCount + 0, idFillExtrusionPosVertexAttribute},
    AttributeInfo{1, gfx::AttributeDataType::UShort2, fillExtrusionUBOCount + 0, idFillExtrusionDecimalsEdAttribute},

    // Data driven
    AttributeInfo{2, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 1, idFillExtrusionBaseVertexAttribute},
    AttributeInfo{3, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 1, idFillExtrusionHeightVertexAttribute},
    AttributeInfo{
        4, gfx::AttributeDataType::UShort4, fillExtrusionUBOCount + 1, idFillExtrusionPatternFromVertexAttribute},
    AttributeInfo{
        5, gfx::AttributeDataType::UShort4, fillExtrusionUBOCount + 1, idFillExtrusionPatternToVertexAttribute},

    // Polygon centroid for the terrain elevation lookup, interleaved in the same shared vertex
    // buffer as pos/decimals_ed, so it shares their buffer index.
    AttributeInfo{6, gfx::AttributeDataType::Short2, fillExtrusionUBOCount + 0, idFillExtrusionCentroidVertexAttribute},
};
// The image is sampled in the fragment stage, the DEM in the vertex stage; Metal binds both
// textures to both stages, so they need different slots.
const std::array<TextureInfo, 2> FillExtrusionPatternShaderSource::textures = {
    TextureInfo{0, idFillExtrusionImageTexture},
    TextureInfo{1, idFillExtrusionDEMTexture},
};

//
// Fill extrusion pattern walls (vertex pulling by vertex_id — no static quad instancing)

using FillExtrusionPatternInstancedShaderSource =
    ShaderSource<BuiltIn::FillExtrusionPatternInstancedShader, gfx::Backend::Type::Metal>;

const std::array<AttributeInfo, 5> FillExtrusionPatternInstancedShaderSource::attributes = {
    AttributeInfo{0, gfx::AttributeDataType::Short2, fillExtrusionUBOCount + 0, idFillExtrusionPosVertexAttribute},

    // Data driven (pulled from device const DataVertex* in vertexMain)
    AttributeInfo{1, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 1, idFillExtrusionBaseVertexAttribute},
    AttributeInfo{2, gfx::AttributeDataType::Float2, fillExtrusionUBOCount + 1, idFillExtrusionHeightVertexAttribute},
    AttributeInfo{
        3, gfx::AttributeDataType::UShort4, fillExtrusionUBOCount + 1, idFillExtrusionPatternFromVertexAttribute},
    AttributeInfo{
        4, gfx::AttributeDataType::UShort4, fillExtrusionUBOCount + 1, idFillExtrusionPatternToVertexAttribute},
};
const std::array<TextureInfo, 2> FillExtrusionPatternInstancedShaderSource::textures = {
    TextureInfo{0, idFillExtrusionImageTexture},
    TextureInfo{1, idFillExtrusionDEMTexture},
};

} // namespace shaders
} // namespace mln
