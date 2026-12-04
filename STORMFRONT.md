# FieldLite 0.10.0 — Stormfront

## Implemented
- Four persisted presets. Medium adds screen-space edge smoothing and color grading. High adds screen-space ambient occlusion, perspective haze and quarter-resolution bloom. Ultra extends draw detail and uses FP16 rendering and tone mapping when available. Gameplay UI is composited separately.
- Textured terrain materials for grass, concrete, asphalt and gravel plus animated tiled water, camera-aware sky, moving clouds and sun glow. Medium and above use soft projected contact shadows; High and Ultra animate some trees. Building interiors and the simulation terrain height are unchanged.
- Quaternius character art in two palettes plus 42 new baked GLB poses: walk, fire, cosmetic reload and death. Existing idle and run poses remain. First-person reload motion uses the existing reload timer.
- Bounded visual particle and surface-mark pools: muzzle flash, tinted impact particles, traces, smoke, embers and vehicle dust. The HUD has a readable reticle, vital and ammo displays, and a reload progress indicator.
- View-frustum culling for major props, vehicles, and troops; distance LOD for troops; bounded effects and quarter-resolution bloom. No simulation source was modified.
- Existing CC0 models from Kenney and Quaternius, with attributions. Six original generated PNG files for the terrain/sky pipeline.

## Not included in this release
Indirect global illumination, shadow maps for directional cast shadows, interior light baking, geometry-level terrain changes, screen-space reflections, motion blur, GPU instancing and replacement of all existing first-person/vehicle models. Contact shadows and SSAO do not replace those features. This is not a hardware performance certification.

## Performance
Identical fixed Tidal Causeway view, 12 bots per team, 960 × 540, Linux software OpenGL, vsync and frame cap disabled for the benchmark, 150 measured frames after warm-up. These numbers characterize this controlled render test, not a physical gaming PC.

| Version and preset | Mean ms | Mean FPS | 95th-percentile ms |
| --- | ---: | ---: | ---: |
| 0.9.6 Standard | 15.93 | 62.8 | 18.21 |
| 0.10.0 Low | 8.49 | 117.7 | 11.86 |
| 0.10.0 Medium | 10.68 | 93.6 | 14.36 |
| 0.10.0 High | 13.84 | 72.3 | 20.31 |
| 0.10.0 Ultra | 14.65 | 68.3 | 18.82 |

Native release build; actual match entry on Granite Divide, Tidal Causeway and Iron Junction; switch and persistence check for all four graphics presets. Windows x64 was cross-compiled and checked as a complete package, not launched on physical Windows hardware.
