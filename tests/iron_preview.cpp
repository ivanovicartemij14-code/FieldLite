// Offscreen visual QA. Uses the same map, models and renderer as the shipping game.
#define main fieldlite_main
#include "../src/main.cpp"
#undef main

int main() {
    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(1600, 900, "FieldLite Iron Junction render QA");
    gImportedAssets.Load();
    if (gImportedAssets.items.count("boxcar-teal") == 0) return 2;
    RoundConfig config;
    config.mapIndex = 2;
    config.botCount = 8;
    const GameSession scene(config);
    const Camera3D views[] = {
        {{-40,26,-61},{5,1.3,9},{0,1,0},47,CAMERA_PERSPECTIVE},
        {{10.9f,3.8f,-39},{-7,1.9f,-17},{0,1,0},57,CAMERA_PERSPECTIVE}
    };
    const char* const files[] = {"Junction-Overview.png","Junction-Closeup.png"};
    for (size_t i=0; i<std::size(views); ++i) {
        BeginDrawing();
        ClearBackground(BLACK);
        DrawRailSky(1600,900);
        BeginMode3D(views[i]);
        DrawArena(scene,f::SceneDetail::Standard);
        EndMode3D();
        EndDrawing();
        TakeScreenshot(files[i]);
    }
    gImportedAssets.Unload();
    CloseWindow();
    return 0;
}
