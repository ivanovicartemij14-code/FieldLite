#pragma once
#include "raylib.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include <unordered_map>
#include <cstdint>

namespace flui {
inline constexpr Color Ink{242,243,235,255}, Muted{185,196,185,255}, Steel{204,225,129,255};
inline constexpr Color Blue{145,204,232,255}, Red{245,155,134,255}, Sand{222,200,147,255};
inline constexpr Color Base{15,20,19,255}, Panel{27,35,32,247}, Edge{70,84,76,255};
inline Font regular{}, bold{};
inline float scale=1, margin=0, opacity=1,sweep=0,frameDt=0;
inline bool motion=false;
inline std::unordered_map<std::uint64_t,float> states;
inline float Ease(float t){t=std::clamp(t,0.f,1.f);return 1.f-(1.f-t)*(1.f-t)*(1.f-t);}
inline void Animate(bool enabled,float dt,float age,bool transition) {
    motion=enabled;frameDt=dt;sweep=enabled&&transition?11.f*(1-Ease(age/.24f)):0;
    if(states.size()>360)states.clear();
}
inline float Smooth(std::uint64_t id,float goal) {
    if(!motion)return goal;
    auto& current=states[id];
    current+=(goal-current)*(1.f-std::exp(-frameDt*18.f));
    return current;
}
inline std::uint64_t Control(Rectangle r,unsigned kind) {
    return (std::uint64_t(unsigned(r.x+1600))<<24)^(std::uint64_t(unsigned(r.y+800))<<12)
           ^(std::uint64_t(unsigned(r.width))<<2)^kind;
}
inline Color Mix(Color a,Color b,float t) {
    const auto channel=[t](int x,int y){return static_cast<unsigned char>(x+(y-x)*t);};
    return {channel(a.r,b.r),channel(a.g,b.g),channel(a.b,b.b),channel(a.a,b.a)};
}

inline Color Tint(Color c) { c.a=static_cast<unsigned char>(c.a*opacity); return c; }

inline Font Face(const char* name) {
    std::string file = std::string(GetApplicationDirectory())+"assets/ui/"+name;
    if(!FileExists(file.c_str())) file=std::string("assets/ui/")+name;
    std::vector<int> glyphs;
    for(int cp=32;cp<=255;++cp) glyphs.push_back(cp);
    for(int cp=0x400;cp<=0x52f;++cp) glyphs.push_back(cp);
    for(int cp : {0x2013,0x2014,0x2019,0x2022,0x2026,0x2192,0x2212}) glyphs.push_back(cp);
    auto font=LoadFontEx(file.c_str(),84,glyphs.data(),int(glyphs.size()));
    if(font.texture.id!=GetFontDefault().texture.id && font.texture.id!=0) {
        GenTextureMipmaps(&font.texture);
        SetTextureFilter(font.texture,TEXTURE_FILTER_TRILINEAR);
    }
    return font.texture.id?font:GetFontDefault();
}
inline void Init() { regular=Face("NotoSans-Regular.ttf"); bold=Face("NotoSans-Bold.ttf"); }
inline void Shutdown() {
    if(regular.texture.id!=GetFontDefault().texture.id) UnloadFont(regular);
    if(bold.texture.id!=GetFontDefault().texture.id) UnloadFont(bold);
}
inline Font For(int px,bool strong) { return strong||px>=28 ? bold : regular; }
inline int Width(const char* s,int px,bool strong=false) {
    return int(std::ceil(MeasureTextEx(For(px,strong),s,float(px),.22f).x));
}
inline void Text(const char* s,int x,int y,int px,Color c=Ink,bool strong=false) {
    DrawTextEx(For(px,strong),s,{float(x),float(y)},float(px),.22f,Tint(c));
}
inline void Center(const char* s,int x,int y,int px,Color c=Ink,bool strong=false) {
    Text(s,x-Width(s,px,strong)/2,y,px,c,strong);
}
inline void Rect(Rectangle r,Color c) { DrawRectangleRec(r,Tint(c)); }
inline void Round(Rectangle r,Color c,float radius=.18f) { DrawRectangleRounded(r,radius,6,Tint(c)); }
inline Color Blend(Color base,Color next,float q) {
    q=std::clamp(q,0.f,1.f);
    const auto channel=[q](unsigned char a,unsigned char b){return static_cast<unsigned char>(a+(float(b)-a)*q);};
    return {channel(base.r,next.r),channel(base.g,next.g),channel(base.b,next.b),channel(base.a,next.a)};
}
inline float EaseToward(float current,float target,float speed=14.f) {
    return target+(current-target)*std::exp(-std::clamp(GetFrameTime(),0.f,.1f)*speed);
}
inline void Rule(float x,float y,float w,Color color=Edge) { Rect({x,y,w,1},color); }
inline void SetupCanvas(int w,int h) { scale=std::min(w/1280.f,h/720.f); margin=(w-1280*scale)*.5f; }
inline float Top() { return (GetScreenHeight()-720*scale)*.5f; }
inline void Begin(float fade=1) { opacity=fade; rlPushMatrix(); rlTranslatef(margin,Top()+sweep*scale,0);rlScalef(scale,scale,1); }
inline void End() { rlPopMatrix();opacity=1; }
inline Vector2 Mouse() { const auto p=GetMousePosition();return {(p.x-margin)/scale,(p.y-Top())/scale-sweep}; }
inline Rectangle Physical(Rectangle r) { return {margin+r.x*scale,Top()+(r.y+sweep)*scale,r.width*scale,r.height*scale}; }
inline void PanelBox(Rectangle r) {
    Round(r,Edge,.09f);
    if(r.width>2&&r.height>2) Round({r.x+1,r.y+1,r.width-2,r.height-2},Panel,.09f);
}
inline bool Button(Rectangle r,const char* s,bool active=false,int size=18,bool left=false) {
    const bool hot=CheckCollisionPointRec(Mouse(),r);
    const float enter=Smooth(Control(r,1),hot?1.f:0.f);
    const Color fill=active?Blend({57,68,43,255},{76,90,54,255},enter):
                            Blend({34,42,38,250},{54,64,56,255},enter);
    Round(r,active?Blend(Edge,Steel,.55f):Blend(Edge,{137,152,138,255},enter*.68f));
    if(r.width>2&&r.height>2) Round({r.x+1,r.y+1,r.width-2,r.height-2},fill);
    if(active) Round({r.x+7,r.y+8,3,r.height-16},Steel,.8f);
    const int x=left?int(r.x+18+(motion?enter*3.f:0.f)):int(r.x+(r.width-Width(s,size,active))*.5f);
    Text(s,x,int(r.y+(r.height-size)*.5f-2),size,active?Ink:Blend(Muted,Ink,enter),active);
    return hot&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}
inline bool Toggle(Rectangle r,const char* s,bool& value) {
    const bool clicked=Button(r,s,false,15,true);
    if(clicked)value=!value;
    const Rectangle track{r.x+r.width-53,r.y+(r.height-16)*.5f,35,16};
    Rect(track,value?Color{57,91,105,255}:Color{49,58,65,255});
    Rect({track.x+3.f+17.f*Smooth(Control(r,3),value?1.f:0.f),track.y+3,12,10},value?Steel:Muted);
    return clicked;
}
inline bool Slider(Rectangle r,const char* label,float& v,float low,float high,float steps=0) {
    const auto mouse=Mouse();
    const float endpoint=r.x+r.width-12;
    const Rectangle track{r.x+r.width*.53f,r.y+r.height*.66f,endpoint-(r.x+r.width*.53f),3};
    const Rectangle hit{track.x-7,r.y,track.width+14,r.height};
    static unsigned active=0;
    unsigned id=2166136261u;
    for(const char* p=label;*p;++p) id=(id^static_cast<unsigned char>(*p))*16777619u;
    if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&CheckCollisionPointRec(mouse,hit))active=id;
    if(!IsMouseButtonDown(MOUSE_BUTTON_LEFT))active=0;
    const float old=v;
    if(active==id) {
        float t=std::clamp((mouse.x-track.x)/track.width,0.f,1.f);
        if(steps>0) t=std::round(t*steps)/steps;
        v=low+(high-low)*t;
    }
    Text(label,int(r.x),int(r.y+4),17);
    Text(TextFormat("%.0f",high<=1.5f?v*100:v),int(track.x),int(r.y-4),13,Steel,true);
    Rect(track,Edge);
    const float filled=track.width*std::clamp((v-low)/(high-low),0.f,1.f);
    Rect({track.x,track.y,filled,track.height},Steel);
    Rect({track.x+filled-3,track.y-4,6,11},Ink);
    return std::fabs(v-old)>.0001f;
}
inline void Chevron(float x,float y, Color c=Steel) {
    DrawLineEx({x,y-4},{x+5,y},1.6f,Tint(c));DrawLineEx({x+5,y},{x,y+4},1.6f,Tint(c));
}
inline void Header(const char* category,const char* title,const char* description) {
    Text(category,64,43,14,Steel,true);
    Text(title,64,69,46);
    Text(description,66,134,17,Muted);
    Rule(64,171,1152);
    Rect({64,171,60,2},Steel);
}
}
