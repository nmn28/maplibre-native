# Endure Fork — Branch Strategy

## Production line: `endure-terrain`

Tracks upstream PR #4190 (terrain-3d) head **fa3e3ab289e9**.
No local patches — upstream already contains the iOS elevation wrapper,
Metal fill-extrusion DEM bindings, and pattern-instanced z declaration.

### Proof (2026-12-02, macOS arm64 Metal)

| Suite | Result |
|---|---|
| Unit tests (1435, with test server) | 1435 passed, 0 failed |
| Render style tests (release manifest) | 1383 passed (91.4%), 0 failed |
| iOS Bazel (`MapLibre.static`) | xcframework produced, exit 0 |
| Android `assembleOpenglRelease` | exit 0 |

Render results match upstream CI for the same SHA exactly:
1383 passed (91.4%), 23 passed-but-ignored (1.5%), 107 ignored (7.1%), 0 failed.

### iOS elevation API

Already upstream at `MLNMapView.h:612`:

```objc
- (nullable NSNumber *)terrainElevationForCoordinate:(CLLocationCoordinate2D)coordinate
    NS_SWIFT_NAME(terrainElevation(at:));
```

Returns exaggerated metres; nil when terrain is off or the DEM tile is not loaded.
Unit tests in `MLNMapViewTerrainElevationTests.mm`.

## Parked: `main` (globe + terrain merge)

The `main` branch carries a hand-merge of #4190 (terrain-3d) and #4533 (globe).
It has 18 unit test regressions from merge-resolution bugs and is not production-ready.

Globe comes to this fork when upstream combines the two PRs.
As of 2026-12-02, **#4533 does NOT contain #4190**:

```
git merge-base --is-ancestor fa3e3ab289e9 16c466f17830  # exits 1
```

Do not rebase, force-push, or reset `main`. It preserves the merge history
and the 9 FIX commits for reference.
