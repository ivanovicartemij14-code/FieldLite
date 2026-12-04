#include "TrainingRange.hpp"
#include "PlayerMovement.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cmath>
#include <limits>

using namespace fieldlite;

namespace {
ShotResult Segment(Vec3 end) {
    ShotResult result;
    result.fired=true;
    result.impact=end;
    return result;
}
}

int main() {
    TrainingRange range;
    assert(range.Drill()==TrainingDrill::Free);
    assert(range.Stats().shots==0);
    const auto world=TrainingRange::MakeScenario();
    assert(world.bots.empty());
    assert(world.mapHalfSize==TrainingRange::MapHalfSize && world.obstacles.size()>=3);
    const auto start=range.Targets()[0];
    const Vec3 behind{start.center.x,start.center.y,start.center.z-5};
    assert(range.RegisterShot(behind,{})==-1 && range.Stats().shots==0);
    // Exact Simulation impact endpoints can stop before the exercise target.
    assert(range.RegisterShot(behind,Segment({start.center.x,start.center.y,start.center.z-1}))==-1);
    const auto through=Segment({start.center.x,start.center.y,start.center.z+6});
    assert(range.RegisterShot(behind,through)==0);
    assert(range.Stats().hits==1 && range.Stats().shots==2);
    assert(range.Stats().score==15 && std::abs(range.Stats().Accuracy()-.5f)<.001f);
    assert(!range.Targets()[0].active&&range.Targets()[0].flash>0);
    assert(range.RegisterShot(behind,through)==-1 && range.Stats().streak==0);
    const float movingX=range.Targets()[4].center.x;
    const bool popup=range.Targets()[9].active;
    range.Tick(1.4f,TrainingRange::Spawn(),false);
    assert(range.Targets()[0].active && range.Targets()[0].flash==0);
    assert(std::abs(movingX-range.Targets()[4].center.x)>.01f);
    assert(popup!=range.Targets()[9].active);
    assert(range.RegisterShot(behind,through,true)==-1);
    assert(range.RegisterBlast(start.center,.5f)==0);
    assert(range.Stats().hits==2);
    assert(range.RegisterBlast(start.center,.5f)==-1); // unrelated blast
    range.Start(TrainingDrill::Timed);
    assert(range.Stats().timeRemaining==TrainingRange::TimedLimit && !range.Stats().complete);
    range.Tick(std::numeric_limits<float>::quiet_NaN(),TrainingRange::Spawn(),false);
    assert(range.Stats().timeRemaining==TrainingRange::TimedLimit);
    range.Tick(TrainingRange::TimedLimit+1,TrainingRange::Spawn(),false);
    assert(range.Stats().complete && range.Stats().timeRemaining==0);
    assert(range.RegisterShot(behind,through)==-1 && range.Stats().shots==0);
    range.Restart();
    assert(!range.Stats().complete && range.Stats().elapsed==0);
    range.Start(TrainingDrill::Movement);
    for(const auto& t:range.Targets()) assert(!t.active);
    const auto gates=range.Gates();
    range.Tick(.1f,gates[2].center,false);
    assert(range.Stats().gatesCleared==0);
    range.Tick(.1f,gates[0].center,false);
    assert(range.Stats().gatesCleared==1);
    range.Tick(.1f,gates[1].center,false);
    assert(range.Stats().gatesCleared==1);
    for(int i=1;i<TrainingRange::GateCount;++i)
        range.Tick(.1f,gates[static_cast<std::size_t>(i)].center,gates[static_cast<std::size_t>(i)].needsVault);
    assert(range.Stats().gatesCleared==TrainingRange::GateCount && range.Stats().complete);
    assert(range.Stats().score>110);

    // Check an actual Simulation hit segment before trusting target scoring.
    range.Start(TrainingDrill::Free);
    Simulation simulation(TrainingRange::MakeScenario());
    simulation.SetPlayerPosition(behind);
    const auto simulatedShot = simulation.FirePlayer(simulation.Player().position,{0,0,1},true);
    assert(simulatedShot.fired && range.RegisterShot(behind,simulatedShot)==0);

    // Each required gate accepts a genuine mantle returned by PlayerMovement,
    // with obstacle collision data from exactly the deployed exercise scene.
    range.Start(TrainingDrill::Movement);
    for(const auto& gate:range.Gates()) {
        if (!gate.needsVault) {
            range.Tick(.01f,gate.center,false);
            continue;
        }
        PlayerMovement movement;
        Vec3 at = Add(gate.center,{0,1.65f,-1.7f});
        MovementInput move;
        move.wish={0,0,1};
        move.jumpPressed=true;
        const auto initial=movement.Step(.016f,move,at,simulation.Obstacles(),TrainingRange::MapHalfSize);
        assert(initial.vaulting && initial.overridesPosition);
        move.jumpPressed=false;
        for(int i=0;i<90;++i) {
            const auto pose=movement.Step(.016f,move,at,simulation.Obstacles(),TrainingRange::MapHalfSize);
            if (pose.overridesPosition) at=pose.vaultPosition;
            range.Tick(.016f,at,pose.vaulting);
            if(!pose.vaulting) break;
        }
        assert(at.z>gate.center.z);
    }
    assert(range.Stats().complete && range.Stats().gatesCleared==TrainingRange::GateCount);
}
