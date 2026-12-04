# FieldLite 0.13.0 — Crosswind

Crosswind builds on Meridian and keeps the existing 37 arcade loadouts
and movement mechanics. No new external art was imported.

## Expanded battlefields

| Map | Old bounds | New bounds | New sectors |
|---|---:|---:|---|
| Granite Divide | 100 × 100 | 152 × 152 | West Quarry, East Service Yard |
| Tidal Causeway | 116 × 116 | 174 × 174 | West Dry Dock, East Container Berth |
| Iron Junction | 108 × 108 | 164 × 164 | West Freight Terminal, East Sorting Yard |

Measurements are game units, not geographic distances. All three now have
seven capture points, with cover and routes in the new sectors. Match
briefing, deployment, compass markers and scoreboard accept the expanded
map layouts. Quays and railway graphics extend to the new perimeter.

## Infantry behavior and collision

- Local AI favors targets it can see, has a short acquisition delay, and
  tries to route around obstacles rather than pursue straight through them.
- Teams assign infantry to up to three objective groups; commanded squad
  members use distinct reachable positions when there is room.
- Alive infantry have body collision (player vs. bots and bots vs. bots).
  Corpses, seated player control and airborne clearance don't behave
  like normal foot traffic. This is not a new physics system for every
  vehicle or decorative prop.

## Rendering and interface

- The sky reconstructs a world ray for each pixel from the camera basis.
  Clouds and sun appear in the expected direction as the camera rotates.
  Reflections use the reflected camera and the same sky logic.
- Ground material patches at crossing roads no longer overlap. The harbor
  and rail floor keep visible textures, with anisotropic filtering on
  desktop GL. Some stock asset meshes remain stylized and deliberately flat.
  Plain vehicle hulls and fallback structures receive tiled surface detail.
- First-person equipment draws into a separate layer with a depth buffer,
  so one part no longer paints over another simply due to draw order.
- The arsenal has search across profiles, list navigation by keyboard or
  scroll, attachment counts, and visible cosmetic representations of
  equipped optics, suppressor, grip and extended magazine. The combination
  for each profile is stored locally between launches. These 3D add-ons
  are stylized; they are not exact reproductions of real accessories.
- Menus slide/fade, buttons ease between states, and selected gear animates.
  Decorative motion can still be switched off under HUD & Controls.

## Verification

Native CTest covers collision, line-of-sight decisions, objective squads,
saved equipment and 84 walkable routes over the expanded maps. Windows x64
is cross-compiled; Windows device performance has not been measured.
