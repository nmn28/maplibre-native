# Fork Gap Audit — MapLibre Native (globe release ios-v2026.11.2-globe)

Base: `a8e58afd6753` (ios-v2026.11.2-globe / android-v2026.11.2-globe)
GL JS reference: v6.20.0 (`0a5b073`)
Date: 2026-11-27

---

## A. Mercator Projection Matrix — Custom Layer vs Fill-Extrusion

### Custom layer matrix

`CustomLayerRenderParameters::projectionMatrix` is built in
`src/mln/style/layers/custom_layer_render_parameters.cpp:20-22`:

```cpp
mat4 projMatrix;
state.getProjMatrix(projMatrix);        // nearZ = 1 (default)
projectionMatrix = projMatrix;
```

`TransformState::getProjMatrix()` (`src/mln/map/transform_state.cpp:164`) builds a
camera→clip perspective matrix using `Camera::getWorldToCamera(scale, ...)` and
`Camera::getCameraToClipPerspective(fov, aspect, nearZ, farZ)`.  The world-to-camera
matrix operates in Mercator tile coordinates where the world size is `scale` =
`512 * 2^zoom` pixels.

### Fill-extrusion matrix

`FillExtrusionLayerTweaker::execute()` (`src/mln/renderer/layers/fill_extrusion_layer_tweaker.cpp:91-93`):

```cpp
const auto projection = getProjectionData(
    tileID, parameters, translation, anchor, nearClipped, inViewportPixelUnits, drawable);
const auto& matrix = projection.fallbackMatrix;
```

`LayerTweaker::getProjectionData()` (`src/mln/renderer/layer_tweaker.cpp:74-98`) calls
`getTileMatrix()` which does:
1. `state.matrixFor(tileMatrix, tileID)` — positions the tile in world space
2. `multiplyWithProjectionMatrix(tileMatrix, ...)` — multiplies by `nearClippedProjMatrix`
   (fill-extrusion uses `nearClipped = true`) with per-layer depth offset baked in
3. `RenderTile::translateVtxMatrix()` — applies translation

The resulting `fallbackMatrix` is `tilePositionMatrix * nearClippedProjMatrix` (with depth offset).

### Mismatch analysis

| Property | Custom layer | Fill-extrusion |
|---|---|---|
| Projection matrix | `projMatrix` (nearZ=1) | `nearClippedProjMatrix` (nearZ pushed further) |
| Coordinate space | World (full Mercator) | Per-tile (tile origin at 0,0) |
| Depth offset | None | Per-layer epsilon baked in |

**MISMATCH**: Custom layers get a world-space projection matrix with nearZ=1. Fill-extrusions
get a per-tile matrix with the near-clipped projection and per-layer depth offsets. A custom
layer drawing in the same Mercator tile coordinates will NOT share the same clip-space
positions unless it manually applies `matrixFor(tileID)` and uses `nearClippedProjMatrix`.

The custom layer **also** receives `nearClippedProjectionMatrix` (line 23 of
`custom_layer_render_parameters.cpp`), so a custom layer CAN use the same near plane as
fill-extrusion if it builds its own tile matrix. But the standard `projectionMatrix` field
does NOT match.

**Impact**: For shared depth testing, the custom layer must use `nearClippedProjectionMatrix`
and build its own tile matrix. The `projectionMatrix` field is for simple 2D overlays.

---

## B. Depth Buffer During Custom Layer Pass

### Metal (iOS — the only iOS backend)

Custom layer rendering goes through `DrawableCustomLayerHostTweaker::execute()`
(`src/mln/gfx/drawable_custom_layer_host_tweaker.cpp:22-48`):

```cpp
context.resetState(paintParameters.depthModeForSublayer(0, gfx::DepthMaskType::ReadOnly),
                   paintParameters.colorModeForRenderPass());
```

`depthModeForSublayer()` (`src/mln/renderer/paint_parameters.cpp:124-134`):
- If `currentLayer < opaquePassCutoff` OR `state.isGlobeRendering()`: **depth disabled**
- Otherwise (non-globe, translucent pass): depth test `LessEqual`, mask `ReadOnly`

Custom layers always render in the **translucent pass** (`RenderPass::Translucent`, set at
`render_custom_layer.cpp:88`). So in non-globe Mercator mode, depth test IS enabled with
ReadOnly mask.

The Metal render pass is NOT cleared before the custom layer — it uses the same
`MTLRenderPassDescriptor` with the shared depth attachment. Prior opaque-pass geometry
(including fill-extrusions in the opaque pass) will have written depth values.

After the custom layer, `resetState()` on the Metal render pass restores Metal state.

**Result (Metal, Mercator)**: Custom layer gets LessEqual depth test, ReadOnly mask.
Fill-extrusion depth IS in the buffer. Custom geometry behind extrusions will be occluded.
Custom geometry CANNOT write depth (ReadOnly), so it cannot occlude later layers.

**Result (Metal, Globe)**: Depth **disabled** for custom layers. No occlusion in either
direction.

### OpenGL ES (Android)

Same `DrawableCustomLayerHostTweaker::execute()` path applies. On OpenGL:
- `depthModeForSublayer` with non-globe returns `DepthMode{LessEqual, ReadOnly, {depth, depth}}`
  where depth is a narrow range based on layer index
- OpenGL uses `glDepthRange` to separate layers

**Result (OpenGL ES, Mercator)**: Depth test on, ReadOnly, with layer-specific depth range.
Fill-extrusion depth is in the buffer.

**Result (OpenGL ES, Globe)**: Depth disabled (same code path).

### Vulkan (experimental, not audited)

The Vulkan backend exists but is experimental. Its custom layer path
(`style/layers/vulkan/custom_layer_render_parameters.cpp`) follows the same pattern.
Not audited per instructions — Android ships OpenGL ES.

### Key issues

**1. ReadOnly depth mask**: Custom layers can read depth (be occluded by extrusions)
but cannot write depth (cannot occlude extrusions behind them). To get full
bidirectional occlusion, the custom layer would need `ReadWrite` depth mask.

**2. Metal `resetState` is a NO-OP**:
`src/mln/mtl/context.cpp:254`: `void Context::resetState(gfx::DepthMode, gfx::ColorMode) {}`
On Metal, the depth mode passed by the custom layer tweaker is **silently ignored**.
The custom layer inherits whatever depth/stencil state the previous drawable left.
OpenGL ES (`src/mln/gl/context.cpp:495-505`) correctly calls `setDepthMode(depthMode)`.

This is a known issue — upstream PR #5142 "fix(metal): set cull mode, winding and
stencil reference again after a custom layer" is OPEN and addresses related Metal
state leakage.

**3. Globe disables depth entirely**: `depthModeForSublayer()` returns
`DepthMode::disabled()` when `state.isGlobeRendering()`. Custom layers on the globe
have no depth interaction with any other geometry.

---

## C. Terrain — GL JS vs Native

### GL JS terrain components (v6.20.0)

| Component | GL JS file | Lines |
|---|---|---|
| Terrain manager | `src/render/terrain.ts` | 569 |
| Sky | `src/style/sky.ts` | ~100 |
| Draw terrain (RTT drape) | `src/webgl/draw/draw_terrain.ts` | present |
| Draw sky | `src/webgl/draw/draw_sky.ts` | present |
| Terrain program | `src/webgl/program/terrain_program.ts` | present |
| Sky program | `src/webgl/program/sky_program.ts` | present |
| Camera elevation | `src/camera/mercator_camera_math.ts` | elevation handling |
| Terrain control UI | `src/ui/control/terrain_control.ts` | present |

GL JS terrain render tests: `test/integration/render/tests/terrain/` (not counted yet —
shallow clone).

### Native main branch (globe release) — no terrain

Native main has **DEM source** (`raster_dem_source`, `raster_dem_tile`), **hillshade layer**
(`render_hillshade_layer`, shaders), and **color-relief layer** but NO:
- Terrain mesh / 3D terrain elevation
- Render-to-texture drape
- Elevation in transform/camera
- `queryTerrainElevation` API
- Extrusions/symbols on terrain
- Custom layer elevation access

### Native `feature/terrain-3d` branch — comprehensive port in progress

Branch: `origin/feature/terrain-3d`
Latest merge from main: 2026-11-27 (today)
Diff from main: **55,090 insertions, 49,244 deletions across 1,551 files**

Key terrain files in the branch:

| Component | File | Lines added |
|---|---|---|
| Render terrain | `src/mln/renderer/render_terrain.cpp` | 1,896 |
| Render terrain header | `src/mln/renderer/render_terrain.hpp` | 699 |
| Terrain layer tweaker | `src/mln/renderer/layers/terrain_layer_tweaker.cpp` | 131 |
| DEM elevation provider | `src/mln/renderer/dem_elevation_provider.cpp` | 33 |
| Terrain elevation index | `src/mln/renderer/terrain_elevation_index.cpp` | 128 |
| Terrain cache policy | `include/mln/renderer/terrain_cache_policy.hpp` | 193 |
| Style terrain | `include/mln/style/terrain.hpp` | 56 |
| Terrain shaders (Metal) | `include/mln/shaders/mtl/terrain.hpp` | 146 |
| Terrain shaders (GL) | `include/mln/shaders/gl/terrain.hpp` | 105 |
| Terrain shaders (Vulkan) | `include/mln/shaders/vulkan/terrain.hpp` | 131 |
| Terrain shaders (WebGPU) | `include/mln/shaders/webgpu/terrain.hpp` | 133 |
| Terrain depth shaders | (all backends) | ~400 total |

Related PRs (all targeting feature/terrain-3d):
- PR #4190: "Terrain 3D" (DRAFT, opened 2026-03-26, still open)
- PR #5006: "darwin: set terrain at runtime with MLNStyle.terrain" (MERGED)
- PR #5013: "core: report terrain heights again for a terrain that is set again" (MERGED)
- PR #4791: "terrain: lift heatmap kernels onto the terrain" (MERGED)
- PR #5143: "fix(core): pick terrain below sea level" (OPEN)
- PR #5150: "test(core): give the real reason five pitched terrain render tests differ" (OPEN)
- PR #5151: "test(core): redraw the set-terrain render test image" (OPEN)
- PR #5142: "fix(metal): set cull mode, winding and stencil reference after custom layer" (OPEN)

**Assessment**: The terrain-3d branch is a major, active port. It has terrain mesh rendering,
DEM elevation, terrain depth, shaders for all backends, and a runtime API. It is NOT a
small prototype — it's the real terrain implementation being developed upstream. We should
base our terrain work on this branch rather than porting from GL JS independently.

---

## D. Sky / Atmosphere / Fog

### GL JS (v6.20.0)

| Feature | Files | Status |
|---|---|---|
| Sky layer | `src/style/sky.ts`, `src/webgl/draw/draw_sky.ts`, `src/webgl/program/sky_program.ts` | Full implementation |
| Fog | Fog uniforms in terrain drawing, `fogColor`/`fogRange` in terrain program | Part of terrain render |
| Atmosphere | Globe atmosphere in `globe_camera_math.ts` | Globe-specific |

### Native main (globe release)

| Feature | Status |
|---|---|
| Sky layer | **None** — no sky layer, no sky shader, no sky drawing |
| Fog | **None** — no fog uniforms, no fog in any shader |
| Atmosphere | Partial — `vertical_perspective_projection.cpp` has some atmosphere-related math for globe rendering |

### Native `feature/terrain-3d` branch

No sky or fog files appear in the terrain-3d branch diff. Sky/fog would need to be ported
separately, either from GL JS or as new work.

---

## E. Android Custom Layer API

### Current state: Native-only

The Android `CustomLayer.java` (`platform/android/MapLibreAndroid/src/main/java/org/maplibre/android/style/layers/CustomLayer.java`)
takes a `long host` parameter — a raw pointer to a C++ `mln::style::CustomLayerHost`.

The JNI bridge (`platform/android/MapLibreAndroid/src/cpp/style/layers/custom_layer.cpp`)
reinterpret_casts the long to a `CustomLayerHost*` and wraps it in a `unique_ptr`.

**There is no Kotlin/Java-level render callback.** The user must:
1. Write C++ implementing `mln::style::CustomLayerHost` (initialize/render/deinitialize)
2. Compile it as a native library
3. Pass the host pointer through JNI

### C++ entry points for a JNI bridge

The `CustomLayerHost` interface (`include/mln/style/layers/custom_layer_host.hpp`):

```cpp
class CustomLayerHost {
public:
    virtual ~CustomLayerHost() = default;
    virtual void initialize(const CustomLayerInitParameters&) = 0;
    virtual void preRender(gfx::Context&, const CustomLayerRenderParameters&) = 0;
    virtual void render(const CustomLayerRenderParameters&) = 0;
    virtual void contextLost() = 0;
    virtual void deinitialize() = 0;
};
```

For a Kotlin-facing API, a JNI bridge would need to:
1. Wrap each `CustomLayerRenderParameters` field (all the matrices, globe fields, camera)
   into a Kotlin data class
2. Create a C++ `CustomLayerHost` subclass that calls back into Java/Kotlin via JNI
3. Marshal the `render()` call with the OpenGL ES context active
4. Handle the Metal `MTLRenderCommandEncoder` and `MTLCommandBuffer` (not applicable on
   Android — OpenGL ES only)

The Vulkan custom layer has additional init parameters
(`include/mln/style/layers/vulkan/custom_layer_init_parameters.hpp`):
`VkInstance`, `VkDevice`, `VkPhysicalDevice`.

### Android platform layer changes (globe vs upstream main)

The globe branch adds to `CustomLayerRenderParameters`:
- `globe` (bool)
- `projectionTransition` (double)
- `globeProjectionMatrix` (array<double,16>)
- `globeClippingPlane` (array<double,4>)

These are in the base struct, so they flow through to Android automatically via the
existing native-only path. A Kotlin JNI bridge would need to marshal these additional fields.

---

## F. Upstream List

| Change | Scope | Upstreamable? |
|---|---|---|
| Custom layer depth mask ReadWrite option | Small — add parameter or mode | Yes — useful generically |
| Android Kotlin custom layer JNI bridge | Medium — new API surface | Yes — addresses issue #2806 |
| Terrain | Large — 55K+ lines | Already upstream (feature/terrain-3d) |
| Sky / fog | Medium — new layer type + shaders | Yes — not started anywhere |
| Custom layer elevation query | Small — terrain API exposure | Yes — depends on terrain |

---

## G. Merge Cost: Globe + Terrain-3d

### Branch distances from upstream main

| Branch | Ahead of upstream/main | Behind upstream/main |
|---|---|---|
| Our main (globe release) | 178 commits | **75 commits** |
| upstream/feature/terrain-3d | 306 commits | **0 commits** (fully up to date) |

### merge-tree result: 169 conflicted files

Computed with `git merge-tree --write-tree main upstream/feature/terrain-3d` (dry run,
no working tree changes). Same 169 conflicts in both directions.

**Conflicts by area:**

| Area | Count | Notes |
|---|---|---|
| Shader backend headers (GL/MTL/Vulkan/WebGPU) | 56 | Both branches modified projection UBOs in every shader |
| Renderer (render_orchestrator, layer tweakers, buckets) | 31 | Both changed render pipeline |
| GLSL vertex shaders | 22 | Both added projection code to vertex shaders |
| Build/config (CMakeLists, bazel, etc) | 10 | |
| Other includes | 8 | |
| Metrics/ignores | 7 | Likely trivial |
| Text/placement | 6 | Symbol placement changes |
| Style (parser, impl) | 6 | |
| Map/transform (transform_state, transform) | 6 | Core overlap |
| Tests | 4 | |
| platform/android | 4 | |
| platform/ios+darwin | 3 | |
| Backends (MTL, GL, WebGPU contexts) | 3 | |
| Plugins | 3 | |

**Analysis**: The 56 shader header conflicts and 22 GLSL conflicts are likely mechanical —
both branches added fields to the same projection UBO (globe added globe fields, terrain
added elevation fields). The 31 renderer conflicts and 6 transform conflicts are the
meaningful ones where logic from both features touches the same code paths.

**Recommendation**: Since terrain-3d is 0 commits behind upstream main while our globe main
is 75 commits behind, it may be cleaner to base on terrain-3d and merge globe in. The
conflict count is the same either way (169), but terrain-3d has the fresher mainline code.
Nick should decide which direction.

---

## H. Terrain-3d Branch Status (from TERRAIN.md + PR #4389)

PR #4389 "Continue 3d terrain work" is **MERGED** into `feature/terrain-3d`.

### What's done
- Draping: background, fill, line, raster, hillshade, color-relief into per-tile targets
  (all 4 backends: OpenGL, Metal, Vulkan, WebGPU)
- Elevated layers: symbol, circle, heatmap, fill-extrusion sample DEM in vertex shaders
- Symbol/circle/heatmap occlusion behind terrain via depth texture
- DEM decoding (Terrain-RGB, Terrarium), CPU elevation queries, terrain root-property parsing
- Mesh skirts on all backends (with on/off API)
- Fill-extrusion elevation: GL/WebGPU always worked; Vulkan fixed (binding=1 fix);
  Metal fixed (shaders sample DEM; CI pending)

### Backend parity (from TERRAIN.md audit 2026-07-29)
- **OpenGL**: Primary development platform, most tested
- **Metal**: Builds for device (bazel, `--//:renderer=metal`). Terrain renders on
  iPhone 16 Pro Max / iOS 26.6. Symbol occlusion verified on iOS simulator.
  Fill-extrusion elevation: shaders sample DEM, CI confirmation pending.
- **Vulkan**: Verified on Pixel 9 Pro. Fill-extrusion fixed.
- **WebGPU**: Builds (Dawn), untested at runtime.

### What remains (from TERRAIN.md)
1. **Mesh skirt render tests** — baselines don't cover it yet
2. **Drape target size** — sizing/resolution of per-tile render targets
3. **Camera-terrain anchoring** — `_elevateCameraIfInsideTerrain` from GL JS
4. **Zoom-0 exaggeration bug** — lowering exaggeration blanks the map
5. **Gesture freezing** — reported in #4190 when adjusting exaggeration
6. **Skirt render tests** — `terrain/skirts-auto` and `terrain/skirts-none` don't
   currently render terrain in their baselines

### NOT covered (our work)
- Custom layer elevation access (`queryTerrainElevation` in custom layer params)
- Sky / fog / atmosphere
- Globe + terrain together

---

## I. Recommendations (Updated)

1. **Build on `feature/terrain-3d`**, not port from GL JS. The branch is comprehensive,
   actively maintained, and has the upstream community behind it. 169 files conflict with
   our globe release; most are mechanical shader/UBO conflicts. The merge is real work but
   far less than porting terrain independently.

2. **Choose merge direction**: terrain-3d is 0 behind upstream main, our globe is 75 behind.
   Basing on terrain-3d and merging globe in gives a fresher mainline. Nick to decide.

3. **Matrix test before patching**: Custom layer `projectionMatrix` vs fill-extrusion
   per-tile matrix may not be a bug — it may be the same world matrix expressed differently.
   Write a numeric unit test at 3 zooms / 2 pitches before deciding on a patch.

4. **Custom layer depth**: Confirm ReadOnly depth mode on Metal and OpenGL ES, and that
   extrusion depth is in the buffer. If bidirectional occlusion is needed, add a ReadWrite
   option.

5. **Android JNI bridge**: Write a C++ CustomLayerHost that calls back to Kotlin. Marshal
   all parameters including globe fields.

6. **Sky/fog**: Port from GL JS. No existing work in Native or terrain-3d.

7. **Custom layer elevation**: After merging terrain-3d, expose `queryTerrainElevation` to
   custom layer parameters on both platforms.

8. **iOS Metal terrain parity**: Terrain-3d has been tested mostly on Android/OpenGL. Metal
   "renders" per one tester on iOS 26.6, but symbol occlusion is unverified on device, and
   fill-extrusion CI is pending. Our fork should exercise the Metal terrain path thoroughly.
