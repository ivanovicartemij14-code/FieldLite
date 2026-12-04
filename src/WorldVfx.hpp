#pragma once

// Client-side art effects only: these pools never interact with game simulation.
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace fieldlite {

enum class ImpactSurface { Ground, Wood, Metal, Concrete };

class WorldVfx {
public:
    void Reset() { *this = WorldVfx{}; }
    void SetPreset(int presetIndex) { preset_ = std::clamp(presetIndex, 0, 3); }

    void Update(float dt) {
        if (!std::isfinite(dt) || dt <= 0.0f) return;
        dt = std::min(dt, 0.12f);
        for (auto& p : particles_) {
            if (p.life <= 0.0f) continue;
            p.life -= dt;
            p.pos = Vector3Add(p.pos, Vector3Scale(p.vel, dt));
            const bool solid = p.kind == Kind::Debris;
            const float drag = solid ? 0.42f : p.kind == Kind::Spark ? 0.12f : 0.95f;
            p.vel = Vector3Scale(p.vel, std::max(0.0f,1.0f-dt*drag));
            p.vel.y += dt*(solid ? -11.2f : p.kind == Kind::Spark ? -7.0f :
                           p.kind == Kind::Smoke ? 0.6f : 0.0f);
            if (solid && p.pos.y < p.floor+p.size*.55f) {
                p.pos.y=p.floor+p.size*.55f;
                p.vel.y = p.vel.y < -1.5f ? -p.vel.y*.33f : 0.0f;
                p.vel.x *= .55f;
                p.vel.z *= .55f;
            }
            if (p.kind == Kind::Spark && p.pos.y < -0.02f) p.life = 0.0f;
        }
        for (auto& d : decals_) if (d.life > 0) d.life -= dt;
        for (auto& t : traces_) if (t.life > 0) t.life -= dt;
    }

    void Explosion(Vector3 position) {
        Spawn(position, {}, {255,233,171,242}, 1.15f, 4.7f, 0.19f, Kind::Glow);
        const int flames = 4+2*preset_;
        const int smoke = 5+3*preset_;
        for (int i=0;i<flames;++i) {
            const Vector3 dir = UpwardSpread();
            const Vector3 at = Vector3Add(position, Vector3Scale(dir,Range(0.08f,0.68f)));
            const Color tint = (i%2) ? Color{255,119,38,235} : Color{255,186,63,246};
            Spawn(at, Vector3Scale(dir,Range(0.8f,3.8f)), tint,
                  Range(0.48f,1.15f), 1.0f, Range(0.25f,0.58f), Kind::Glow);
        }
        for (int i=0;i<smoke;++i) {
            const Vector3 dir = UpwardSpread();
            const auto shade = static_cast<unsigned char>(Range(31.0f,61.0f));
            const Vector3 at = Vector3Add(position, Vector3Scale(dir,Range(0.02f,0.82f)));
            Spawn(at, Vector3Scale(dir,Range(0.52f,2.25f)),
                  {shade,static_cast<unsigned char>(shade+3),static_cast<unsigned char>(shade+6),170},
                  Range(0.42f,0.92f), Range(0.75f,1.45f), Range(1.0f,2.3f), Kind::Smoke);
        }
        for (int i=0;i<6+4*preset_;++i) {
            Vector3 vel = Vector3Scale(UpwardSpread(),Range(2.4f,8.0f));
            Spawn(position,vel,{255,176,77,245},Range(0.026f,0.043f),0.0f,Range(0.32f,0.79f),Kind::Spark);
        }
    }

    void CoverCollapse(Vector3 position,Color material,int seed,float groundY=0.0f) {
        if (!std::isfinite(position.x)||!std::isfinite(position.y)||
            !std::isfinite(position.z)||!std::isfinite(groundY)) return;
        // A cover break's visual pattern is keyed by its serial, not other effects.
        const std::uint32_t previousRandom=random_;
        random_=(0xC61405E3u^(static_cast<std::uint32_t>(seed)*0x9E3779B9u))|1u;
        const float reach=std::clamp(position.y-groundY,.4f,1.4f);
        const int shards=10+8*preset_;
        for(int i=0;i<shards;++i) {
            const float phase=Range(0.0f,6.2831853f);
            const float x=std::cos(phase), z=std::sin(phase);
            const float radius=Range(0.03f,0.82f);
            const float startY=groundY+Range(.17f,reach+.30f);
            const Vector3 at{position.x+radius*x,startY,position.z+radius*z};
            const float speed=Range(1.0f,5.25f), up=Range(1.55f,4.35f);
            const Color tint=ScaleRgb(material,Range(.61f,1.08f));
            Spawn(at,{x*speed,up,z*speed},tint,Range(.065f,.22f),0.0f,
                  Range(.75f,1.65f),Kind::Debris,groundY,phase);
        }
        const Color dust{
            static_cast<unsigned char>((unsigned(material.r)+225)/2),
            static_cast<unsigned char>((unsigned(material.g)+205)/2),
            static_cast<unsigned char>((unsigned(material.b)+171)/2),174
        };
        for(int i=0;i<5+4*preset_;++i) {
            const float phase=Range(0.0f,6.2831853f);
            const float x=std::cos(phase),z=std::sin(phase);
            const float radius=Range(.15f,.95f),speed=Range(.5f,1.55f);
            Spawn({position.x+x*radius,groundY+Range(.10f,.36f),position.z+z*radius},
                  {x*speed,Range(.05f,.29f),z*speed},dust,Range(.28f,.61f),Range(.65f,1.35f),
                  Range(.55f,1.45f),Kind::Smoke);
        }
        random_=previousRandom;
    }

    // Call at a distance- or time-gated rate for each moving vehicle.
    void VehicleDust(Vector3 position, float intensity) {
        if (!std::isfinite(intensity)) return;
        intensity = std::clamp(intensity,0.0f,1.0f);
        if (intensity < 0.05f) return;
        for (int i=0;i<(preset_>=2 ? 2 : 1);++i) {
            const Vector3 pos{position.x+Range(-0.75f,0.75f),position.y+0.12f,position.z+Range(-0.62f,0.62f)};
            Spawn(pos,{Range(-0.50f,0.50f),Range(0.25f,0.70f),Range(-0.50f,0.50f)},
                  {183,158,124,static_cast<unsigned char>(65+65*intensity)},
                  Range(0.24f,0.45f)*intensity, 0.85f, Range(0.42f,0.86f),Kind::Smoke);
        }
    }

    void Impact(Vector3 position, Vector3 normal, ImpactSurface surface) {
        const float n2 = Vector3LengthSqr(normal);
        normal = n2 > 0.0001f ? Vector3Scale(normal,1.0f/std::sqrt(n2)) : Vector3{0,1,0};
        const Vector3 at = Vector3Add(position,Vector3Scale(normal,0.014f));
        const int base = 2+2*preset_;
        if (surface == ImpactSurface::Metal) {
            Spawn(at,{}, {255,232,174,235},0.12f,0.6f,0.075f,Kind::Glow);
        } else {
            const Color dust = surface == ImpactSurface::Wood ? Color{148,108,66,143}
                             : surface == ImpactSurface::Concrete ? Color{176,174,164,151}
                             : Color{169,137,101,164};
            for (int i=0;i<2+preset_;++i) {
                const Vector3 vel = Vector3Scale(SurfaceSpread(normal),Range(0.25f,1.25f));
                Spawn(at,vel,dust,Range(0.07f,0.16f),Range(0.35f,0.55f),Range(0.26f,0.52f),Kind::Smoke);
            }
        }
        const int chips = surface == ImpactSurface::Metal ? base+2
                        : surface == ImpactSurface::Ground ? base/2 : base;
        const Color color = surface == ImpactSurface::Metal ? Color{255,192,87,242}
                          : surface == ImpactSurface::Wood ? Color{180,118,63,224}
                          : surface == ImpactSurface::Concrete ? Color{181,179,161,219}
                          : Color{161,115,74,201};
        for (int i=0;i<chips;++i) {
            const Vector3 vel = Vector3Scale(SurfaceSpread(normal),Range(0.7f,3.8f));
            Spawn(at,vel,color,Range(0.010f,0.019f),0.0f,Range(0.13f,0.37f),Kind::Spark);
        }
        const float seconds = 12.0f+5.0f*preset_;
        const Color mark = surface == ImpactSurface::Metal ? Color{30,35,39,207}
                         : surface == ImpactSurface::Wood ? Color{48,30,18,181}
                         : surface == ImpactSurface::Concrete ? Color{52,50,45,184}
                         : Color{64,45,27,178};
        const std::size_t limit = DecalLimit(preset_);
        decals_[decalNext_++%limit] = {at,normal,Range(0.044f,0.071f),seconds,mark};
    }

    void Muzzle(Vector3 position, Vector3 direction) {
        const Vector3 dir = Vector3Normalize(direction);
        Spawn(position,Vector3Scale(dir,2.2f),{255,246,188,237},0.19f,1.4f,0.068f,Kind::Glow);
        Spawn(Vector3Add(position,Vector3Scale(dir,0.10f)),Vector3Scale(dir,2.8f),
              {255,146,52,209},0.14f,1.65f,0.103f,Kind::Glow);
    }

    void Tracer(Vector3 from, Vector3 to, Color color) {
        const Vector3 delta = Vector3Subtract(to,from);
        if (Vector3LengthSqr(delta) < 0.0025f) return;
        // A brief travelling trail, not a lingering full-length laser line.
        traces_[traceNext_++%traces_.size()] = {from,to,0.115f,color};
    }

    void Draw(const Camera3D& camera, int presetIndex) const {
        const int preset = std::clamp(presetIndex,0,3);
        Vector3 forward = Vector3Normalize(Vector3Subtract(camera.target,camera.position));
        Vector3 right = Vector3Normalize(Vector3CrossProduct(forward,camera.up));
        if (Vector3LengthSqr(right)<0.0001f) right = {1,0,0};
        const Vector3 up = Vector3Normalize(Vector3CrossProduct(right,forward));
        // Preserve world-depth occlusion; transparent quads themselves do not write depth.
        rlDrawRenderBatchActive();
        rlDisableDepthMask();
        rlDisableBackfaceCulling();
        rlBegin(RL_TRIANGLES);
        const auto limit = DecalLimit(preset);
        for (std::size_t i=0;i<limit;++i) {
            const auto& d = decals_[i];
            if (d.life<=0 || Vector3DistanceSqr(camera.position,d.pos)>3600.0f) continue;
            const Vector3 ref = std::fabs(d.normal.y) > 0.84f ? Vector3{1,0,0} : Vector3{0,1,0};
            const Vector3 axis = Vector3Normalize(Vector3CrossProduct(d.normal,ref));
            const Vector3 other = Vector3CrossProduct(axis,d.normal);
            Disc(d.pos,axis,other,d.size,Fade(d.color,std::min(d.life*0.65f,1.0f)),7);
        }
        for (const auto& t : traces_) {
            if (t.life<=0) continue;
            const float time = 1.0f-t.life/0.115f;
            const float head = std::clamp(time*1.35f+0.24f,0.0f,1.0f);
            const float len = Vector3Distance(t.from,t.to);
            const float tail = std::max(0.0f,head-std::min(0.62f,12.0f/std::max(0.1f,len)));
            const Vector3 a = Vector3Lerp(t.from,t.to,tail);
            const Vector3 b = Vector3Lerp(t.from,t.to,head);
            const float alpha = std::min(1.0f,t.life*12.0f);
            Ribbon(a,b,camera.position,0.025f,Fade(t.color,alpha*0.34f));
            Ribbon(a,b,camera.position,0.009f,Fade({255,242,200,238},alpha));
        }
        // Back-to-front smoke for consistent alpha when puffs overlap.
        struct Sorted { const Particle* p; float depth; };
        std::array<Sorted, 640> order{};
        std::size_t count = 0;
        const float far = preset == 0 ? 48.0f : preset == 1 ? 65.0f : 85.0f;
        for (const auto& p : particles_) {
            if (p.life<=0) continue;
            const Vector3 delta = Vector3Subtract(p.pos,camera.position);
            const float depth = Vector3DotProduct(delta,forward);
            if (depth < -1.6f || Vector3LengthSqr(delta)>far*far) continue;
            order[count++] = {&p,depth};
        }
        std::sort(order.begin(),order.begin()+count,[](const Sorted& a,const Sorted& b){return a.depth>b.depth;});
        for (std::size_t i=0;i<count;++i) {
            const auto& p = *order[i].p;
            const float rest = std::clamp(p.life/p.total,0.0f,1.0f);
            const float radius = p.size+p.growth*(p.total-p.life);
            if (p.kind==Kind::Debris) {
                DrawShard(p);
                continue;
            }
            if (p.kind==Kind::Spark) {
                Ribbon(Vector3Subtract(p.pos,Vector3Scale(p.vel,0.023f)),p.pos,
                       camera.position,radius,Fade(p.color,rest));
                continue;
            }
            const float fade = std::min(1.0f,rest*(p.kind==Kind::Glow?2.2f:1.55f));
            Disc(p.pos,right,up,radius,Fade(p.color,fade),preset>=2?10:7);
            if (p.kind==Kind::Glow && preset>=1)
                Disc(p.pos,right,up,radius*0.48f,Fade({255,235,186,150},fade),7);
        }
        rlEnd();
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
        rlEnableDepthMask();
    }

    std::size_t ActiveParticles() const {
        return static_cast<std::size_t>(std::count_if(particles_.begin(),particles_.end(),
            [](const Particle& p){return p.life>0.0f;}));
    }
    std::size_t ActiveDecals() const {
        return static_cast<std::size_t>(std::count_if(decals_.begin(),decals_.end(),
            [](const Decal& d){return d.life>0.0f;}));
    }

private:
    enum class Kind : unsigned char { Glow, Smoke, Spark, Debris };
    struct Particle {
        Vector3 pos{},vel{};
        Color color{};
        float size{},growth{},life{},total{};
        Kind kind{};
        float floor{},rotation{};
    };
    struct Decal { Vector3 pos{},normal{}; float size{},life{}; Color color{}; };
    struct Trace { Vector3 from{},to{}; float life{}; Color color{}; };
    int preset_ = 1;
    std::uint32_t random_ = 0x917A19B5u;
    std::size_t next_ = 0, decalNext_ = 0, traceNext_ = 0;
    std::array<Particle,640> particles_{};
    std::array<Decal,160> decals_{};
    std::array<Trace,20> traces_{};

    static std::size_t DecalLimit(int preset) {
        constexpr std::array<std::size_t,4> count{32,64,112,160};
        return count[preset];
    }
    float Range(float a,float b) {
        random_ ^= random_<<13; random_ ^= random_>>17; random_ ^= random_<<5;
        return a+(b-a)*float(random_&0xFFFFFFu)/16777215.0f;
    }
    Vector3 UpwardSpread() {
        return Vector3Normalize({Range(-1,1),Range(0.24f,1.1f),Range(-1,1)});
    }
    Vector3 SurfaceSpread(Vector3 normal) {
        Vector3 jitter{Range(-0.58f,0.58f),Range(-0.58f,0.58f),Range(-0.58f,0.58f)};
        return Vector3Normalize(Vector3Add(normal,jitter));
    }
    void Spawn(Vector3 pos,Vector3 vel,Color tint,float size,float growth,float life,Kind kind,
               float floor=0.0f,float rotation=0.0f) {
        constexpr std::array<std::size_t,4> caps{110,240,440,640};
        particles_[next_++%caps[preset_]]={pos,vel,tint,size,growth,life,life,kind,floor,rotation};
    }
    static Color ScaleRgb(Color color, float factor) {
        const auto scale=[factor](unsigned char value) {
            return static_cast<unsigned char>(std::clamp(value*factor,0.0f,255.0f));
        };
        return {scale(color.r),scale(color.g),scale(color.b),color.a};
    }
    static void DrawShard(const Particle& p) {
        const float age=p.total-p.life;
        const float rotation=p.rotation+age*(4.1f+.32f*p.rotation);
        const float s=std::sin(rotation),c=std::cos(rotation);
        const float tip=std::cos(rotation*.83f);
        const Vector3 x{c,0,s},z{-s,0,c},y{0,1.0f,0};
        const auto tipAt=[&](float a,float b,float q) {
            const Vector3 local=Vector3Add(Vector3Scale(x,a),Vector3Add(Vector3Scale(y,b),Vector3Scale(z,q)));
            return Vector3Add(p.pos,Vector3Scale(local,p.size));
        };
        const Vector3 a=tipAt(-.83f,-.37f,-.40f),b=tipAt(.77f,-.44f,-.14f),
                      c0=tipAt(.22f,.33f,1.05f),d=tipAt(-.27f,.96f*tip,.03f);
        const Color core=Fade(p.color,std::min(p.life*4.0f,1.0f));
        const auto face=[](Vector3 p0,Vector3 p1,Vector3 p2,Color color) {
            Vertex(p0,color);Vertex(p1,color);Vertex(p2,color);
        };
        face(a,b,c0,ScaleRgb(core,.66f));
        face(a,b,d,ScaleRgb(core,.86f));
        face(b,c0,d,core);
        face(c0,a,d,ScaleRgb(core,.74f));
    }
    static Color Fade(Color color,float amount) {
        color.a=static_cast<unsigned char>(float(color.a)*std::clamp(amount,0.0f,1.0f));
        return color;
    }
    static void Vertex(Vector3 p,Color color) {
        rlColor4ub(color.r,color.g,color.b,color.a);
        rlVertex3f(p.x,p.y,p.z);
    }
    static void Disc(Vector3 center,Vector3 u,Vector3 v,float r,Color color,int segments) {
        static constexpr std::array<Vector2,7> ring7{{
            {1,0},{.62349f,.78183f},{-.22252f,.97493f},{-.90097f,.43388f},
            {-.90097f,-.43388f},{-.22252f,-.97493f},{.62349f,-.78183f}
        }};
        static constexpr std::array<Vector2,10> ring10{{
            {1,0},{.80902f,.58779f},{.30902f,.95106f},{-.30902f,.95106f},{-.80902f,.58779f},
            {-1,0},{-.80902f,-.58779f},{-.30902f,-.95106f},{.30902f,-.95106f},{.80902f,-.58779f}
        }};
        const Vector2* ring = segments==7 ? ring7.data() : ring10.data();
        const Color edge = {color.r,color.g,color.b,0};
        Vector3 from = Vector3Add(center,Vector3Scale(u,r));
        for (int i=1;i<=segments;++i) {
            const Vector2 p = ring[i%segments];
            const Vector3 to = Vector3Add(center,Vector3Add(Vector3Scale(u,r*p.x),Vector3Scale(v,r*p.y)));
            Vertex(center,color); Vertex(from,edge); Vertex(to,edge);
            from=to;
        }
    }
    static void Ribbon(Vector3 a,Vector3 b,Vector3 camera,float halfWidth,Color color) {
        const Vector3 along = Vector3Subtract(b,a);
        Vector3 side = Vector3Normalize(Vector3CrossProduct(along,Vector3Subtract(camera,b)));
        if (Vector3LengthSqr(side)<0.0001f) return;
        side=Vector3Scale(side,halfWidth);
        const Vector3 a0=Vector3Add(a,side);
        const Vector3 a1=Vector3Subtract(a,side);
        const Vector3 b0=Vector3Add(b,side);
        const Vector3 b1=Vector3Subtract(b,side);
        const Color start = Fade(color,0.20f);
        Vertex(a0,start); Vertex(a1,start); Vertex(b0,color);
        Vertex(b0,color); Vertex(a1,start); Vertex(b1,color);
    }
};

} // namespace fieldlite
