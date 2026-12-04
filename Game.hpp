#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <queue>
#include <vector>

namespace bw {
constexpr float pi=3.14159265359f;
struct V {
    float x=0,y=0,z=0;
    V operator+(V v)const{return {x+v.x,y+v.y,z+v.z};}
    V operator-(V v)const{return {x-v.x,y-v.y,z-v.z};}
    V operator*(float s)const{return {x*s,y*s,z*s};}
    V& operator+=(V v){*this=*this+v;return *this;}
};
inline float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline float len(V v){return std::sqrt(dot(v,v));}
inline V unit(V v){const float d=len(v);return d>1e-5f?v*(1/d):V{};}
inline V flat(V v){v.y=0;return v;}
inline V fwd(float yaw,float pitch=0){return {std::sin(yaw)*std::cos(pitch),std::sin(pitch),std::cos(yaw)*std::cos(pitch)};}
inline V right(float yaw){return {-std::cos(yaw),0,std::sin(yaw)};}
struct Solid { V center,size; int style; };
inline const std::vector<Solid> solids={
    {{8,3,7},{16,6,18},0}, {{19,2.1f,19},{7,4.2f,13},1},
    {{-17,2.0f,-3},{9,4,12},1}, {{-23,2.6f,19},{8,5.2f,13},0},
    {{22,1.3f,-23},{8,2.6f,13},1}, {{9,1.4f,30},{9,2.8f,5},1},
    {{-18,1.4f,35},{12,2.8f,4},1},{{9,.9f,-21},{9,1.8f,2.8f},1},
    {{-11,.85f,-15},{4,1.7f,3.8f},1},{{-26,1,-17},{3,2,7},1},
    {{-4,.75f,22},{4,1.5f,6},1},{{-8,.6f,5},{2.4f,1.2f,6},2},
    {{-2,.6f,-11},{5.4f,1.2f,1.5f},2},{{-24,.7f,1},{1.6f,1.4f,8},2},
    {{15,.6f,-6},{1.6f,1.2f,6},2},{{25,.6f,-6},{3.6f,1.2f,1.5f},2},
    {{26,.7f,28},{2,1.4f,9},2},{{-8,.65f,37},{5,1.3f,1.5f},2},
    {{-8,.65f,46},{9,1.3f,1.5f},2},{{5,.7f,-32},{2.6f,1.4f,4},2},
    {{-2,.55f,-31},{1.8f,1.1f,3},2},{{-20,.6f,-36},{4,1.2f,2},2}
};
inline constexpr float left=-34,rightEdge=32,nearEdge=-49,farEdge=52;
inline bool blocked(V q,float r=.37f){
    if(q.x<left+r||q.x>rightEdge-r||q.z<nearEdge+r||q.z>farEdge-r)return true;
    for(const auto& b:solids){
        const auto d=q-b.center;
        if(std::fabs(d.x)<b.size.x*.5f+r&&std::fabs(d.z)<b.size.z*.5f+r)return true;
    }
    return false;
}
inline V moveFree(V p,V d,float r=.37f){
    const int n=std::max(1,int(std::ceil(len(flat(d))/.2f)));
    d=d*(1.f/n);
    for(int i=0;i<n;++i){
        V x=p;x.x+=d.x;if(!blocked(x,r))p.x=x.x;
        V z=p;z.z+=d.z;if(!blocked(z,r))p.z=z.z;
    }
    return p;
}
inline float boxHit(V from,V dir,const Solid& s){
    float lo=0,hi=10000;
    const auto p=from-s.center;
    const float a[]={p.x,p.y,p.z},d[]={dir.x,dir.y,dir.z},h[]={s.size.x*.5f,s.size.y*.5f,s.size.z*.5f};
    for(int k=0;k<3;++k){
        if(std::fabs(d[k])<.00001f){if(std::fabs(a[k])>h[k])return 1e5f;continue;}
        float x=(-h[k]-a[k])/d[k],y=(h[k]-a[k])/d[k];if(x>y)std::swap(x,y);
        lo=std::max(lo,x);hi=std::min(hi,y);if(lo>hi)return 1e5f;
    }
    return lo;
}
inline float cover(V from,V dir,float far){
    for(auto& o:solids)far=std::min(far,boxHit(from,dir,o));
    return far;
}
inline bool clear(V a,V b){
    const auto d=b-a;const float dis=len(d);
    return dis<.002f||cover(a,d*(1/dis),dis)>=dis-.06f;
}
inline bool walkClear(V a,V b){
    const auto d=unit(flat(b-a));const V off{d.z*.48f,.33f,-d.x*.48f};
    const V mid{0,.33f,0};const V other{-off.x,.33f,-off.z};
    return clear(a+mid,b+mid)&&clear(a+off,b+off)&&clear(a+other,b+other);
}
inline float sphere(V origin,V dir,V center,float r){
    const auto d=origin-center;const float p=dot(d,dir),q=dot(d,d)-r*r;
    const float disc=p*p-q;if(disc<0)return 1e5f;
    const float s=-p-std::sqrt(disc);return s>0?s:1e5f;
}
// Small static two-dimensional navigation grid with compressed line-of-sight paths.
class Navigation {
    static constexpr int nx=35,nz=53,size=nx*nz;
    std::array<unsigned char,size> open_{};
    static V at(int i){return {-35.f+(i%nx)*2.1f,0,-51.f+(i/nx)*2.0f};}
    int nearest(V p)const{
        int best=-1;float value=20;
        for(int i=0;i<size;++i)if(open_[i]){
            const auto v=at(i)-p;const float d=dot(v,v);
            if(d<value&&walkClear(p,at(i))){best=i;value=d;}
        }
        return best;
    }
public:
    Navigation(){for(int i=0;i<size;++i)open_[i]=!blocked(at(i),.55f);}
    V next(V p,V q)const{
        if(walkClear(p,q))return q;
        const int a=nearest(p),b=nearest(q);if(a<0||b<0||a==b)return p;
        std::array<int,size> prev;prev.fill(-1);
        std::array<float,size> g;g.fill(1e5f);
        using Pair=std::pair<float,int>;
        std::priority_queue<Pair,std::vector<Pair>,std::greater<Pair>> work;
        g[a]=0;work.push({0,a});
        while(!work.empty()){
            const auto n=work.top();work.pop();const int i=n.second;
            if(i==b)break;
            if(i!=a&&n.first>g[i]+len(at(i)-at(b))+.01f)continue;
            for(int offset:{-nx,-1,1,nx}){
                const int j=i+offset;
                if(j<0||j>=size||!open_[j]||((offset==-1||offset==1)&&j/nx!=i/nx))continue;
                if(!walkClear(at(i),at(j)))continue;
                const float d=g[i]+len(at(j)-at(i));
                if(d<g[j]){g[j]=d;prev[j]=i;work.push({d+len(at(j)-at(b)),j});}
            }
        }
        if(prev[b]<0)return p;
        int target=b;while(prev[target]>=0&&prev[target]!=a&&!walkClear(p,at(target)))target=prev[target];
        return at(target);
    }
};
struct Input{float ahead=0,side=0,yaw=0,pitch=0;bool sprint=false,crouch=false,jump=false,aim=false,shoot=false,reload=false;int kit=-1;};
struct Kit{const char* title;int capacity;float rate,damage,spread,reload;bool automatic;};
inline constexpr Kit kits[]={{"NORTHLINE C7",28,.118f,29,.015f,1.70f,true},{"TIDE WATCH",9,.31f,47,.008f,1.39f,false}};
struct Agent{V at{},spawn{},goal{};float yaw=0,hp=100,reload=0,wait=0,route=0,phase=0,shootTime=0;int team=1,sector=0;};
struct Relay{V p;const char* name;float progress=0;int owner=-1;bool contested=false;};
struct Effect{V a{},b{};float age=99;int team=0;bool impact=false;};
class Game{
    Navigation nav_;
    float cooldown_=0,reloadTimer_=0,vertical_=0,scoreTick_=0,respawn_=0;
    unsigned rng_=137;
    float rand(){rng_^=rng_<<13;rng_^=rng_>>17;rng_^=rng_<<5;return float(rng_&65535u)/65535.f;}
    void emit(V a,V b,int team,bool hit){effects[fx++%effects.size()]={a,b,0,team,hit};}
public:
    std::array<Relay,3> relays{{{{-20,0,-10},"ПРИЧАЛ"},{{-4,0,11},"РЕТРАНСЛЯТОР"},{{19,0,-4},"МАЯК"}}};
    std::array<Agent,10> agents{};
    std::array<Effect,32> effects{};
    std::array<int,2> points{};
    std::array<int,2> mags{{28,9}},reserve{{112,45}};
    unsigned fx=0;
    V p{0,0,-43},speed{};
    int kit=0,kills=0,deaths=0,shots=0,playerHits=0,winner=-1;
    float yaw=0,pitch=0,health=100,time=0,stance=1.65f,aim=0,kick=0,hit=0,hurt=0;
    bool grounded=true;
    Game(){
        for(size_t i=0;i<agents.size();++i){
            auto& a=agents[i];a.team=i<4?0:1;int n=int(i%4);
            a.spawn={-14.f+n*8.f,0,a.team==0?-42.f:48.f-float(i%2)*2};
            if(blocked(a.spawn))a.spawn={4.f+float(i),0,a.team==0?-44.f:48.f};
            a.at=a.spawn;a.yaw=a.team==0?0:pi;a.route=i*.047f;a.wait=.45f+i*.095f;
            a.sector=int(i%3);a.phase=float(i)*1.02f;
        }
    }
    V eye()const{return p+V{0,stance,0};}
    float reloadProgress()const{return reloadTimer_<=0?0.f:1.f-reloadTimer_/kits[kit].reload;}
    bool reloading()const{return reloadTimer_>0;}
    float respawn()const{return respawn_;}
    void fire(){
        if(health<=0||winner>=0||cooldown_>0||reloading()||mags[kit]==0)return;
        --mags[kit];++shots;const auto& k=kits[kit];cooldown_=k.rate;kick=1;
        const auto origin=eye();
        const float spread=k.spread*(1-.65f*aim)*(1+.12f*len(speed));
        const auto d=fwd(yaw+(rand()-.5f)*spread,pitch+(rand()-.5f)*spread);
        float dis=cover(origin,d,110.f);
        if(d.y<0)dis=std::min(dis,origin.y/-d.y);
        int target=-1;
        for(size_t i=0;i<agents.size();++i)if(agents[i].hp>0&&agents[i].team==1){
            auto& a=agents[i];const float chest=sphere(origin,d,a.at+V{0,1.05f,0},.52f),head=sphere(origin,d,a.at+V{0,1.64f,0},.28f);
            const float s=std::min(chest,head);if(s<dis){dis=s;target=int(i);}
        }
        if(target>=0){
            auto& a=agents[target];a.hp-=k.damage;hit=.17f;++playerHits;
            if(a.hp<=0){a.reload=5.f;++kills;}
        }
        emit(origin+d*.6f,origin+d*dis,0,dis<109);
    }
    void step(float dt,Input in){
        if(winner>=0||dt<=0)return;
        time+=dt;cooldown_=std::max(0.f,cooldown_-dt);hit=std::max(0.f,hit-dt);
        hurt=std::max(0.f,hurt-dt*1.5f);kick=std::max(0.f,kick-dt*6.2f);
        for(auto& e:effects)e.age+=dt;
        if(health>0){
            yaw=in.yaw;pitch=in.pitch;
            if(in.kit>=0&&in.kit<2&&in.kit!=kit){kit=in.kit;reloadTimer_=0;cooldown_=.22f;kick=.38f;}
            if((in.reload||(in.shoot&&mags[kit]==0))&&reloadTimer_<=0&&mags[kit]<kits[kit].capacity&&reserve[kit]>0)reloadTimer_=kits[kit].reload;
            if(reloadTimer_>0){reloadTimer_-=dt;if(reloadTimer_<=0){const int n=std::min(kits[kit].capacity-mags[kit],reserve[kit]);mags[kit]+=n;reserve[kit]-=n;}}
            aim+=(float(in.aim)-aim)*std::min(1.f,dt*11.f);stance+=((in.crouch?1.09f:1.65f)-stance)*std::min(1.f,dt*13);
            const auto wish=unit(fwd(yaw)*in.ahead+right(yaw)*in.side);
            const float vmax=in.crouch?3.1f:in.aim?3.8f:(in.sprint&&in.ahead>.15f?9.f:6.f);
            speed+=(wish*vmax-speed)*std::min(1.f,dt*(grounded?13.f:3.f));
            const auto old=p;
            p=moveFree(p,speed*dt);
            if(p.y<1.10f)for(const auto& a:agents)if(a.hp>0){
                const auto before=flat(old-a.at),after=flat(p-a.at);
                if(dot(after,after)<.57f&&dot(after,after)<dot(before,before)) {
                    const V sideOnly{p.x,old.y,old.z},forwardOnly{old.x,old.y,p.z};
                    if(len(flat(sideOnly-a.at))>=std::max(.75f,len(before)))p=sideOnly;
                    else if(len(flat(forwardOnly-a.at))>=std::max(.75f,len(before)))p=forwardOnly;
                    else p=old;
                }
            }
            if(std::fabs(p.x-old.x)<.001f&&std::fabs(speed.x)>.15f)speed.x=0;
            if(std::fabs(p.z-old.z)<.001f&&std::fabs(speed.z)>.15f)speed.z=0;
            if(in.jump&&grounded){grounded=false;vertical_=5.65f;}
            if(!grounded){vertical_-=17.f*dt;p.y+=vertical_*dt;if(p.y<=0){p.y=0;vertical_=0;grounded=true;}}
            if(in.shoot)fire();
        }else{
            respawn_-=dt;
            if(respawn_<=0){p={0,0,-43};health=100;speed={};grounded=true;vertical_=0;reloadTimer_=0;mags={28,9};reserve={112,45};}
        }
        for(size_t i=0;i<agents.size();++i){
            auto& a=agents[i];a.phase+=dt;a.shootTime=std::max(0.f,a.shootTime-dt);
            if(a.hp<=0){a.reload-=dt;if(a.reload<=0){a.hp=100;a.at=a.spawn;a.route=0;a.wait=1;}continue;}
            V target{};bool enemy=false,player=false;int chosen=-1;float best=33.f;
            const auto eye_=a.at+V{0,1.46f,0};
            const auto consider=[&](V t,int id,bool P){
                const float d=len(t-eye_);
                if(d<best&&clear(eye_,t)){enemy=true;player=P;chosen=id;target=t;best=d;}
            };
            if(a.team==1&&health>0)consider(eye()-V{0,.35f,0},-1,true);
            for(size_t j=0;j<agents.size();++j)if(agents[j].team!=a.team&&agents[j].hp>0)
                consider(agents[j].at+V{0,1.18f,0},int(j),false);
            if(enemy){
                const auto d=flat(target-a.at);a.yaw=std::atan2(d.x,d.z);
                a.wait-=dt;
                if(a.wait<=0){
                    a.wait=.52f+rand()*.65f;a.shootTime=.095f;
                    const float chance=std::clamp(.65f-best*.015f,.16f,.60f);
                    const bool hits=rand()<chance;
                    emit(eye_,target+(hits?V{}:V{(rand()-.5f)*4,rand()*1.1f,.4f}),a.team,hits);
                    if(hits&&player){health=std::max(0.f,health-(6.f+rand()*5.f));hurt=1;if(health<=0){++deaths;respawn_=4;}}
                    else if(hits&&chosen>=0){auto& b=agents[chosen];b.hp-=21;if(b.hp<=0)b.reload=5;}
                }
            }else a.wait=std::max(.23f,a.wait-dt*.3f);
            V order=relays[a.sector].p;
            if(relays[a.sector].owner==a.team)order=relays[(a.sector+1)%3].p;
            order.x+=(float(i%3)-1)*1.65f;
            order.z+=a.team==0?-1.8f:1.9f;
            if(enemy&&best>12.f)order=flat(target);
            V walk{};
            if(!enemy||best>12.f){
                a.route-=dt;
                if(a.route<=0){a.goal=nav_.next(a.at,order);a.route=.38f+float(i%4)*.073f;}
                walk=flat(a.goal-a.at);
                if(len(walk)>.12f){walk=unit(walk)*3.1f;if(!enemy)a.yaw=std::atan2(walk.x,walk.z);}
                else walk={};
            }else walk=right(a.yaw)*(1.55f*std::sin(a.phase*1.7f));
            for(size_t j=0;j<agents.size();++j)if(i!=j&&agents[j].hp>0){
                const auto d=flat(a.at-agents[j].at);const float dist=len(d);
                if(dist>.02f&&dist<1.10f)walk+=d*(2.15f*(1.10f-dist)/dist);
            }
            a.at=moveFree(a.at,walk*dt,.40f);
        }
        for(auto& r:relays){
            int n[]={int(health>0&&len(flat(p-r.p))<4.8f),0};
            for(auto& a:agents)if(a.hp>0&&len(flat(a.at-r.p))<4.8f)++n[a.team];
            r.contested=n[0]&&n[1];
            if(!r.contested&&(n[0]||n[1])){
                const float sign=n[0]?1.f:-1.f;
                r.progress=std::clamp(r.progress+dt*sign*.31f,-1.f,1.f);
                if(r.owner==0&&r.progress<0)r.owner=-1;
                if(r.owner==1&&r.progress>0)r.owner=-1;
                if(r.progress>=.999f)r.owner=0;
                if(r.progress<=-.999f)r.owner=1;
            }
        }
        scoreTick_+=dt;
        if(scoreTick_>=1.15f){scoreTick_-=1.15f;for(auto& r:relays)if(r.owner>=0&&!r.contested)points[r.owner]++;}
        if(points[0]>=100||points[1]>=100||time>=150)
            winner=points[0]==points[1]?2:points[0]>points[1]?0:1;
    }
};
}
