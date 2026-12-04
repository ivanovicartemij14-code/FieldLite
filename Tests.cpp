#include "Game.hpp"
#include <iostream>
using namespace bw;
int main(){
    if(!blocked({8,0,7})||blocked({-29,0,-12})||moveFree({8,0,-8},{0,0,25}).z> -2.f)return 1;
    Navigation nav;const V a{-2,0,6},b{19,0,6};auto p=nav.next(a,b);
    if(len(p-a)<.2f||!clear(a+V{0,.35f,0},p+V{0,.35f,0}))return 2;
    Game t;for(auto& e:t.agents){e.hp=-1;e.reload=999;}
    t.p={-30,0,-11};t.fire();
    if(t.mags[0]!=27||t.shots!=1||t.fx!=1)return 3;
    Input in;in.reload=true;
    for(int i=0;i<150;++i)t.step(1.f/60,in);
    if(t.mags[0]!=28||t.reserve[0]!=111)return 4;
    t.p=t.relays[1].p;
    in={};in.jump=true;t.step(1.f/60,in);if(t.p.y<=0)return 5;
    for(int i=0;i<55;++i)t.step(1.f/60,{});
    if(t.p.y>0||!t.grounded)return 6;
    for(int i=0;i<400;++i)t.step(1.f/60,{});
    if(t.relays[1].owner!=0||t.points[0]<2)return 7;
    t.points[0]=100;t.step(1.f/60,{});
    if(t.winner!=0)return 8;
    Game fight;int vulnerable=4;
    for(int i=0;i<10;++i){fight.agents[i].hp=-1;fight.agents[i].reload=99;}
    fight.p={0,0,-43};fight.agents[vulnerable].at={0,0,-39};fight.agents[vulnerable].hp=100;
    fight.fire();if(fight.playerHits!=1||fight.agents[vulnerable].hp>=100)return 9;
    std::cout<<"Cover, routing, hit detection, reload, jump, relay capture and win checks passed\n";
}
