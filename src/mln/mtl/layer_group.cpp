#include <mln/mtl/layer_group.hpp>

#include <mln/gfx/drawable_tweaker.hpp>
#include <mln/gfx/renderable.hpp>
#include <mln/gfx/renderer_backend.hpp>
#include <mln/gfx/upload_pass.hpp>
#include <mln/mtl/context.hpp>
#include <mln/mtl/drawable.hpp>
#include <mln/mtl/render_pass.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/shaders/mtl/shader_program.hpp>
#include <mln/util/convert.hpp>

namespace mln {
namespace mtl {

LayerGroup::LayerGroup(int32_t layerIndex_, std::size_t initialCapacity, std::string name_, bool renderToTerrain_)
    : mln::LayerGroup(layerIndex_, initialCapacity, std::move(name_), renderToTerrain_) {}

void LayerGroup::upload(gfx::UploadPass& uploadPass) {
    if (!enabled) {
        return;
    }

#if !defined(NDEBUG)
    const auto debugGroup = uploadPass.createDebugGroup(getName() + "-upload");
#endif

    visitDrawables([&](gfx::Drawable& drawable) {
        if (drawable.getEnabled()) {
            auto& drawableMTL = static_cast<mtl::Drawable&>(drawable);
            drawableMTL.upload(uploadPass);
        }
    });
}

void LayerGroup::render(RenderOrchestrator&, PaintParameters& parameters) {
    if (!enabled || !getDrawableCount() || !parameters.renderPass) {
        return;
    }

#if !defined(NDEBUG)
    const auto debugGroup = parameters.encoder->createDebugGroup(getName() + "-render");
#endif

    auto& context = static_cast<Context&>(parameters.context);
    auto& renderPass = static_cast<RenderPass&>(*parameters.renderPass);
    const auto& renderable = renderPass.getDescriptor().renderable;

    // mtl::Drawable::draw sets no depth-stencil state for 3D drawables - the layer
    // group owns it, so all its 3D drawables share one stencilModeFor3D value (see
    // TileLayerGroup::render, which has always done this). This plain layer group
    // never did its part, so 3D drawables here - the terrain surface mesh and its
    // depth pass - drew with the encoder's DEFAULT state: depth test Always, write
    // off. Draw order then decided visibility, and the terrain skirts (later in the
    // index buffer than the surface) painted over it; the render tests showed the
    // drape tiles' black border texels smeared down every curtain. GL and Vulkan
    // pick depthModeFor3D in the drawable itself, so only Metal was affected.
    bool features3d = false;
    bool stencil3d = false;
    visitDrawables([&](const gfx::Drawable& drawable) {
        if (drawable.getEnabled() && drawable.getIs3D() && drawable.hasRenderPass(parameters.pass)) {
            features3d = true;
            if (drawable.getEnableStencil()) {
                stencil3d = true;
            }
        }
    });

    // Stencil-based states can't be cached across frames: stencilModeFor3D hands out
    // a new reference value per call. The depth-only ones persist in the members.
    std::optional<MTLDepthStencilStatePtr> stateStencil;
    std::optional<MTLDepthStencilStatePtr> stateDepthStencil;
    gfx::StencilMode stencilMode3d;
    if (stencil3d) {
        stencilMode3d = parameters.stencilModeFor3D();
        renderPass.getMetalEncoder()->setStencilReferenceValue(stencilMode3d.ref);
    }
    const auto getDepthStencilState = [&](const gfx::Drawable& d, bool stencil) -> const MTLDepthStencilStatePtr& {
        // Globe distinguishes ReadOnly vs ReadWrite depth masks; terrain adds stencil.
        // Stencil states aren't cached across frames (stencilModeFor3D changes ref),
        // so they go in frame-local optionals. Depth-only states persist in members.
        const bool depth = d.getEnableDepth();
        if (!depth) {
            if (stencil) {
                if (!stateStencil) {
                    stateStencil = context.makeDepthStencilState(
                        gfx::DepthMode::disabled(), stencilMode3d, renderable);
                }
                return *stateStencil;
            }
            if (!stateNone) {
                stateNone = context.makeDepthStencilState(
                    gfx::DepthMode::disabled(), gfx::StencilMode::disabled(), renderable);
            }
            return *stateNone;
        }
        const auto maskType = d.getDepthType();
        if (maskType == gfx::DepthMaskType::ReadOnly) {
            if (stencil) {
                if (!stateDepthStencil) {
                    stateDepthStencil = context.makeDepthStencilState(
                        parameters.depthModeFor3D(gfx::DepthMaskType::ReadOnly), stencilMode3d, renderable);
                }
                return *stateDepthStencil;
            }
            if (!stateDepthReadOnly) {
                stateDepthReadOnly = context.makeDepthStencilState(
                    parameters.depthModeFor3D(gfx::DepthMaskType::ReadOnly),
                    gfx::StencilMode::disabled(), renderable);
            }
            return *stateDepthReadOnly;
        }
        // ReadWrite
        if (stencil) {
            if (!stateDepthStencil) {
                stateDepthStencil = context.makeDepthStencilState(
                    parameters.depthModeFor3D(gfx::DepthMaskType::ReadWrite), stencilMode3d, renderable);
            }
            return *stateDepthStencil;
        }
        if (!stateDepthReadWrite) {
            stateDepthReadWrite = context.makeDepthStencilState(
                parameters.depthModeFor3D(gfx::DepthMaskType::ReadWrite),
                gfx::StencilMode::disabled(), renderable);
        }
        return *stateDepthReadWrite;
    };

    bool bindUBOs = false;
    visitDrawables([&](gfx::Drawable& drawable) {
        if (!drawable.getEnabled() || !drawable.hasRenderPass(parameters.pass)) {
            return;
        }

        if (!bindUBOs) {
            uniformBuffers.bindMtl(renderPass);
            bindUBOs = true;
        }

        for (const auto& tweaker : drawable.getTweakers()) {
            tweaker->execute(drawable, parameters);
        }

        // 2D drawables set their own depth-stencil state inside draw()
        if (features3d && drawable.getIs3D()) {
            renderPass.setDepthStencilState(
                getDepthStencilState(drawable, drawable.getEnableStencil()));
        }

        drawable.draw(parameters);
    });
}

} // namespace mtl
} // namespace mln
