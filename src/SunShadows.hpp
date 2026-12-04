#pragma once

// FieldLite directional light: render opaque casters once into an orthographic
// depth map, then sample that map in the normal world pass. OpenGL desktop only.
#include "raylib.h"
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include "raymath.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#include "rlgl.h"

#include <algorithm>
#include <cmath>

namespace fieldlite {

class SunShadows {
public:
    SunShadows() = default;
    SunShadows(const SunShadows&) = delete;
    SunShadows& operator=(const SunShadows&) = delete;

    void Init() {
        const auto version=rlGetVersion();
        if (version != RL_OPENGL_33 && version != RL_OPENGL_43) return;
        batch_=LoadShaderFromMemory(batchVertex_,fragment_);
        mesh_=LoadShaderFromMemory(meshVertex_,fragment_);
        if (batch_.id == rlGetShaderIdDefault()) batch_={};
        if (mesh_.id == rlGetShaderIdDefault()) mesh_={};
        if (!(batch_.id && mesh_.id)) return;
        mesh_.locs[SHADER_LOC_MATRIX_MODEL]=GetShaderLocation(mesh_,"matModel");
        batchLoc_=Locations(batch_);
        meshLoc_=Locations(mesh_);
    }

    // Direction points from the ground toward the sun. Keep it above the horizon.
    void SetSunDirection(Vector3 direction) {
        direction.y=std::max(.25f,direction.y);
        sun_=Vector3Normalize(direction);
    }
    void SetHalfExtent(float extent) { extent_=std::clamp(extent,22.0f,100.0f); }
    bool HasMap() const { return ready_; }

    // Call before screen/world-FBO drawing. Caller draws only opaque world
    // geometry, without a second BeginMode3D or translucent effects.
    bool BeginShadowMap(Vector3 focus,int preset) {
        ready_=false;
        if (!batch_.id || !mesh_.id || preset < 2) return false;
        const int resolution=preset >= 3 ? 2048 : 1024;
        if (requested_!=resolution) {
            if (target_.id) UnloadRenderTexture(target_);
            target_=MakeTarget(resolution);
            requested_=resolution;
        }
        if (!target_.id) return false;

        // Lock in light-space texels to keep shadows stable as the camera moves.
        const Vector3 reference=std::fabs(sun_.y)>.98f ? Vector3{0,0,1} : Vector3{0,1,0};
        const Vector3 right=Vector3Normalize(Vector3CrossProduct(reference,sun_));
        const Vector3 up=Vector3CrossProduct(sun_,right);
        const float texel=2.0f*extent_/resolution;
        const float x=Vector3DotProduct(focus,right),y=Vector3DotProduct(focus,up);
        const Vector3 snapped=Vector3Add(focus,
            Vector3Add(Vector3Scale(right,std::round(x/texel)*texel-x),
                       Vector3Scale(up,std::round(y/texel)*texel-y)));
        const float distance=extent_*1.55f;
        const Camera3D cam{Vector3Add(snapped,Vector3Scale(sun_,distance)),snapped,up,
                           2.0f*extent_,CAMERA_ORTHOGRAPHIC};
        BeginTextureMode(target_);
        ClearBackground(BLACK);
        const double nearOld=rlGetCullDistanceNear(),farOld=rlGetCullDistanceFar();
        rlSetClipPlanes(.25,distance+extent_*1.6f);
        BeginMode3D(cam);
        lightVP_=MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection());
        rlSetClipPlanes(nearOld,farOld);
        rlColorMask(false,false,false,false);
        casting_=true;
        filterScale_=preset >= 3 ? 2.0f : 1.15f;
        return true;
    }

    void EndShadowMap() {
        if (!casting_) return;
        EndMode3D(); // flush opaque depth writes while color remains disabled
        rlColorMask(true,true,true,true);
        EndTextureMode();
        casting_=false;
        ready_=true;
    }

    // Call within world BeginMode3D, after sky and before lit geometry. This
    // programs both immediate primitives and DrawModelLit's mesh shader.
    bool BeginReceivers() {
        if (!ready_ || !target_.id) return false;
        BindUniforms(mesh_,meshLoc_);
        BindUniforms(batch_,batchLoc_);
        BeginShaderMode(batch_);
        rlActiveTextureSlot(depthSlot_);
        rlEnableTexture(target_.depth.id);
        rlActiveTextureSlot(0);
        receiving_=true;
        return true;
    }

    void EndReceivers() {
        if (!receiving_) return;
        EndShaderMode();   // flush all primitive receivers before unbinding depth
        rlActiveTextureSlot(depthSlot_);
        rlDisableTexture();
        rlActiveTextureSlot(0);
        receiving_=false;
    }

    // Raylib DrawModel uses its materials' shader, not BeginShaderMode. Keep
    // this small adapter around loaded meshes when they participate in lighting.
    void DrawModelLit(Model model, Vector3 position,float scale,Color tint) const {
        DrawModelLitEx(model,position,{0,1,0},0,{scale,scale,scale},tint);
    }

    void DrawModelLitEx(Model model,Vector3 position,Vector3 axis,float angle,
                        Vector3 scale,Color tint) const {
        if (!receiving_) {
            DrawModelEx(model,position,axis,angle,scale,tint);
            return;
        }
        const Matrix placement=MatrixMultiply(
            MatrixMultiply(MatrixScale(scale.x,scale.y,scale.z),MatrixRotate(axis,angle*DEG2RAD)),
            MatrixTranslate(position.x,position.y,position.z));
        const Matrix world=MatrixMultiply(model.transform,placement);
        rlDrawRenderBatchActive(); // preserve order when interleaving primitives and meshes
        for (int i=0;i<model.meshCount;++i) {
            Material mat=model.materials[model.meshMaterial[i]];
            const Color previous=mat.maps[MATERIAL_MAP_DIFFUSE].color;
            mat.maps[MATERIAL_MAP_DIFFUSE].color=ColorTint(previous,tint);
            mat.shader=mesh_;
            DrawMesh(model.meshes[i],mat,world);
            mat.maps[MATERIAL_MAP_DIFFUSE].color=previous;
        }
        rlActiveTextureSlot(0);
    }

    void Unload() {
        if (casting_) EndShadowMap();
        if (receiving_) EndReceivers();
        if (target_.id) UnloadRenderTexture(target_);
        if (batch_.id) UnloadShader(batch_);
        if (mesh_.id) UnloadShader(mesh_);
        batch_={}; mesh_={}; target_={};
        requested_=0;
        ready_=false;
    }

private:
    struct Uniforms { int vp,sun,depth,texel,filter; };
    static constexpr int depthSlot_=13; // desktop GL3.3 guarantees >=16 slots
    RenderTexture2D target_{};
    Shader batch_{},mesh_{};
    Uniforms batchLoc_{},meshLoc_{};
    Matrix lightVP_{};
    Vector3 sun_=Vector3Normalize({-.67f,1.04f,.47f});
    float extent_=51.0f,filterScale_=1.15f;
    int requested_=0;
    bool casting_=false,receiving_=false,ready_=false;

    static Uniforms Locations(Shader shader) {
        return {GetShaderLocation(shader,"lightVP"),GetShaderLocation(shader,"sunDirection"),
                GetShaderLocation(shader,"shadowDepth"),GetShaderLocation(shader,"shadowTexel"),
                GetShaderLocation(shader,"filterScale")};
    }

    void BindUniforms(Shader shader,Uniforms u) const {
        const float texel=1.0f/target_.texture.width;
        SetShaderValueMatrix(shader,u.vp,lightVP_);
        SetShaderValue(shader,u.sun,&sun_,SHADER_UNIFORM_VEC3);
        SetShaderValue(shader,u.depth,&depthSlot_,SHADER_UNIFORM_INT);
        SetShaderValue(shader,u.texel,&texel,SHADER_UNIFORM_FLOAT);
        SetShaderValue(shader,u.filter,&filterScale_,SHADER_UNIFORM_FLOAT);
    }

    static RenderTexture2D MakeTarget(int size) {
        RenderTexture2D t{};
        t.id=rlLoadFramebuffer();
        if (!t.id) return t;
        // Color attachment keeps the FBO portable with raylib; writes are disabled.
        t.texture={rlLoadTexture(nullptr,size,size,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,1),
                   size,size,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        t.depth={rlLoadTextureDepth(size,size,false),size,size,1,19};
        rlFramebufferAttach(t.id,t.texture.id,RL_ATTACHMENT_COLOR_CHANNEL0,RL_ATTACHMENT_TEXTURE2D,0);
        rlFramebufferAttach(t.id,t.depth.id,RL_ATTACHMENT_DEPTH,RL_ATTACHMENT_TEXTURE2D,0);
        if (!t.texture.id || !t.depth.id || !rlFramebufferComplete(t.id)) {
            UnloadRenderTexture(t);
            return {};
        }
        return t;
    }

    static constexpr const char* batchVertex_=R"GLSL(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexColor;
uniform mat4 mvp;
out vec2 uv;
out vec4 tint;
out vec3 worldPos;
void main() {
    uv=vertexTexCoord;
    tint=vertexColor;
    worldPos=vertexPosition;
    gl_Position=mvp*vec4(vertexPosition,1.0);
}
)GLSL";

    static constexpr const char* meshVertex_=R"GLSL(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexColor;
uniform mat4 mvp;
uniform mat4 matModel;
out vec2 uv;
out vec4 tint;
out vec3 worldPos;
void main() {
    uv=vertexTexCoord;
    tint=vertexColor;
    worldPos=(matModel*vec4(vertexPosition,1.0)).xyz;
    gl_Position=mvp*vec4(vertexPosition,1.0);
}
)GLSL";

    static constexpr const char* fragment_=R"GLSL(#version 330
in vec2 uv;
in vec4 tint;
in vec3 worldPos;
out vec4 finalColor;
uniform sampler2D texture0;
uniform sampler2D shadowDepth;
uniform vec4 colDiffuse;
uniform mat4 lightVP;
uniform vec3 sunDirection;
uniform float shadowTexel;
uniform float filterScale;

float sunlight(vec3 p,float facing) {
    vec4 projected=lightVP*vec4(p,1.0);
    vec3 shadow=projected.xyz/projected.w*.5+.5;
    // Estimate the receiver plane in shadow-map UV space. Compare each tap
    // against the plane at that texel rather than its depth at the center.
    vec3 dx=dFdx(shadow),dy=dFdy(shadow);
    float det=dx.x*dy.y-dy.x*dx.y;
    vec2 grad=(abs(det)>1.0e-9)
        ? vec2(dx.z*dy.y-dy.z*dx.y,dx.x*dy.z-dy.x*dx.z)/det
        : vec2(0);
    grad=clamp(grad,vec2(-3),vec2(3));
    float edge=min(min(shadow.x,shadow.y),min(1.0-shadow.x,1.0-shadow.y));
    if (edge<=.0 || shadow.z<=.0 || shadow.z>=1.0) return 1.0;
    float bias=.00037+.00042*(1.0-facing)+shadowTexel*.62*(abs(grad.x)+abs(grad.y));
    const vec2 taps[9]=vec2[](vec2(0,0),vec2(-1,0),vec2(1,0),vec2(0,-1),
        vec2(0,1),vec2(-1,-1),vec2(-1,1),vec2(1,-1),vec2(1,1));
    float visible=0.0,weightTotal=0.0;
    for (int i=0;i<9;++i) {
        vec2 shift=taps[i]*shadowTexel*filterScale;
        float depth=texture(shadowDepth,shadow.xy+shift).r;
        float weight=i==0 ? 2.0 : (i<5 ? 1.30 : .77);
        visible+=weight*step(shadow.z+dot(grad,shift)-bias,depth);
        weightTotal+=weight;
    }
    return mix(1.0,visible/weightTotal,smoothstep(.002,.035,edge));
}
void main() {
    vec4 base=texture(texture0,uv)*colDiffuse*tint;
    vec3 normal=cross(dFdx(worldPos),dFdy(worldPos));
    float n2=dot(normal,normal);
    normal=(n2>1.0e-12) ? normal*inversesqrt(n2) : vec3(0,1,0);
    if (!gl_FrontFacing) normal=-normal;
    float ndl=max(dot(normal,sunDirection),0.0);
    float lit=sunlight(worldPos,ndl);
    vec3 sky=vec3(.69,.74,.83);
    vec3 sun=vec3(.42,.365,.282)*ndl*lit;
    finalColor=vec4(base.rgb*(sky+sun),base.a);
}
)GLSL";
};

} // namespace fieldlite
