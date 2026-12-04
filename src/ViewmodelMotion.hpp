#pragma once

#include <algorithm>
#include <cmath>

namespace fieldlite {

// Presentation inputs only. Offsets/rotations from this module never affect
// the aiming ray, player collision, control input, or simulation timing.
struct ViewmodelInput {
    float speed = 0.0f;     // Normalized horizontal movement speed.
    float lookYaw = 0.0f;   // Signed camera delta in degrees this frame.
    float lookPitch = 0.0f; // Signed camera delta in degrees this frame.
    float reload = 0.0f;    // Normalized elapsed animation phase, not time left.
    bool reloading = false;
    bool aiming = false;
    bool crouching = false;
    bool grounded = true;
    bool fired = false;     // One-frame impulse; not a held trigger.
    bool equipped = false;  // One-frame selection-change impulse.
    bool inspect = false;   // One-frame visual action request.
    bool sprinting=false,tactical=false,sliding=false,vaulting=false;
    float landingImpact=-1.f; // -1 preserves the legacy air-to-ground detector.
    float stridePhase=-1.f; // Optional movement-synchronized phase in radians.
};

struct ViewmodelPose {
    float x = 0.0f;         // Offset along camera right.
    float y = 0.0f;         // Offset along camera up.
    float z = 0.0f;         // Offset along camera forward.
    float pitch = 0.0f;     // Degrees around local X.
    float yaw = 0.0f;       // Degrees around local Y.
    float roll = 0.0f;      // Degrees around local Z.
    float aimBlend = 0.0f;  // 0 = relaxed, 1 = centered viewmodel.
    float action = 0.0f;    // Optional additive mesh motion weight; [0,1].
};

class ViewmodelMotion {
public:
    void Reset() { *this = {}; }

    ViewmodelPose Update(float dt, const ViewmodelInput& in) {
        dt = Clean(dt, 0.0f, 0.05f);
        const float speed = Clean(in.speed, 0.0f, 1.0f);
        if (in.equipped) {
            drawClock_ = 0;
            kick_ = 0;
            action_ = 0;
        }
        if (in.fired) {
            kick_ = std::min(kick_ + (in.aiming ? 0.77f : 1.0f), 1.45f);
            action_ = 1;
        }
        if (in.inspect && !in.reloading && !in.aiming && !in.equipped && !in.fired)
            inspectClock_ = 0;
        if (in.reloading || in.aiming || in.equipped || in.fired || speed > 0.82f)
            inspectClock_ = kInspectSeconds;

        const bool traversing=in.sliding || in.vaulting;
        const bool run=in.sprinting && !in.aiming && !in.reloading && !traversing;
        sprint_ = Approach(sprint_,run ? (in.tactical ? 1.f : .56f) : 0.f,run ? 11.f : 16.f,dt);
        slide_ = Approach(slide_,in.sliding?1.f:0.f,13.f,dt);
        vault_ = Approach(vault_,in.vaulting?1.f:0.f,14.f,dt);
        if(traversing || run) inspectClock_=kInspectSeconds;
        aim_ = Approach(aim_, in.aiming && !in.reloading && !traversing ? 1.0f : 0.0f, 14.0f, dt);
        crouch_ = Approach(crouch_, in.crouching ? 1.0f : 0.0f, 11.0f, dt);
        stride_ = Approach(stride_, in.grounded ? speed : 0.0f, 11.5f, dt);
        air_ = Approach(air_, in.grounded ? 0.0f : 1.0f, 7.0f, dt);
        // Input is converted from per-frame angle to angular speed so sway is
        // approximately independent of rendering rate.
        const float yawTarget = dt > 1e-5f ? Clean(in.lookYaw, -45.0f, 45.0f)/dt : 0.0f;
        const float pitchTarget = dt > 1e-5f ? Clean(in.lookPitch, -45.0f, 45.0f)/dt : 0.0f;
        swayYaw_ = Approach(swayYaw_, std::clamp(-yawTarget*0.012f,-4.5f,4.5f), 15.0f, dt);
        swayPitch_ = Approach(swayPitch_, std::clamp(-pitchTarget*0.010f,-3.0f,3.0f), 15.0f, dt);
        if (in.landingImpact>=0) landing_=std::max(landing_,Clean(in.landingImpact,0.f,1.f));
        else if(in.grounded && !lastGrounded_) landing_=std::max(landing_,air_+.20f);
        lastGrounded_ = in.grounded;

        stridePhase_ = std::fmod(stridePhase_ + dt*(3.0f + 6.0f*stride_), 6.283185307f);
        idlePhase_ = std::fmod(idlePhase_ + dt*2.15f, 6.283185307f);
        const float aimReduce = 1.0f - 0.76f*aim_;
        const float bob = stride_*aimReduce*(1.0f - 0.48f*crouch_)*(1.f-.75f*std::max(slide_,vault_));
        const float gait=std::isfinite(in.stridePhase) && in.stridePhase>=0 ? in.stridePhase : stridePhase_;
        const float swing = std::sin(gait);
        const float steps = std::cos(gait*2.0f);
        ViewmodelPose p;
        p.aimBlend = aim_;
        p.x = swing*bob*0.024f + swayYaw_*0.0025f*aimReduce;
        p.y = steps*bob*0.018f - crouch_*0.026f - air_*0.030f - landing_*0.024f
              + std::sin(idlePhase_)*0.0040f*aimReduce*(1.0f-stride_);
        p.z = -kick_*0.064f - stride_*0.017f*(1.0f-aim_);
        p.pitch = swayPitch_*aimReduce - kick_*6.4f + air_*2.8f - landing_*3.3f;
        p.yaw = swayYaw_*aimReduce + swing*bob*0.9f;
        p.roll = -swayYaw_*0.42f*aimReduce + swing*bob*2.1f - crouch_*1.3f;

        // Traversal motion is presentation only, layered onto the base posture.
        p.x+=.094f*sprint_-.075f*slide_-.04f*vault_;
        p.y-=.092f*sprint_+.085f*slide_+.31f*vault_;
        p.z-=.043f*sprint_+.026f*slide_+.06f*vault_;
        p.pitch+=20.f*sprint_-6.f*slide_+19.f*vault_;
        p.yaw+=11.f*sprint_-7.f*slide_;
        p.roll-=17.f*sprint_-19.f*slide_+9.f*vault_;

        // Draw/inspect/reload are art-direction envelopes, not instructions
        // for the represented object. Their shapes are normalized.
        const float draw = 1.0f - Ease(drawClock_/kDrawSeconds);
        p.y -= 0.24f*draw;
        p.z -= 0.075f*draw;
        p.pitch += 23.0f*draw;
        p.roll -= 13.0f*draw;
        const float reload = in.reloading ? Clean(in.reload, 0.0f, 1.0f) : 0.0f;
        const float reloadEnvelope = in.reloading
            ? Ease(reload/0.23f)*(1.0f-Ease((reload-0.60f)/0.40f)) : 0.0f;
        const float reloadGesture = in.reloading
            ? Ease((reload-0.26f)/0.14f)*(1.0f-Ease((reload-0.68f)/0.18f)) : 0.0f;
        p.x += reloadEnvelope*0.083f;
        p.y -= reloadEnvelope*0.15f + reloadGesture*0.022f;
        p.z -= reloadEnvelope*0.067f;
        p.pitch += reloadEnvelope*18.0f;
        p.yaw += reloadGesture*8.0f;
        p.roll -= reloadEnvelope*22.0f;

        const float phase = inspectClock_/kInspectSeconds;
        const float inspect = Ease(phase/0.20f)*(1.0f-Ease((phase-0.76f)/0.24f));
        const float turn = std::sin(phase*6.283185307f)*inspect;
        p.x -= inspect*0.13f;
        p.y += inspect*0.075f;
        p.z -= inspect*0.055f;
        p.yaw += inspect*22.0f + turn*10.0f;
        p.pitch -= inspect*12.0f;
        p.roll -= inspect*18.0f - turn*13.0f;
        p.action = std::clamp(std::max(action_,reloadGesture),0.0f,1.0f);

        kick_ *= std::exp(-dt*(in.aiming ? 15.0f : 12.0f));
        action_ *= std::exp(-dt*20.0f);
        landing_ *= std::exp(-dt*13.0f);
        drawClock_ = std::min(kDrawSeconds,drawClock_+dt);
        inspectClock_ = std::min(kInspectSeconds,inspectClock_+dt);
        return p;
    }

private:
    static constexpr float kDrawSeconds = 0.33f;
    static constexpr float kInspectSeconds = 1.72f;
    static float Clean(float v, float low, float high) {
        return std::isfinite(v) ? std::clamp(v,low,high) : 0.0f;
    }
    static float Approach(float from,float to,float response,float dt) {
        return to + (from-to)*std::exp(-response*dt);
    }
    static float Ease(float t) {
        t = std::clamp(t,0.0f,1.0f);
        return t*t*(3.0f-2.0f*t);
    }

    float sprint_=0, slide_=0, vault_=0;
    float aim_ = 0.0f, crouch_ = 0.0f, stride_ = 0.0f, air_ = 0.0f;
    float stridePhase_ = 0.0f, idlePhase_ = 0.0f, swayYaw_ = 0.0f, swayPitch_ = 0.0f;
    float kick_ = 0.0f, action_ = 0.0f, landing_ = 0.0f;
    float drawClock_ = kDrawSeconds, inspectClock_ = kInspectSeconds;
    bool lastGrounded_ = true;
};

} // namespace fieldlite
