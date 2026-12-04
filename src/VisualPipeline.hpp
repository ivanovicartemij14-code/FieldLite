#pragma once

// FieldLite's frame passes. World color/depth are isolated from the UI.
#include "raylib.h"
#include "rlgl.h"

#include <algorithm>
#include <cmath>

namespace fieldlite {

// A cheap, world-space contact shadow that follows its caster (not a shadow
// map). Draw after the terrain surface in BeginMode3D, before taller geometry.
inline void DrawSoftContactShadow(Vector3 center, Vector2 radius, float opacity=.36f,
                                  int segments=12) {
    if (radius.x <= 0 || radius.y <= 0 || opacity <= 0) return;
    segments=std::clamp(segments,8,24);
    const float alpha=std::clamp(opacity,0.0f,.75f);
    const float y=center.y+.023f;
    const auto vertex=[&](float x,float z,float a) {
        rlColor4ub(21,26,34,static_cast<unsigned char>(a*255.0f));
        rlVertex3f(center.x+x,y,center.z+z);
    };
    float prevX=radius.x, prevZ=0;
    rlSetTexture(0);
    rlBegin(RL_TRIANGLES);
    for (int i=1;i<=segments;++i) {
        const float angle=6.28318530718f*i/segments;
        const float x=std::cos(angle)*radius.x, z=std::sin(angle)*radius.y;
        vertex(0,0,alpha);
        vertex(x*.49f,z*.49f,alpha*.67f);
        vertex(prevX*.49f,prevZ*.49f,alpha*.67f);
        vertex(prevX*.49f,prevZ*.49f,alpha*.67f);
        vertex(x,z,0);
        vertex(prevX,prevZ,0);
        vertex(prevX*.49f,prevZ*.49f,alpha*.67f);
        vertex(x*.49f,z*.49f,alpha*.67f);
        vertex(x,z,0);
        prevX=x; prevZ=z;
    }
    rlEnd();
}

class VisualPipeline {
public:
    VisualPipeline() = default;
    VisualPipeline(const VisualPipeline&) = delete;
    VisualPipeline& operator=(const VisualPipeline&) = delete;

    void Init() {
        if (rlGetVersion() != RL_OPENGL_33 && rlGetVersion() != RL_OPENGL_43) return;
        composite_ = LoadShaderFromMemory(nullptr, postSource_);
        blur_ = LoadShaderFromMemory(nullptr, blurSource_);
        const unsigned int stock = rlGetShaderIdDefault();
        if (composite_.id == stock) composite_ = {};
        if (blur_.id == stock) blur_ = {};
        if (!composite_.id) return;
        post_.invSize = GetShaderLocation(composite_, "invSize");
        post_.depthTex = GetShaderLocation(composite_, "depthTex");
        post_.glowTex = GetShaderLocation(composite_, "glowTex");
        post_.planes = GetShaderLocation(composite_, "planes");
        post_.lens = GetShaderLocation(composite_, "lens");
        post_.fog = GetShaderLocation(composite_, "fog");
        post_.effects = GetShaderLocation(composite_, "effects");
        post_.mode = GetShaderLocation(composite_, "mode");
        if (blur_.id) {
            blurStep_ = GetShaderLocation(blur_, "stepUV");
            blurExtract_ = GetShaderLocation(blur_, "extractLight");
        }
    }

    // Fog is world-space perspective haze. Sky pixels and the HUD are not fogged.
    void SetAtmosphere(Color fog, float density, float fovY=60, bool orthographic=false) {
        fog_ = {fog.r/255.0f,fog.g/255.0f,fog.b/255.0f,
                orthographic ? 0.0f : std::clamp(density,0.0f,.02f)};
        fovY_ = std::clamp(fovY, 20.0f, 125.0f);
        perspective_ = !orthographic;
    }

    // Call before BeginDrawing(); returns true if the world is drawn to the FBO.
    bool Begin(int width, int height, int preset) {
        if (!composite_.id || preset <= 0 || width < 4 || height < 4) return false;
        width_ = width;
        height_ = height;
        const int tw=std::min(width,3840), th=std::min(height,2160);
        const bool hdr = preset >= 3;
        const bool sampled = preset >= 2 && perspective_;
        if (tw != requestedW_ || th != requestedH_ || hdr != requestedHdr_ ||
            sampled != requestedDepth_) {
            ReleaseTargets();
            requestedW_ = tw; requestedH_ = th;
            requestedHdr_ = hdr; requestedDepth_ = sampled;
            if (hdr) scene_ = MakeScene(tw,th,PIXELFORMAT_UNCOMPRESSED_R16G16B16A16,sampled);
            if (!scene_.id) scene_ = MakeScene(tw,th,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,sampled);
            if (!scene_.id && sampled) {
                scene_ = MakeScene(tw,th,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,false);
                hasDepth_ = false;
            }
            if (scene_.id && preset >= 2 && blur_.id) {
                int bw=std::max(2,tw/4), bh=std::max(2,th/4);
                bloomA_ = LoadRenderTexture(bw,bh);
                bloomB_ = LoadRenderTexture(bw,bh);
                if (bloomA_.id) SetTextureFilter(bloomA_.texture,TEXTURE_FILTER_BILINEAR);
                if (bloomB_.id) SetTextureFilter(bloomB_.texture,TEXTURE_FILTER_BILINEAR);
            }
        }
        if (!scene_.id) return false;
        active_ = true;
        BeginTextureMode(scene_);
        return true;
    }

    // Ends world drawing; prepares the glow buffers before screen drawing starts.
    void End(int preset) {
        if (!active_) return;
        EndTextureMode();
        active_ = false;
        if (preset < 2 || !bloomA_.id || !bloomB_.id) return;
        BlurPass(scene_.texture,bloomA_,{2.8f/scene_.texture.width,0.0f},true);
        BlurPass(bloomA_.texture,bloomB_,{0.0f,1.35f/bloomA_.texture.height},false);
    }

    // Draw once inside BeginDrawing(), before HUD/UI.
    void Composite(int preset) {
        if (!scene_.id || !composite_.id || preset <= 0) return;
        const Vector2 inv{1.0f/scene_.texture.width,1.0f/scene_.texture.height};
        const Vector2 planes{static_cast<float>(rlGetCullDistanceNear()),
                             static_cast<float>(rlGetCullDistanceFar())};
        const float h = std::tan(fovY_*0.00872664626f);
        const Vector2 lens{h*(static_cast<float>(width_)/height_),h};
        const bool depth = preset >= 2 && hasDepth_ && perspective_;
        const bool glow = preset >= 2 && bloomA_.id != 0 && bloomB_.id != 0;
        const Vector4 effects{depth ? (preset >= 3 ? 0.61f : 0.39f) : 0.0f,
                              glow ? (preset >= 3 ? 0.54f : 0.32f) : 0.0f,
                              depth ? fog_.w : 0.0f,
                              preset >= 3 ? 0.14f : 0.08f};
        const int mode = scene_.texture.format == PIXELFORMAT_UNCOMPRESSED_R16G16B16A16 ? 1 : 0;
        BeginShaderMode(composite_);
        SetShaderValue(composite_,post_.invSize,&inv,SHADER_UNIFORM_VEC2);
        SetShaderValue(composite_,post_.planes,&planes,SHADER_UNIFORM_VEC2);
        SetShaderValue(composite_,post_.lens,&lens,SHADER_UNIFORM_VEC2);
        SetShaderValue(composite_,post_.fog,&fog_,SHADER_UNIFORM_VEC4);
        SetShaderValue(composite_,post_.effects,&effects,SHADER_UNIFORM_VEC4);
        SetShaderValue(composite_,post_.mode,&mode,SHADER_UNIFORM_INT);
        if (depth) SetShaderValueTexture(composite_,post_.depthTex,scene_.depth);
        if (glow) SetShaderValueTexture(composite_,post_.glowTex,bloomB_.texture);
        DrawSurface(scene_.texture,width_,height_);
        EndShaderMode();
    }

    bool IsHdr() const {
        return scene_.texture.format == PIXELFORMAT_UNCOMPRESSED_R16G16B16A16;
    }
    bool HasDepth() const { return hasDepth_; }

    void Unload() {
        if (active_) { EndTextureMode(); active_=false; }
        ReleaseTargets();
        if (composite_.id) UnloadShader(composite_);
        if (blur_.id) UnloadShader(blur_);
        composite_={}; blur_={};
        requestedW_=0; requestedH_=0;
    }

private:
    struct PostLocations { int invSize{},depthTex{},glowTex{},planes{},lens{},fog{},effects{},mode{}; };
    PostLocations post_{};
    Shader composite_{},blur_{};
    RenderTexture2D scene_{},bloomA_{},bloomB_{};
    int blurStep_{},blurExtract_{},width_{},height_{},requestedW_{},requestedH_{};
    bool requestedHdr_{},requestedDepth_{},hasDepth_{},active_{},perspective_{true};
    float fovY_{60};
    Vector4 fog_{0.60f,0.70f,0.71f,0.0030f};

    RenderTexture2D MakeScene(int width,int height,int format,bool sampleDepth) {
        // Attach depth as a sampleable image on GL 3.3 desktop; raylib handles
        // attachment ownership when releasing the framebuffer.
        RenderTexture2D fb{};
        fb.id=rlLoadFramebuffer();
        if (!fb.id) return {};
        fb.texture={rlLoadTexture(nullptr,width,height,format,1),width,height,1,format};
        fb.depth={rlLoadTextureDepth(width,height,!sampleDepth),width,height,1,19};
        rlFramebufferAttach(fb.id,fb.texture.id,RL_ATTACHMENT_COLOR_CHANNEL0,RL_ATTACHMENT_TEXTURE2D,0);
        rlFramebufferAttach(fb.id,fb.depth.id,RL_ATTACHMENT_DEPTH,
                            sampleDepth ? RL_ATTACHMENT_TEXTURE2D : RL_ATTACHMENT_RENDERBUFFER,0);
        if (!fb.texture.id || !fb.depth.id || !rlFramebufferComplete(fb.id)) {
            UnloadRenderTexture(fb);
            return {};
        }
        SetTextureFilter(fb.texture,TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(fb.texture,TEXTURE_WRAP_CLAMP);
        hasDepth_=sampleDepth;
        return fb;
    }

    void ReleaseTargets() {
        if (scene_.id) UnloadRenderTexture(scene_);
        if (bloomA_.id) UnloadRenderTexture(bloomA_);
        if (bloomB_.id) UnloadRenderTexture(bloomB_);
        scene_={}; bloomA_={}; bloomB_={};
        hasDepth_=false;
    }

    static void DrawSurface(Texture2D tex,int width,int height) {
        DrawTexturePro(tex,{0,0,static_cast<float>(tex.width),-static_cast<float>(tex.height)},
                       {0,0,static_cast<float>(width),static_cast<float>(height)},
                       {0,0},0,WHITE);
    }

    void BlurPass(Texture2D source,RenderTexture2D target,Vector2 step,bool extract) {
        BeginTextureMode(target);
        ClearBackground(BLACK);
        BeginShaderMode(blur_);
        const int pick=extract ? 1 : 0;
        SetShaderValue(blur_,blurStep_,&step,SHADER_UNIFORM_VEC2);
        SetShaderValue(blur_,blurExtract_,&pick,SHADER_UNIFORM_INT);
        DrawSurface(source,target.texture.width,target.texture.height);
        EndShaderMode();
        EndTextureMode();
    }

    static constexpr const char* blurSource_=R"GLSL(#version 330
in vec2 fragTexCoord;
out vec4 finalColor;
uniform sampler2D texture0;
uniform vec2 stepUV;
uniform int extractLight;

vec3 tap(vec2 p) {
    vec3 c=texture(texture0,clamp(p,vec2(0),vec2(1))).rgb;
    if (extractLight == 0) return c;
    float l=max(max(c.r,c.g),c.b);
    return c*smoothstep(.72,1.10,l)*min(.90,max(l-.61,0.0));
}
void main() {
    vec2 uv=fragTexCoord;
    vec3 r=tap(uv)*.227027;
    r+=(tap(uv+stepUV*1.384615)+tap(uv-stepUV*1.384615))*.316216;
    r+=(tap(uv+stepUV*3.230769)+tap(uv-stepUV*3.230769))*.070270;
    finalColor=vec4(r,1.0);
}
)GLSL";

    static constexpr const char* postSource_=R"GLSL(#version 330
in vec2 fragTexCoord;
out vec4 finalColor;
uniform sampler2D texture0;
uniform sampler2D depthTex;
uniform sampler2D glowTex;
uniform vec2 invSize;
uniform vec2 planes;
uniform vec2 lens;
uniform vec4 fog;
uniform vec4 effects; // AO, glow, haze, vignette
uniform int mode;

vec3 sampleWorld(vec2 p) {
    return texture(texture0,clamp(p,vec2(0),vec2(1))).rgb;
}
float luminance(vec3 c) { return dot(c,vec3(.2126,.7152,.0722)); }

// Early-exit, edge-directed FXAA filter; pixels away from edges retain details.
vec3 antialias(vec2 uv) {
    vec3 c=sampleWorld(uv);
    float m=luminance(c);
    float n=luminance(sampleWorld(uv+vec2(-1,1)*invSize));
    float e=luminance(sampleWorld(uv+vec2(1,1)*invSize));
    float w=luminance(sampleWorld(uv+vec2(-1,-1)*invSize));
    float s=luminance(sampleWorld(uv+vec2(1,-1)*invSize));
    float lo=min(m,min(min(n,e),min(w,s)));
    float hi=max(m,max(max(n,e),max(w,s)));
    if (hi-lo < max(.038,hi*.11)) return c;
    vec2 d=vec2(-((n+e)-(w+s)),(n+w)-(e+s));
    float damp=max((n+e+w+s)*.025,.008);
    d=clamp(d/(min(abs(d.x),abs(d.y))+damp),vec2(-6),vec2(6))*invSize;
    vec3 a=.5*(sampleWorld(uv-d*.16667)+sampleWorld(uv+d*.16667));
    vec3 b=.5*a+.25*(sampleWorld(uv-d*.5)+sampleWorld(uv+d*.5));
    float l=luminance(b);
    return (l<lo || l>hi) ? a : b;
}

float eyeDepth(float d) {
    return planes.x*planes.y/max(.0001,planes.y-d*(planes.y-planes.x));
}
vec3 eyePos(vec2 p,float d) {
    return vec3((p*2.0-1.0)*lens*d,-d);
}
float getDepth(vec2 p) { return texture(depthTex,clamp(p,vec2(0),vec2(1))).r; }

float ambientVisibility(vec2 uv,float z) {
    if (z>160.0) return 1.0;
    vec3 p=eyePos(uv,z);
    // A one-sided derivative chosen on the same surface avoids false
    // occluders when a 2x2 derivative group straddles a silhouette.
    vec2 ux=vec2(invSize.x,0),uy=vec2(0,invSize.y);
    float zx0=eyeDepth(getDepth(uv-ux)),zx1=eyeDepth(getDepth(uv+ux));
    float zy0=eyeDepth(getDepth(uv-uy)),zy1=eyeDepth(getDepth(uv+uy));
    vec3 dX=abs(zx0-z)<abs(zx1-z) ? p-eyePos(uv-ux,zx0) : eyePos(uv+ux,zx1)-p;
    vec3 dY=abs(zy0-z)<abs(zy1-z) ? p-eyePos(uv-uy,zy0) : eyePos(uv+uy,zy1)-p;
    vec3 n=cross(dX,dY);
    float n2=dot(n,n);
    if (n2<1.0e-12) return 1.0;
    n*=inversesqrt(n2);
    if (dot(n,-p)<0.0) n=-n;
    const vec2 taps[8]=vec2[](vec2(1,0),vec2(.707,.707),vec2(0,1),vec2(-.707,.707),
                          vec2(-1,0),vec2(-.707,-.707),vec2(0,-1),vec2(.707,-.707));
    float radius=clamp(.65/z,3.0*invSize.y,.030);
    vec2 aniso=vec2(invSize.x/invSize.y,1);
    float occ=0.0;
    for (int i=0;i<8;i++) {
        vec2 q=uv+taps[i]*aniso*radius*((i%2==0) ? .65 : 1.0);
        float sampleZ=getDepth(q);
        if (sampleZ>.99998) continue;
        vec3 delta=eyePos(q,eyeDepth(sampleZ))-p;
        float len=length(delta);
        if (len < .002) continue;
        float toward=max(dot(n,delta)/len-.16,0.0);
        occ+=toward*(1.0-smoothstep(.25,2.1,len));
    }
    return 1.0-effects.x*clamp(occ*.48,0.0,1.0)*(1.0-smoothstep(85.0,155.0,z));
}

vec3 toneMap(vec3 color) {
    vec3 c=max(color,vec3(0));
    // Neutral shoulder retains diffuse SDR brightness, compressing highlights
    // above one when the Ultra framebuffer supports half floats.
    if (mode == 1) {
        vec3 linear=pow(c,vec3(2.2));
        vec3 shoulder=linear/(1.0+linear);
        vec3 mapped=mix(linear,shoulder,smoothstep(vec3(.4),vec3(2.0),linear)*.46);
        c=pow(max(mapped,vec3(0)),vec3(1.0/2.2));
    }
    return c;
}

void main() {
    vec2 uv=fragTexCoord;
    vec3 c=antialias(uv);
    if (effects.x>0.0 || effects.z>0.0) {
        float dd=getDepth(uv);
        if (dd<.99999) {
            float z=max(.050,eyeDepth(dd));
            if (effects.x>0.0) c*=ambientVisibility(uv,z);
            float h=1.0-exp(-max(z-7.0,0.0)*effects.z);
            c=mix(c,fog.rgb,min(.88,h));
        }
    }
    if (effects.y>0.0) c+=texture(glowTex,uv).rgb*effects.y;
    c=toneMap(c);
    float l=luminance(c);
    c=mix(vec3(l),c,1.065);
    c*=mix(vec3(.92,.98,1.07),vec3(1.045,1.007,.945),smoothstep(.20,.75,l));
    c=(c-.50)*1.055+.50;
    vec2 p=uv*2.0-1.0;
    c*=1.0-effects.w*smoothstep(.29,1.62,dot(p,p));
    finalColor=vec4(clamp(c,0.0,1.0),1.0);
}
)GLSL";
};

} // namespace fieldlite
