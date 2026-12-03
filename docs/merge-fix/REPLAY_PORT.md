# REPLAY_PORT.md — Mapbox → MapLibre Replay Inventory

> Generated 2026-12-02 against endure-terrain branch `f491f49c3fc3`.
> Scope: 3D route replay only. Excludes turn-by-turn, ancient map, live stream,
> offline maps, flat map views (already MapLibre), and `MapboxTokenService`.

---

## 1. Version Delta

### iOS: `maplibre-gl-native-distribution` 6.23.0 → fork 7.1.0

| Breaking change | Changelog | Affected app files |
|---|---|---|
| Min iOS raised to 15.5 | 7.0.0 #4648 | None (app already targets 16.0) |
| `Mapbox.h` umbrella header removed → `MapLibre.h` | 7.0.0 #4731 | None — Swift uses `import MapLibre` unchanged |
| `CustomDrawableLayer` API removed | 6.31.0 #4611 | None (unused) |
| `MLNCustomStyleLayer` gains `nearClippedProjectionMatrix` | 6.28.0 #4364 | `MannequinCustomLayer.swift` — opportunity, not breakage |
| Custom Metal layer render changes (more flexible) | 6.29.0 #4446 | `MannequinCustomLayer.swift:537` — verify `renderEncoder` still exposed |
| `MLNSource.isVolatile` added | 7.1.0 #4843 | `RouteMapLibre3DReplayView.swift` — can use for terrain DEM source |
| `mbgl` namespace renamed to `mln` | 6.29.0 #4487 | C++ plugin code only — no app impact |
| `MLNBackendResource` exported from Metal dynamic framework | 7.0.0 #4731 | `MannequinCustomLayer.swift` — verify Metal interop |

**Net impact**: Zero breaking changes for the app. All are additive or internal.

### Android: `org.maplibre.gl:android-sdk` 11.5.2 → fork 13.8.0

| Breaking change | Changelog | Affected app files |
|---|---|---|
| **Min SDK 21 → 23** | 12.0.0 #3849 | `build.gradle.kts` — app already targets minSdk 24 ✅ |
| **Default renderer Vulkan** (was OpenGL ES) | 13.0.0 | `MapLibre3DRouteView.kt` — test on Vulkan; use `android-sdk-opengl` to stay on GLES if needed |
| `GeoJsonSource` sync methods replaced | 13.0.0 #4092 | `MapLibre3DRouteView.kt:231` — uses `GeoJsonSource(id, json)` constructor, not sync methods ✅ |
| Icon scaling with offsets changed | 13.1.0 #3928 | None (no icons in replay) |
| `TileSet.setBounds()` infinite recursion fix | 13.1.0 #4252 | None (no custom TileSet) |

**Net impact**: Test Vulkan renderer. If GLES custom layers are needed (e.g. `BuildingCustomLayer`), use `android-sdk-opengl` variant. No code changes required for existing MapLibre views.

---

## 2. Per-Feature Diff Table

### Legend
- **Mapbox**: Current shipping code (Mapbox SDK, to be replaced)
- **Legacy MapLibre**: Existing MapLibre code in the repo (dormant, to be revived)
- **Gap**: What must be built/changed to revive the legacy path

### iOS

| # | Feature | Mapbox current | Legacy MapLibre | Gap |
|---|---------|----------------|-----------------|-----|
| 1 | **Style / basemap** | Mapbox Streets v12 via `Style.MAPBOX_STREETS` token auth | `mapstyle-gltf.json` bundled (OpenMapTiles) | Switch to Protomaps / endure self-hosted style `assets.endure.health/tiles/styles/` — same as Android already uses |
| 2 | **Terrain DEM** | Mapbox Standard terrain (built-in) | Not present in legacy | Add `RasterDemSource` with AWS Terrarium `https://s3.amazonaws.com/elevation-tiles-prod/terrarium/{z}/{x}/{y}.png`, encoding: terrarium. Set via `MLNMapView` terrain API. Android `MapLibre3DRouteView.kt:184-195` has reference impl. |
| 3 | **Route line** | `MapboxRoute3DReplayMapView` coordinator adds line source + glow + main layers via Mapbox DSL (`LineLayer`, `lineColor`, etc.) | `addRouteLine(to:)` at `:443-470` — `MLNShapeSource` + `MLNLineStyleLayer` glow + main | ✅ Already implemented in legacy. No gap. |
| 4 | **Camera multiplexer + choreography** | `CameraSourceMultiplexer.swift` — `CADisplayLink`-driven, 3 modes (firstPerson/follow/overview), blend state machine, orbit joystick, `MapboxMaps.MapView` camera API | Not present in legacy — legacy uses simple `MLNMapCamera` per-frame ease at `:192-198` | Port `CameraSourceMultiplexer` to use `MLNMapView.setCamera(_:withDuration:animationTimingFunction:)`. Replace `MapboxMaps.CameraOptions` with `MLNMapCamera`. ~300 lines, medium effort. |
| 5 | **Gestures (orbit, joystick)** | `OrbitJoystick.swift` feeds `bearingVelocityDegPerSec` / `userPitch` into multiplexer; Mapbox gesture delegate detects user interaction | Not present in legacy | Port gesture arbitration. `MLNMapViewDelegate` has `mapViewRegionIsChanging` for detecting user drags. `OrbitJoystick` is SDK-agnostic (pure SwiftUI). Low effort. |
| 6 | **Avatar render (SceneKit)** | `MapboxAvatarCustomLayer.swift` (3053 lines) — `CustomLayerHost` protocol, renders into Mapbox's Metal pass, per-pixel depth occlusion vs buildings, Rust animation via uniffi, IK, props, skateboard, bike bones | `MannequinCustomLayer.swift` (552 lines) — `MLNCustomStyleLayer`, offscreen SCNRenderer → blit pipeline, no depth occlusion, GLTFKit2 animation only | **Largest item.** Two sub-strategies: (A) Port `MapboxAvatarCustomLayer` to `MLNCustomStyleLayer` — replace `CustomLayerHost` callbacks with `didMove(to:)` / `draw(in:with:)`. The Metal render encoder is exposed as `self.renderEncoder` on `MLNCustomStyleLayer`. Rust animation + IK + props carry over unchanged. (B) Use legacy blit approach (simpler, no occlusion). Recommend (A). High effort (~2 weeks). |
| 7 | **Buildings (procedural)** | `BuildingTileManager.swift` — MVT tiles from CloudFront Lambda, Rust FFI mesh generation, `SCNGeometry` nodes, facade shader via `SCNShaderModifier` + `Facade.metal`, dark mode, night windows | Not present in legacy (buildings were from vector tile `fill-extrusion`) | Port unchanged — `BuildingTileManager` is SDK-agnostic (SceneKit nodes under `containerNode` in `MapboxAvatarCustomLayer.scene`). Just needs the scene root wired from the new `MLNCustomStyleLayer`. Or: use MapLibre native `fill-extrusion` from vector tiles (simpler, no facade shader). |
| 8 | **Kits / props (EnvPropsLayer)** | `EnvPropsLayer.swift` — GLTFKit2 kit loading, wind shader, flattened batching, placed as SCNNode siblings under `containerNode` | Not present in legacy | Port unchanged — `EnvPropsLayer` is SDK-agnostic (SceneKit). Same wiring as buildings. |
| 9 | **Weather effects** | SwiftUI overlays (`EnhancedRainView`, `EnhancedSnowView`, `VolumetricFogView`, `VolumetricCloudsView`, `GodRaysView`, `LightningBoltView`) layered on top of map | `WeatherCustomLayer.swift` — `MLNCustomStyleLayer` with Metal shaders for volumetric fog, clouds, rain, snow, god rays directly in MapLibre's render pass | ✅ Legacy has RICHER weather than Mapbox path (scene-integrated vs overlay). Revive as-is. |
| 10 | **Lighting / night mode** | `MapboxRoute3DReplayView` does in-place recolor of Streets v12 layers + dims SCNLight in `MapboxAvatarCustomLayer`. Solar position from `SunCalculator`. | Not present in legacy | Port solar lighting uniform to `MannequinCustomLayer` / `WeatherCustomLayer`. Style recolor: apply `setPaintProperty` loop over Protomaps/OMT layers (same approach as Android `applyDarkMode`). Medium effort. |
| 11 | **Scenes prefetch** | Scenes feed from API → `Route3DReplaySheet` / `Route3DReplayWithAvatar` queries scenes and passes `sceneMode` + water manifest | Not present in legacy (legacy predates scenes) | Wire `sceneMode` / `waterManifest` / `checkpoints` through to new MapLibre entry point. UI-only plumbing. Low effort. |

### Android

| # | Feature | Mapbox current | Legacy MapLibre | Gap |
|---|---------|----------------|-----------------|-----|
| 1 | **Style / basemap** | Mapbox Streets v12 via `Style.MAPBOX_STREETS` | `EndureMapConfig.resolvedStyle()` → `assets.endure.health/tiles/styles/{light,dark}.json` | ✅ Already implemented in legacy. |
| 2 | **Terrain DEM** | Not in `MapboxRoute3DView` (uses Mapbox Standard built-in) | `RasterDemSource` with `EndureMapConfig.TERRAIN_TILE_URL` at `MapLibre3DRouteView.kt:184-195` | ✅ Already implemented in legacy — AWS Terrarium. Needs `style.setTerrain()` call or terrain JSON property (verify on 13.8.0). |
| 3 | **Route line** | `addRoutePolyline()` at `:350-409` — `GeoJsonSource` + `LineLayer` glow + main + circle markers | `MapLibre3DRouteView.kt:227-301` — `GeoJsonSource` + `LineLayer` glow + main + circle markers | ✅ Already implemented in legacy. Near-identical code. |
| 4 | **Camera choreography** | `Route3DAvatarReplayScreen.kt` — ViewModel drives `CameraOptions` per tick, 3 view modes (follow/firstPerson/overview), `easeCamera` | Not present in legacy — legacy uses one-shot `CameraPosition.Builder` | Port camera loop from `Route3DAvatarReplayScreen`. Replace `CameraOptions.Builder()` with `CameraPosition.Builder()`. Low-medium effort. |
| 5 | **Gestures** | Mapbox gestures plugin (`mapView.gestures.*`) | `map.uiSettings.setAllGesturesEnabled(gesturesEnabled)` at `:178` | ✅ Equivalent. |
| 6 | **Avatar render (Filament)** | `AvatarRouteOverlay.kt` + `Route3DAvatarReplayScreen` — Filament `SceneView` transparent overlay (separate view, no depth occlusion with map) | Not present in legacy | Port overlay approach — SDK-agnostic since it's a separate `SceneView` composable on top. Wire position/heading from camera loop. The Filament code doesn't touch Mapbox at all. Medium effort. |
| 7 | **Buildings (procedural)** | `BuildingCustomLayer.kt` (1051 lines) — Mapbox `CustomLayerHost` (OpenGL ES), `BuildingTileManager.kt` for MVT tiles, procedural mesh, facade shader | `FillExtrusionLayer` from `openmaptiles` source layer `building` at `:199-224` | Two options: (A) Port `BuildingCustomLayer` to MapLibre custom layer (verify Vulkan custom layer support — 13.4.0 #4348 added it). (B) Keep legacy `FillExtrusionLayer` (simpler, no facade shader). |
| 8 | **Kits / props** | `MapboxRoute3DView.kt:477-524` — Mapbox `ModelLayer` + `model()` DSL | Not present in legacy | MapLibre has no `ModelLayer`. Options: (A) Filament overlay (same as avatar). (B) Skip props on MapLibre path initially. |
| 9 | **Weather effects** | Not implemented on Android Mapbox path | Not implemented in legacy | Out of scope for initial port. |
| 10 | **Lighting / night mode** | `MapboxRoute3DView.kt:416-472` — `applyDarkMode()` in-place recolor of Streets v12 layers | `MapLibre3DRouteView.kt:344-449` — style URL swap (light/dark) + `FillExtrusionLayer` color update from `SolarLightingState` | ✅ Already implemented in legacy. `applyDarkMode` is Mapbox-specific; legacy uses style swap which is cleaner on MapLibre. |
| 11 | **Scenes prefetch** | `Route3DAvatarReplayScreen` queries scenes via ViewModel | Not present in legacy | Wire through ViewModel. UI plumbing only. Low effort. |

---

## 3. Terrain Source Configuration (All Platforms)

All three platforms use the same AWS Terrain Tiles (terrarium encoding):

```
URL:      https://s3.amazonaws.com/elevation-tiles-prod/terrarium/{z}/{x}/{y}.png
Encoding: terrarium  (R×256 + G + B/256 − 32768 = meters)
Format:   PNG 256×256
MaxZoom:  15
```

- **Android**: Already configured in `EndureMapConfig.TERRAIN_TILE_URL`
- **iOS**: Add `MLNRasterDEMSource` with encoding `.terrarium`
- **Web**: Already uses `addSource("terrain", { type: "raster-dem", url: ... })` in existing MapLibre path

The fork's endure-terrain branch fixes DEM tile loading to only fetch tiles the mesh actually draws from (#5165), which reduces bandwidth vs upstream.

---

## 4. Effort Summary

| Item | iOS | Android |
|------|-----|---------|
| Basemap style | Switch to self-hosted OMT/Protomaps | ✅ Done |
| Terrain DEM | Add RasterDemSource + terrain enable | ✅ Done (verify on 13.8) |
| Route line | ✅ Done | ✅ Done |
| Camera multiplexer | Port CameraSourceMultiplexer (~M) | Port camera loop (~S-M) |
| Gestures / joystick | Low effort (SDK-agnostic UI) | ✅ Done |
| Avatar render | **High** — port CustomLayerHost → MLNCustomStyleLayer (~2w) | Medium — overlay approach is SDK-agnostic |
| Procedural buildings | Medium — SceneKit code is SDK-agnostic | Medium if custom layer, Low if fill-extrusion |
| Props / kits | Low — SceneKit code is SDK-agnostic | Medium — no ModelLayer in MapLibre |
| Weather | ✅ Done (richer than Mapbox path) | N/A |
| Lighting / night mode | Medium — solar uniforms + style recolor | ✅ Done |
| Scenes prefetch | Low — UI plumbing | Low — UI plumbing |

**Critical path**: iOS avatar render (CustomLayerHost → MLNCustomStyleLayer port). Everything else is S-M effort.

---

## 5. File Reference

### iOS — Mapbox current (replace)
| File | Lines | Role |
|------|-------|------|
| `Views/Routes/Route3D/MapboxRoute3DReplayView.swift` | 1770 | Entry point, token fetch, SwiftUI wrapper |
| `Views/Routes/Route3D/MapboxAvatarCustomLayer.swift` | 3053 | CustomLayerHost: SceneKit avatar in Mapbox Metal pass |
| `Views/Routes/Route3D/CameraSourceMultiplexer.swift` | ~400 | CADisplayLink camera driver, choreography, blend |
| `Views/Routes/Route3D/ReplayLocationProvider.swift` | ~100 | Mapbox location provider adapter |
| `Views/Routes/Route3D/EnvPropsLayer.swift` | ~300 | SCNNode kit instances (SDK-agnostic) |
| `Views/Routes/Route3D/BuildingTileManager.swift` | ~400 | MVT tile → SCNGeometry mesh (SDK-agnostic) |

### iOS — Legacy MapLibre (revive)
| File | Lines | Role |
|------|-------|------|
| `Views/Routes/Route3D/RouteMapLibre3DReplayView.swift` | 598 | Entry point, GLTF plugin map view, weather overlay |
| `Views/Routes/Route3D/MannequinCustomLayer.swift` | 552 | MLNCustomStyleLayer: offscreen SCNRenderer + blit |
| `Views/Routes/Route3D/WeatherCustomLayer.swift` | ~600 | MLNCustomStyleLayer: volumetric weather Metal shaders |

### Android — Mapbox current (replace)
| File | Lines | Role |
|------|-------|------|
| `ui/screens/map/components/MapboxRoute3DView.kt` | 524 | Streets v12, route line, props ModelLayer, procedural buildings |
| `ui/screens/activity/route3d/BuildingCustomLayer.kt` | 1051 | CustomLayerHost: OpenGL ES procedural buildings |
| `ui/screens/activity/route3d/Route3DAvatarReplayScreen.kt` | 1512 | Composable screen, ViewModel, Filament overlay, camera loop |

### Android — Legacy MapLibre (revive)
| File | Lines | Role |
|------|-------|------|
| `ui/screens/map/components/MapLibre3DRouteView.kt` | 452 | OMT style, terrain DEM, buildings, route line, dark mode |

### Shared entry point
| File | Role |
|------|------|
| `Views/Routes/Route3D/Route3DReplayWithAvatar.swift` | iOS: routes to Mapbox vs MapLibre via `useMapbox` / `useMapLibre` flags |

---

## 6. Package Consumption

### iOS — SPM

The app has two SPM references to change:

1. **`maplibre-gl-native-distribution`** — direct dependency, currently `maplibre/maplibre-gl-native-distribution` from `6.23.0` (`upToNextMajorVersion`, i.e. `< 7.0.0`). Change to `nmn28/maplibre-gl-native-distribution` from `7.1.0`.

2. **`swiftui-dsl`** (MapLibreSwiftUI, MapLibreSwiftDSL, MapLibreSwiftMacros) — currently `maplibre/swiftui-dsl` branch `main`. Change URL to `nmn28/swiftui-dsl` branch `main`. The fork points its MapLibre dependency at the distribution fork.

The swiftui-dsl fork builds cleanly against the 7.1.0 xcframework (`xcodebuild -scheme MapLibreSwiftUI -destination 'generic/platform=iOS' build` — BUILD SUCCEEDED, zero errors).

Delete `Package.resolved` to force SPM re-resolution.

### Android — Local Maven

Release asset: `maplibre-android-maven-repo.zip`

Layout:
```
maven-repo/org/maplibre/gl/android-sdk-opengl/13.8.0-endure.f491f49c/
├── android-sdk-opengl-13.8.0-endure.f491f49c.aar
├── android-sdk-opengl-13.8.0-endure.f491f49c.aar.md5
├── android-sdk-opengl-13.8.0-endure.f491f49c.aar.sha1
├── android-sdk-opengl-13.8.0-endure.f491f49c.pom
├── android-sdk-opengl-13.8.0-endure.f491f49c.pom.md5
└── android-sdk-opengl-13.8.0-endure.f491f49c.pom.sha1
```

POM generated by Gradle (`generatePomFileForOpenglReleasePublication`), version patched to `13.8.0-endure.f491f49c`.

In `settings.gradle.kts`:
```kotlin
dependencyResolutionManagement {
    repositories {
        maven { url = uri("${rootProject.projectDir}/libs") }
    }
}
```

In `app/build.gradle.kts`:
```kotlin
implementation("org.maplibre.gl:android-sdk-opengl:13.8.0-endure.f491f49c")
```

Transitive dependencies (from `./gradlew :app:dependencies`):
```
org.maplibre.gl:android-sdk-opengl:13.8.0-endure.f491f49c
├── org.maplibre.gl:android-sdk-turf:6.0.1
│   └── org.maplibre.gl:android-sdk-geojson:6.0.1
├── org.maplibre.gl:android-sdk-geojson:6.0.1
└── org.maplibre.gl:maplibre-android-gestures:0.0.4  (up from 0.0.3)
```

The gestures bump `0.0.3 → 0.0.4` is the only transitive change. All other deps (okhttp, timber, kotlinx-coroutines) are runtime-scoped and version-compatible.
