#pragma once

#include <mln/mtl/mtl_fwd.hpp>
#include <mln/util/size.hpp>

#include <type_traits>
#include <cstdint>

#include <Foundation/NSSharedPtr.hpp>
#include <Metal/MTLSampler.hpp>
#include <Metal/MTLTexture.hpp>

namespace mln {
namespace mtl {

class Context;
class RenderPass;

/// A Metal MTL::TextureType2DArray of RGBA8 layers, all the same size. Used to pack
/// per-tile terrain DEM textures into one texture object so a single instanced draw
/// can sample a different layer per instance (texture2d_array<float>), collapsing N
/// per-tile depth draws into one.
class Texture2DArray {
public:
    explicit Texture2DArray(Context& context_);
    ~Texture2DArray();

    Texture2DArray(const Texture2DArray&) = delete;
    Texture2DArray& operator=(const Texture2DArray&) = delete;

    /// Ensure RGBA8 storage for `layers` layers of `size`. Recreates the underlying
    /// Metal texture if the requested size or layer count differs.
    void allocate(Size size, uint32_t layers);

    /// Upload one layer's RGBA8 pixels (row-major, size.width * size.height * 4 bytes).
    void uploadLayer(uint32_t layer, const void* rgbaData);

    /// Bind to vertex + fragment stages at `location`.
    void bind(RenderPass& renderPass, int32_t location);

    /// Mirror bind() for RenderingStats::numTextureBindings accounting.
    void unbind(RenderPass& renderPass, int32_t location) noexcept;

    uint32_t getLayerCount() const noexcept { return layers; }
    Size getSize() const noexcept { return size; }
    bool valid() const noexcept { return static_cast<bool>(metalTexture); }

private:
    void destroy() noexcept;

    Context& context;
    MTLTexturePtr metalTexture;
    MTLSamplerStatePtr metalSamplerState;
    Size size{0, 0};
    uint32_t layers = 0;
    size_t trackedBytes = 0;
};

} // namespace mtl
} // namespace mln
