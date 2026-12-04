#pragma once

// Original tiled material and sky pass. No simulation or camera mutations.
#include "raylib.h"
#include "rlgl.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace flart {

enum class Biome { Granite, Tidal, Rail };
enum class Surface { Grass, Asphalt, Gravel, Concrete, Water };

class WorldAtmosphere {
public:
    bool Load() {
        static constexpr const char* names[] = {"grass", "asphalt", "gravel", "concrete", "water"};
        bool ready = true;
        for (size_t i = 0; i < surfaces_.size(); ++i) {
            surfaces_[i] = Open(names[i]);
            ready = ready && surfaces_[i].id != 0;
        }
        clouds_ = Open("clouds");
        return ready && clouds_.id != 0;
    }

    void Unload() {
        for (Texture2D& texture : surfaces_) Close(texture);
        Close(clouds_);
    }

    // Call before BeginMode3D, after the frame clear. Layers are screen-space
    // projections of a distant compass-fixed sky, not a texture on the arena.
    void DrawSky(int w, int h, Biome type, const Camera3D& c, double seconds,
                 bool clouds = true) const {
        if (w < 1 || h < 1) return;
        constexpr float pi = 3.14159265359f;
        const SkyColors palette = Palette(type);
        const Vector3 dir{c.target.x-c.position.x,c.target.y-c.position.y,c.target.z-c.position.z};
        const float span = std::sqrt(dir.x*dir.x+dir.z*dir.z);
        const float fovy = std::clamp(c.fovy,30.0f,120.0f)*pi/180.0f;
        const float lens = float(h)*.5f/std::tan(fovy*.5f);
        const float horizon = float(h)*.5f + lens*std::clamp(dir.y/std::max(span,.02f),-1.6f,1.6f);
        const auto colorAt = [&](float y) {
            const float altitude=(horizon-y)/lens;
            if (altitude < 0.0f) return Mix(palette.horizon,palette.below,-altitude*1.16f);
            if (altitude < .36f) return Mix(palette.horizon,palette.air,altitude/.36f);
            return Mix(palette.air,palette.zenith,(altitude-.36f)*1.24f);
        };
        // Enough vertical stops to keep the horizon transition smooth when
        // leaning from a first-person view into a high chase camera.
        constexpr int bands = 8;
        for (int i=0; i<bands; ++i) {
            const int a=i*h/bands, b=(i+1)*h/bands;
            DrawRectangleGradientV(0,a,w,b-a,colorAt(float(a)),colorAt(float(b)));
        }

        // Soft solar aureole, brighter over the harbour and broken by the cloud layer.
        const Vector3 sunDir{-.57f,.51f,.64f};
        if (dir.x*sunDir.x+dir.y*sunDir.y+dir.z*sunDir.z>.1f) {
            const Vector2 p=GetWorldToScreenEx({c.position.x+300*sunDir.x,
                c.position.y+300*sunDir.y,c.position.z+300*sunDir.z},c,w,h);
            const float radius=std::max(3.0f,lens*.017f);
            if (p.x > -radius*10 && p.x < w+radius*10 && p.y > -radius*10 && p.y < h+radius*10) {
                DrawCircleGradient(p,radius*(type==Biome::Tidal?7.8f:6.7f),
                    Color{252,216,153,100},Color{253,223,174,0});
                DrawCircleV(p,radius,Color{255,242,202,234});
            }
        }

        if (clouds && clouds_.id != 0) {
            const float yaw = std::atan2(dir.x,dir.z);
            const float hfov = 2.0f*std::atan(std::tan(fovy*.5f)*float(w)/float(h));
            const float portion = hfov/(2.0f*pi);
            const float slow = float(std::fmod(seconds*.0018,1.0));
            const float u = .5f+yaw/(2.0f*pi)-portion*.5f+slow;
            const float top = horizon-lens*.97f;
            const float depth = lens*.90f;
            DrawTexturePro(clouds_,{u*clouds_.width,0.0f,portion*clouds_.width,float(clouds_.height)},
                {0.0f,top,float(w),depth},{0,0},0,palette.cloud);
        }
    }

    // Call inside BeginMode3D. Metre-aligned coordinates mean adjacent planes
    // of the same surface tile cleanly. Use tint.a to texture an existing floor.
    bool DrawGround(Surface material, Vector3 center, Vector2 extent,
                    float tileMeters=9.0f, Color tint=WHITE, double seconds=0) const {
        const auto index=static_cast<size_t>(material);
        if (index>=surfaces_.size() || surfaces_[index].id==0 ||
            extent.x<=0 || extent.y<=0 || tileMeters<=.1f) return false;
        const Texture2D texture=surfaces_[index];
        const float l = center.x-extent.x*.5f, r = center.x+extent.x*.5f;
        const float n = center.z-extent.y*.5f, f = center.z+extent.y*.5f;
        const float drift = material==Surface::Water ? float(std::fmod(seconds*.027,1.0)) : 0.0f;
        const auto corner = [=](float x,float z) {
            rlTexCoord2f(x/tileMeters+drift,z/tileMeters+drift*.40f);
            rlVertex3f(x,center.y,z);
        };
        rlSetTexture(texture.id);
        rlBegin(RL_QUADS);
        rlColor4ub(tint.r,tint.g,tint.b,tint.a);
        rlNormal3f(0,1,0);
        corner(l,n);corner(l,f);corner(r,f);corner(r,n);
        rlEnd();
        rlSetTexture(0);
        return true;
    }

private:
    struct SkyColors { Color zenith,air,horizon,below,cloud; };
    static SkyColors Palette(Biome biome) {
        switch (biome) {
        case Biome::Granite: return {{49,104,144,255},{111,164,188,255},{224,220,168,255},{170,175,144,255},{255,244,218,206}};
        case Biome::Tidal: return {{49,102,148,255},{119,170,192,255},{229,208,166,255},{143,178,176,255},{250,239,217,225}};
        case Biome::Rail: return {{59,98,133,255},{123,156,176,255},{232,200,163,255},{172,163,137,255},{247,228,200,209}};
        }
        return {};
    }
    static Color Mix(Color a,Color b,float t) {
        t=std::clamp(t,0.0f,1.0f);
        const auto channel=[=](unsigned char x,unsigned char y){return static_cast<unsigned char>(x+(y-x)*t+.5f);};
        return {channel(a.r,b.r),channel(a.g,b.g),channel(a.b,b.b),255};
    }
    static Texture2D Open(const char* name) {
        const std::string relative=std::string("assets/surfaces/")+name+".png";
        std::string file=std::string(GetApplicationDirectory())+relative;
        if (!FileExists(file.c_str())) file=relative;
        if (!FileExists(file.c_str())) return {};
        Texture2D texture=LoadTexture(file.c_str());
        if (texture.id!=0) {
            GenTextureMipmaps(&texture);
            SetTextureWrap(texture,TEXTURE_WRAP_REPEAT);
            SetTextureFilter(texture,TEXTURE_FILTER_TRILINEAR);
        }
        return texture;
    }
    static void Close(Texture2D& texture) {
        if (texture.id!=0) UnloadTexture(texture);
        texture={};
    }
    std::array<Texture2D,5> surfaces_{};
    Texture2D clouds_{};
};

} // namespace flart
