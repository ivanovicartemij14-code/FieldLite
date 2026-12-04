#pragma once

// Original tiled material and sky pass. No simulation or camera mutations.
#include "raylib.h"
#include "rlgl.h"
#include "Weather.hpp"
#include <cstdint>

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
            surfaces_[i] = Open(names[i],true);
            ready = ready && surfaces_[i].id != 0;
        }
        clouds_ = Open("clouds");
        LoadSkyShader();
        return ready && clouds_.id != 0;
    }

    void Unload() {
        for (Texture2D& texture : surfaces_) Close(texture);
        Close(clouds_);
        if (sky_.id != 0) UnloadShader(sky_);
        sky_={};
    }

    // Fullscreen draw, but every pixel's color is picked by a ray in world
    // coordinates, exactly like a skybox at infinity. Position is intentionally
    // ignored; the camera orientation/FOV and target aspect are not.
    void DrawSky(int w, int h, Biome type, const Camera3D& c, double seconds,
                 bool clouds = true,const WeatherFrame* weather=nullptr) const {
        if (rlGetActiveFramebuffer()!=0) {
            w=GetRenderWidth(); h=GetRenderHeight();
        }
        if (w < 1 || h < 1) return;
        const SkyColors palette=weather ? WeatherPalette(Palette(type),*weather) : Palette(type);
        const SkyView view=ComputeView(c,w,h);
        const Vector3 sun=weather ? weather->sunDirection : Vector3{-.57155f,.51138f,.64174f};
        if (!sky_.id) {
            DrawSkyFallback(w,h,palette,view,sun);
            return;
        }
        const Vector2 size{float(w),float(h)};
        const auto color=[](Color p) -> Vector4 {return {p.r/255.0f,p.g/255.0f,p.b/255.0f,p.a/255.0f};};
        const Vector4 zenith=color(palette.zenith),air=color(palette.air),horizon=color(palette.horizon),
                      below=color(palette.below),cloud=color(palette.cloud);
        const int useCloud=clouds && clouds_.id!=0 && c.projection!=CAMERA_ORTHOGRAPHIC;
        const float drift=static_cast<float>(std::fmod(seconds*.0018,1.0));
        const Vector4 weatherSky{weather ? weather->daylight : 1.0f,
                                 weather ? weather->cloudCover : .52f,
                                 weather ? weather->lightning : 0.0f,
                                 weather ? weather->rain : 0.0f};
        BeginShaderMode(sky_);
        SetShaderValue(sky_,loc_.size,&size,SHADER_UNIFORM_VEC2);
        SetShaderValue(sky_,loc_.forward,&view.forward,SHADER_UNIFORM_VEC3);
        SetShaderValue(sky_,loc_.right,&view.right,SHADER_UNIFORM_VEC3);
        SetShaderValue(sky_,loc_.up,&view.up,SHADER_UNIFORM_VEC3);
        SetShaderValue(sky_,loc_.tangent,&view.tangent,SHADER_UNIFORM_VEC2);
        SetShaderValue(sky_,loc_.zenith,&zenith,SHADER_UNIFORM_VEC4);
        SetShaderValue(sky_,loc_.air,&air,SHADER_UNIFORM_VEC4);
        SetShaderValue(sky_,loc_.horizon,&horizon,SHADER_UNIFORM_VEC4);
        SetShaderValue(sky_,loc_.below,&below,SHADER_UNIFORM_VEC4);
        SetShaderValue(sky_,loc_.cloud,&cloud,SHADER_UNIFORM_VEC4);
        SetShaderValue(sky_,loc_.useCloud,&useCloud,SHADER_UNIFORM_INT);
        SetShaderValue(sky_,loc_.drift,&drift,SHADER_UNIFORM_FLOAT);
        SetShaderValue(sky_,loc_.sun,&sun,SHADER_UNIFORM_VEC3);
        SetShaderValue(sky_,loc_.weather,&weatherSky,SHADER_UNIFORM_VEC4);
        if (useCloud) {
            DrawTexturePro(clouds_,{0,0,float(clouds_.width),float(clouds_.height)},
                           {0,0,float(w),float(h)},{},0.0f,WHITE);
        } else {
            DrawRectangle(0,0,w,h,WHITE);
        }
        EndShaderMode();
    }

    // A deterministic world-space rain volume. Only cells around the current
    // observer draw, with one render batch and a hard particle cap per preset.
    // Draw after opaque objects; depth testing hides rain behind them.
    void DrawPrecipitation(const Camera3D& camera,double seconds,
                           const WeatherFrame& weather,int preset) const {
        if (!(weather.rain>.015f) || !std::isfinite(seconds)) return;
        const int slots=std::array<int,4>{4,8,13,19}[std::clamp(preset,0,3)];
        constexpr float cell=7.6f,halfSpan=17.0f;
        const int cx=int(std::floor(camera.position.x/cell));
        const int cz=int(std::floor(camera.position.z/cell));
        const float time=static_cast<float>(std::fmod(std::max(seconds,0.0),4096.0));
        const float heightBase=camera.position.y-2.0f;
        const auto hash=[](std::uint32_t x) {
            x ^= x>>16; x *= 0x7feb352du; x ^= x>>15; x *= 0x846ca68bu; x ^= x>>16;
            return x;
        };
        const auto rnd=[&](std::uint32_t x) {return float(hash(x)&0x00ffffffu)/16777216.0f;};
        const auto frac=[](float x){return x-std::floor(x);};
        const float exposure=.42f+.58f*weather.daylight;
        rlSetTexture(0);
        rlBegin(RL_LINES);
        for (int z=cz-2;z<=cz+2;++z) for (int x=cx-2;x<=cx+2;++x) {
            const std::uint32_t id=hash(static_cast<std::uint32_t>(x)*0x9e3779b9u ^
                                        static_cast<std::uint32_t>(z)*0x85ebca6bu);
            for (int k=0;k<slots;++k) {
                const auto key=id+static_cast<std::uint32_t>(k)*0xa24baed5u;
                if (rnd(key+13)>.10f+.90f*weather.rain) continue;
                const float speed=7.6f+4.0f*rnd(key+9);
                const float dropX=(x+frac(rnd(key+2)+time*weather.wind.x/cell*.13f))*cell;
                const float dropZ=(z+frac(rnd(key+4)+time*weather.wind.y/cell*.13f))*cell;
                const float dropY=heightBase+13.0f*frac(rnd(key+7)-time*speed/13.0f);
                const float dx=dropX-camera.position.x,dz=dropZ-camera.position.z;
                const float d=std::sqrt(dx*dx+dz*dz);
                if (d>=halfSpan || d<.7f) continue;
                const float fade=(1.0f-WeatherSmooth(10.0f,halfSpan,d))*WeatherSmooth(.7f,2.4f,d);
                const float len=.24f+.34f*rnd(key+3)+weather.rain*.18f;
                const auto a=static_cast<unsigned char>(fade*(73.0f+weather.rain*46.0f)*exposure);
                rlColor4ub(171,201,222,a);
                rlVertex3f(dropX,dropY,dropZ);
                rlColor4ub(195,216,231,0);
                rlVertex3f(dropX-weather.wind.x*len/speed,dropY+len,
                                 dropZ-weather.wind.y*len/speed);
            }
        }
        rlEnd();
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

    // Texture the six faces of plain procedural geometry without adding
    // a second coplanar shell. Coordinates are local to the current matrix.
    bool DrawCladBox(Surface mat,Vector3 c,Vector3 size,Color tint,float span=3.0f) const {
        const auto i=static_cast<size_t>(mat);
        if(i>=surfaces_.size()||!surfaces_[i].id||span<.1f)return false;
        const float l=c.x-size.x*.5f,r=c.x+size.x*.5f;
        const float b=c.y-size.y*.5f,t=c.y+size.y*.5f;
        const float n=c.z-size.z*.5f,f=c.z+size.z*.5f;
        const auto face=[span,tint](Vector3 a,Vector3 d,Vector3 e,Vector3 g,Vector3 normal,float u,float v,float light){
            const auto shade=[light](unsigned char d){return static_cast<unsigned char>(d*light);};
            rlColor4ub(shade(tint.r),shade(tint.g),shade(tint.b),tint.a);
            rlNormal3f(normal.x,normal.y,normal.z);
            rlTexCoord2f(0,0);rlVertex3f(a.x,a.y,a.z);
            rlTexCoord2f(u/span,0);rlVertex3f(d.x,d.y,d.z);
            rlTexCoord2f(u/span,v/span);rlVertex3f(e.x,e.y,e.z);
            rlTexCoord2f(0,v/span);rlVertex3f(g.x,g.y,g.z);
        };
        rlSetTexture(surfaces_[i].id);rlBegin(RL_QUADS);
        face({l,b,f},{r,b,f},{r,t,f},{l,t,f},{0,0,1},size.x,size.y,.89f);
        face({r,b,n},{l,b,n},{l,t,n},{r,t,n},{0,0,-1},size.x,size.y,.78f);
        face({l,b,n},{l,b,f},{l,t,f},{l,t,n},{-1,0,0},size.z,size.y,.78f);
        face({r,b,f},{r,b,n},{r,t,n},{r,t,f},{1,0,0},size.z,size.y,.85f);
        face({l,t,n},{l,t,f},{r,t,f},{r,t,n},{0,1,0},size.z,size.x,1.f);
        face({l,b,f},{l,b,n},{r,b,n},{r,b,f},{0,-1,0},size.z,size.x,.62f);
        rlEnd();rlSetTexture(0);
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
    static SkyColors WeatherPalette(SkyColors p,const WeatherFrame& w) {
        const float storm=w.cloudCover*.68f;
        const float night=1.0f-w.daylight;
        const float sunset=w.dusk*(1.0f-storm);
        const auto grade=[&](Color color,Color dark,Color overcast,Color dusk,float twilight) {
            color=WeatherMix(color,overcast,storm);
            color=WeatherMix(color,dusk,sunset*twilight);
            color=WeatherMix(color,dark,night);
            return WeatherMix(color,{137,159,192,255},w.lightning*.66f);
        };
        p.zenith=grade(p.zenith,{5,11,26,255},{56,75,92,255},{40,52,98,255},.35f);
        p.air=grade(p.air,{10,22,44,255},{76,91,109,255},{115,89,113,255},.41f);
        p.horizon=grade(p.horizon,{29,43,65,255},{139,147,155,255},{242,148,82,255},.74f);
        p.below=grade(p.below,{16,29,44,255},{97,115,127,255},{163,112,86,255},.48f);
        const unsigned char opacity=p.cloud.a;
        p.cloud=grade(p.cloud,{80,100,132,255},{142,153,167,255},{241,171,122,255},.49f);
        p.cloud.a=opacity;
        return p;
    }
    static Color Mix(Color a,Color b,float t) {
        t=std::clamp(t,0.0f,1.0f);
        const auto channel=[=](unsigned char x,unsigned char y){return static_cast<unsigned char>(x+(y-x)*t+.5f);};
        return {channel(a.r,b.r),channel(a.g,b.g),channel(a.b,b.b),255};
    }
    struct SkyView { Vector3 forward,right,up; Vector2 tangent; };
    static Vector3 cross(Vector3 a,Vector3 b) {
        return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
    }
    static Vector3 unit(Vector3 a,Vector3 fallback) {
        const float d=a.x*a.x+a.y*a.y+a.z*a.z;
        if (!(d>.000001f)) return fallback;
        const float i=1.0f/std::sqrt(d);
        return {a.x*i,a.y*i,a.z*i};
    }
    static SkyView ComputeView(const Camera3D& c,int w,int h) {
        const Vector3 forward=unit({c.target.x-c.position.x,c.target.y-c.position.y,c.target.z-c.position.z},{0,0,1});
        const Vector3 fallback=std::fabs(forward.y)<.98f ? Vector3{0,1,0} : Vector3{0,0,-1};
        const Vector3 right=unit(cross(forward,c.up),unit(cross(forward,fallback),{-1,0,0}));
        const Vector3 up=unit(cross(right,forward),fallback);
        const float tangent=c.projection==CAMERA_ORTHOGRAPHIC ? 0:
            std::tan(std::clamp(c.fovy,1.0f,175.0f)*.00872664626f);
        return {forward,right,up,{tangent*float(w)/float(h),tangent}};
    }

    static void DrawSkyFallback(int w,int h,const SkyColors& p,const SkyView& v,Vector3 sun) {
        const auto vertex=[&](float x,float y) {
            const float dx=(2*x/w-1.0f)*v.tangent.x,dy=(1.0f-2*y/h)*v.tangent.y;
            const Vector3 ray=unit({v.forward.x+v.right.x*dx+v.up.x*dy,
                                   v.forward.y+v.right.y*dx+v.up.y*dy,
                                   v.forward.z+v.right.z*dx+v.up.z*dy},v.forward);
            const float elevation=std::asin(std::clamp(ray.y,-1.0f,1.0f));
            const float solar=sun.y>-.025f ? ray.x*sun.x+ray.y*sun.y+ray.z*sun.z : 0.0f;
            Color c=elevation<0 ? Mix(p.horizon,p.below,-elevation*1.25f)
                : elevation<.36f ? Mix(p.horizon,p.air,elevation/.36f)
                : Mix(p.air,p.zenith,(elevation-.36f)*1.20f);
            c=Mix(c,{255,224,171,255},.42f*std::pow(std::max(solar,0.0f),31));
            rlColor4ub(c.r,c.g,c.b,255);
            rlVertex2f(x,y);
        };
        // Provides a compass-fixed gradient even on the pre-shader backend.
        rlSetTexture(0);
        rlBegin(RL_TRIANGLES);
        constexpr int nx=24,ny=16;
        for (int j=0;j<ny;++j) for (int i=0;i<nx;++i) {
            const float x=w*float(i)/nx,z=w*float(i+1)/nx;
            const float y=h*float(j)/ny,t=h*float(j+1)/ny;
            vertex(x,y); vertex(x,t); vertex(z,t);
            vertex(x,y); vertex(z,t); vertex(z,y);
        }
        rlEnd();
    }

    void LoadSkyShader() {
        const auto version=rlGetVersion();
        if (version!=RL_OPENGL_33 && version!=RL_OPENGL_43) return;
        sky_=LoadShaderFromMemory(skyVertex_,skyFragment_);
        if (sky_.id==rlGetShaderIdDefault()) sky_={};
        if (!sky_.id) return;
        const auto loc=[&](const char* n){return GetShaderLocation(sky_,n);};
        loc_={loc("canvasSize"),loc("cameraForward"),loc("cameraRight"),loc("cameraUp"),loc("tangent"),
              loc("zenithColor"),loc("airColor"),loc("horizonColor"),loc("belowColor"),loc("cloudColor"),
              loc("useCloud"),loc("windTurn"),loc("sunDirection"),loc("weatherSky")};
    }

    struct SkyLoc { int size,forward,right,up,tangent,zenith,air,horizon,below,cloud,useCloud,drift,sun,weather; };
    SkyLoc loc_{};
    Shader sky_{};

    static constexpr const char* skyVertex_=R"GLSL(#version 330
in vec3 vertexPosition;
uniform mat4 mvp;
uniform vec2 canvasSize;
out vec2 screenUV;
void main() {
    screenUV=vertexPosition.xy/canvasSize;
    gl_Position=mvp*vec4(vertexPosition,1.0);
}
)GLSL";
    static constexpr const char* skyFragment_=R"GLSL(#version 330
in vec2 screenUV;
out vec4 finalColor;
uniform sampler2D texture0;
uniform vec3 cameraForward,cameraRight,cameraUp;
uniform vec2 tangent;
uniform vec4 zenithColor,airColor,horizonColor,belowColor,cloudColor;
uniform int useCloud;
uniform float windTurn;
const float TWO_PI=6.28318530718;
uniform vec3 sunDirection;
uniform vec4 weatherSky;
float starHash(vec2 c) { return fract(sin(dot(c,vec2(43.741,289.13)))*43758.5453); }
void main() {
    vec2 p=vec2(2.0*screenUV.x-1.0,1.0-2.0*screenUV.y)*tangent;
    vec3 ray=normalize(cameraForward+p.x*cameraRight+p.y*cameraUp);
    float elevation=asin(clamp(ray.y,-1.0,1.0));
    vec3 sky=mix(horizonColor.rgb,airColor.rgb,smoothstep(0.0,.38,elevation));
    sky=mix(sky,zenithColor.rgb,smoothstep(.33,1.28,elevation));
    sky=mix(sky,belowColor.rgb,smoothstep(0.0,.83,-elevation));
    float solar=max(dot(ray,sunDirection),0.0);
    float visible=smoothstep(-.033,.028,sunDirection.y);
    float skyClarity=1.0-.84*smoothstep(.53,1.0,weatherSky.y);
    float glow=(.33*pow(solar,35.0)+.17*pow(solar,155.0))*visible;
    sky=mix(sky,vec3(1,.79,.53),glow*skyClarity);
    float disk=smoothstep(.99979,.99990,solar);
    sky=mix(sky,vec3(1,.947,.795),disk*skyClarity*visible);
    if (weatherSky.x<.88) {
        float night=(1.0-smoothstep(.08,.88,weatherSky.x))*skyClarity;
        vec3 moonDirection=normalize(vec3(-sunDirection.x,-sunDirection.y,-sunDirection.z));
        float lunar=max(dot(ray,moonDirection),0.0);
        float lunarGlow=.14*pow(lunar,82.0)+.14*pow(lunar,280.0);
        sky=mix(sky,vec3(.69,.77,1.0),(lunarGlow+.91*smoothstep(.99987,.99994,lunar))*night);
        vec2 st=vec2(atan(ray.x,ray.z)/TWO_PI+.5,elevation/1.570796327)*vec2(178,81);
        vec2 cell=floor(st),f=fract(st);
        float seed=starHash(cell);
        float brightness=smoothstep(.965,.997,seed);
        float dotMask=1.0-smoothstep(.055,.175,length(f-vec2(.25+.50*starHash(cell+7.13),.24+.52*starHash(cell+2.7))));
        sky+=vec3(.57,.71,1.0)*brightness*dotMask*night*smoothstep(.16,.42,elevation);
    }
    sky=mix(sky,vec3(.73,.82,1.0),weatherSky.z*.31);
    if (useCloud!=0) {
        // Use unwrapped longitude so hardware texture derivatives do not
        // normally spike across the repeat boundary; the 180° seam uses a
        // gradient wrapped into the same local chart as the current sample.
        float longitude=atan(ray.x,ray.z)/TWO_PI+.5+windTurn;
        float height=(.92-elevation)/.885;
        vec2 uv=vec2(longitude,height);
        vec2 gx=dFdx(uv),gy=dFdy(uv);
        gx.x-=round(gx.x);
        gy.x-=round(gy.x);
        vec4 cloud=textureGrad(texture0,uv,gx,gy);
        float body=mix(smoothstep(.15,.80,cloud.a)*.65,max(cloud.a,weatherSky.y*.29),weatherSky.y);
        float mask=body*cloudColor.a*smoothstep(.035,.13,elevation)*
                   (1.0-smoothstep(.77,.92,elevation));
        vec3 lit=cloud.rgb*cloudColor.rgb+vec3(.11,.072,.037)*pow(solar,10.0);
        sky=mix(sky,lit,mask);
    }
    finalColor=vec4(clamp(sky,0.0,1.0),1.0);
}
)GLSL";

    static Texture2D Open(const char* name,bool terrain=false) {
        const std::string relative=std::string("assets/surfaces/")+name+".png";
        std::string file=std::string(GetApplicationDirectory())+relative;
        if (!FileExists(file.c_str())) file=relative;
        if (!FileExists(file.c_str())) return {};
        Texture2D texture=LoadTexture(file.c_str());
        if (texture.id!=0) {
            GenTextureMipmaps(&texture);
            SetTextureWrap(texture,TEXTURE_WRAP_REPEAT);
            SetTextureFilter(texture,texture.mipmaps>1 ? TEXTURE_FILTER_TRILINEAR : TEXTURE_FILTER_BILINEAR);
            // Preserve texture detail on shallow ground-view angles and avoid
            // narrow bands turning into a flat mip prematurely. Raylib clamps
            // the request to the driver's limit or leaves trilinear intact.
            if (terrain && texture.mipmaps>1 && (rlGetVersion()==RL_OPENGL_33 || rlGetVersion()==RL_OPENGL_43))
                SetTextureFilter(texture,TEXTURE_FILTER_ANISOTROPIC_8X);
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
