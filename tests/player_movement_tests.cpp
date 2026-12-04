#include "PlayerMovement.hpp"
#include <iostream>

using namespace fieldlite;

static bool Check(bool works,const char* why) {
    if(!works) std::cerr<<why<<'\n';
    return works;
}
int main() {
    PlayerMovement m;
    MovementInput move;
    move.wish={0,0,1};
    Vec3 p{0,1.65f,0};
    std::vector<Obstacle> none;
    auto f=m.Step(.016f,move,p,none,50);
    if(!Check(f.speed>0&&f.speed<1.0f,"accelerate gradually")) return 1;
    for(int i=0;i<35;++i) f=m.Step(.016f,move,p,none,50);
    if(!Check(f.speed>5.9f&&f.speed<6.2f,"steady walk")) return 1;
    f=m.Step(.016f,{},p,none,50);
    if(!Check(f.speed>0&&f.speed<6.1f,"brake gradually")) return 1;

    move.sprint=true; move.tactical=true;
    for(int i=0;i<35;++i) f=m.Step(.016f,move,p,none,50);
    if(!Check(f.tactical&&f.speed>10.f,"tactical sprint")) return 1;
    move.slide=true;
    f=m.Step(.016f,move,p,none,50);
    if(!Check(f.sliding&&f.speed>10.f&&!f.aiming,"slide after sprint")) return 1;
    move={};move.prone=true;move.aiming=true;
    for(int i=0;i<80;++i) f=m.Step(.016f,move,p,none,50);
    if(!Check(f.prone&&!f.sliding&&f.eyeOffset<-1.15f&&f.aimBlend>.98f,"prone and aim transition")) return 1;

    m.Reset();
    move={};move.jumpPressed=true;
    f=m.Step(.016f,move,p,none,50);
    if(!Check(f.eyeOffset>.07f&&!f.overridesPosition,"ordinary jump")) return 1;
    float peak=0; bool landed=false;
    for(int i=0;i<70;++i){
        f=m.Step(.016f,{},p,none,50);
        peak=std::max(peak,f.eyeOffset);
        landed=landed||f.landing>.03f;
    }
    if(!Check(peak>.98f&&peak<1.16f&&landed&&f.eyeOffset==0,"ballistic rise and landing")) return 1;

    m.Reset(); move.wish={0,0,1};
    std::vector<Obstacle> cover{{{0,1.1f,2.4f},{4,2.2f,3.0f}}};
    f=m.Step(.016f,move,p,cover,50);
    if(!Check(f.vaulting&&f.overridesPosition,"valid mantle")) return 1;
    float eyeInside=0;
    bool finished=false;
    for(int i=0;i<90;++i){
        move.jumpPressed=false;
        f=m.Step(.016f,move,p,cover,50);
        if(f.overridesPosition&&f.vaultPosition.z>1.f&&f.vaultPosition.z<3.8f) eyeInside=f.vaultPosition.y;
        if(f.overridesPosition&&!f.vaulting){
            finished=f.vaultPosition.z>4.45f&&std::fabs(f.vaultPosition.y-1.65f)<.001f;
            break;
        }
    }
    if(!Check(eyeInside>3.9f&&finished,"mantle reaches clearance and valid landing")) return 1;
    m.Reset();move.jumpPressed=true;
    auto blocked=cover;blocked.push_back({{0,.7f,4.6f},{3,1.4f,.55f}});
    if(!Check(!m.Step(.016f,move,p,blocked,50).overridesPosition,"refuse blocked landing")) return 1;
    m.Reset();
    if(!Check(!m.Step(.016f,move,p,cover,4.6f).overridesPosition,"respect world boundary")) return 1;
    m.Reset(); cover.front().size.y=4;
    if(!Check(!m.Step(.016f,move,p,cover,50).overridesPosition,"refuse tall wall")) return 1;
    return 0;
}
