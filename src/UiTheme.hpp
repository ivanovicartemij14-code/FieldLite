#pragma once
#include "raylib.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace flui {
inline constexpr Color Ink{237,240,240,255}, Muted{166,179,187,255}, Steel{154,190,204,255};
inline constexpr Color Blue{138,184,207,255}, Red{217,143,130,255}, Sand{202,186,146,255};
inline constexpr Color Base{13,19,25,255}, Panel{23,32,41,245}, Edge{61,76,87,255};
inline Font regular{}, bold{};
inline float scale=1, margin=0, opacity=1;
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
inline void Rule(float x,float y,float w,Color color=Edge) { Rect({x,y,w,1},color); }
inline void SetupCanvas(int w,int h) { scale=std::min(w/1280.f,h/720.f); margin=(w-1280*scale)*.5f; }
inline float Top() { return (GetScreenHeight()-720*scale)*.5f; }
inline void Begin(float fade=1) { opacity=fade; rlPushMatrix(); rlTranslatef(margin,Top(),0);rlScalef(scale,scale,1); }
inline void End() { rlPopMatrix();opacity=1; }
inline Vector2 Mouse() { const auto p=GetMousePosition();return {(p.x-margin)/scale,(p.y-Top())/scale}; }
inline Rectangle Physical(Rectangle r) { return {margin+r.x*scale,Top()+r.y*scale,r.width*scale,r.height*scale}; }
inline void PanelBox(Rectangle r) { Rect(r,Panel); Rule(r.x,r.y,r.width); }
inline bool Button(Rectangle r,const char* s,bool active=false,int size=18,bool left=false) {
    const bool hot=CheckCollisionPointRec(Mouse(),r);
    const Color fill=active?(hot?Color{60,89,102,255}:Color{45,68,81,255}):
                           hot?Color{42,54,65,255}:Color{28,38,47,247};
    Rect(r,fill);
    if(active) Rect({r.x,r.y,3,r.height},Steel);
    const int x=left?int(r.x+18):int(r.x+(r.width-Width(s,size,active))*.5f);
    Text(s,x,int(r.y+(r.height-size)*.5f-2),size,active||hot?Ink:Muted,active);
    return hot&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}
inline bool Toggle(Rectangle r,const char* s,bool& value) {
    const bool clicked=Button(r,s,false,15,true);
    if(clicked)value=!value;
    const Rectangle track{r.x+r.width-53,r.y+(r.height-16)*.5f,35,16};
    Rect(track,value?Color{57,91,105,255}:Color{49,58,65,255});
    Rect({track.x+(value?20.f:3.f),track.y+3,12,10},value?Steel:Muted);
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
}
}
