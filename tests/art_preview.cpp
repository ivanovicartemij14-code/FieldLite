// FieldLite visual QA: capture the shipping renderer with fixed review cameras.
#define main fieldlite_main
#include "../src/main.cpp"
#undef main
int main() {
    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(1600,900,"FieldLite art QA");
    if (!IsWindowReady()) return 2;
    gImportedAssets.Load();
    const Camera3D maps[] = {
        {{-40,26,-56},{6,0,9},{0,1,0},47,CAMERA_PERSPECTIVE},
        {{-55,25,-67},{2,0,4},{0,1,0},52,CAMERA_PERSPECTIVE},
        {{-38,25,-61},{5,1.3,9},{0,1,0},47,CAMERA_PERSPECTIVE}
    };
    const char* const files[]={"Granite-Divide.png","Tidal-Causeway.png","Iron-Junction.png"};
    for (int i=0;i<3;++i) {
        RoundConfig rc;
        rc.mapIndex = i;
        const GameSession scene(rc);
        BeginDrawing();
        ClearBackground(BLACK);
        DrawRectangleGradientV(0,0,1600,900,{103,153,181,255},{221,226,207,255});
        BeginMode3D(maps[i]);
        DrawArena(scene,f::SceneDetail::Standard);
        EndMode3D();
        EndDrawing();
        TakeScreenshot(files[i]);
    }
    const Camera3D detail{{3.6f,2.4f,7.8f},{0,1.04f,0},{0,1,0},42,CAMERA_PERSPECTIVE};
    BeginDrawing();
    ClearBackground({129,166,183,255});
    DrawRectangleGradientV(0,0,1600,900,{91,137,162,255},{220,215,179,255});
    BeginMode3D(detail);
    DrawPlane({0,-.05f,0},{25,25},{114,126,126,255});
    f::BotState blue,red;
    blue.position = {-1.3f,0,0};
    blue.team = f::Team::Blue;
    red.position = {1.5f,0,.03f};
    red.team = f::Team::Red;
    TroopMotion a,b;
    a.yaw=21;
    b.yaw=3;
    b.speed=3.5f;
    b.gait=1.5f;
    if (!DrawImportedSoldier(blue,0,a) || !DrawImportedSoldier(red,0,b)) return 3;
    EndMode3D();
    EndDrawing();
    TakeScreenshot("Soldier-Models.png");
    gImportedAssets.Unload();
    CloseWindow();
    return 0;
}
