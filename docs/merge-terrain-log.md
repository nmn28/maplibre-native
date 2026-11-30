# Terrain-3D Merge Log

Merging `upstream/feature/terrain-3d` (commit `1e486f7d844e`) into `main` (globe base, `a2d62975efed`).

## Strategy
- **Globe vs Terrain in shaders**: Globe projection under `#ifdef PROJECTION_GLOBE`, terrain elevation + drape in the Mercator path. Known gap: elevation on the globe shader variant is deferred.
- **Generated files**: GLSL sources resolved first, then `node shaders/generate_shader_code.mjs` regenerates `include/mln/shaders/gl/*.hpp` + `include/mln/shaders/shader_source.hpp` + `src/mln/shaders/shader_source.cpp`.
- **Hand-written backend headers**: Metal (`mtl/`), Vulkan (`vulkan/`), WebGPU (`webgpu/`) resolved manually.
- **162 total conflicts** at merge start.

## Known Gaps
- **Elevation on globe variant**: During `PROJECTION_GLOBE` (globe zoom), terrain elevation is not applied. At street zoom (projectionTransition=0), the Mercator path runs and terrain works. During the transition, the Mercator fallback matrix path is used by `interpolateProjection()`, which does include elevation in `flatPosition = u_projection_fallback_matrix * vec4(posInTile, elevation, 1.0)`. So terrain should survive the transition. Need runtime confirmation.
- **Globe + terrain together**: Full elevation on the globe sphere surface is future work.

## Resolution Log

### GLSL Sources (shaders/*.glsl) — 22 files
| File | Resolution | Notes |
|------|-----------|-------|
| _prelude.vertex.glsl | both | Globe projection funcs + terrain DEM/drape funcs |
| background.vertex.glsl | | |
| background_pattern.vertex.glsl | | |
| circle.vertex.glsl | | |
| color_relief.vertex.glsl | | |
| fill.vertex.glsl | | |
| fill_extrusion_pattern.vertex.glsl | | |
| fill_outline.vertex.glsl | | |
| fill_outline_pattern.vertex.glsl | | |
| fill_outline_triangulated.vertex.glsl | | |
| fill_pattern.vertex.glsl | | |
| heatmap.vertex.glsl | | |
| hillshade.vertex.glsl | | |
| line.vertex.glsl | | |
| line_gradient.vertex.glsl | | |
| line_gradient_sdf.vertex.glsl | | |
| line_pattern.vertex.glsl | | |
| line_sdf.vertex.glsl | | |
| raster.vertex.glsl | | |
| symbol_icon.vertex.glsl | | |
| symbol_sdf.vertex.glsl | | |
| symbol_text_and_icon.vertex.glsl | | |

### Generated GL Headers (include/mln/shaders/gl/) — regenerated after GLSL resolve
Will be regenerated, not hand-merged.

### Hand-Written Backend Headers
| File | Resolution | Notes |
|------|-----------|-------|
| shaders/mtl/ (10 files) | | |
| shaders/vulkan/ (11 files) | | |
| shaders/webgpu/ (10 files) | | |
| shaders/shader_defines.hpp | | |
| shaders/shader_source.hpp | | Generated, will regenerate |
| shaders/heatmap_layer_ubo.hpp | | |

### Renderer (24 files)
| File | Resolution | Notes |
|------|-----------|-------|
| render_orchestrator.cpp | both | crossTileSymbolIndex.addLayer passes TransformState + RenderTerrain*; kept globe has3D + terrain tile budget |
| tile_pyramid.cpp | clean | No conflicts remained |
| layer_tweaker.cpp | fix | Removed stray `<<<<<<< HEAD` marker from prior session |

### Label / Symbol Pipeline (6 files — session 2026-11-29)
| File | Resolution | Notes |
|------|-----------|-------|
| cross_tile_symbol_index.cpp | both (5 blocks) | isInVewport uses TileProjector.projectAsDrawn with elevation; addBucket/addLayer take both TransformState + RenderTerrain* |
| collision_index.cpp | both (7 blocks) | Point-label: globe's pitched/rotated path + elevation. Line-label: TileProjector + elevation. Kept BOTH globe TileProjector overloads AND terrain mat4 overloads of projectAndGetPerspectiveRatio/projectPoint/getProjectedCollisionBoundaries |
| collision_index.hpp | both | Updated TileProjector overload signatures: projectAndGetPerspectiveRatio(elevation=0.0), projectPoint(getElevation=nullptr) |
| placement.cpp | both (13 blocks) | PlacementContext: translate + terrain. placeFeature uses .placed (globe struct). reprojectLineLabels: translation + elevation + maxAngle + cameraAtRest. Variable anchor: LabelPlaneProjector with elevation |
| symbol_projection.cpp | both (21 blocks) | LabelPlaneProjector: globe's TileProjector-based impl with per-call elevation. project() free fn: terrain's elevation-aware mat4 version. projectTruncatedLineSegment: LabelPlaneProjector (not template). reprojectLineLabels: full merged signature. PlacementResult enum class from header (removed local copy) |
| symbol_projection.hpp | both | Signatures for reprojectLineLabels (translation + elevation + maxAngle + cameraAtRest), placeGlyphsAlongLine (+ getElevation), placeFirstAndLastGlyph (+ getElevation) |

## Known Issues (pre-commit)
1. **Label elevation not threaded through all sites**: LabelPlaneProjector.project() pitch-with-map branch, LineProjectionCache.get(), projectTruncatedLineSegment all project at sea level. Road names on hills will float/sink. Fix: hold SymbolElevationFn in LabelPlaneProjector at construction time.
2. **Test file won't compile**: test/text/symbol_projection.test.cpp uses old 3-matrix placeGlyphsAlongLine signature.
3. **GL headers not regenerated**: Need `node shaders/generate_shader_code.mjs` after GLSL resolve.

### Build/Config
| File | Resolution | Notes |
|------|-----------|-------|
| CMakeLists.txt | | |
| bazel/core.bzl | | |

### Other
| File | Resolution | Notes |
|------|-----------|-------|
