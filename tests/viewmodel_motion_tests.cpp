#include "../src/ViewmodelMotion.hpp"
#include <cassert>
#include <cmath>
#include <limits>
using namespace fieldlite;

int main() {
    ViewmodelMotion motion;
    ViewmodelInput in;
    auto step = [&](int frames=1) {
        ViewmodelPose p;
        while(frames-- > 0) p=motion.Update(1.0f/60.0f,in);
        return p;
    };
    const ViewmodelPose idle=step(30);
    assert(idle.aimBlend==0 && std::abs(idle.y)<.005f);
    in.aiming=true;
    const auto firstAim=step();
    assert(firstAim.aimBlend>0 && firstAim.aimBlend<1);
    assert(step(40).aimBlend>.99f);
    in.fired=true;
    const auto pulse=step();
    assert(pulse.z<-.03f && pulse.pitch<-4.0f && pulse.action>.9f);
    in.fired=false;
    assert(std::abs(step(45).z)<.001f);
    in.aiming=false;
    in.reloading=true;
    in.reload=.5f;
    const auto reload=step(12);
    assert(reload.aimBlend<.1f && reload.roll<-15 && reload.y<-.12f);
    in.reloading=false;
    in.equipped=true;
    const auto draw=step();
    assert(draw.y<-.2f && draw.pitch>20);
    in.equipped=false;
    assert(std::abs(step(30).y)<.005f);
    in.inspect=true;
    step();
    in.inspect=false;
    assert(step(25).yaw>12);
    in.aiming=true;
    assert(std::abs(step().yaw)<.01f);
    in.aiming=false;
    in.speed=1;
    const auto a=step(20);
    const auto b=step(10);
    assert(std::abs(a.x-b.x)>.007f);
    motion.Reset();
    in.speed=std::numeric_limits<float>::quiet_NaN();
    in.lookYaw=std::numeric_limits<float>::infinity();
    assert(std::isfinite(step().yaw));
    motion.Reset();
    assert(motion.Update(0,{}).aimBlend==0);

    motion.Reset();
    in={};in.sprinting=true;in.speed=1;
    const auto run=step(30);
    in.tactical=true;
    const auto tactical=step(30);
    assert(tactical.y < run.y-.02f && tactical.pitch > run.pitch+5.f);
    in={};in.vaulting=true;
    const auto vault=step(24);
    assert(vault.y<-.29f && vault.pitch>16.f);
    in={};in.sliding=true;
    const auto slide=step(25);
    assert(slide.roll>13.f && slide.y<-.07f);
    motion.Reset();in={};in.landingImpact=.95f;
    const auto impact=step();
    in.landingImpact=0.f;
    assert(impact.y<-.019f && impact.pitch<-2.9f);
    assert(std::abs(step(40).pitch)<.01f);
}
