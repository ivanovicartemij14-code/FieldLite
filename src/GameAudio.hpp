#pragma once
#include "raylib.h"
#include "Weapons.hpp"
#include <array>
#include <vector>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace fieldlite {
// Original, stylized synthesized game audio, not recorded or measured from firearms.
class GameAudio {
public:
    void Init() {
        InitAudioDevice();
        if (!IsAudioDeviceReady()) return;
        for(int id=0;id<kGameWeaponCount;++id) {
            sounds_[id][0]=Make(id,false);
            sounds_[id][1]=Make(id,true);
        }
    }
    void Play(int id,bool quiet) const {
        if(id>=0 && id<kGameWeaponCount && IsAudioDeviceReady()) {
            const Sound s=sounds_[id][quiet?1:0];
            if(IsSoundValid(s)) PlaySound(s);
        }
    }
    void Unload() {
        if(!IsAudioDeviceReady()) return;
        for(const auto& pair:sounds_) for(auto s:pair) if(IsSoundValid(s)) UnloadSound(s);
        CloseAudioDevice();
    }
private:
    std::array<std::array<Sound,2>,kGameWeaponCount> sounds_{};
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
