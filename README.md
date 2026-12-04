# FieldLite 2.0 — Vanguard Alpha 01

Vanguard is an offline sandbox built from FieldLite Crosswind. The old working
version is retained on `graphics/stormfront`. Vanguard is a playable alpha,
not a promise of feature parity with a commercial shooter.

- **Play:** Conquest (control points and tickets), Skirmish (infantry score),
  or Hardpoint (hold a rotating zone). Choose map, weather and starting time.
- **Training:** title screen → Enter range. F5 free, F6 timed targets, F7
  traversal, F8 restart, L loadout. Walk, slide or mantle through the indicated
  gates; shots register against real target positions.
- **Weapons:** 67 playable profiles, including 30 new fictional profiles with
  unique imported meshes. Search by name and use the mouse wheel or arrow keys
  in the list. Mouse-drag the 3D preview, wheel to zoom, and right click to reset.
  Attachments have visual models and arcade gameplay effects.
- **Controls:** WASD, Shift sprint, left Alt tactical sprint, Ctrl/C crouch,
  Z prone, X slide, Space jump/mantle, RMB aim, R reload, B fire mode, I inspect,
  E vehicle, Q squad order, H clear order, Tab scoreboard, Esc pause.
- **Accessibility:** HUD scale and opacity, interface scale, separate camera
  shake and decorative-motion switches, optional weather flashes (off by default).

Install: extract the Windows x64 archive and start `FieldLite.exe` next to
its `assets` directory. CMake unpacks the branch's licensed asset archives
if their source directories aren't present.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

See [VANGUARD.md](VANGUARD.md) for tested scope and [AUDIT.md](AUDIT.md) for
architecture, outstanding work and verification limits.
