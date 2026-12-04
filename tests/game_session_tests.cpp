#include "GameSession.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
using namespace fieldlite;
int main() {
    RoundConfig range;range.training=true;range.botCount=40;
    GameSession a(range);a.Deploy(-1,37);a.Tick(.1f);
    if(!a.sim.Bots().empty()||!a.vehicles.empty()||a.sim.Player().weaponIndex!=37||
       a.range.Targets().size()!=12||!a.match.Points().empty())return 1;
    RoundConfig sk;sk.rules.mode=MatchMode::Skirmish;sk.mapIndex=2;sk.botCount=4;
    GameSession b(sk);
    if(b.sim.Bots().size()!=8||!b.vehicles.empty())return 2;
    RoundConfig point;point.mapIndex=1;point.rules.mode=MatchMode::Hardpoint;point.botCount=8;
    GameSession c(point);
    if(c.match.ActiveHardpoint()<0||c.map.halfSize!=100||c.vehicles.size()!=12)return 3;
    c.Deploy(-1,0);c.Tick(.05f);
    const auto p=c.sim.Player().position;
    if(std::fabs(p.y-c.WorldFloor(p.x,p.z)-1.65f)>.02f)return 4;
    const auto boat=std::find_if(c.vehicles.begin(),c.vehicles.end(),[](const auto& v){
        return v.type==VehicleType::Boat&&v.team==Team::Blue;
    });
    if(boat==c.vehicles.end())return 5;
    const auto index=size_t(boat-c.vehicles.begin());
    const auto old=boat->position;
    VehicleInput input;input.throttle=1;
    for(int i=0;i<60;++i)c.Drive(index,input,1.f/60.f);
    if(c.vehicles[index].position.z<old.z+1.f||std::fabs(c.vehicles[index].position.y+.29f)>.015f)return 6;
    if(c.WorldFloor(old.x,old.z)>-.38f||c.WorldFloor(0,0)<-.10f)return 7;
    std::cout<<"Training, infantry-only rules, rotating objective, terrain deployment and motorboat navigation verified\n";
}
