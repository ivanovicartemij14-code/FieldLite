# FieldLite 0.10.1 — Sun and Water

## What works
- Directional sunlight and filtered shadow maps for nearby cover, trees, vehicles and soldiers. High uses a 1K map and lower refresh rate; Ultra uses a 2K map and fuller models for very near animated casters. Soft contact shadows and SSAO remain separate effects.
- Tidal Causeway has actual plane reflections, not a pre-rendered texture. The half-resolution (Ultra) or 36%-resolution (High) mirror pass reflects selected coastal props, vessels and sky with an above-water clip plane, wave distortion and Fresnel variation. Soldiers, vehicle units and particles are excluded from the mirror pass.
- Sun and water have separate saved settings with defaults for existing config files. Both are off on Low and Medium; shader/framebuffer failures fall back to the original unshadowed/tiled rendering.
- Added waterfront markers and mild bobbing of decorative ships and buoys. No game rules, map geometry, hitboxes, controls, or licensed model files changed.

## What is not included
No indirect global illumination, indoor lighting, reflections on other materials, motion blur, terrain geometry change or GPU instancing in this patch. These are optional visual passes, not a Windows hardware performance guarantee.

## Controlled comparison
Same fixed Tidal Causeway camera, 12 bots per team, 960 × 540, Linux software OpenGL, uncapped, after 25 warm-up frames. This is a relative render measurement, not a real-PC benchmark.

| Build and preset | Mean frame | Mean FPS | 95th percentile |
| --- | ---: | ---: | ---: |
| 0.10.0 Ultra | 14.53 ms | 68.8 | 18.17 ms |
| 0.10.1 Medium, new passes off | 11.46 ms | 87.3 | 14.76 ms |
| 0.10.1 High, both on | 19.34 ms | 51.7 | 23.42 ms |
| 0.10.1 Ultra, both on | 28.34 ms | 35.3 | 44.17 ms |

11 native test suites passed, including compatibility with the older graphics settings file. Both passes were exercised through the real OpenGL world pipeline and captured from matching cameras. Windows x64 was cross-compiled and the complete distribution was checked; no physical Windows launch.
