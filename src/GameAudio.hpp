#pragma once
#include "raylib.h"
#include "Weapons.hpp"
#include <array>
#include <vector>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace fieldlite {
// Spatial policy is independent of the sound device so it can be regression-tested.
struct AudioPlacement { float gain; float pan; };

inline AudioPlacement SpatialAudioPlacement(Vector3 source, Vector3 listener, Vector3 right,
                                            float fullDistance=5.0f, float maxDistance=70.0f) {
    const Vector3 d{source.x-listener.x,source.y-listener.y,source.z-listener.z};
    const float distance=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);
    if (!std::isfinite(distance) || maxDistance<=fullDistance || distance>=maxDistance)
        return {0.0f,0.0f};
    const float beyond=std::max(0.0f,distance-fullDistance);
    const float rolloff=1.0f/(1.0f+0.060f*beyond+0.0040f*beyond*beyond);
    const float edge=std::clamp((maxDistance-distance)/std::max(1.0f,maxDistance*.16f),0.0f,1.0f);
    const float axis=std::hypot(right.x,right.z);
    const float horizontal=std::hypot(d.x,d.z);
    const float pan=axis>0.001f&&horizontal>0.001f
        ? std::clamp((d.x*right.x+d.z*right.z)/(axis*horizontal),-1.0f,1.0f)
          *.80f*std::clamp(horizontal/4.0f,0.0f,1.0f) : 0.0f;
    return {rolloff*edge*edge*(3.0f-2.0f*edge),pan};
}

// Original, stylized synthesized game audio, not recorded or measured from firearms.
// Raylib initializes softly on systems without an audio device.
class GameAudio {
public:
    GameAudio()=default;
    GameAudio(const GameAudio&)=delete;
    GameAudio& operator=(const GameAudio&)=delete;

    void Init() {
        if (ready_) return;
        ownsDevice_=!IsAudioDeviceReady();
        if (ownsDevice_) InitAudioDevice();
        ready_=IsAudioDeviceReady();
        if (!ready_) { ownsDevice_=false; return; }
        for(int id=0;id<kGameWeaponCount;++id) {
            sounds_[id][0]=Make(id,false);
            sounds_[id][1]=Make(id,true);
        }
        explosion_=MakeExplosion();
        for (int i=0;i<3;++i) {
            ambianceBytes_[i]=MakeAmbience(i);
            ambience_[i]=LoadMusicStreamFromMemory(".wav",ambianceBytes_[i].data(),
                                                     static_cast<int>(ambianceBytes_[i].size()));
            if (IsMusicValid(ambience_[i])) {
                ambience_[i].looping=true;
                SetMusicVolume(ambience_[i],0.0f);
            }
        }
    }

    void Reset() {
        if (!ready_) return;
        for (auto& v:voices_) if (IsSoundValid(v.alias)) StopSound(v.alias);
        listenerSet_=false;
    }

    void Listener(const Camera3D& camera) {
        listener_=camera.position;
        // right = forward cross camera up. Normalize in SpatialAudioPlacement.
        const Vector3 view{camera.target.x-camera.position.x,camera.target.y-camera.position.y,
                           camera.target.z-camera.position.z};
        right_={view.y*camera.up.z-view.z*camera.up.y,0.0f,
                view.x*camera.up.y-view.y*camera.up.x};
        listenerSet_=true;
    }

    void Play(int id,bool quiet) { Shot(listener_,id,quiet,true); }

    void Shot(Vector3 world,int id,bool quiet,bool local=false) {
        if (!ready_ || id<0 || id>=kGameWeaponCount || (!local && !listenerSet_)) return;
        PlayVoice(sounds_[id][quiet?1:0], id*2+(quiet?1:0), world, local,
                  local ? .72f : .45f, false);
    }

    void Explosion(Vector3 world) {
        if (!ready_ || !listenerSet_) return;
        PlayVoice(explosion_, kGameWeaponCount*2, world, false, .54f, true);
    }

    void Update(float dt,int mapIndex,bool inMatch) {
        if (!ready_) return;
        dt=std::isfinite(dt)?std::clamp(dt,0.0f,0.10f):0.0f;
        for (auto& v:voices_) {
            if (v.local || !IsSoundValid(v.alias) || !IsSoundPlaying(v.alias)) continue;
            const auto pose=Placement(v.position,v.explosion);
            const float gain=v.amplitude*pose.gain;
            if (std::fabs(gain-v.gain)>.014f) { SetSoundVolume(v.alias,gain);v.gain=gain; }
            if (std::fabs(pose.pan-v.pan)>.03f) { SetSoundPan(v.alias,pose.pan);v.pan=pose.pan; }
        }
        const int chosen=inMatch ? std::clamp(mapIndex,0,2): -1;
        for (int i=0;i<3;++i) {
            auto& m=ambience_[i];
            if (!IsMusicValid(m)) continue;
            const float target=i==chosen ? 0.27f : 0.0f;
            auto& gain=ambienceGain_[i];
            gain+=(target-gain)*std::min(dt*(target>gain?2.8f:4.2f),1.0f);
            if (i==chosen && !IsMusicStreamPlaying(m)) PlayMusicStream(m);
            if (IsMusicStreamPlaying(m)) {
                if (i!=chosen && gain<.001f) { StopMusicStream(m);gain=0.0f; }
                else { SetMusicVolume(m,gain);UpdateMusicStream(m); }
            }
        }
    }

    void Shutdown() { Unload(); }
    void Unload() {
        if(!ready_) return;
        for(auto& v:voices_) {
            if(IsSoundValid(v.alias)) UnloadSoundAlias(v.alias);
            v=Voice{};
        }
        for(auto& pair:sounds_) for(auto& s:pair) {
            if(IsSoundValid(s)) UnloadSound(s);
            s={};
        }
        if(IsSoundValid(explosion_)) UnloadSound(explosion_);
        explosion_={};
        for(int i=0;i<3;++i) {
            if(IsMusicValid(ambience_[i])) UnloadMusicStream(ambience_[i]);
            ambience_[i]={};
            ambienceGain_[i]=0.0f;
            ambianceBytes_[i].clear();
        }
        if(ownsDevice_) CloseAudioDevice();
        ownsDevice_=false;
        ready_=false;
    }
private:
    struct Voice {
        Sound alias{};
        int sample=-1;
        float gain=0,pan=0,amplitude=0;
        Vector3 position{};
        bool local=false,explosion=false;
    };
    bool ready_=false,ownsDevice_=false,listenerSet_=false;
    Vector3 listener_{},right_{1,0,0};
    std::array<std::array<Sound,2>,kGameWeaponCount> sounds_{};
    std::array<Voice,16> voices_{}; // Four reserved local voices; twelve remote/effect voices.
    Sound explosion_{};
    std::array<Music,3> ambience_{};
    std::array<std::vector<unsigned char>,3> ambianceBytes_{};
    std::array<float,3> ambienceGain_{};

    AudioPlacement Placement(Vector3 position,bool explosion) const {
        return explosion ? SpatialAudioPlacement(position,listener_,right_,8.0f,100.0f)
                         : SpatialAudioPlacement(position,listener_,right_);
    }

    void PlayVoice(Sound original,int key,Vector3 position,bool local,float amplitude,bool explosion) {
        if (!IsSoundValid(original)) return;
        const auto place=local ? AudioPlacement{1.0f,0.0f}:Placement(position,explosion);
        const float gain=amplitude*place.gain;
        if (gain<.012f) return;
        const int begin=local ? 0 : 4;
        const int end=local ? 4 : static_cast<int>(voices_.size());
        Voice* free=nullptr;
        Voice* quietest=&voices_[begin];
        for (int i=begin;i<end;++i) {
            auto& v=voices_[i];
            if (!IsSoundValid(v.alias) || !IsSoundPlaying(v.alias)) {
                free=&v;
                if (v.sample==key) break;
            }
            if (v.gain<quietest->gain) quietest=&v;
        }
        if (!free && !local && quietest->gain>gain*.90f) return;
        auto& v=*(free ? free : quietest);
        if (!IsSoundValid(v.alias) || v.sample!=key) {
            if (IsSoundValid(v.alias)) UnloadSoundAlias(v.alias);
            v.alias=LoadSoundAlias(original);
            v.sample=key;
            if (!IsSoundValid(v.alias)) return;
        }
        v.gain=gain;v.pan=place.pan;v.amplitude=amplitude;
        v.local=local;v.explosion=explosion;v.position=position;
        SetSoundVolume(v.alias,gain);
        SetSoundPan(v.alias,place.pan);
        PlaySound(v.alias);
    }

    static float Noise(std::uint32_t& random) {
        random^=random<<13;random^=random>>17;random^=random<<5;
        return float(random&65535u)/32767.5f-1.0f;
    }
    static Sound MakeExplosion() {
        constexpr unsigned rate=24000,count=rate/2;
        std::vector<std::int16_t> pcm(count);
        std::uint32_t seed=0x75A2920Bu;
        float smooth=0.0f;
        for (unsigned i=0;i<count;++i) {
            const float t=float(i)/rate, random=Noise(seed);
            smooth+=(random-smooth)*.095f;
            const float body=.37f*std::sin(6.283185f*(32.0f+12.0f*std::exp(-t*14.0f))*t)
                             *std::exp(-t*11.0f);
            pcm[i]=static_cast<std::int16_t>(30000.0f*std::clamp(body+smooth*std::exp(-t*7.0f)*.72f+
                       (random-smooth)*std::exp(-t*55.0f)*.39f,-1.0f,1.0f));
        }
        Wave wave{count,rate,16,1,pcm.data()};
        return LoadSoundFromWave(wave);
    }

    static std::vector<unsigned char> MakeAmbience(int map) {
        constexpr unsigned rate=24000, seconds=8, frames=rate*seconds;
        constexpr unsigned seam=rate/3;
        constexpr float tau=6.28318530718f;
        auto put16=[](std::vector<unsigned char>& b,unsigned n){
            b.push_back(static_cast<unsigned char>(n));
            b.push_back(static_cast<unsigned char>(n>>8));
        };
        auto put32=[&](std::vector<unsigned char>& b,unsigned n){put16(b,n);put16(b,n>>16);};
        auto tag=[](std::vector<unsigned char>& b,const char* s){b.insert(b.end(),s,s+4);};
        std::vector<std::array<float,2>> framesWithTail(frames+seam);
        std::uint32_t rng=0x714A53E3u+static_cast<unsigned>(map)*367u;
        float wind=0.0f,rush=0.0f,detail=0.0f;
        for (unsigned i=0;i<framesWithTail.size();++i) {
            const float t=float(i)/float(rate),phase=t/seconds;
            const float n=Noise(rng),n2=Noise(rng);
            wind+=(n-wind)*.035f;
            rush+=(n-rush)*.15f;
            detail+=(n2-detail)*.07f;
            const float swell=.48f+.31f*std::sin(tau*phase*2.0f)+.16f*std::sin(tau*phase*3.0f+1.6f);
            float bed=map==1 ? (rush*.105f+wind*.18f)*swell : wind*(.17f+.13f*swell);
            if(map==0) {
                const float birds=std::pow(std::max(0.0f,std::sin(phase*tau*5.0f+.8f)),15.0f);
                const float twitter=std::sin(tau*1668.0f*t+.8f*std::sin(tau*13.0f*t));
                bed+=.012f*birds*twitter;
            }
            if(map==2) bed+=(.016f*std::sin(tau*42.0f*t)+.010f*std::sin(tau*79.0f*t))*(.71f+.17f*swell);
            const float spatial=(map==1?.053f:.033f)*detail;
            framesWithTail[i]={bed+spatial,bed-spatial};
        }
        std::vector<unsigned char> bytes;
        bytes.reserve(44+frames*4);
        tag(bytes,"RIFF");put32(bytes,36+frames*4);tag(bytes,"WAVE");
        tag(bytes,"fmt ");put32(bytes,16);put16(bytes,1);put16(bytes,2);put32(bytes,rate);
        put32(bytes,rate*4);put16(bytes,4);put16(bytes,16);
        tag(bytes,"data");put32(bytes,frames*4);
        for(unsigned i=0;i<frames;++i) for(unsigned c=0;c<2;++c) {
            float sample=framesWithTail[i][c];
            if (i<seam) {
                const float blend=float(i)/float(seam);
                sample=sample*blend+framesWithTail[frames+i][c]*(1.0f-blend);
            }
            put16(bytes,static_cast<std::uint16_t>(static_cast<std::int16_t>(
                27000.0f*std::clamp(sample,-1.0f,1.0f))));
        }
        return bytes;
    }

    static Sound Make(int id,bool quiet) {
        const auto cat=ClassOf(static_cast<WeaponId>(id));
        constexpr int rate=24000;
        const float mass=cat==WeaponClass::Launcher?1.4f:cat==WeaponClass::Precision?1.15f:
                         cat==WeaponClass::Sidearm||cat==WeaponClass::Submachine?.65f:.94f;
        const float timeScale=mass*(quiet?.70f:1.0f);
        const size_t count=static_cast<size_t>(rate*.21f*timeScale);
        std::vector<std::int16_t> pcm(count);
        std::uint32_t rand=21791u+static_cast<unsigned>(6337*id);
        float low=0;
        for(size_t i=0;i<count;++i) {
            const float t=float(i)/float(rate);
            rand^=rand<<13; rand^=rand>>17; rand^=rand<<5;
            const float noise=float(rand&65535u)/32767.5f-1.0f;
            low+=(noise-low)*(.16f+.026f*(id%6));
            const float tail=std::exp(-t*(23.0f+id%7)/timeScale);
            const float snap=std::exp(-t*(78.f+id%13)/timeScale);
            const float tone=std::sin((94.f+id*3.1f)*t*6.283185f)*std::exp(-t*48.f);
            const float output=(low*.68f+tone*.26f)*tail+(noise-low)*snap*(quiet?.17f:.42f);
            pcm[i]=static_cast<std::int16_t>(std::clamp(output*(quiet?.47f:.82f),-1.f,1.f)*31000.f);
        }
        Wave wave{static_cast<unsigned int>(count),rate,16,1,pcm.data()};
        return LoadSoundFromWave(wave);
    }
};
}
