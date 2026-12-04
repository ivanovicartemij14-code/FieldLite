#pragma once
#include "raylib.h"
#include "UiTheme.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>

namespace fieldlite {

struct CombatHudSettings {
    float scale=1.0f, opacity=.9f;
    bool visible=true, minimap=true, compass=true, feed=true, decorativeMotion=true;
};

struct CombatHudFrame {
    int width=1280,height=720;
    float dt=0, yawRadians=0, health=100, reticleSpread=7, damage=0, ads=0, hit=0, reloadProgress=0;
    int ammo=0,reserve=0,blueScore=0,redScore=0;
    bool reloading=false,automatic=false;
    const char* mapName=nullptr;
    const char* weaponName=nullptr;
    const char* equipment=nullptr;
    const char* scoreLabel=nullptr;
    const char* fireMode=nullptr;
};

class CombatHud {
    struct FeedRow { std::string actor, victim; Color team{}; float age=0; };
    static constexpr Color White{235,238,238,255}, Muted{166,176,178,255};
    static constexpr Color Blue{141,181,198,255}, Red{215,139,130,255};
    static constexpr Color Gold{225,188,136,255}, Teal{178,191,182,255};
    static constexpr Color Dark{24,27,28,220};
    std::array<FeedRow,4> events_{};
    std::size_t count_=0;
    float health_=100, spread_=7, hit_=0, damage_=0;
    bool first_=true;

    static const char* text(const char* x,const char* fallback) {
        return x && *x ? x : fallback;
    }
    static float unit(float x) { return std::clamp(x,0.f,1.f); }
    static Color alpha(Color c,float a) {
        c.a=static_cast<unsigned char>(float(c.a)*unit(a)); return c;
    }
    static void rect(float x,float y,float w,float h,Color c) {
        if(w>0 && h>0) DrawRectangleRec({x,y,w,h},c);
    }
    static void label(const char* v,float x,float y,float sc,float points,Color color) {
        flui::Text(v,int(x),int(y),std::max(9,int(points*sc+.5f)),color,points>=20);
    }
    static int measure(const char* v,float sc,float points) {
        return flui::Width(v,std::max(9,int(points*sc+.5f)),points>=20);
    }
    static void center(const char* v,float x,float y,float sc,float points,Color color) {
        label(v,x-measure(v,sc,points)*.5f,y,sc,points,color);
    }
    static void clipped(const char* v,float x,float y,float max,float sc,float size,Color c) {
        std::string str(v);
        if(measure(str.c_str(),sc,size)>max) {
            do {
                if(str.empty()) return;
                auto last=str.size()-1;
                while(last>0 && (static_cast<unsigned char>(str[last])&0xc0)==0x80) --last;
                str.resize(last);
            } while(measure((str+"...").c_str(),sc,size)>max);
            str+="...";
        }
        label(str.c_str(),x,y,sc,size,c);
    }
    static void panel(Rectangle r,Color accent,float a) {
        DrawRectangleRec(r,alpha(Dark,a*.93f));
        rect(r.x,r.y,r.width,1,alpha(accent,.24f*a));
    }
    static float viewportScale(const CombatHudFrame& v,const CombatHudSettings& s) {
        return std::clamp(std::min(v.width/1280.f,v.height/720.f)*std::clamp(s.scale,.70f,1.35f),.37f,1.6f);
    }

    void compass(float x,float y,float sc,float a,float yaw) const {
        constexpr std::array<const char*,8> names{{"N","NE","E","SE","S","SW","W","NW"}};
        const float deg=std::fmod(yaw*57.2957795f+3600.f,360.f);
        const Rectangle bar{x-132*sc,y,264*sc,31*sc};
        DrawRectangleRounded(bar,.18f,4,alpha(Dark,a*.70f));
        int lo=static_cast<int>(std::floor((deg-55)/5))*5;
        int hi=static_cast<int>(std::ceil((deg+55)/5))*5;
        for(int d=lo;d<=hi;d+=5) {
            const float dx=(d-deg)*2.35f*sc;
            if(std::fabs(dx)>127*sc) continue;
            const int wrap=(d+360)%360;
            const float opacity=a*(1.f-.8f*std::pow(std::fabs(dx)/(132*sc),2.f));
            const float tick=wrap%45==0 ? 7.f : wrap%15==0 ? 4.f : 2.f;
            rect(x+dx,y+16*sc,std::max(1.f,sc),tick*sc,alpha(Muted,opacity));
            if(wrap%45==0) center(names[wrap/45],x+dx,y+3*sc,sc,11,alpha(White,opacity));
        }
        rect(x-.5f*sc,y+14*sc,std::max(1.f,sc),10*sc,alpha(Gold,a));
        char h[12]{};
        std::snprintf(h,sizeof(h),"%03d",int(std::lround(deg))%360);
        center(h,x,y+23*sc,sc,9,alpha(Gold,a));
    }

    void reticle(const CombatHudFrame& v,float sc,float a) const {
        const float x=v.width*.5f,y=v.height*.5f;
        const float gap=spread_*std::min(sc,1.30f);
        const float size=(8.f-3.f*unit(v.ads))*sc, thickness=std::max(1.f,sc);
        auto arm=[&](Vector2 p,Vector2 q) {
            DrawLineEx(p,q,thickness+2,alpha(BLACK,a*.68f));
            DrawLineEx(p,q,thickness,alpha(White,a*(1.f-.28f*unit(v.ads))));
        };
        arm({x-gap-size,y},{x-gap,y}); arm({x+gap,y},{x+gap+size,y});
        arm({x,y-gap-size},{x,y-gap}); arm({x,y+gap},{x,y+gap+size});
        DrawCircleV({x,y},std::max(.7f,sc*.92f),alpha(White,a));
        if(hit_>.02f) {
            for(float i:{-1.f,1.f}) for(float j:{-1.f,1.f}) {
                const float f=13+4*(1-hit_);
                DrawLineEx({x+i*6*sc,y+j*6*sc},{x+i*f*sc,y+j*f*sc},
                           std::max(1.3f,1.6f*sc),alpha(Gold,a*hit_));
            }
        }
        if(damage_>.02f) {
            const float t=23*sc;
            const auto ink=alpha(Red,damage_*a*.61f), clear=alpha(Red,0);
            DrawRectangleGradientV(0,0,v.width,int(t)+1,ink,clear);
            DrawRectangleGradientV(0,v.height-int(t)-1,v.width,int(t)+1,clear,ink);
            DrawRectangleGradientH(0,0,int(t)+1,v.height,ink,clear);
            DrawRectangleGradientH(v.width-int(t)-1,0,int(t)+1,v.height,clear,ink);
        }
    }

    void feed(float x,float y,float sc,float a,bool motion) const {
        const float maxW=270*sc;
        for(std::size_t i=0;i<count_;++i) {
            const auto& row=events_[i];
            const float in=motion?unit(row.age*9):1.f, out=motion?unit((5.5f-row.age)*1.25f):1.f;
            const float level=a*in*out;
            if(level<=0) continue;
            const float width=std::min(maxW,(34+std::min(16,int(row.actor.size()))*7+
                               std::min(16,int(row.victim.size()))*7)*sc);
            const float left=x-width+(1.f-in)*12*sc;
            const float h=22*sc;
            panel({left,y,width,h},row.team,level);
            const float mid=width*.51f;
            clipped(row.actor.c_str(),left+8*sc,y+5*sc,mid-16*sc,sc,11,alpha(row.team,level));
            center(">",left+mid,y+4*sc,sc,12,alpha(Gold,level));
            clipped(row.victim.c_str(),left+mid+9*sc,y+5*sc,width-mid-12*sc,sc,11,alpha(White,level));
            y+=h+4*sc;
        }
    }

public:
    void Reset() { *this=CombatHud{}; }

    void AddFeed(const char* actor,const char* victim,Color color) {
        count_=std::min(count_+1,events_.size());
        for(std::size_t i=count_-1;i>0;--i) events_[i]=std::move(events_[i-1]);
        events_[0]={std::string(text(actor,"Unknown")).substr(0,36),
                    std::string(text(victim,"Unknown")).substr(0,36),color,0};
    }

    Rectangle MinimapRect(const CombatHudFrame& v,const CombatHudSettings& s) const {
        if(!s.visible || !s.minimap || s.opacity<=.01f) return {};
        const float sc=viewportScale(v,s);
        const float gap=18*sc, size=124*sc;
        return {gap,v.height-gap-(50+8)*sc-size,size,size};
    }

    void Draw(const CombatHudFrame& v,const CombatHudSettings& s) {
        if(v.width<=0 || v.height<=0) return;
        const float dt=std::clamp(v.dt,0.f,.1f);
        if(first_) { health_=v.health; first_=false; }
        health_+=(v.health-health_)*unit(dt*10);
        spread_+=(std::clamp(v.reticleSpread,1.5f,30.f)-spread_)*unit(dt*16);
        hit_=std::max(unit(v.hit),hit_-dt*5);
        damage_=std::max(unit(v.damage),damage_-dt*2);
        for(std::size_t i=0;i<count_;++i) events_[i].age+=dt;
        while(count_ && events_[count_-1].age>=5.5f) --count_;
        if(!s.visible) return;
        const float sc=viewportScale(v,s),a=unit(s.opacity);
        if(a<=.01f) return;
        const float x=v.width*.5f, pad=18*sc;
        const float bot=v.height-pad;
        const float h=50*sc,leftW=124*sc,rightW=186*sc;
        const Color hp=health_<=28 ? Red : health_<=58 ? Gold : Teal;
        char b[48]{};

        // Keep the essentials at the peripheral edges of the view.
        panel({pad,bot-h,leftW,h},hp,a);
        label("HEALTH",pad+9*sc,bot-39*sc,sc,10,alpha(Muted,a));
        std::snprintf(b,sizeof(b),"%d",int(std::round(std::clamp(health_,0.f,100.f))));
        label(b,pad+leftW-9*sc-measure(b,sc,23),bot-43*sc,sc,23,alpha(White,a));
        rect(pad+9*sc,bot-13*sc,leftW-18*sc,3*sc,alpha(Muted,.22f*a));
        rect(pad+9*sc,bot-13*sc,(leftW-18*sc)*unit(health_/100.f),3*sc,alpha(hp,a));

        const float xr=v.width-rightW-pad;
        const Color ammoColor=(v.ammo<5 ? Gold : White);
        const char* mode=text(v.fireMode,v.automatic?"AUTO":"SEMI");
        panel({xr,bot-h,rightW,h},v.ammo<5 ? Gold : Muted,a);
        const float modeWidth=measure(mode,sc,10);
        clipped(text(v.weaponName,"PRIMARY"),xr+9*sc,bot-43*sc,rightW-26*sc-modeWidth,sc,11,alpha(White,a));
        label(mode,xr+rightW-9*sc-modeWidth,bot-43*sc,sc,10,alpha(Muted,a));
        std::snprintf(b,sizeof(b),"%02d",std::max(0,v.ammo));
        label(b,xr+9*sc,bot-29*sc,sc,22,alpha(ammoColor,a));
        const float ammoText=measure(b,sc,22);
        std::snprintf(b,sizeof(b),"/ %d",std::max(0,v.reserve));
        const float reserveText=measure(b,sc,13);
        label(b,xr+14*sc+ammoText,bot-24*sc,sc,13,alpha(Muted,a));
        const float eqLeft=xr+21*sc+ammoText+reserveText;
        const char* equipment=v.reloading?"RELOADING":v.equipment;
        if(equipment && *equipment)
            clipped(equipment,eqLeft,bot-21*sc,xr+rightW-8*sc-eqLeft,sc,10,alpha(v.reloading?Gold:Muted,a));
        if(v.reloading)
            rect(xr+9*sc,bot-4*sc,(rightW-18*sc)*unit(v.reloadProgress),2*sc,alpha(Gold,a));

        const float sy=pad+(s.compass ? 35*sc : 0);
        const float sw=132*sc;
        panel({x-sw*.5f,sy,sw,21*sc},Muted,a*.85f);
        std::snprintf(b,sizeof(b),"%d",std::max(0,v.blueScore));
        label(b,x-sw*.5f+8*sc,sy+4*sc,sc,12,alpha(Blue,a));
        std::snprintf(b,sizeof(b),"%d",std::max(0,v.redScore));
        label(b,x+sw*.5f-8*sc-measure(b,sc,12),sy+4*sc,sc,12,alpha(Red,a));
        center(text(v.scoreLabel,"TICKETS"),x,sy+5*sc,sc,10,alpha(Muted,a));
        if(s.compass) compass(x,pad,sc,a,v.yawRadians);

        const Rectangle map=MinimapRect(v,s);
        if(map.width>0) {
            const Color edge=alpha(Muted,.40f*a);
            rect(map.x,map.y-1,map.width,1,edge);
            rect(map.x,map.y+map.height,map.width,1,edge);
            rect(map.x-1,map.y,1,map.height,edge);
            rect(map.x+map.width,map.y,1,map.height,edge);
            const float nameY=map.y-20*sc;
            rect(map.x,nameY,map.width,16*sc,alpha(Dark,a*.88f));
            clipped(text(v.mapName,"FIELDLITE"),map.x+5*sc,nameY+3*sc,map.width-10*sc,sc,10,alpha(White,a));
        }
        if(s.feed) feed(v.width-pad,pad+3*sc,sc,a,s.decorativeMotion);
        reticle(v,sc,a);
    }
};

} // namespace fieldlite

