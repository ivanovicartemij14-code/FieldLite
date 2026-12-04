#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

#include "raylib.h"
#include "Weapons.hpp"
#include "UiTheme.hpp"

namespace fieldlite {

// Call Prepare while no other render target or 3D mode is active (normally
// before BeginDrawing). The callback draws one centered, model-local mesh:
// X lateral, Y up, long axis +Z, about 2.6 scene units nose to tail.
// Call Draw in the normal 2D GUI pass; call Unload before CloseWindow.
class ArsenalPreview {
public:
    ArsenalPreview() = default;
    ArsenalPreview(const ArsenalPreview&) = delete;
    ArsenalPreview& operator=(const ArsenalPreview&) = delete;

    template<class DrawModelFn>
    void Prepare(Rectangle box, int item, bool reducedMotion, float dt, DrawModelFn&& drawModel) {
        if (box.width < 2 || box.height < 2) { Suspend(); return; }
        constexpr Color top{13,19,25,255}, bottom{29,40,52,255};
        const int width = static_cast<int>(std::clamp(box.width, 2.0f, 960.0f));
        const int height = static_cast<int>(std::clamp(box.height, 2.0f, 660.0f));
        if (width != width_ || height != height_) {
            if (target_.id != 0) UnloadRenderTexture(target_);
            target_ = LoadRenderTexture(width,height);
            width_ = width;
            height_ = height;
            if (target_.id != 0) SetTextureFilter(target_.texture,TEXTURE_FILTER_BILINEAR);
            dirty_ = true;
        }

        if (selected_ != item) {
            selected_ = item;
            yaw_ = 73.0f;
            pitch_ = 12.0f;
            zoom_ = 4.25f;
            dirty_ = true;
        }

        const Vector2 mouse = GetMousePosition();
        const bool over = CheckCollisionPointRec(mouse,box);
        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) dragging_ = false;
        if (over && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) dragging_ = true;
        if (dragging_) {
            const Vector2 delta = GetMouseDelta();
            if (delta.x != 0 || delta.y != 0) {
                yaw_ = std::remainder(yaw_ - delta.x*0.52f, 360.0f);
                pitch_ = std::clamp(pitch_ + delta.y*0.40f,-40.0f,52.0f);
                dirty_ = true;
            }
        }
        if (over) {
            const float wheel = GetMouseWheelMove();
            if (wheel != 0 && std::isfinite(wheel)) {
                zoom_ = std::clamp(zoom_ - wheel*0.36f,2.4f,7.1f);
                dirty_ = true;
            }
            if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
                yaw_ = 73.0f;
                pitch_ = 12.0f;
                zoom_ = 4.25f;
                dirty_ = true;
            }
        }
        if (!reducedMotion && !over && !dragging_ && std::isfinite(dt) && dt > 0) {
            yaw_ = std::remainder(yaw_ + std::min(dt,0.05f)*7.0f,360.0f);
            dirty_ = true;
        }
        if (!dirty_ || target_.id == 0) return;

        constexpr float radians = 0.017453292519943295f;
        const float angle = yaw_*radians;
        const float tilt = pitch_*radians;
        const float horizontal = zoom_*std::cos(tilt);
        Camera3D camera{};
        camera.position = {horizontal*std::sin(angle), zoom_*std::sin(tilt),
                           horizontal*std::cos(angle)};
        camera.target = {0,0,0};
        camera.up = {0,1,0};
        camera.fovy = 36.0f;
        camera.projection = CAMERA_PERSPECTIVE;

        BeginTextureMode(target_);
        ClearBackground(top);
        DrawRectangleGradientV(0,0,width,height,top,bottom);
        // Screen-space reference marks make the silhouette readable without
        // overlaying the model's pixels or modifying its materials.
        constexpr Color grid{137,169,188,23};
        for (int u=width/2;u<width;u+=38) DrawLine(u,0,u,height,grid);
        for (int u=width/2-38;u>0;u-=38) DrawLine(u,0,u,height,grid);
        for (int v=height/2;v<height;v+=38) DrawLine(0,v,width,v,grid);
        for (int v=height/2-38;v>0;v-=38) DrawLine(0,v,width,v,grid);
        DrawCircleLines(width/2,height/2,std::min(width,height)*0.34f,Color{144,181,198,38});
        BeginMode3D(camera);
        drawModel();
        EndMode3D();
        EndTextureMode();
        dirty_ = false;
    }

    void Draw(Rectangle box) const {
        constexpr Color bkg=flui::Base, border=flui::Edge, label=flui::Muted;
        if (target_.id == 0) {
            flui::Rect(box,bkg);
            flui::Text("3D PREVIEW UNAVAILABLE",static_cast<int>(box.x+14),static_cast<int>(box.y+13),16,label);
        } else {
            const Rectangle source{0,0,static_cast<float>(width_),-static_cast<float>(height_)};
            DrawTexturePro(target_.texture,source,box,{0,0},0,flui::Tint(WHITE));
            flui::Text("3D PREVIEW",static_cast<int>(box.x+12),static_cast<int>(box.y+10),14,label);
            if (box.height >= 130 && box.width >= 150) {
                const char* controls = box.width >= 375
                    ? "DRAG  ROTATE    WHEEL  ZOOM    RMB  RESET" : "DRAG  ROTATE    WHEEL  ZOOM";
                flui::Text(controls,static_cast<int>(box.x+12),static_cast<int>(box.y+box.height-25),13,label);
            }
        }
        DrawRectangleLinesEx(box,1.0f,flui::Tint(border));
    }

    void Invalidate() { dirty_ = true; }

    void Suspend() { dragging_ = false; }

    void Unload() {
        if (target_.id != 0) UnloadRenderTexture(target_);
        target_ = {};
        width_ = height_ = 0;
        selected_ = -1;
        Suspend();
        dirty_ = true;
    }

private:
    RenderTexture2D target_{};
    int width_ = 0, height_ = 0, selected_ = -1;
    float yaw_ = 73.0f, pitch_ = 12.0f, zoom_ = 4.25f;
    bool dragging_ = false, dirty_ = true;
};

// Statistical values come exclusively from FieldLite's live rules, including
// any selected arcade attachments if the caller passes the effective spec.
// Bars share illustrative fixed scales; printed values are the precise stats.
inline void DrawArsenalStats(Rectangle box, const WeaponSpec& current,
                            const WeaponSpec* previous = nullptr) {
    constexpr Color base=flui::Panel, text=flui::Ink, dim=flui::Muted;
    constexpr Color line=flui::Edge, good=flui::Steel, down=flui::Red;
    if (box.width < 155 || box.height < 50) return;
    if (previous == &current) previous = nullptr;
    flui::Rect(box,base);
    DrawRectangleLinesEx(box,1,flui::Tint(line));
    const int left = static_cast<int>(box.x+12);
    const int start = static_cast<int>(box.y+9);
    flui::Text(previous ? (box.width >= 240.0f ? "ARCADE STATS  /  VS PREVIOUS" : "VS PREVIOUS")
                      : "ARCADE STATS",left,start,14,dim);
    const auto cadence = [](const WeaponSpec& s) { return s.fireInterval>0.0f ? 1.0f/s.fireInterval : 0.0f; };
    const auto shotValue = [](const WeaponSpec& s) {
        return s.damage*static_cast<float>(std::max(1,s.pellets));
    };
    struct Stat { const char* name; float value; float other; float maximum; bool lowerBetter; const char* format; };
    const std::array<Stat,4> stats{{
        {"MAX / HIT",shotValue(current),previous ? shotValue(*previous) : 0,140,false,"%.0f"},
        {"CAPACITY",static_cast<float>(current.magazine),previous ? static_cast<float>(previous->magazine) : 0,80,false,"%.0f"},
        {"PACE",cadence(current),previous ? cadence(*previous) : 0,16,false,"%.1f/s"},
        {"RECOVER",current.reloadSeconds,previous ? previous->reloadSeconds : 0,4,true,"%.1fs"},
    }};
    const bool roomy = box.width >= 300.0f;
    const int row = static_cast<int>(std::clamp((box.height-34.0f)/4,12.0f,30.0f));
    const int font = row < 17 ? 11 : 13;
    for (int i=0;i<4;++i) {
        const auto& s = stats[static_cast<std::size_t>(i)];
        const int y = start+22+i*row;
        if (y+font > box.y+box.height-3) break;
        char value[24]{};
        std::snprintf(value,sizeof(value),s.format,s.value);
        flui::Text(s.name,left,y,font,dim);
        const int right = static_cast<int>(box.x+box.width-12);
        const int valueX = right-flui::Width(value,font);
        flui::Text(value,valueX,y,font,text);
        constexpr int labelW = 92;
        const int x = left+labelW;
        int w = valueX-x-12;
        if (previous != nullptr) {
            const float delta = s.value-s.other;
            char comparison[24]{};
            std::snprintf(comparison,sizeof(comparison),std::abs(delta)>0.05f ? "%+.1f" : "=",
                          delta);
            const int cw = flui::Width(comparison,font);
            const bool better = s.lowerBetter ? delta<0 : delta>0;
            const Color tint = std::abs(delta)<=0.05f ? dim : better ? good : down;
            if (valueX-cw-12 > left+flui::Width(s.name,font)+6)
                flui::Text(comparison,valueX-cw-12,y,font,tint);
            w -= cw+12;
        }
        if (roomy && w>10) {
            const float filled = std::clamp(s.value/s.maximum,0.0f,1.0f);
            flui::Rect({float(x),float(y+font/2-1),float(w),3.f},line);
            flui::Rect({float(x),float(y+font/2-1),w*filled,3.f},good);
        }
    }
}

} // namespace fieldlite
