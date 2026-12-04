#include "Art.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {
using namespace bw;
constexpr Color dim{172,194,196,255}, pale{167,220,218,255}, paper{228,239,236,255};
constexpr Color background{11,24,31,255},hair{73,104,108,255};
enum class page{title,briefing,options,match,pause,results};
struct Preferences{
    float sensitivity=.00245f, volume=.42f;
    bool reduced=false;
    int quality=1;
    static std::filesystem::path where(){
#ifdef _WIN32
        if(const auto* d=std::getenv("LOCALAPPDATA"))return std::filesystem::path(d)/"Breakwater"/"view.cfg";
#else
        if(const auto* d=std::getenv("XDG_CONFIG_HOME"))return std::filesystem::path(d)/"Breakwater"/"view.cfg";
        if(const auto* d=std::getenv("HOME"))return std::filesystem::path(d)/".config"/"Breakwater"/"view.cfg";
#endif
        return {};
    }
    void load(){
        std::ifstream f(where());float s=.00245f,v=.42f;int r=0;
        if(f>>s>>v>>r){sensitivity=std::clamp(s,.00125f,.00480f);volume=std::clamp(v,0.f,1.f);reduced=r==1;}
        int q=1;if(f>>q)quality=std::clamp(q,0,2);
    }
    void save()const{
        const auto p=where();if(p.empty())return;
        std::error_code e;std::filesystem::create_directories(p.parent_path(),e);
        if(!e)std::ofstream(p)<<sensitivity<<' '<<volume<<' '<<int(reduced)<<' '<<quality<<'\n';
    }
};
class Sounds{
    std::array<Sound,3> samples_{};
    bool on_=false;
    std::vector<unsigned char> wav_;
    Music sea_{};
    static void in(std::vector<unsigned char>& b,unsigned n,int k){for(int i=0;i<k;++i)b.push_back((n>>(i*8))&255);}
public:
    void load(){
        InitAudioDevice();on_=IsAudioDeviceReady();if(!on_)return;
        constexpr unsigned sr=24000;
        uint32_t random=0x94afb11au;float filtered=0.f;
        const auto noise=[&](){random^=random<<13;random^=random>>17;random^=random<<5;return (float(random&65535u)/32767.5f)-1;};
        for(size_t id=0;id<samples_.size();++id){
            unsigned count=id==2?3500:6300;std::vector<int16_t> pcm(count);
            for(unsigned i=0;i<count;++i){
                const float t=float(i)/sr,w=noise();filtered+=(w-filtered)*.17f;
                const float sample=id==2?std::sin((760-180*t)*2*pi*t)*std::exp(-t*38.f)*.35f:
                    (.52f*filtered+.22f*std::sin(2*pi*(96+id*40)*t)+.28f*w*std::exp(-t*30))*std::exp(-t*(16+id*4));
                pcm[i]=int16_t(std::clamp(sample,-1.f,1.f)*25800);
            }
            Wave data{count,sr,16,1,pcm.data()};samples_[id]=LoadSoundFromWave(data);
        }
        constexpr unsigned count=sr*6;
        const auto four=[&](const char* s){wav_.insert(wav_.end(),s,s+4);};
        four("RIFF");in(wav_,count*2+36,4);four("WAVE");four("fmt ");in(wav_,16,4);
        in(wav_,1,2);in(wav_,1,2);in(wav_,sr,4);in(wav_,sr*2,4);in(wav_,2,2);in(wav_,16,2);
        four("data");in(wav_,count*2,4);float slow=0;
        for(unsigned n=0;n<count;++n){
            const float t=float(n)/sr,w=noise();filtered+=(w-filtered)*.038f;slow+=(filtered-slow)*.012f;
            const float swell=.25f+.18f*std::sin(t*2*pi/3.f)+.06f*std::cos(t*2*pi/6.f);
            const float fade=std::min({1.f,t*7.f,(6-t)*7.f});
            const float x=fade*(.085f*filtered+slow*3.1f*swell+.009f*std::sin(2*pi*64*t));
            in(wav_,unsigned(int(x*32700))&65535,2);
        }
        sea_=LoadMusicStreamFromMemory(".wav",wav_.data(),int(wav_.size()));
        if(IsMusicValid(sea_)){sea_.looping=true;SetMusicVolume(sea_,.24f);PlayMusicStream(sea_);}
    }
    void tick(float volume){
        if(!on_)return;
        SetMasterVolume(volume);
        if(IsMusicValid(sea_))UpdateMusicStream(sea_);
    }
    void play(int event,float volume=.65f,float pan=.5f){
        if(!on_||event<0||event>=3||!IsSoundValid(samples_[event]))return;
        SetSoundPan(samples_[event],pan);SetSoundVolume(samples_[event],volume);PlaySound(samples_[event]);
    }
    void close(){
        if(!on_)return;
        if(IsMusicValid(sea_))UnloadMusicStream(sea_);
        for(auto s:samples_)if(IsSoundValid(s))UnloadSound(s);
        CloseAudioDevice();
    }
};
class UI{
    Font font[2]{};
    Camera2D matrix_{};
    float s_=1;
    float age_=1;
    float dt_=0;
    bool reduced_=false;
    std::array<float,24> anim_{};
    Font make(const char* n){
        const std::string path=std::string(GetApplicationDirectory())+"fonts/"+n;
        std::vector<int> glyph;for(int i=32;i<127;i++)glyph.push_back(i);for(int i=0x400;i<=0x45f;++i)glyph.push_back(i);
        glyph.push_back(0x2014);glyph.push_back(0x2022);
        auto f=LoadFontEx(path.c_str(),90,glyph.data(),int(glyph.size()));
        if(f.texture.id&&f.texture.id!=GetFontDefault().texture.id){GenTextureMipmaps(&f.texture);SetTextureFilter(f.texture,TEXTURE_FILTER_TRILINEAR);}
        return f.texture.id?f:GetFontDefault();
    }
public:
    void load(){font[0]=make("NotoSans-Regular.ttf");font[1]=make("NotoSans-Bold.ttf");}
    void close(){for(auto f:font)if(f.texture.id!=GetFontDefault().texture.id)UnloadFont(f);}
    void begin(int w,int h,float age,float dt,bool reduced){
        age_=age;dt_=dt;reduced_=reduced;
        s_=std::min(w/1280.f,h/720.f);matrix_={{(w-1280*s_)*.5f,(h-720*s_)*.5f},{0,0},0,s_};
        BeginMode2D(matrix_);
    }
    void end(){EndMode2D();}
    void text(const char* a,float x,float y,float px,Color c=paper,bool heavy=false,float spacing=.27f){
        DrawTextEx(font[heavy?1:0],a,{x,y},px,spacing,c);
    }
    float width(const char* a,float px,bool heavy=false,float spacing=.27f)const{return MeasureTextEx(font[heavy?1:0],a,px,spacing).x;}
    void center(const char* a,float x,float y,float px,Color c=paper,bool heavy=false){text(a,x-width(a,px,heavy)/2,y,px,c,heavy);}
    void rule(float x,float y,float w,Color c=hair){DrawRectangleRec({x,y,w,1},c);}
    void slab(Rectangle r,Color c={12,26,34,225}){DrawRectangleRec(r,c);}
    Vector2 mouse()const{return GetScreenToWorld2D(GetMousePosition(),matrix_);}
    bool button(int id,Rectangle r,const char* label,bool primary=false,bool align=true){
        const auto p=mouse();const bool over=CheckCollisionPointRec(p,r);
        auto& v=anim_[size_t(id)%anim_.size()];
        v+=(float(over)-v)*(reduced_?1.f:std::min(1.f,dt_*13));
        const auto color=ColorLerp(primary?Color{132,199,192,255}:Color{17,37,44,220},
                                   primary?Color{184,230,220,255}:Color{34,61,65,247},v);
        slab(r,color);
        if(!primary){rule(r.x,r.y,r.width,ColorLerp(hair,pale,v));}
        const float x=align?r.x+17+v*3:r.x+(r.width-width(label,18,primary))*.5f;
        text(label,x,r.y+10,18,primary?background:paper,primary);
        if(align){
            const auto c=primary?background:pale;const float xx=r.x+r.width-25,yy=r.y+r.height*.5f;
            DrawLineEx({xx-7,yy},{xx,yy},1.6f,c);
            DrawLineEx({xx-4,yy-4},{xx,yy},1.6f,c);DrawLineEx({xx,yy},{xx-4,yy+4},1.6f,c);
        }
        return over&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    }
    bool slider(Rectangle r,const char* title,float& v,float min,float max,int id){
        const auto p=mouse();
        const Rectangle track{r.x+215,r.y+20,r.width-225,5};const float u=(v-min)/(max-min);
        static int held=-1;
        if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&CheckCollisionPointRec(p,{track.x-7,r.y,track.width+15,41}))held=id;
        if(!IsMouseButtonDown(MOUSE_BUTTON_LEFT))held=-1;
        const float old=v;
        if(held==id)v=min+(max-min)*std::clamp((p.x-track.x)/track.width,0.f,1.f);
        slab(r);text(title,r.x+13,r.y+10,17);slab(track,{45,77,82,255});slab({track.x,track.y,track.width*u,5},pale);
        slab({track.x+track.width*u-2,track.y-4,4,13},paper);
        return std::fabs(v-old)>1e-6f;
    }
    float fade()const{return reduced_?1.f:std::clamp(age_*4.f,0.f,1.f);}
    void map(const Game& g,float x,float y,float w){
        slab({x,y,w,w},{9,23,29,235});rule(x,y,w);
        const auto xp=[&](float v){return x+(v-left)/(rightEdge-left)*w;};
        const auto yp=[&](float v){return y+w-(v-nearEdge)/(farEdge-nearEdge)*w;};
        for(auto& o:solids){
            const float ww=o.size.x*w/(rightEdge-left),hh=o.size.z*w/(farEdge-nearEdge);
            slab({xp(o.center.x)-ww*.5f,yp(o.center.z)-hh*.5f,ww,hh},{52,76,80,255});
        }
        for(const auto& a:g.agents)if(a.team==0&&a.hp>0)DrawCircleV({xp(a.at.x),yp(a.at.z)},2,Fade(blue,.68f));
        for(auto& r:g.relays){
            const auto c=r.owner==0?blue:r.owner==1?amber:dim;
            DrawPoly({xp(r.p.x),yp(r.p.z)},4,4,0,c);
        }
        const Vector2 p{xp(g.p.x),yp(g.p.z)};
        DrawCircleV(p,3.8f,WHITE);DrawLineV(p,{p.x+std::sin(g.yaw)*9,p.y-std::cos(g.yaw)*9},WHITE);
    }
    void hud(const Game& g,bool showMap,bool scoreboard){
        const float pad=29;
        // Team total and relay state, without floating world text competing with the reticle.
        slab({507,24,266,47},{9,23,30,231});rule(507,24,266,Fade(pale,.7f));
        text(TextFormat("%02d",g.points[0]),521,34,22,blue,true);
        const int time=std::max(0,int(std::ceil(150-g.time)));
        center(TextFormat("%d:%02d",time/60,time%60),640,36,19,paper,true);
        const auto score=TextFormat("%02d",g.points[1]);text(score,755-width(score,22,true),34,22,amber,true);
        for(size_t i=0;i<g.relays.size();++i){
            const auto& r=g.relays[i];
            const float x=507+90.4f*i;const auto c=r.contested?Color{235,204,136,255}:r.owner==0?blue:r.owner==1?amber:dim;
            slab({x,75,84,21},{9,23,30,211});center(TextFormat("%c",char('A'+i)),x+42,75,14,c,true);
            slab({x,95,84*std::fabs(r.progress),2},c);
        }
        if(showMap){map(g,pad,491,113);text("СЕКТОР / 01",pad+2,472,12,dim,true,1);}
        slab({pad,615,155,63},{10,24,32,231});rule(pad,615,155);
        text("СОСТОЯНИЕ",pad+11,622,12,dim,true,1);
        text(TextFormat("%03d",int(g.health+.5f)),pad+9,635,27,g.health<35?amber:paper,true);
        slab({pad+71,657,64*std::max(0.f,g.health/100.f),3},g.health<35?amber:blue);
        slab({1048,615,203,63},{10,24,32,231});rule(1048,615,203);
        text(kits[g.kit].title,1058,621,13,dim,true,.75f);
        text(TextFormat("%02d",g.mags[g.kit]),1057,636,27,paper,true);
        text(TextFormat("/ %d",g.reserve[g.kit]),1106,647,15,dim);
        if(g.reloading()){slab({1058,669,181*g.reloadProgress(),2},pale);text("ЗАРЯЖАНИЕ",1144,645,12,pale);}
        else text(kits[g.kit].automatic?"АВТО":"ОДИН",1183,645,12,dim,true);
        for(auto& r:g.relays)if(len(flat(g.p-r.p))<4.8f&&g.health>0){
            slab({482,450,316,37},{12,25,30,222});
            center(r.contested?"ЗОНА ОСПАРИВАЕТСЯ":r.name,640,458,16,r.contested?amber:pale,true);
        }
        if(g.health<=0){
            slab({0,0,1280,720},Fade(background,.56f));center("СВЯЗЬ ПОТЕРЯНА",640,315,38,ink,true);
            center(TextFormat("Возвращение через %.1f с",g.respawn()),640,373,16,dim);
        }else if(!scoreboard){
            const float gap=3+len(g.speed)*.27f+g.kick*6.f;
            const auto c=g.hit>0?amber:Fade(paper,.78f);
            for(float q:{-1.f,1.f}){
                DrawLineEx({640+q*gap,360},{640+q*(gap+5),360},1.3f,c);
                DrawLineEx({640,360+q*gap},{640,360+q*(gap+5)},1.3f,c);
            }
        }
        if(scoreboard){
            slab({353,188,574,345},{10,25,32,250});rule(353,188,574,pale);
            text("ОТЧЁТ / СЕКТОР 01",381,214,15,pale,true,1.3f);
            text("Положение на карте",378,250,33,paper,true);
            for(size_t i=0;i<g.relays.size();++i){
                const auto& r=g.relays[i];const float y=318+float(i)*39;
                rule(380,y-6,518);text(r.name,394,y,17,paper,true);
                text(r.contested?"ОСПАРИВАЕТСЯ":r.owner==0?"ПОД КОНТРОЛЕМ":r.owner==1?"СОПЕРНИК":"НЕЙТРАЛЬНО",
                     700,y,13,r.owner==0?blue:r.owner==1?amber:dim,true);
            }
            rule(380,450,518);
            text(TextFormat("ПОПАДАНИЯ %d   /   ВЫСТРЕЛЫ %d   /   ПОТЕРИ %d",g.playerHits,g.shots,g.deaths),392,467,14,dim,true);
        }
    }
};
}

int main(int argc,char** argv){
    const bool qa=argc>1&&std::string(argv[1])=="--qa";
    const bool bench=argc>1&&std::string(argv[1])=="--benchmark";
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(1440,810,"FieldLite - Breakwater");
    if(!IsWindowReady())return 2;
    SetWindowMinSize(960,540);SetExitKey(KEY_NULL);
    SetTargetFPS(bench?0:60);
    Scene scene;scene.load();
    Sounds sounds;sounds.load();
    UI ui;ui.load();
    Preferences pref;pref.load();
    if(bench)pref.quality=argc>2?std::clamp(std::atoi(argv[2]),0,2):1;
    constexpr float scaleOptions[]={.72f,.87f,1.f};
    Game game;page current=bench?page::match:page::title,back=page::title;
    int selected=0;
    float yaw=0,pitch=0,clock=0,age=0,walk=0,acc=0;
    bool pointer=false,run=true,pendingShot=false,pendingJump=false,pendingReload=false;
    unsigned heard=0;
    int frames=0;std::vector<float> ms;
    const auto go=[&](page p){current=p;age=0;};
    const auto launch=[&]{
        game=Game{};game.kit=selected;yaw=0;pitch=0;acc=0;walk=0;heard=0;
        pendingShot=pendingJump=pendingReload=false;go(page::match);if(qa)std::puts("QA match deployed");
    };
    if(bench)launch();
    while(run&&!WindowShouldClose()){
        float dt=std::clamp(GetFrameTime(),.0f,.16f);clock+=dt;age+=dt;
        const auto previous=current;
        if(IsKeyPressed(KEY_ESCAPE)){
            if(current==page::match)go(page::pause);
            else if(current==page::pause)go(page::match);
            else if(current==page::options)go(back);
            else if(current!=page::title)go(page::title);
        }
        const bool active=current==page::match;
        bool skipInput=false;
        if(active!=pointer){
            if(active)DisableCursor();else EnableCursor();
            pointer=active;skipInput=true;
            pendingShot=pendingJump=pendingReload=false;
        }
        if(active){
            const auto m=GetMouseDelta();const float s=pref.sensitivity*(1-game.aim*.48f);
            if(!skipInput&&!bench){yaw-=std::clamp(m.x,-125.f,125.f)*s;pitch=std::clamp(pitch-m.y*s,-1.23f,1.23f);}
            if(bench){yaw=clock*.46f;pitch=.03f;}
            yaw=std::remainder(yaw,2*pi);
            Input input{};
            input.ahead=float(IsKeyDown(KEY_W))-float(IsKeyDown(KEY_S));
            input.side=float(IsKeyDown(KEY_D))-float(IsKeyDown(KEY_A));
            input.yaw=yaw;input.pitch=pitch;input.sprint=IsKeyDown(KEY_LEFT_SHIFT);
            input.crouch=IsKeyDown(KEY_LEFT_CONTROL)||IsKeyDown(KEY_C);
            input.aim=IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
            if(IsKeyPressed(KEY_ONE))input.kit=0;
            if(IsKeyPressed(KEY_TWO))input.kit=1;
            pendingJump|=IsKeyPressed(KEY_SPACE);pendingReload|=IsKeyPressed(KEY_R);
            if(!skipInput&&age>.15f)pendingShot|=IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
            const bool held=!skipInput&&age>.15f&&IsMouseButtonDown(MOUSE_BUTTON_LEFT);
            const int priorShots=game.shots,priorHealth=int(game.health),priorKit=game.kit;
            acc=std::min(acc+dt,.16f);
            while(acc>=.01f){
                input.shoot=pendingShot||(held&&kits[game.kit].automatic);
                input.jump=pendingJump;input.reload=pendingReload;
                game.step(.01f,input);pendingShot=pendingJump=pendingReload=false;
                acc-=.01f;
            }
            walk+=dt*len(game.speed)*1.95f;
            if(game.shots>priorShots){sounds.play(game.kit);if(qa)std::printf("QA shot %d ammo %d\n",game.shots,game.mags[game.kit]);}
            if(game.hit>.155f)sounds.play(2,.29f);
            for(unsigned i=std::max(heard,game.fx>32?game.fx-32:0u);i<game.fx;++i){
                const auto& e=game.effects[i%game.effects.size()];
                const auto to=e.a-game.eye();const float distance=len(to);
                if(len(to)>.95f&&distance<29.f){
                    const float pan=.5f+dot(unit(flat(to)),right(game.yaw))*.31f;
                    sounds.play(e.team==0?0:1,.16f*(1.f-distance/29.f),pan);
                }
            }
            heard=game.fx;
            if(qa&&priorHealth>0&&game.health<=0)std::puts("QA respawn");
            if(qa&&priorKit!=game.kit)std::printf("QA switched %d\n",game.kit);
            if(game.winner>=0)go(page::results);
        }
        sounds.tick(pref.volume);
        const float t=pref.reduced?0:clock;
        const int w=GetScreenWidth(),h=GetScreenHeight();
        const bool inWorld=current==page::match||current==page::pause||current==page::results||
                            (current==page::options&&back==page::pause);
        Camera3D c{};
        c.up={0,1,0};c.projection=CAMERA_PERSPECTIVE;
        if(inWorld){
            auto e=game.eye();
            if(!pref.reduced)e.y+=std::sin(walk)*.030f*std::min(1.f,len(game.speed)/6.f);
            c.position=rv(e);c.target=rv(e+fwd(game.yaw,game.pitch));c.fovy=66-17*game.aim;
        }else{
            c.position={29.f+std::sin(t*.19f)*1.6f,12.9f,-31.f+std::sin(t*.23f)*2.1f};
            c.target={-27,3,21};c.fovy=52;
        }
        if(bench){c.position={7,5,-36};c.target=rv(V{7,5,-36}+fwd(yaw,.03f));}
        scene.draw(c,game,t,active,w,h,pref.reduced,walk,scaleOptions[pref.quality]);
        if(!active){
            DrawRectangle(0,0,w,h,{9,24,33,62});
            DrawRectangleGradientH(0,0,int(w*.88f),h,{8,20,27,246},{8,20,27,0});
            DrawRectangleGradientV(0,int(h*.65f),w,int(h*.35f),{8,20,27,0},{8,20,27,230});
        }
        if(active&&game.hurt>0){
            const Color tint=Fade({133,48,31,255},game.hurt*.36f);
            DrawRectangleGradientV(0,0,w,h/5,tint,Fade(tint,0));
            DrawRectangleGradientV(0,h*4/5,w,h/5,Fade(tint,0),tint);
        }
        ui.begin(w,h,age,dt,pref.reduced);
        constexpr float lx=74;
        if(current==page::title){
            const float a=ui.fade();
            ui.rule(lx,79,80,pale);
            ui.text("F I E L D L I T E    /    0 1",lx,95,15,Fade(pale,a),true,1.2f);
            ui.text("BREAKWATER",lx-4,131,83,Fade(paper,a),true,-.6f);
            ui.text("Операция на дальнем побережье",lx,238,23,Fade(pale,a));
            ui.text("Отбей три узла связи у команды соперника.",lx,282,17,Fade(dim,a));
            if(ui.button(0,{lx,355,274,48},"К операции",true))go(page::briefing);
            if(ui.button(1,{lx,415,274,44},"Настройки")){back=page::title;go(page::options);}
            if(ui.button(2,{lx,469,274,44},"Выход"))run=false;
            ui.rule(lx,654,1132);
            ui.text("СЕКТОР 01  /  СЕВЕРНЫЙ МОЛ",lx,668,13,dim,true,1.25f);
            ui.text("АВТОНОМНАЯ ВЕРСИЯ  •  0.1",941,668,13,dim,true,1.10f);
        }else if(current==page::briefing){
            ui.rule(lx,67,81,pale);ui.text("БРИФИНГ     /     01",lx,86,14,pale,true,1.5f);
            ui.text("Северный мол",lx,113,61,paper,true);
            ui.text("Захватывай и удерживай узлы связи. Спорная зона очков не даёт.",lx,190,20,dim);
            ui.slab({lx,249,560,224});ui.rule(lx,249,560,pale);
            ui.text("ЭКИПИРОВКА",lx+23,267,14,pale,true,1.4f);
            if(ui.button(3,{lx+23,303,240,45},kits[0].title,selected==0,false))selected=0;
            if(ui.button(4,{lx+282,303,255,45},kits[1].title,selected==1,false))selected=1;
            ui.text(selected==0?"Автоматический · 28 зарядов":"Одиночный · 9 зарядов",lx+24,371,22,paper,true);
            ui.text(selected==0?"Гибкий комплект для ближних и средних дистанций.":"Более точный комплект, но без автоматического режима.",lx+24,405,16,dim);
            ui.text("WASD движение   /   Shift бег   /   Пробел прыжок   /   C присесть",lx,510,17,dim);
            ui.text("ПКМ прицел   /   R перезарядка   /   1–2 смена   /   Tab отчёт",lx,539,17,dim);
            if(ui.button(5,{lx,604,182,45},"Назад"))go(page::title);
            if(ui.button(6,{lx+293,604,267,45},"Развернуться",true))launch();
            ui.slab({888,309,293,293},{9,20,27,236});
            ui.text("ПЛАН УЧАСТКА",905,324,13,pale,true,1.2f);
            ui.map(game,921,354,224);
        }else if(current==page::options){
            ui.rule(lx,112,84,pale);ui.text("ПАРАМЕТРЫ / ЛОКАЛЬНО",lx,130,14,pale,true,1.3f);
            ui.text("Настройки",lx,158,55,paper,true);
            if(ui.slider({lx,255,502,45},"Чувствительность",pref.sensitivity,.00125f,.00480f,20))pref.save();
            if(ui.slider({lx,316,502,45},"Громкость",pref.volume,0,1,21))pref.save();
            if(ui.button(7,{lx,377,502,45},pref.reduced?"Движение камеры: минимум":"Движение камеры: обычное")){pref.reduced=!pref.reduced;pref.save();}
            ui.text("МАСШТАБ СЦЕНЫ",lx,450,13,pale,true,1.1f);
            const char* options[]={"72 %","87 %","100 %"};
            for(int i=0;i<3;++i)if(ui.button(14+i,{lx+i*173.f,474,157,39},options[i],pref.quality==i,false)){pref.quality=i;pref.save();}
            if(ui.button(8,{lx,543,206,45},"Назад",true))go(back);
        }else if(current==page::pause){
            ui.rule(lx,151,84,pale);ui.text("СЕВЕРНЫЙ МОЛ",lx,168,15,pale,true,1.2f);
            ui.text("Пауза",lx,190,62,paper,true);
            if(ui.button(9,{lx,301,309,48},"Продолжить",true))go(page::match);
            if(ui.button(10,{lx,366,309,44},"Настройки")){back=page::pause;go(page::options);}
            if(ui.button(11,{lx,426,309,44},"В главное меню"))go(page::title);
        }else if(current==page::results){
            ui.rule(lx,111,86,pale);ui.text("ОПЕРАЦИЯ ЗАВЕРШЕНА",lx,129,15,pale,true,1.3f);
            ui.text(game.winner==0?"Побережье под контролем":game.winner==1?"Сектор потерян":"Ничья",lx,160,52,paper,true);
            ui.text(TextFormat("%02d  /  %02d",game.points[0],game.points[1]),lx,254,51,pale,true);
            ui.text(TextFormat("Попадания: %d из %d  ·  Возвращения: %d",game.playerHits,game.shots,game.deaths),lx,339,20,dim);
            if(ui.button(12,{lx,432,305,47},"Повторить операцию",true))launch();
            if(ui.button(13,{lx,494,305,44},"В главное меню"))go(page::title);
        }else ui.hud(game,true,IsKeyDown(KEY_TAB));
        ui.end();EndDrawing();
        if(qa&&current!=previous)std::printf("QA screen %d\n",int(current));
        if(bench&&++frames>70){ms.push_back(GetFrameTime()*1000);if(ms.size()==140)run=false;}
    }
    if(bench&&!ms.empty()){
        float total=0;for(float v:ms)total+=v;
        std::sort(ms.begin(),ms.end());
        std::printf("BREAKWATER_BENCH frames=%zu preset=%d avg_fps=%.2f p95_ms=%.2f\n",ms.size(),pref.quality,
                    1000.f*ms.size()/total,ms[size_t((ms.size()-1)*.95f)]);
    }
    if(qa)std::printf("QA final shots %d position %.2f %.2f %.2f\n",game.shots,game.p.x,game.p.y,game.p.z);
    if(pointer)EnableCursor();
    sounds.close();ui.close();scene.cleanup();CloseWindow();return 0;
}
