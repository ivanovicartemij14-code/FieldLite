# FieldLite: Breakwater

An independent 0.1 prototype, built on a new codebase. No FieldLite
Vanguard scenarios, assets, loadouts or simulation files are used. Raylib
provides windowing and OpenGL, and Noto Sans is bundled under SIL OFL.

The package contains an offline first-person operation at the Northern Mole:
two teams, three relays, two fictional loadouts and a full deploy-to-results
loop. Hold relays to reach 100 points before the opposition or retain the
lead when the clock expires. Contested relays do not score.

## Run
Extract the Windows ZIP and run `Breakwater.exe` next to the `fonts` folder.
WASD, Shift, Ctrl/C, Space, mouse, R, 1/2, Tab and Escape. Settings persist
locally. There is no network connection or sign-in required.

## Build
```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

`Breakwater --benchmark` samples the actual render loop after a warmup.
The level, materials, sky/water shaders and audio are authored in source.
This is one finished gameplay slice, not a feature-complete replacement
for Vanguard's modes, vehicle and weapon roster.

Settings provide three render-resolution scales. These change the 3D scene
only; text and controls remain sharp at the window's native resolution.
The world uses original projected ground shadows and world-direction sky
and wave shaders. No other external game-art packs are required.
