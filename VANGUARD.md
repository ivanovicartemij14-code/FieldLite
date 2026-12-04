# Vanguard — FieldLite 2.0 Alpha 01

## Implemented

- Granite Divide **176×176**, Tidal Causeway **200×200**, Iron Junction
  **190×190** game units, with sculpted terrain, outer cover routes and
  seven objectives each. Visual and physical floor are sampled from the same
  baked height data. Dedicated training map has 12 movable/reactive targets,
  a timer, scores and a six-gate movement circuit.
- Conquest, infantry-only Skirmish and Hardpoint (hold a rotating zone);
  terrain-aware bots, navigation and squad commands. The nearest eligible
  collider absorbs a direct ray before farther targets. Destructible light
  cover is removed from rendering, cover checks, movement and navigation
  when it breaks. Buildings don't collapse.
- Buffered jump, airborne carry, contact braking, terrain-checked mantle
  landing and distinct virtual weapon motion for sprint, slide and vault.
- 30 new fictional profiles (67 total), each with distinct geometry,
  in-game parameters and synthesized shot signatures. Editor includes
  named categories, search, 3D rotate/zoom, comparison, and visible attachments.
- Textured art for all six existing vehicle types; drive, fly or steer the
  harbor boat in its water lane. Vehicles and infantry rest on the terrain.
- World-oriented daylight and clouds, night, fog, rain and selectable weather.
  Positional shot/explosion playback and map ambience. Camera motion and
  lightning flashes can be separately disabled.
- New menu and HUD styling, saved loadouts, XP/rank, match totals, and range
  best records. No telemetry or online account requirement.

## Source and licenses

Weapon expansion is licensed CC0: Kenney Blaster Kit (18) and the Quaternius
Sci-Fi Modular Gun Pack (12). Exact mappings, licenses and import script are
included. Vehicle art attribution is in `assets/vehicles/ATTRIBUTION.txt`;
the set uses CC0 and CC BY 4.0 sources. Noto Sans stays under the SIL OFL.

## Verification method

Run CTest on a native build. For the native OpenGL input and visual passes,
enter all three battle modes from the main menu, test loadout attachments on a
new profile, and switch among the real training drills. The benchmark option
launches a 12-v-12 Granite match with rotating camera at 1280×720:

```sh
./build/FieldLite --benchmark 0 1 120
```

Arguments: map index (0–2), graphic preset (0–3), rendered frames after 60-frame
warmup. Windows distribution is cross-compiled. Software-renderer readings
are not Windows or hardware recommendations. See [AUDIT.md](AUDIT.md) for
specific outstanding work.
