#pragma once

// Pure game locomotion. Only a mantle whose entire path has been validated
// may bypass the simulation's legacy two-dimensional collision.
#include "Simulation.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <vector>

namespace fieldlite {

struct MovementInput {
    Vec3 wish{}, forward{0,0,1};
    bool sprint=false, tactical=false, crouch=false, prone=false, slide=false;
    bool jumpPressed=false, aiming=false;
};

struct MovementFrame {
    Vec3 displacement{}, vaultPosition{};
    float eyeOffset=0, bob=0, landing=0, speed=0, aimBlend=0;
    bool aiming=false, sprinting=false, tactical=false, crouched=false, prone=false;
    bool sliding=false, vaulting=false, overridesPosition=false;
    bool grounded=true;
    float stridePhase=0, cameraRoll=0;
    float landingImpact=0; // Discrete touchdown impulse, normalized [0,1].
};

class PlayerMovement {
public:
    void Reset() { *this=PlayerMovement{}; }
    // Call after horizontal simulation movement (not after a teleport).
    // Remove only blocked velocity axes, preserving speed along a wall.
    void ResolveDisplacement(Vec3 requested,Vec3 actual) {
        const auto rejected=[](float expected,float observed) {
            return std::fabs(expected)>.0005f && (!std::isfinite(observed) ||
                std::abs(observed)<std::abs(expected)*.72f || expected*observed<0);
        };
        bool bx=rejected(requested.x,actual.x),bz=rejected(requested.z,actual.z);
        if (bx) velocity_.x=0;
        if (bz) velocity_.z=0;
        if ((bx||bz) && slideLeft_>0) {
            if (Size(velocity_)<3.0f) slideLeft_=0;
            else { slideDir_=Unit(velocity_); slideSpeed_=Size(velocity_); }
        }
    }
    MovementFrame Step(float dt,const MovementInput& input,Vec3 at,
                       const std::vector<Obstacle>& obstacles,float halfSize,
                       const std::function<float(float,float)>& floorAt={}) {
        dt=std::isfinite(dt)?std::clamp(dt,0.f,.065f):0.f;
        const float inputMagnitude=Size(input.wish);
        const float amount=std::isfinite(inputMagnitude)?std::min(1.f,inputMagnitude):0.f;
        const Vec3 direction=Unit(input.wish), wish=Times(direction,amount), forward=Unit(input.forward);
        const bool front=amount>.28f && Dot(direction,forward)>.37f;
        const bool grounded=rise_<=0 && fall_<=0;
        const bool newSlide=input.slide&&!heldSlide_;
        if(dt>0) heldSlide_=input.slide;

        if (vault_.duration>0) {
            jumpBuffer_=0;
            return UpdateVault(dt);
        }
        if (dt>0) {
            if(input.prone) jumpBuffer_=0;
            else if(input.jumpPressed) jumpBuffer_=.14f;
            else jumpBuffer_=std::max(0.f,jumpBuffer_-dt);
        }
        if (dt>0 && grounded && jumpBuffer_>0 && slideLeft_<=0) {
            if (front && FindVault(at,forward,obstacles,halfSize,floorAt)) {
                velocity_={};
                jumpBuffer_=0;
                return UpdateVault(dt);
            }
            if (!input.crouch) {
                fall_=6.4f;
                jumpBuffer_=0;
            }
        }

        const float oldSpeed=Size(velocity_);
        if (dt>0 && (newSlide || (input.crouch&&!heldCrouch_)) && grounded &&
            fall_<=0 && !input.prone && slideLeft_<=0 && oldSpeed>6.7f && (input.sprint||input.tactical)) {
            slideLeft_=.68f;
            slideDir_=Unit(velocity_);
            slideSpeed_=std::min(11.6f,oldSpeed+1.15f);
        }
        if(dt>0) heldCrouch_=input.crouch;

        MovementFrame out;
        out.sliding=slideLeft_>0;
        out.prone=input.prone&&!out.sliding;
        out.crouched=(input.crouch&&!out.prone)||out.sliding;
        out.aiming=input.aiming&&!out.sliding;
        const bool onFloor=grounded && fall_<=0;
        const bool wantsRun=(input.sprint||input.tactical)&&front&&!out.aiming&&!out.crouched&&!out.prone;
        if(!input.tactical) {
            tacticalLeft_=std::min(1.7f,tacticalLeft_+.78f*dt);
            tacticalSpent_=false;
        }
        out.tactical=wantsRun&&input.tactical&&!tacticalSpent_&&tacticalLeft_>0&&!out.sliding;
        if(out.tactical && onFloor) {
            tacticalLeft_=std::max(0.f,tacticalLeft_-dt);
            if(tacticalLeft_<=0) tacticalSpent_=true;
        }
        out.sprinting=wantsRun&&!out.sliding;
        const float targetSpeed=out.prone?1.38f:out.crouched?3.15f:out.aiming?4.05f:
                                out.tactical?11.2f:out.sprinting?8.9f:6.1f;
        if(out.sliding) {
            velocity_=Times(slideDir_,slideSpeed_);
            slideSpeed_=std::max(3.0f,slideSpeed_-dt*11.2f);
            slideLeft_=std::max(0.f,slideLeft_-dt);
        } else {
            const float control=onFloor ? 1.f : amount>.1f ? .38f : .07f;
            const Vec3 target=Times(wish,targetSpeed);
            const float rate=amount<.1f ? 34.f : (Dot(velocity_,target)<0 ? 44.f : 29.f);
            velocity_=Approach(velocity_,target,rate*dt*control);
        }

        if (rise_>0 || fall_>0) {
            rise_+=fall_*dt-.5f*18.6f*dt*dt;
            fall_-=18.6f*dt;
            if(rise_<=0 && fall_<=0) {
                out.landingImpact=std::clamp((-fall_-2.f)*.21f,0.f,1.f);
                landing_=std::max(landing_,out.landingImpact*.145f);
                rise_=fall_=0;
            }
        }
        const float wantedEye=out.prone?-1.17f:out.sliding?-.82f:out.crouched?-.52f:0.f;
        stance_=Toward(stance_,wantedEye,4.7f*dt);
        aim_=Toward(aim_,out.aiming?1.f:0.f,dt*(out.aiming?8.f:10.f));
        landing_=Toward(landing_,0.f,dt*.57f);
        out.speed=Size(velocity_);
        out.grounded=rise_<=0 && fall_<=0;
        if (out.speed>.18f && out.grounded && amount>.1f && !out.sliding)
            stride_=std::fmod(stride_+out.speed*dt*(out.prone?2.45f:out.crouched?1.95f:1.52f),6.283185307f);
        const float bobPower=std::min(1.25f,out.speed/6.1f)*(1.f-.75f*aim_)*
                             (out.sliding || !out.grounded ? 0.f : 1.f);
        bobBlend_=Toward(bobBlend_,bobPower,dt*6.8f);
        const float side=Dot(velocity_,{-forward.z,0,forward.x});
        lean_=Toward(lean_,std::clamp(-side*.28f,-1.7f,1.7f)*(1.f-.65f*aim_),8.5f*dt);
        out.eyeOffset=stance_+rise_;
        out.bob=std::sin(stride_*2.f)*.034f*bobBlend_;
        out.stridePhase=stride_;
        out.cameraRoll=lean_+std::sin(stride_)*.54f*bobBlend_;
        out.landing=landing_;
        out.aimBlend=aim_;
        out.displacement=Times(velocity_,dt);
        return out;
    }

private:
    static constexpr float playerRadius_=.46f;
    struct Mantle { Vec3 from{}, to{}; float top=0,floorFrom=0,elapsed=0,duration=0; };
    static float Dot(Vec3 a,Vec3 b){return a.x*b.x+a.z*b.z;}
    static float Size(Vec3 v){return std::hypot(v.x,v.z);}
    static Vec3 Times(Vec3 v,float k){return {v.x*k, 0, v.z*k};}
    static Vec3 Unit(Vec3 v){
        const auto n=Size(v);
        return n>.0001f&&std::isfinite(n)?Times(v,1.f/n):Vec3{};
    }
    static Vec3 Approach(Vec3 a, Vec3 b,float amount){
        const Vec3 difference{b.x-a.x,0,b.z-a.z};
        const auto n=Size(difference);
        if(n<=amount || n<=.00001f) return b;
        const auto t=amount/n;
        return {a.x+difference.x*t,0,a.z+difference.z*t};
    }
    static float Toward(float current,float target,float amount) {
        return current+std::clamp(target-current,-amount,amount);
    }
    static float Smooth(float x){x=std::clamp(x,0.f,1.f);return x*x*(3-2*x);}
    static bool Sweep(Vec3 p,Vec3 dir,const Obstacle& o,float pad,float& near,float& far) {
        near=-std::numeric_limits<float>::infinity();
        far=std::numeric_limits<float>::infinity();
        const float pos[]{p.x,p.z}, delta[]{dir.x,dir.z}, center[]{o.center.x,o.center.z};
        const float width[]{o.size.x*.5f+pad,o.size.z*.5f+pad};
        for(int i=0;i<2;++i) {
            if(std::fabs(delta[i])<.00001f) {
                if(std::fabs(pos[i]-center[i])>width[i]) return false;
            } else {
                float a=(center[i]-width[i]-pos[i])/delta[i],b=(center[i]+width[i]-pos[i])/delta[i];
                if(a>b) std::swap(a,b);
                near=std::max(near,a);
                far=std::min(far,b);
                if(near>far) return false;
            }
        }
        return far>=0;
    }
    bool FindVault(Vec3 p,Vec3 dir,const std::vector<Obstacle>& boxes,float limit,
                   const std::function<float(float,float)>& floorAt) {
        if(Size(dir)<.95f || !std::isfinite(limit) || limit<=0) return false;
        int target=-1;
        float nearest=1.28f, exit=0;
        for(std::size_t i=0;i<boxes.size();++i) {
            float a,b;
            if(Sweep(p,dir,boxes[i],playerRadius_,a,b)&&a>=-.03f&&a<nearest) {
                target=int(i);nearest=a;exit=b;
            }
        }
        if(target<0) return false;
        const auto& box=boxes[std::size_t(target)];
        const float top=box.center.y+box.size.y*.5f;
        const float low=box.center.y-box.size.y*.5f;
        const auto floor=[&](float x,float z) { return floorAt?floorAt(x,z):0.f; };
        const float groundFrom=floor(p.x,p.z);
        const float faceDistance=nearest+playerRadius_;
        const float groundAtFace=floor(p.x+faceDistance*dir.x,p.z+faceDistance*dir.z);
        if (!std::isfinite(groundFrom) || !std::isfinite(groundAtFace) ||
            top-groundAtFace<.42f || top-groundFrom>2.42f || low-groundAtFace>.24f ||
            exit-nearest>4.95f) return false;
        const float travel=exit+.17f;
        Vec3 land{p.x+travel*dir.x,0.f,p.z+travel*dir.z};
        if (std::fabs(land.x)>limit-playerRadius_ || std::fabs(land.z)>limit-playerRadius_) return false;
        const float groundTo=floor(land.x,land.z);
        if (!std::isfinite(groundTo) || groundTo>top-.12f || groundTo<groundFrom-2.25f) return false;
        land.y=groundTo+1.65f;
        float maxGround=groundFrom;
        if (floorAt) {
            const int steps=std::max(1,static_cast<int>(std::ceil(travel/.22f)));
            for(int i=1;i<=steps;++i) {
                const float along=travel*static_cast<float>(i)/steps;
                for(float side : {0.f,-playerRadius_,playerRadius_}) {
                    const float height=floor(p.x+along*dir.x-side*dir.z,p.z+along*dir.z+side*dir.x);
                    if(!std::isfinite(height)) return false;
                    maxGround=std::max(maxGround,height);
                }
            }
        }
        const float clearHeight=std::max(top,maxGround);
        if(clearHeight-groundFrom>2.42f) return false;
        for(std::size_t i=0;i<boxes.size();++i) {
            if(int(i)==target) continue;
            float a,b;
            // Do not straddle adjacent cover or land against another collider.
            if(Sweep(p,dir,boxes[i],playerRadius_+.06f,a,b)&&a<=travel+.08f) return false;
        }
        vault_={p,land,clearHeight,groundFrom,0,
                std::clamp(.45f+travel*.079f+(clearHeight-groundFrom)*.12f,.62f,1.25f)};
        return true;
    }
    MovementFrame UpdateVault(float dt) {
        vault_.elapsed=std::min(vault_.elapsed+dt,vault_.duration);
        const float t=vault_.elapsed/vault_.duration;
        const float across=Smooth((t-.23f)/.54f);
        const float lifted=1.65f+vault_.top+.12f;
        const float y=t<.23f?vault_.from.y+(lifted-vault_.from.y)*Smooth(t/.23f):
                       t>.77f?lifted+(vault_.to.y-lifted)*Smooth((t-.77f)/.23f):lifted;
        MovementFrame out;
        out.vaulting=t<1.f;
        out.grounded=!out.vaulting;
        out.overridesPosition=true;
        out.vaultPosition={vault_.from.x+(vault_.to.x-vault_.from.x)*across,y,
                           vault_.from.z+(vault_.to.z-vault_.from.z)*across};
        out.eyeOffset=y-1.65f-(vault_.floorFrom+(vault_.to.y-1.65f-vault_.floorFrom)*across);
        aim_=Toward(aim_,0.f,10.f*dt);
        out.aimBlend=aim_;
        if(t>=1.f) {
            vault_={};
            stance_=rise_=fall_=0;
            out.landing=landing_=.10f;
            out.landingImpact=.48f;
        }
        return out;
    }

    Vec3 velocity_{},slideDir_{};
    Mantle vault_{};
    float stance_=0, aim_=0, tacticalLeft_=1.7f, slideLeft_=0,slideSpeed_=0;
    float rise_=0,fall_=0,stride_=0,landing_=0,jumpBuffer_=0,bobBlend_=0,lean_=0;
    bool heldSlide_=false,heldCrouch_=false,tacticalSpent_=false;
};

} // namespace fieldlite
