# FieldLite 0.13.0
Standalone low-poly game inspired by Ravenfield. Start a Quick Demo (8 seconds of practice, then up to 45 seconds in battle) or configure a full match. After the results, Rematch starts a clean round with the same initial setup. See README_RU.md for launch and build instructions. Keep the assets folder with the Windows x64 executable.
See [CROSSWIND.md](CROSSWIND.md) for the larger maps, bot updates and terrain fixes.
See [MERIDIAN.md](MERIDIAN.md) for the visual redesign and controls.

Settings → Low reduces cost of decorative world geometry without changing match rules.

Iron Junction adds a third original arena.

Match setup previews each map. Menu clicks are not passed through as shots when gameplay resumes.

0.9.5 brings a yard art pass: original GLB freight cars, warehouses, cargo, concrete barriers,
an overhead freight gantry, modeled rails and hand-colored ground. The route and hitboxes are
unchanged. Low keeps the major models and reduces rail and perimeter decoration.

0.9.6 integrates Quaternius' Toon Shooter soldier with two palettes and idle/run pose cycles,
plus 26 Kenney scenery GLBs across all three maps. Built-in battle rules, map layout and
collision volumes are unchanged. See asset credits in assets/scenery and assets/troops.

## 0.10.0 — Stormfront graphics

See STORMFRONT.md for the implementation and measured render budgets. All three original maps work
with four graphics presets. The default is Medium. On the GitHub branch the licensed model and
texture files are bundled in FieldLite-resources.zip; CMake unpacks this beside its build outputs.
For the ready Windows x64 distribution, expand the ZIP and run FieldLite.exe from its folder.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## 0.10.1 — Sun and Water

On High and Ultra, the optional Sun Shadows and Water Reflections settings enable
a filtered directional shadow map and a planar harbor mirror on Tidal Causeway.
See SOLSTICE.md for the performance comparison and limitations.

## 0.11.0 — Linebreak

See LINEBREAK.md for controls, new loadouts, attribution and verification. Main
menu Settings → HUD / Controls adjusts HUD visibility/scale/opacity and view motion.
The assets/viewmodels/ files are CC0 stylized game art, not exact manufacturer replicas.
