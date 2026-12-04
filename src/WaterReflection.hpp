#pragma once

// Planar reflection renderer. Run the mirror pass before opening any main
// scene framebuffer: raylib render texture modes are not nested.
#include "raylib.h"
#include "rlgl.h"

#include <algorithm>
#include <cmath>

namespace flart {

class WaterReflection {
public:
    WaterReflection() = default;
    WaterReflection(const WaterReflection&) = delete;
    WaterReflection& operator=(const WaterReflection&) = delete;

    bool Begin(int frameW, int frameH, const Camera3D& real,float waterY,float renderScale=.50f) {
        if (phase_ != Phase::Idle) return false;
        valid_ = false;
        if (frameW < 2 || frameH < 2 || real.position.y <= waterY+.025f ||
            rlGetActiveFramebuffer() != 0 ||
            real.projection != CAMERA_PERSPECTIVE || !EnsureShader()) return false;
        // Quarter-pixel budget at normal screen sizes, capped at 960 x 700.
        const float scale=std::min({std::clamp(renderScale,.28f,.50f),960.0f/frameW,700.0f/frameH});
        const int rw=std::max(1,int(std::lround(float(frameW)*scale)));
        const int rh=std::max(1,int(std::lround(float(frameH)*scale)));
        if (!EnsureTarget(rw,rh)) return false;

        camera_ = real;
        camera_.position.y = 2*waterY-real.position.y;
        camera_.target.y = 2*waterY-real.target.y;
        camera_.up = {-real.up.x,real.up.y,-real.up.z};
        waterY_ = waterY;

        BeginTextureMode(target_);
        phase_ = Phase::Target;
        return true;
    }

    const Camera3D& Camera() const { return camera_; }
    int Width() const { return target_.texture.width; }
    int Height() const { return target_.texture.height; }

    bool BeginScene() {
        if (phase_ != Phase::Target) return false;
        BeginMode3D(camera_);
        ClipToWater();
        phase_ = Phase::Scene;
        return true;
    }

    void End() {
        if (phase_ == Phase::Idle) return;
        const bool finished = phase_ == Phase::Scene;
        if (finished) EndMode3D();
        EndTextureMode();
        phase_ = Phase::Idle;
        valid_ = finished;
    }

    bool Draw(Vector3 center, Vector2 extent, int frameW, int frameH,
              const Camera3D& camera, double seconds) const {
        if (phase_ != Phase::Idle || !valid_ || !target_.id || !shader_.id ||
            frameW < 2 || frameH < 2 || extent.x <= 0 || extent.y <= 0 ||
            std::fabs(center.y-waterY_) > .013f) return false;
        const float clock = float(std::fmod(seconds,4096.0));
        const float l = center.x-extent.x*.5f, r = center.x+extent.x*.5f;
        const float n = center.z-extent.y*.5f, f = center.z+extent.y*.5f;
        BeginShaderMode(shader_);
        SetShaderValueTexture(shader_,reflectionLoc_,target_.texture);
        SetShaderValue(shader_,eyeLoc_,&camera.position,SHADER_UNIFORM_VEC3);
        SetShaderValue(shader_,clockLoc_,&clock,SHADER_UNIFORM_FLOAT);
        rlBegin(RL_QUADS);
        rlColor4ub(255,255,255,255);
        rlVertex3f(l,center.y,n); rlVertex3f(l,center.y,f);
        rlVertex3f(r,center.y,f); rlVertex3f(r,center.y,n);
        rlEnd();
        // Keep the reflection sampler live until the batch has rendered.
        rlDrawRenderBatchActive();
        EndShaderMode();
        return true;
    }

    void Unload() {
        End();
        if (target_.id) UnloadRenderTexture(target_);
        if (shader_.id && shader_.id != rlGetShaderIdDefault()) UnloadShader(shader_);
        target_={};
        shader_={};
        shaderAttempted_=false;
        valid_=false;
    }

private:
    // Eric Lengyel's oblique-near-plane construction. The mirrored camera
    // stays at the physically correct point below water, but its projection
    // throws away below-water geometry, including hulls and effect sprites.
    void ClipToWater() const {
        Matrix projection=rlGetMatrixProjection();
        const Matrix view=rlGetMatrixModelview();
        const Vector4 clip{view.m4,view.m5,view.m6,camera_.position.y-waterY_-.012f};
        const auto sign=[](float v){return v>=0.f?1.f:-1.f;};
        const Vector4 corner{(sign(clip.x)+projection.m8)/projection.m0,
            (sign(clip.y)+projection.m9)/projection.m5,-1.f,
            (1.f+projection.m10)/projection.m14};
        const float dot=clip.x*corner.x+clip.y*corner.y+clip.z*corner.z+clip.w*corner.w;
        // Edge-on / entirely downward clipped views can make this near-plane
        // transform singular. Skip the adjustment for that frame; callers
        // still omit the water plane from the reflected draw list.
        if (!std::isfinite(dot) || dot <= .001f) return;
        const float k=2.f/dot;
        projection.m2=clip.x*k;
        projection.m6=clip.y*k;
        projection.m10=clip.z*k+1.f;
        projection.m14=clip.w*k;
        rlSetMatrixProjection(projection);
    }

    bool EnsureTarget(int w,int h) {
        if (target_.id && Width()==w && Height()==h) return true;
        if (target_.id) UnloadRenderTexture(target_);
        target_=LoadRenderTexture(w,h);
        if (!IsRenderTextureValid(target_)) {
            if (target_.id) UnloadRenderTexture(target_);
            target_={};
            return false;
        }
        SetTextureFilter(target_.texture,TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(target_.texture,TEXTURE_WRAP_CLAMP);
        return true;
    }

    bool EnsureShader() {
        if (shaderAttempted_) return shader_.id!=0;
        shaderAttempted_=true;
        static constexpr auto vertex=R"GLSL(#version 330
            in vec3 vertexPosition;
            uniform mat4 mvp;
            out vec3 waterPosition;
            out vec3 projectionPoint;
            void main() {
                waterPosition = vertexPosition;
                vec4 clip = mvp*vec4(vertexPosition,1.0);
                projectionPoint = vec3(clip.xy,clip.w);
                gl_Position=clip;
            }
        )GLSL";
        static constexpr auto fragment=R"GLSL(#version 330
            uniform sampler2D reflectionTex;
            uniform vec3 eyePosition;
            uniform float time;
            in vec3 waterPosition;
            in vec3 projectionPoint;
            out vec4 finalColor;
            void main() {
                vec2 viewport=projectionPoint.xy/projectionPoint.z*.5+.5;
                vec3 V=normalize(eyePosition-waterPosition);
                vec2 p=waterPosition.xz;
                float footprint=max(length(dFdx(p)),length(dFdy(p)));
                float ripple=1.0-smoothstep(.18,1.08,footprint);
                float fine=1.0-smoothstep(.10,.51,footprint);
                float a=sin(dot(p,vec2(.51,.91))+time*.68)*ripple;
                float b=sin(dot(p,vec2(-.83,1.39))-time*.81)*ripple;
                float c=sin(dot(p,vec2(1.71,.35))+time*1.10)*fine;
                float d=sin(dot(p,vec2(.26,2.95))-time*.91)*fine;
                vec3 N=normalize(vec3(a*.040+b*.029,1.0,c*.039+d*.021));
                float NoV=clamp(dot(N,V),0.0,1.0);
                float fresnel=.24+.57*pow(1.0-NoV,3.8);
                // The mirror camera keeps X right-handed but is vertically
                // flipped relative to the real camera, hence 1-viewport.y.
                vec2 reflected=vec2(viewport.x,1.0-viewport.y);
                vec2 offset=vec2(a*.0055+b*.0040,c*.006+d*.0030);
                float margin=clamp(min(min(reflected.x,1.0-reflected.x),
                                       min(reflected.y,1.0-reflected.y))*28.0,0.0,1.0);
                vec3 mirror=texture(reflectionTex,clamp(reflected+offset*margin,.001,.999)).rgb;
                vec3 deep=vec3(.16,.33,.365)+vec3(.034,.074,.070)*(a*.26+b*.22+c*.18+d*.12);
                vec3 result=mix(deep,mirror*vec3(.84,.93,.91),fresnel);
                vec3 sun=normalize(vec3(-.57,.51,.64));
                vec3 H=normalize(V+sun);
                float glitter=pow(clamp(dot(N,H),0.0,1.0),52.0)*.20;
                result+=vec3(.96,.82,.59)*glitter;
                finalColor=vec4(clamp(result,0.0,1.0),1.0);
            }
        )GLSL";
        shader_=LoadShaderFromMemory(vertex,fragment);
        if (!shader_.id || shader_.id==rlGetShaderIdDefault()) {
            shader_={};
            return false;
        }
        reflectionLoc_=GetShaderLocation(shader_,"reflectionTex");
        eyeLoc_=GetShaderLocation(shader_,"eyePosition");
        clockLoc_=GetShaderLocation(shader_,"time");
        if (reflectionLoc_<0 || eyeLoc_<0 || clockLoc_<0) {
            UnloadShader(shader_);
            shader_={};
            return false;
        }
        return true;
    }

    enum class Phase { Idle, Target, Scene };
    Phase phase_=Phase::Idle;
    bool valid_=false;
    bool shaderAttempted_=false;
    float waterY_=0;
    RenderTexture2D target_{};
    Camera3D camera_{};
    Shader shader_{};
    int reflectionLoc_=-1,eyeLoc_=-1,clockLoc_=-1;
};

} // namespace flart
