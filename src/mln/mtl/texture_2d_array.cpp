#include <mln/mtl/texture_2d_array.hpp>

#include <mln/mtl/context.hpp>
#include <mln/mtl/render_pass.hpp>
#include <mln/util/instrumentation.hpp>

#include <Metal/MTLPixelFormat.hpp>
#include <Metal/MTLSampler.hpp>
#include <Metal/MTLTexture.hpp>

#include <new>

namespace mln {
namespace mtl {

Texture2DArray::Texture2DArray(Context& context_)
    : context(context_) {}

Texture2DArray::~Texture2DArray() {
    destroy();
}

void Texture2DArray::destroy() noexcept {
    if (!metalTexture) {
        return;
    }
    metalTexture.reset();
    context.threadSafeAccessRenderingStats([&](gfx::RenderingStats& stats) {
        stats.numActiveTextures--;
        stats.memTextures -= trackedBytes;
    });
    trackedBytes = 0;
}

void Texture2DArray::allocate(Size size_, uint32_t layers_) {
    MLN_TRACE_FUNC();

    if (metalTexture && (size_ != size || layers_ != layers)) {
        destroy();
    }
    if (metalTexture) {
        return;
    }

    size = size_;
    layers = layers_;
    if (size.width == 0 || size.height == 0 || layers == 0) {
        return;
    }

    auto desc = NS::TransferPtr(MTL::TextureDescriptor::alloc()->init());
    desc->setTextureType(MTL::TextureType2DArray);
    desc->setPixelFormat(MTL::PixelFormatRGBA8Unorm);
    desc->setWidth(size.width);
    desc->setHeight(size.height);
    desc->setArrayLength(layers);
    desc->setMipmapLevelCount(1);
    desc->setUsage(MTL::TextureUsageShaderRead);
    desc->setStorageMode(MTL::StorageModeShared);

    metalTexture = context.createMetalTexture(std::move(desc));
    if (!metalTexture) {
        throw std::bad_alloc();
    }

    if (!metalSamplerState) {
        auto samplerDesc = NS::TransferPtr(MTL::SamplerDescriptor::alloc()->init());
        samplerDesc->setMinFilter(MTL::SamplerMinMagFilterNearest);
        samplerDesc->setMagFilter(MTL::SamplerMinMagFilterNearest);
        samplerDesc->setSAddressMode(MTL::SamplerAddressModeClampToEdge);
        samplerDesc->setTAddressMode(MTL::SamplerAddressModeClampToEdge);
        metalSamplerState = context.createMetalSamplerState(std::move(samplerDesc));
        if (!metalSamplerState) {
            throw std::bad_alloc();
        }
    }

    trackedBytes = static_cast<size_t>(size.width) * static_cast<size_t>(size.height) * 4u * layers;
    context.threadSafeAccessRenderingStats([&](gfx::RenderingStats& stats) {
        stats.numCreatedTextures++;
        stats.numActiveTextures++;
        stats.memTextures += trackedBytes;
    });
}

void Texture2DArray::uploadLayer(uint32_t layer, const void* rgbaData) {
    MLN_TRACE_FUNC();
    if (!metalTexture || layer >= layers || rgbaData == nullptr) {
        return;
    }

    const MTL::Region region = MTL::Region::Make2D(0, 0, size.width, size.height);
    const NS::UInteger bytesPerRow = static_cast<NS::UInteger>(size.width) * 4u;
    metalTexture->replaceRegion(region, /*mipmapLevel=*/0, /*slice=*/layer, rgbaData, bytesPerRow, /*bytesPerImage=*/0);

    context.threadSafeAccessRenderingStats([&](gfx::RenderingStats& stats) {
        stats.numTextureUpdates++;
        stats.textureUpdateBytes += static_cast<std::size_t>(bytesPerRow) * size.height;
    });
}

void Texture2DArray::bind(RenderPass& renderPass, int32_t location) {
    if (!metalTexture) {
        return;
    }
    renderPass.setVertexTexture(metalTexture, location);
    renderPass.setVertexSamplerState(metalSamplerState, location);
    renderPass.setFragmentTexture(metalTexture, location);
    renderPass.setFragmentSamplerState(metalSamplerState, location);

    context.threadSafeAccessRenderingStats([&](gfx::RenderingStats& stats) { stats.numTextureBindings++; });
}

void Texture2DArray::unbind(RenderPass&, int32_t /*location*/) noexcept {
    if (!metalTexture) {
        return;
    }
    context.threadSafeAccessRenderingStats([&](gfx::RenderingStats& stats) { stats.numTextureBindings--; });
}

} // namespace mtl
} // namespace mln
