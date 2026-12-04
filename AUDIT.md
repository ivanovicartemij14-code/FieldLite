# FieldLite 2.0 audit

Scope: simulation, modes and vehicle rules, map navigation and collision,
world and post-process rendering, asset lifecycle, input and locomotion,
UI/UX and profile storage, audio/VFX, asset licensing and packaging.

| Subsystem | Found in Crosswind | Addressed in Vanguard | Remaining |
|---|---|---|---|
| Session/engine | Round rules, AI vehicle logic, scene and menus in one translation unit | Extracted independent `GameSession`; headless tests exercise real round setup, modes and boat movement | Rendering, input routing and menu transitions still share `main.cpp`; separate scene/pass ownership and add a real loading job |
| Traces/physics | Same click could trace infantry with spread, then separately damage a vehicle with an unspread ray; height ignored by hitboxes and squad orders | Shared nearest-hit ordering and vehicle damage events, height-aware hitboxes/sight/orders, substepped walking, terrain-aware mantle and contact braking | Simplified body volumes, no soft-body model, limited swimming/shore handling and no slope classification for wheel suspension |
| Maps/nav | Flat or decoratively textured floors; repeated cover; single broad battlefront | Three actual heightfields, enlarged routes and terrain pads, dedicated test range, multiple squad targets and rotating Hardpoint objective | No multiplayer-grade navmesh, squad/vehicle coordination still reactive heuristics, many older modular structures |
| Renderer | Far geometry, optical equipment and other passes tightly coupled; imported material textures not explicitly released | Persistent terrain meshes, texture ownership cleanup, world-direction weather, bounded effects, first-person depth layer retained and no double default MSAA | No full graphics rewrite, no PBR overhaul, shader passes still costly; investigate spatial binning and queued streaming before raising scene density |
| Models | Existing baked poses and primitive vehicle fallback; limited catalog | Six licensed vehicle models, 30 additional distinct playable weapon meshes, eight category views and rendered attachments | Existing stylized infantry/architecture remain. Shared viewmodel animation controller; no individually rigged hand animation and helicopter rotor art is static |
| UI / persistence | Previous UI moved off pixel font but still narrow mode choices and plain numbers | Redesigned launch menu, HUD hierarchy, transitions, range/mode displays, local XP/rank, saved loadout settings and reduced flashes | Mouse/keyboard-first; no controller/remapping, localized menus, cloud save, stable external profile schema or crash-safe transactional save |
| Sound & VFX | Primarily player mono shot sounds; unreliable per-tick explosion triggering | Bounded spatial voices, directional mix, map ambience, serial-numbered events and real debris for destroyed cover | No full mix bus, environmental occlusion, recorded audio, footstep/reload/vehicle sounds or physical speaker verification |
| Validation | Headless tests and manually inspected Linux builds, not a physical PC benchmark | Expanded automated coverage, native OpenGL navigation/gameplay passes, software-renderer frame timing and a verified x64 package | No hardware GPU/Windows playtest, representative long-play study, ASan/LeakSanitizer full run or 60 FPS guarantee |

Baseline `graphics/stormfront` stays at Crosswind. Vanguard is intentionally a
separate test release. Do not equate imported distinct silhouettes with new
motion-capture sets or partial cover destruction with arbitrary building collapse.
