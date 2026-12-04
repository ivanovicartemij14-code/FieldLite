#include "TrainingRange.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace fieldlite {
namespace {

struct TargetDefinition {
    Vec3 start;
    float radius;
    TrainingTargetKind kind;
    float travel;
    float frequency;
    float phase;
};

using TargetKind = TrainingTargetKind;
constexpr std::array<TargetDefinition,TrainingRange::TargetCount> Definitions{{
    {{-17.5f,1.46f,-9.0f},.84f,TargetKind::Static,0,0,0},
    {{-12.5f,1.58f,1.0f},.76f,TargetKind::Static,0,0,0},
    {{-20.5f,1.65f,14.4f},.66f,TargetKind::Static,0,0,0},
    {{-11.4f,1.56f,26.8f},.62f,TargetKind::Static,0,0,0},
    {{ -4.7f,1.62f,9.0f},.72f,TargetKind::Moving,3.8f,1.14f,.38f},
    {{  4.7f,1.81f,17.0f},.66f,TargetKind::Moving,3.2f,1.67f,2.1f},
    {{ -2.0f,1.86f,32.0f},.60f,TargetKind::Moving,2.9f,2.0f,3.2f},
    {{  7.1f,1.65f,28.5f},.64f,TargetKind::Moving,2.0f,1.65f,.7f},
    {{  4.4f,1.48f,-8.5f},.69f,TargetKind::PopUp,0,0,.2f},
    {{  9.0f,1.42f,2.0f},.68f,TargetKind::PopUp,0,0,1.1f},
    {{-21.0f,1.76f,23.1f},.62f,TargetKind::PopUp,0,0,2.1f},
    {{  7.7f,1.76f,36.1f},.58f,TargetKind::PopUp,0,0,3.3f}
}};

constexpr std::array<TrainingGate,TrainingRange::GateCount> MovementGates{{
    {{17.0f,0,-28.0f},2.1f,false,"Lane start"},
    {{18.0f,0,-19.0f},1.7f,true, "First vault"},
    {{24.0f,0,-10.0f},2.0f,false,"Turn"},
    {{23.0f,0, -0.5f},1.8f,true, "Second vault"},
    {{17.0f,0, 10.0f},1.85f,true,"Third vault"},
    {{17.0f,0, 21.0f},2.15f,false,"Finish"}
}};

bool Finite(Vec3 v) {
    return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);
}
float Square(float v) { return v*v; }

} // namespace

Scenario TrainingRange::MakeScenario() {
    Scenario world;
    world.mapHalfSize = MapHalfSize;
    world.player.position = Spawn();
    world.obstacles = {
        {{ 18.0f,.49f,-19.0f},{4.5f,.98f,.58f}},
        {{ 23.0f,.68f, -0.5f},{4.9f,1.36f,.81f}},
        {{ 17.0f,.82f, 10.0f},{4.7f,1.64f,1.02f}},
        {{ 27.5f,1.4f,-17.5f},{1.0f,2.8f,5.2f}},
        {{ 12.5f,1.1f,-8.0f},{1.0f,2.2f,5.0f}},
        {{ 28.5f,1.3f, 3.8f},{1.0f,2.6f,6.0f}},
        {{ 11.6f,1.0f, 8.3f},{1.0f,2.0f,5.2f}},
        {{-25.6f,1.3f, 7.0f},{1.3f,2.6f,53.0f}},
        {{ -7.0f,1.45f,40.5f},{38.0f,2.9f,1.4f}},
        {{-31.0f,1.55f,-21.0f},{6.8f,3.1f,5.3f}},
        {{ 33.2f,1.65f,-22.0f},{7.8f,3.3f,6.1f}},
        {{ 29.7f,1.9f, 23.5f},{7.0f,3.8f,6.9f}}
    };
    return world;
}

void TrainingRange::Start(TrainingDrill drill) {
    drill_ = drill;
    stats_ = {};
    pendingProjectiles_ = 0;
    if (drill == TrainingDrill::Timed) stats_.timeRemaining = TimedLimit;
    else if (drill == TrainingDrill::Movement) stats_.timeRemaining = MovementLimit;
    gates_ = MovementGates;
    respawn_ = {};
    for (std::size_t i=0;i<targets_.size();++i) {
        const auto& d = Definitions[i];
        targets_[i] = {d.start,d.start,d.radius,false,0,d.kind};
    }
    RefreshTargets(0.0f);
}

void TrainingRange::RefreshTargets(float dt) {
    for (std::size_t i=0;i<targets_.size();++i) {
        const auto& d = Definitions[i];
        auto& target = targets_[i];
        target.flash = std::max(0.0f,target.flash-dt);
        respawn_[i] = std::max(0.0f,respawn_[i]-dt);
        target.center = d.start;
        if (d.kind==TargetKind::Moving) {
            target.center.x += d.travel*std::sin(stats_.elapsed*d.frequency+d.phase);
        }
        bool shown = true;
        if (d.kind==TargetKind::PopUp) {
            constexpr float Cycle = 4.15f;
            const float p = std::fmod(stats_.elapsed+d.phase,Cycle);
            const float q = std::clamp(std::min(p/.24f,(2.43f-p)/.25f),0.0f,1.0f);
            target.center.y *= q*q*(3.0f-2.0f*q);
            shown = p>=.19f && p<2.30f;
        }
        target.active = drill_ != TrainingDrill::Movement && shown && respawn_[i]<=0.0f && !stats_.complete;
    }
}

void TrainingRange::Tick(float dt, Vec3 playerPosition, bool vaulting) {
    if (!std::isfinite(dt)||dt<0.0f) return;
    if (stats_.complete) { RefreshTargets(dt); return; }
    if (drill_!=TrainingDrill::Free) dt = std::min(dt,stats_.timeRemaining);
    stats_.elapsed += dt;
    if (drill_!=TrainingDrill::Free) {
        stats_.timeRemaining=std::max(0.0f,stats_.timeRemaining-dt);
        if (stats_.timeRemaining<=0.0f) stats_.complete=true;
    }
    if (!stats_.complete&&drill_==TrainingDrill::Movement&&Finite(playerPosition)
        &&stats_.gatesCleared<GateCount) {
        const auto& gate = gates_[static_cast<std::size_t>(stats_.gatesCleared)];
        if (Square(playerPosition.x-gate.center.x)+Square(playerPosition.z-gate.center.z)<=Square(gate.radius)
            &&(!gate.needsVault||vaulting)) {
            ++stats_.gatesCleared;
            stats_.score += gate.needsVault ? 20 : 10;
            if (stats_.gatesCleared==GateCount) {
                stats_.score += static_cast<int>(stats_.timeRemaining);
                stats_.complete = true;
            }
        }
    }
    RefreshTargets(dt);
}

void TrainingRange::HitAttempt() {
    if (stats_.hits<stats_.shots) ++stats_.hits;
    ++stats_.streak;
    stats_.bestStreak = std::max(stats_.bestStreak,stats_.streak);
}

void TrainingRange::React(int index,float centrality) {
    auto& target = targets_[static_cast<std::size_t>(index)];
    int points = 10;
    if (target.kind==TargetKind::Moving) points=17;
    else if (target.kind==TargetKind::PopUp) points=22;
    if (centrality<=.33f) points+=5;
    stats_.score += points + std::min(std::max(0,stats_.streak-1),5);
    ++stats_.targetsHit;
    target.active=false;
    target.flash=.30f;
    respawn_[static_cast<std::size_t>(index)]=drill_==TrainingDrill::Timed ? .68f : 1.12f;
}

int TrainingRange::RegisterShot(Vec3 origin,const ShotResult& shot,bool projectile) {
    if (stats_.complete||drill_==TrainingDrill::Movement||!shot.fired) return -1;
    ++stats_.shots;
    if (projectile) {
        pendingProjectiles_=std::min(pendingProjectiles_+1,32);
        return -1;
    }
    const Vec3 impact=shot.impact;
    if (!Finite(origin)||!Finite(impact)) { stats_.streak=0; return -1; }
    const float dz=impact.z-origin.z;
    if (std::abs(dz)<.00001f) { stats_.streak=0; return -1; }
    int chosen=-1;
    float closest=2.0f, centerDistance=0.0f;
    for (std::size_t i=0;i<targets_.size();++i) {
        const auto& target=targets_[i];
        if (!target.active) continue;
        const float t=(target.center.z-origin.z)/dz;
        if (t<0||t>1||t>=closest) continue;
        const float x=origin.x+(impact.x-origin.x)*t-target.center.x;
        const float y=origin.y+(impact.y-origin.y)*t-target.center.y;
        const float r=Square(x)+Square(y);
        if (r<=Square(target.radius)) {
            centerDistance=std::sqrt(r)/target.radius;
            chosen=static_cast<int>(i);
            closest=t;
        }
    }
    if (chosen<0) stats_.streak=0;
    else {
        HitAttempt();
        React(chosen,centerDistance);
    }
    return chosen;
}

int TrainingRange::RegisterBlast(Vec3 point,float radius) {
    if (stats_.complete||drill_==TrainingDrill::Movement||pendingProjectiles_<=0||
        !Finite(point)||!std::isfinite(radius)||radius<=0) return -1;
    --pendingProjectiles_;
    int chosen=-1;
    for (std::size_t i=0;i<targets_.size();++i) {
        const auto& target=targets_[i];
        if (!target.active) continue;
        const float d=Square(point.x-target.center.x)+Square(point.y-target.center.y)+Square(point.z-target.center.z);
        if (d<=Square(radius+target.radius*.33f)) {
            if (chosen<0) { chosen=static_cast<int>(i); HitAttempt(); }
            React(static_cast<int>(i),1);
        }
    }
    if (chosen<0) stats_.streak=0;
    return chosen;
}

} // namespace fieldlite
