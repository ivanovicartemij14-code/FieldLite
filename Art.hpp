#pragma once
#include "Game.hpp"
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <array>
#include <cstring>
#include <vector>

namespace bw {
inline Vector3 rv(V p){return {p.x,p.y,p.z};}
inline constexpr Color blue{142,203,212,255},amber{242,173,116,255},ink{235,241,239,255};
inline constexpr Color concrete{108,130,131,255},iron{64,84,86,255},rust{144,76,45,255};
struct Vertex{Vector3 p,n;Color color;};
struct MeshDraft {
    std::vector<Vertex> data;
    void tri(Vector3 a,Vector3 b,Vector3 c,Color co){
        const auto n=Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b,a),Vector3Subtract(c,a)));
        data.insert(data.end(),{{a,n,co},{b,n,co},{c,n,co}});
    }
    void quad(Vector3 a,Vector3 b,Vector3 c,Vector3 d,Color co){tri(a,b,c,co);tri(a,c,d,co);}
    void box(Vector3 p,Vector3 s,Color co){
        const float l=p.x-s.x*.5f,r=p.x+s.x*.5f,b=p.y-s.y*.5f,t=p.y+s.y*.5f,n=p.z-s.z*.5f,f=p.z+s.z*.5f;
        quad({l,b,f},{r,b,f},{r,t,f},{l,t,f},co);quad({r,b,n},{l,b,n},{l,t,n},{r,t,n},co);
        quad({l,b,n},{l,b,f},{l,t,f},{l,t,n},co);quad({r,b,f},{r,b,n},{r,t,n},{r,t,f},co);
        quad({l,t,n},{l,t,f},{r,t,f},{r,t,n},co);quad({l,b,f},{l,b,n},{r,b,n},{r,b,f},co);
    }
    void paved(float left,float right,float near,float far,float y,Color color) {
        const int nx=std::max(1,int(std::ceil((right-left)/1.55f)));
        const int nz=std::max(1,int(std::ceil((far-near)/1.55f)));
        const auto make=[&](int i,int j){
            const float x=left+(right-left)*i/nx,z=near+(far-near)*j/nz;
            float shade=0;
            for(float q:{-.65f,0.f,.65f})shade+=(cover({x+q,y+.07f,z-q*.38f},unit({-.72f,.22f,.37f}),49.f)<48.9f);
            const float f=1-shade*.107f;
            return Vertex{{x,y,z},{0,1,0},{static_cast<unsigned char>(color.r*f),
                static_cast<unsigned char>(color.g*f),static_cast<unsigned char>(std::min(255.f,color.b*(f+shade*.027f))),color.a}};
        };
        std::vector<Vertex> grid;
        const int stride=nx+1;
        grid.reserve(size_t(stride)*(nz+1));for(int j=0;j<=nz;++j)for(int i=0;i<=nx;++i)grid.push_back(make(i,j));
        for(int j=0;j<nz;++j)for(int i=0;i<nx;++i){
            const int a=j*stride+i,b=a+stride,c=b+1,d=a+1;
            data.insert(data.end(),{grid[a],grid[b],grid[c],grid[a],grid[c],grid[d]});
        }
    }

    // Round-corner section with beveled faces, used for hulls and industrial rails.
    void hull(Vector3 p,Vector3 s,float edge,Color co) {
        const float x=s.x*.5f,y=s.y*.5f,n=p.z-s.z*.5f,f=p.z+s.z*.5f;
        edge=std::min({edge,x*.82f,y*.82f});
        const float poly[8][2]={{-x+edge,-y},{x-edge,-y},{x,-y+edge},{x,y-edge},
            {x-edge,y},{-x+edge,y},{-x,y-edge},{-x,-y+edge}};
        for(int i=0;i<8;i++){
            const int j=(i+1)%8;
            const Vector3 a{p.x+poly[i][0],p.y+poly[i][1],n},b{p.x+poly[j][0],p.y+poly[j][1],n};
            auto c=b,d=a;c.z=f;d.z=f;
            quad(b,a,d,c,co);
            tri({p.x,p.y,f},d,c,co);tri({p.x,p.y,n},b,a,co);
        }
    }
    Model finish(Shader shader)const{
        Mesh m{};
        m.vertexCount=int(data.size());m.triangleCount=m.vertexCount/3;
        m.vertices=(float*)MemAlloc(sizeof(float)*data.size()*3);
        m.normals=(float*)MemAlloc(sizeof(float)*data.size()*3);
        m.colors=(unsigned char*)MemAlloc(data.size()*4);
        for(size_t i=0;i<data.size();++i){
            const auto v=data[i];std::memcpy(&m.vertices[i*3],&v.p,sizeof(Vector3));
            std::memcpy(&m.normals[i*3],&v.n,sizeof(Vector3));
            std::memcpy(&m.colors[i*4],&v.color,sizeof(Color));
        }
        UploadMesh(&m,false);
        auto model=LoadModelFromMesh(m);
        if(shader.id)model.materials[0].shader=shader;
        return model;
    }
};
inline Color material(Color c,unsigned char m){c.a=m;return c;}
inline void wall(MeshDraft& a,const Solid& s){
    const auto p=rv(s.center),d=rv(s.size);
    if(s.style==2){
        a.hull(p,d,.12f,material({114,136,135,255},41));
        const int slots=std::max(2,int(d.x/1.1f));
        for(int i=0;i<slots;i++){
            const float x=p.x+(float(i+.5f)/slots-.5f)*d.x;
            a.box({x,p.y+.01f,p.z-d.z*.5f-.024f},{.022f,d.y*.72f,.046f},material(iron,24));
        }
        a.box({p.x,p.y+d.y*.5f+.026f,p.z},{d.x+.08f,.055f,d.z+.08f},material({147,163,160,255},25));
    }else{
        const bool hangar=s.style==0;
        a.box(p,d,material(hangar?concrete:iron,26));
        const float top=p.y+d.y*.5f,z=p.z-d.z*.5f;
        a.box({p.x,top+.12f,p.z},{d.x+.52f,.25f,d.z+.52f},material({134,151,147,255},26));
        const int n=std::max(2,int(d.x/2.5f));
        for(int i=0;i<n;++i){
            const float x=p.x+((i+.5f)/n-.5f)*d.x;
            // Recesses framed by deep sills and oxidized ribs.
            if(hangar){
                a.box({x,top-1.10f,z-.035f},{d.x/n*.73f,.88f,.09f},material({43,68,76,255},90));
                a.box({x,top-1.55f,z-.13f},{d.x/n*.78f,.11f,.27f},material({177,186,171,255},25));
                a.box({x,top-1.09f,z-.13f},{.045f,.84f,.12f},material(iron,22));
            } else {
                a.box({x,p.y,z-.04f},{.15f,d.y*.94f,.19f},material({93,108,105,255},25));
            }
        }
        a.box({p.x,p.y-d.y*.18f,z-.055f},{d.x*.98f,.15f,.12f},material(rust,24));
        if(hangar){
            const float x=p.x+d.x*.20f;
            a.box({x,1.43f,z-.14f},{2.54f,2.88f,.26f},material({42,58,56,255},26));
            a.box({x,2.98f,z-.24f},{2.87f,.11f,.34f},material({149,189,173,255},220));
            a.box({p.x-d.x*.4f,top+.41f,p.z+d.z*.20f},{2.8f,.55f,3.8f},material(iron,25));
            a.box({p.x-d.x*.4f,top+.97f,p.z+d.z*.20f},{1.6f,.63f,2.7f},material({86,105,100,255},30));
        }
        for(float side:{-1.f,1.f}){
            const float xx=p.x+side*(d.x*.5f+.032f);
            for(float frac:{-.31f,.0f,.31f}){
                a.box({xx,p.y+d.y*.28f,p.z+d.z*frac},{.075f,.57f,1.12f},material({63,89,92,255},90));
                a.box({xx,p.y+d.y*.28f-.27f,p.z+d.z*frac},{.145f,.08f,1.26f},material({155,171,161,255},26));
            }
        }
    }
}
inline void rocks(MeshDraft& a,Vector3 c,float sx,float sy,float sz,int seed){
    const Color col=material({88,109,110,255},35);
    std::array<Vector3,7> bottom{},mid{},top{};
    for(int i=0;i<7;i++){
        const float t=float(i)*2*pi/7,noise=.9f+.16f*std::sin(float(i+seed)*5.31f);
        const float x=std::cos(t)*sx*noise,z=std::sin(t)*sz*noise;
        bottom[i]={c.x+x,c.y-.24f,c.z+z};
        mid[i]={c.x+x*.91f,c.y+sy*(.46f+.13f*std::sin(float(i+seed))),c.z+z*.91f};
        top[i]={c.x+x*.44f-sx*.14f,c.y+sy*(.86f+.12f*std::cos(float(i*2+seed))),c.z+z*.45f};
    }
    for(int i=0;i<7;i++){const int j=(i+1)%7;a.quad(bottom[i],bottom[j],mid[j],mid[i],col);a.quad(mid[i],mid[j],top[j],top[i],col);a.tri(top[i],top[j],{c.x-sx*.13f,c.y+sy*.96f,c.z},col);}
}
inline MeshDraft harbor(){
    MeshDraft a;
    // Ground transitions are real disjoint surfaces, with subtle paint markings.
    a.paved(-35,34,-52,55,-.04f,material({91,111,113,255},54));
    a.paved(-6,6,-50,52,-.015f,material({67,88,92,255},65));
    a.paved(-35,-6,-7,2,-.011f,material({68,88,93,255},65));
    a.paved(6,33,-7,2,-.011f,material({68,88,93,255},65));
    a.box({-35,-.52f,1},{1.3f,1.48f,106},material({126,147,142,255},31));
    a.box({-39,-.62f,4},{7.8f,1.1f,81},material({105,128,127,255},32));
    for(int i=-5;i<=5;++i){
        const float z=i*8.f;
        a.box({-42.75f,.39f,z},{.17f,1.9f,.19f},material(iron,25));
        a.box({-42.75f,1.32f,z},{.13f,.13f,7.86f},material(iron,25));
        if(i%2==0)a.box({-43.f,.28f,z+1.35f},{.59f,.61f,.52f},material(rust,27));
        if(i!=0)a.box({0,.007f,z+3.1f},{.16f,.018f,3.25f},material({181,183,141,255},24));
    }
    for(float side:{-1.f,1.f}){
        a.box({side*5.2f,.008f,20.0f},{.095f,.017f,55},material({156,172,159,255},25));
        a.box({side*5.2f,.008f,-30},{.095f,.017f,38},material({156,172,159,255},25));
    }
    for(auto& o:solids)wall(a,o);
    // Harbour gantries and relay pylons give the level distinct silhouettes.
    for(float z:{-25.f,26.f}){
        const float x=-36.8f;
        for(float offset:{-3.1f,3.1f}){
            a.hull({x,5.6f,z+offset},{.94f,11.4f,1.05f},.12f,material(rust,25));
            a.hull({x-1.1f,.35f,z+offset},{3.2f,.75f,1.85f},.1f,material(iron,22));
        }
        a.hull({x-3.5f,11.05f,z},{14.1f,.85f,6.83f},.16f,material(rust,27));
        a.box({x-7.5f,10.45f,z},{3.14f,.54f,4.36f},material(iron,26));
        a.box({x-8.6f,8.05f,z+1.5f},{.055f,4.9f,.055f},material(iron,28));
        a.box({x-8.6f,5.6f,z+1.5f},{1.08f,.42f,1.15f},material(iron,29));
    }
    for(float x:{-29.f,-3.f,27.f})for(float z:{-37.f,21.f,41.f}){
        a.box({x,2.65f,z},{.12f,5.35f,.13f},material(iron,23));
        a.box({x,5.3f,z},{.65f,.14f,.45f},material({197,223,202,255},232));
    }
    for(int i=0;i<15;i++)rocks(a,{37.f+std::sin(i*4.12f)*2.6f,-.2f,-49.f+i*7.3f},
                                       4.7f,3.5f+i%4*1.7f,5.9f,i);
    for(int i=0;i<14;i++)rocks(a,{-9.f+i*7.5f,-.7f,57.f+std::sin(float(i))*3.f},6.6f,4.3f+i%5*2.7f,7.2f,i);
    for(int i=0;i<7;i++)rocks(a,{-87.f+i*7.7f,-1,88.f+i*2.1f},9.0f,9.3f+i%4*3.1f,10.6f,i);
    return a;
}
inline MeshDraft equipment(int k){
    MeshDraft a;
    const auto dark=material({34,48,53,255},27),steel=material({86,111,119,255},27),
               edge=material({159,179,174,255},65),stripe=material({193,124,70,255},27),
               glow=material({132,222,210,255},234);
    if(k==0){
        a.hull({0,0,.06f},{.179f,.195f,.85f},.041f,dark);
        a.hull({0,.02f,.19f},{.164f,.126f,.60f},.036f,steel);
        a.hull({0,.0f,.53f},{.09f,.092f,.27f},.020f,dark);
        a.hull({0,0,.64f},{.109f,.104f,.105f},.023f,edge);
        a.hull({0,-.126f,-.024f},{.100f,.215f,.185f},.024f,dark);
        a.hull({0,-.112f,-.26f},{.096f,.190f,.13f},.024f,steel);
        a.hull({0,.016f,-.44f},{.144f,.112f,.20f},.025f,dark);
        a.hull({0,.104f,.037f},{.108f,.041f,.344f},.012f,edge);
        a.box({0,.181f,.064f},{.129f,.023f,.058f},steel);
        for(float x:{-.060f,.060f}) a.box({x,.147f,.064f},{.019f,.072f,.058f},steel);
        a.box({0,.145f,.093f},{.010f,.012f,.008f},glow);
        for(float x:{-.087f,.087f}){
            a.box({x,.010f,.197f},{.011f,.023f,.288f},stripe);
            for(int i=0;i<5;++i)a.box({x*1.016f,-.020f,.13f+i*.049f},{.013f,.024f,.014f},dark);
        }
    }else{
        a.hull({0,.027f,.08f},{.152f,.171f,.54f},.034f,steel);
        a.hull({0,.049f,.299f},{.119f,.119f,.177f},.028f,edge);
        a.hull({0,-.112f,-.125f},{.125f,.261f,.172f},.028f,dark);
        a.hull({0,-.003f,.025f},{.163f,.098f,.442f},.016f,dark);
        a.hull({0,.124f,-.074f},{.115f,.028f,.073f},.012f,edge);
        a.hull({0,.102f,.309f},{.042f,.047f,.045f},.012f,glow);
        for(float x:{-.076f,.076f})a.box({x,.055f,.05f},{.009f,.019f,.295f},stripe);
    }
    return a;
}

inline std::array<MeshDraft,4> operative(int team){
    std::array<MeshDraft,4> s;
    const auto cloth=material(team==0?Color{59,82,79,255}:Color{82,73,65,255},33),
               plate=material({69,93,91,255},34),dark=material({31,48,50,255},49),
               steel=material({126,143,134,255},45),
               marking=material(team==0?Color{117,188,199,255}:Color{202,131,84,255},96);
    auto& trunk=s[0];
    trunk.hull({0,1.04f,0},{.43f,.48f,.34f},.12f,cloth);
    trunk.hull({0,1.35f,0},{.58f,.52f,.40f},.12f,cloth);
    trunk.hull({0,1.35f,.177f},{.48f,.43f,.175f},.06f,plate);
    trunk.hull({0,1.35f,-.21f},{.44f,.42f,.18f},.065f,dark);
    trunk.box({0,1.48f,.273f},{.285f,.06f,.024f},marking);
    for(int i=-1;i<=1;++i){
        trunk.hull({i*.135f,1.22f,.28f},{.112f,.22f,.11f},.023f,dark);
        trunk.box({i*.135f,1.286f,.344f},{.091f,.030f,.012f},steel);
    }
    for(float side:{-1.f,1.f}){
        trunk.hull({side*.252f,1.14f,.02f},{.14f,.18f,.19f},.032f,plate);
        trunk.box({side*.177f,1.43f,-.309f},{.046f,.39f,.016f},steel);
    }
    trunk.hull({0,1.05f,.009f},{.493f,.11f,.40f},.04f,dark);
    auto& helmet=s[1];
    helmet.hull({0,.028f,0},{.354f,.32f,.353f},.085f,plate);
    helmet.hull({0,-.078f,.044f},{.281f,.14f,.231f},.043f,cloth);
    helmet.hull({0,.06f,.159f},{.339f,.105f,.089f},.035f,dark);
    helmet.hull({0,.077f,.205f},{.288f,.048f,.025f},.017f,marking);
    helmet.box({0,.061f,.223f},{.07f,.010f,.008f},material({167,220,207,255},218));
    for(float side:{-1.f,1.f}){
        helmet.hull({side*.183f,.012f,.02f},{.062f,.139f,.158f},.021f,steel);
        helmet.box({side*.203f,.064f,-.024f},{.018f,.017f,.057f},dark);
    }
    auto& limb=s[2];
    limb.hull({0,-.13f,0},{.23f,.25f,.245f},.071f,cloth);
    limb.hull({0,-.32f,.017f},{.188f,.22f,.188f},.055f,plate);
    limb.hull({0,-.28f,.101f},{.146f,.117f,.083f},.027f,dark);
    limb.hull({0,-.48f,.066f},{.205f,.139f,.30f},.038f,dark);
    limb.box({0,-.504f,.084f},{.193f,.02f,.249f},steel);
    auto& arms=s[3];
    for(float side:{-1.f,1.f}){
        arms.hull({side*.303f,1.34f,.03f},{.176f,.211f,.26f},.067f,cloth);
        arms.hull({side*.286f,1.218f,.20f},{.158f,.188f,.34f},.050f,plate);
        arms.hull({side*.158f,1.192f,.363f},{.139f,.112f,.141f},.039f,dark);
    }
    arms.hull({0,1.235f,.37f},{.125f,.133f,.54f},.022f,dark);
    arms.hull({0,1.235f,.67f},{.074f,.084f,.12f},.021f,steel);
    arms.box({0,1.301f,.512f},{.060f,.026f,.115f},marking);
    return s;
}

inline const char* worldVS=R"GLSL(#version 330
in vec3 vertexPosition; in vec4 vertexColor; in vec3 vertexNormal;
uniform mat4 mvp; uniform mat4 matModel; uniform mat4 matNormal;
out vec3 worldPos; out vec3 norm; out vec4 paint;
void main(){
 worldPos=(matModel*vec4(vertexPosition,1)).xyz;
 norm=normalize((matNormal*vec4(vertexNormal,0)).xyz);
 paint=vertexColor;gl_Position=mvp*vec4(vertexPosition,1);
})GLSL";
inline const char* worldFS=R"GLSL(#version 330
in vec3 worldPos; in vec3 norm; in vec4 paint;
uniform vec3 eye; uniform float clock; uniform float closeModel;
out vec4 finalColor;
float hash(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);}
float nos(vec2 p){vec2 i=floor(p),f=fract(p); f=f*f*(3.-2.*f); return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),mix(hash(i+vec2(0,1)),hash(i+vec2(1,1)),f.x),f.y);}
vec3 sun=normalize(vec3(-.72,.22,.37));
void main(){
 vec3 n=normalize(norm),p=worldPos,v=normalize(eye-p);
 float fog=1.-exp(-length(eye-p)*.0061);
 vec2 uv=abs(n.y)>.65?p.xz:(abs(n.x)>.65?p.zy:p.xy);
 float soil=.75+.21*nos(uv*.78)+.13*nos(uv*11.);
 float damp=smoothstep(.43,.7,nos(uv*.27))*smoothstep(.48,.60,paint.a);
 float facing=max(0.,dot(n,sun));
 float metal=pow(max(0.,dot(normalize(v+sun),n)),30.);
 float grain=(hash(floor(uv*142.))-.5)*.045;
 vec3 tint=paint.rgb*(soil+grain);
 if(abs(n.y)>.8 && p.y<.03&&closeModel<.5){
   vec2 panel=abs(fract(uv/vec2(5.,4.)+.5)-.5);
   float grout=smoothstep(.476,.50,max(panel.x,panel.y));
   tint*=1.-grout*.25;
   damp=max(damp,.50*smoothstep(.52,.77,nos(uv*.35)));
 }
 vec3 rgb=tint*(vec3(.65,.80,.85)+vec3(.44,.30,.15)*facing);
 rgb+=metal*(.10+.35*damp)*vec3(.97,.72,.44);
 rgb=mix(rgb,rgb*.79+vec3(.03,.07,.07),damp*.6);
 if(paint.a>.78)rgb=paint.rgb*1.35;
 else if(paint.a>.30&&paint.a<.42){
  float reflect=pow(1.-clamp(abs(dot(n,v)),0.,1.),2.);
  rgb=mix(rgb,vec3(.32,.45,.47),.12+reflect*.47);
 }
 if(closeModel<.5) {
    float lamps=0.;vec2 fixture[5]=vec2[](vec2(11.2,-2.),vec2(-29,21),vec2(-3,41),vec2(27,-37),vec2(-3,21));
    for(int i=0;i<5;++i){
      vec3 delta=vec3(fixture[i].x,4.7,fixture[i].y)-p;
      float sq=dot(delta,delta);
      lamps+=.63*max(0.,dot(n,normalize(delta)))*max(0.,1.-sq/74.)/(1.+sq*.053);
    }
    rgb+=lamps*vec3(.40,.27,.14);
    rgb=mix(rgb,vec3(.44,.55,.57),fog*.73);
 }
 finalColor=vec4(clamp(rgb,0.,1.),1.);
})GLSL";
inline const char* skyFS=R"GLSL(#version 330
in vec2 fragTexCoord; out vec4 finalColor;
uniform vec2 viewport;uniform vec3 viewF;uniform vec3 viewR;uniform vec3 viewU;uniform float zoom;uniform float clock;
float h(vec2 p){return fract(sin(dot(p,vec2(174.2,294.5)))*42758.3);}
float n(vec2 p){vec2 a=floor(p),t=fract(p); t=t*t*(3.-2.*t);return mix(mix(h(a),h(a+vec2(1.,0.)),t.x),mix(h(a+vec2(0.,1.)),h(a+1.),t.x),t.y);}
float f(vec2 p){return n(p)*.58+n(p*2.08)*.27+n(p*4.17)*.10+n(p*8.15)*.05;}
void main(){
 vec2 uv=2.*gl_FragCoord.xy/viewport-1.;
 vec3 d=normalize(viewF+zoom*(viewR*uv.x*viewport.x/viewport.y+viewU*uv.y));
 vec3 sun=normalize(vec3(-.72,.22,.37));float dp=clamp(dot(d,sun),0.,1.);
 float y=max(0.,d.y);
 vec3 base=mix(vec3(.64,.73,.72),vec3(.12,.25,.35),pow(y,.45));
 base=mix(base,vec3(.31,.43,.48),smoothstep(.0,.13,-d.y));
 base+=vec3(.39,.20,.07)*pow(dp,12.)*.66;
 if(d.y>0.){
   vec2 p=d.xz/(d.y+.27)*vec2(3.2,6.6)+vec2(clock*.013,19.1);
   float fog=smoothstep(.10,.18,d.y),w=f(p+15.3),v=f(p*1.08+w*1.4);
   float coverage=smoothstep(.42,.64,v)*fog;
   vec3 shade=mix(vec3(.23,.36,.44),vec3(.69,.70,.65),smoothstep(.46,.79,v)+.13*pow(dp,8.));
   base=mix(base,shade,coverage*.91);
   base+=vec3(.59,.29,.12)*smoothstep(.99966,.99988,dp);
 }
 finalColor=vec4(base,1.);
})GLSL";
inline const char* seaFS=R"GLSL(#version 330
in vec3 worldPos;in vec3 norm;in vec4 paint;
uniform vec3 eye;uniform float clock;out vec4 finalColor;
void main(){
 vec2 p=worldPos.xz;
 float swell=sin(p.y*.083+p.x*.18)*1.67+cos(p.x*.097+p.y*.11)*1.34;
 float waves=sin(p.x*.42+p.y*.52+clock*1.31+swell)*.43+sin(p.x*1.21-p.y*.39-clock*.88+swell*2.)*.26+sin(p.y*2.3+p.x*.64+clock*2.1)*.11;
 float atten=1.-smoothstep(20.,115.,length(eye-worldPos));
 vec3 n=normalize(vec3(waves*.15*atten,1.,sin(p.x*.7+clock-p.y*.9+swell)*.077*atten));
 vec3 ray=normalize(worldPos-eye),d=reflect(ray,n);
 float fr=pow(1.-max(0.,dot(-ray,n)),3.);
 vec3 sky=mix(vec3(.56,.66,.66),vec3(.20,.35,.44),clamp(d.y*2.,0.,1.));
 vec3 rgb=mix(vec3(.115,.252,.293)+vec3(.020,.031,.034)*waves*atten,sky,fr*.75);
 vec3 sun=normalize(vec3(-.72,.22,.37));
 rgb+=vec3(.53,.36,.16)*pow(max(0.,dot(d,sun)),80.)*.63;
 float foam=(1.-smoothstep(.01,.11,abs(p.x+43.+waves*.85)))*(1.-smoothstep(29.,42.,abs(p.y)));
 rgb+=foam*.22;
 finalColor=vec4(rgb,1.);
})GLSL";
inline const char* postFS=R"GLSL(#version 330
in vec2 fragTexCoord;uniform sampler2D texture0;uniform vec2 frameSize;out vec4 finalColor;
void main(){
 vec2 uv=fragTexCoord;
 vec3 c=texture(texture0,uv).rgb;
 vec3 soft=(texture(texture0,uv+vec2(4,0)/frameSize).rgb+texture(texture0,uv-vec2(4,0)/frameSize).rgb+
            texture(texture0,uv+vec2(0,4)/frameSize).rgb+texture(texture0,uv-vec2(0,4)/frameSize).rgb)*.25;
 c+=max(soft-vec3(.67),0.)*.29;
 c=(c-.45)*1.07+.45;
 float v=dot(uv-.5,uv-.5);
 c*=1.-v*.20;
 finalColor=vec4(clamp(c,0.,1.),1.);
})GLSL";

class Scene{
    Shader world_{},sea_{},sky_{},post_{};
    Model coast_{},water_{},weapon_[2]{};
    Model people_[2][4]{};
    RenderTexture2D screen_{},view_{};
    int sw_=0,sh_=0;
    static void vec(Shader s,const char* k,Vector3 v){SetShaderValue(s,GetShaderLocation(s,k),&v,SHADER_UNIFORM_VEC3);}
    static void number(Shader s,const char* k,float v){SetShaderValue(s,GetShaderLocation(s,k),&v,SHADER_UNIFORM_FLOAT);}
    static void pair(Shader s,const char* k,Vector2 v){SetShaderValue(s,GetShaderLocation(s,k),&v,SHADER_UNIFORM_VEC2);}
    static void fix(Shader s){s.locs[SHADER_LOC_MATRIX_MODEL]=GetShaderLocation(s,"matModel");s.locs[SHADER_LOC_MATRIX_NORMAL]=GetShaderLocation(s,"matNormal");}
    bool resize(int w,int h){
        if(w==sw_&&h==sh_&&screen_.id)return true;
        if(screen_.id)UnloadRenderTexture(screen_);
        if(view_.id)UnloadRenderTexture(view_);
        sw_=w;sh_=h;screen_=LoadRenderTexture(w,h);view_=LoadRenderTexture(w,h);
        if(screen_.id)SetTextureFilter(screen_.texture,TEXTURE_FILTER_BILINEAR);
        if(view_.id)SetTextureFilter(view_.texture,TEXTURE_FILTER_BILINEAR);
        return screen_.id&&view_.id;
    }
    void sky(Camera3D camera,int w,int h,float clock){
        const auto f=Vector3Normalize(Vector3Subtract(camera.target,camera.position));
        const auto r=Vector3Normalize(Vector3CrossProduct(f,camera.up));
        const auto u=Vector3CrossProduct(r,f);
        BeginShaderMode(sky_);pair(sky_,"viewport",{float(w),float(h)});vec(sky_,"viewF",f);
        vec(sky_,"viewR",r);vec(sky_,"viewU",u);number(sky_,"zoom",std::tan(camera.fovy*DEG2RAD*.5f));
        number(sky_,"clock",clock);DrawRectangle(0,0,w,h,WHITE);EndShaderMode();
    }
    void actors(const Game& g,float clock){
        for(const auto& a:g.agents)if(a.hp>0){
            const auto p=rv(a.at);
            DrawCircle3D({p.x,.01f,p.z},.52f,{1,0,0},90,Fade(BLACK,.20f));
            rlPushMatrix();rlTranslatef(p.x,0,p.z);rlRotatef(a.yaw*RAD2DEG,0,1,0);
            auto& kit=people_[a.team];
            const float stride=std::sin(a.phase*8.55f);
            DrawModel(kit[0],{0,.011f*std::cos(a.phase*17),0},1,WHITE);
            DrawModel(kit[1],{0,1.69f,.025f},1,WHITE);
            for(float side:{-1.f,1.f}){
                rlPushMatrix();rlTranslatef(side*.168f,.55f,0);rlRotatef(stride*side*22.f,1,0,0);
                DrawModel(kit[2],{},1,WHITE);rlPopMatrix();
            }
            DrawModel(kit[3],{0,0,-a.shootTime*.31f},1,WHITE);
            if(a.shootTime>0)DrawSphereEx({0,1.25f,.77f},.062f,7,5,a.team==0?blue:amber);
            rlPopMatrix();
        }
        for(const auto& r:g.relays){
            const auto p=rv(r.p);const auto c=r.owner==0?blue:r.owner==1?amber:Color{183,199,179,255};
            DrawCylinder({p.x,.09f,p.z},.58f,.78f,.18f,9,{42,59,61,255});
            DrawCylinder({p.x,1.0f,p.z},.10f,.13f,1.91f,9,{98,121,118,255});
            DrawCylinder({p.x,2.00f,p.z},.28f,.22f,.13f,11,c);
            const float lift=2.28f+.14f*std::sin(clock*2.4f);
            DrawSphereEx({p.x,lift,p.z},.18f,9,7,Fade(c,.77f));
            for(int i=0;i<36;++i){
                const float a=i*2*pi/36,b=(i+.63f)*2*pi/36;
                DrawLine3D({p.x+4.8f*std::cos(a),.018f,p.z+4.8f*std::sin(a)},
                           {p.x+4.8f*std::cos(b),.018f,p.z+4.8f*std::sin(b)},Fade(c,.56f));
            }
        }
        for(const auto& e:g.effects)if(e.age<.20f){
            const auto a=rv(e.a),b=rv(e.b);
            const Color c=e.team==0?Color{206,242,233,255}:Color{250,184,121,255};
            if(e.age<.065f)DrawLine3D(a,b,Fade(c,.79f*(1.f-e.age/.065f)));
            if(e.impact){
                const float phase=e.age;
                for(int i=0;i<7;++i){
                    const float t=i*2.4f;const Vector3 q{b.x+std::cos(t)*phase*.84f,b.y+phase*(.67f+i*.21f),b.z+std::sin(t)*phase*.91f};
                    DrawLine3D(q,{q.x+.025f,q.y+.075f,q.z+.024f},Fade(c,(1-phase/.20f)*.82f));
                }
            }
        }
    }
public:
    void load(){
        world_=LoadShaderFromMemory(worldVS,worldFS);sea_=LoadShaderFromMemory(worldVS,seaFS);
        sky_=LoadShaderFromMemory(nullptr,skyFS);post_=LoadShaderFromMemory(nullptr,postFS);
        fix(world_);fix(sea_);
        coast_=harbor().finish(world_);
        MeshDraft sea;sea.quad({-230,-.70f,-180},{-230,-.70f,220},{155,-.70f,220},{155,-.70f,-180},WHITE);
        water_=sea.finish(sea_);
        for(int i=0;i<2;++i){
            weapon_[i]=equipment(i).finish(world_);
            const auto parts=operative(i);
            for(size_t p=0;p<parts.size();++p)people_[i][p]=parts[p].finish(world_);
        }
    }
    void draw(Camera3D c,const Game& g,float clock,bool body,int w,int h,bool reduced,float phase,float fidelity){
        const int tw=std::max(2,int(w*fidelity)),th=std::max(2,int(h*fidelity));
        if(!resize(tw,th)){BeginDrawing();ClearBackground({45,63,70,255});return;}
        BeginTextureMode(screen_);ClearBackground({130,155,150,255});sky(c,tw,th,clock);
        BeginMode3D(c);
        vec(sea_,"eye",c.position);number(sea_,"clock",clock);DrawModel(water_,{},1,WHITE);
        vec(world_,"eye",c.position);number(world_,"clock",clock);number(world_,"closeModel",0);
        DrawModel(coast_,{},1,WHITE);actors(g,clock);
        EndMode3D();EndTextureMode();
        if(body && g.health>0){
            BeginTextureMode(view_);ClearBackground(BLANK);
            const Camera3D weaponCam{{0,0,0},{0,0,1},{0,1,0},c.fovy,CAMERA_PERSPECTIVE};
            BeginMode3D(weaponCam);vec(world_,"eye",{0,0,0});number(world_,"closeModel",1);
            const float walk=std::min(1.f,len(g.speed)/6.f),bob=reduced?0:std::sin(phase)*walk*.016f;
            const float reload=g.reloading()?std::sin(g.reloadProgress()*pi):0.f;
            const float kick=reduced?g.kick*.28f:g.kick;
            rlPushMatrix();rlTranslatef(-.25f*(1-g.aim)+bob,-.25f+.125f*g.aim-std::fabs(bob)*.42f-reload*.2f,.67f-kick*.062f);
            rlRotatef(kick*3.5f+reload*17.f,1,0,0);
            rlRotatef(reload*-23.f+bob*70,0,0,1);
            DrawModel(weapon_[g.kit],{},.87f,WHITE);
            DrawCapsule({-.36f,-.20f,-.23f},{-.068f,-.086f,-.065f},.069f,8,4,{50,65,58,255});
            DrawCapsule({.29f,-.187f,.025f},{.061f,-.07f,.145f},.065f,8,4,{48,66,61,255});
            DrawCapsule({-.079f,-.065f,-.065f},{-.059f,-.062f,.001f},.061f,8,4,{27,39,42,255});
            DrawCapsule({.056f,-.060f,.122f},{.049f,-.050f,.212f},.057f,8,4,{28,43,43,255});
            if(g.kick>.88f)DrawSphereEx({0,.0f,g.kit==0?.62f:.32f},.043f,7,5,{205,236,227,255});
            rlPopMatrix();EndMode3D();EndTextureMode();
        }
        BeginDrawing();ClearBackground(BLACK);
        BeginShaderMode(post_);pair(post_,"frameSize",{float(tw),float(th)});
        DrawTexturePro(screen_.texture,{0,0,float(tw),-float(th)},{0,0,float(w),float(h)},{},0,WHITE);
        EndShaderMode();
        if(body&&g.health>0)
            DrawTexturePro(view_.texture,{0,0,float(tw),-float(th)},{0,0,float(w),float(h)},{},0,WHITE);
    }
    void cleanup(){
        for(auto& m:weapon_)UnloadModel(m);
        for(auto& team:people_)for(auto& part:team)UnloadModel(part);
        UnloadModel(coast_);UnloadModel(water_);
        if(screen_.id)UnloadRenderTexture(screen_);
        if(view_.id)UnloadRenderTexture(view_);
        UnloadShader(world_);UnloadShader(sea_);UnloadShader(sky_);UnloadShader(post_);
    }
};
}
