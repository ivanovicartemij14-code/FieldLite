#pragma once

// Pure game-clock weather model. The same session time and map always
// produce the same weather, separately from any per-frame graphics settings.
#include "raylib.h"
#include <algorithm>
#include <cmath>

namespace flart {

enum class WeatherPreset { Cycle=0, Clear, Overcast, Rain, Storm, Fog };

struct WeatherFrame {
    float hour=15.0f;
    float daylight=1.0f;
    float dusk=0.0f;
    Vector3 sunDirection{-.57155f,.51138f,.64174f};
    Color fogColor{153,175,161,255};
    float fogDensity=.004f;
    float rain=0.0f;
    float cloudCover=.25f;
    Vector2 wind{1.8f,.3f}; // metres per second, world x/z
    float lightning=0.0f; // brief distant sky flash in active storms
};

inline float WeatherSmooth(float a,float b,float x) {
    const float t=std::clamp((x-a)/(b-a),0.0f,1.0f);
    return t*t*(3.0f-2.0f*t);
}
inline float WeatherLerp(float a,float b,float t) { return a+(b-a)*t; }
inline Color WeatherMix(Color a,Color b,float t) {
    t=std::clamp(t,0.0f,1.0f);
    return {static_cast<unsigned char>(WeatherLerp(a.r,b.r,t)+.5f),
            static_cast<unsigned char>(WeatherLerp(a.g,b.g,t)+.5f),
            static_cast<unsigned char>(WeatherLerp(a.b,b.b,t)+.5f),255};
}

inline WeatherFrame WeatherAt(double seconds,int mapIndex,
                              WeatherPreset preset=WeatherPreset::Cycle,
                              float startHour=15.0f,bool allowFlashes=true) {
    constexpr double pi=3.14159265358979323846;
    constexpr double daySeconds=420.0; // seven minutes per complete visual day
    if (!std::isfinite(seconds)) seconds=0;
    seconds=std::max(0.0,seconds);
    if (!std::isfinite(startHour)) startHour=15;
    WeatherFrame o;
    double hour=std::fmod(startHour+std::fmod(seconds,daySeconds)*24.0/daySeconds,24.0);
    if (hour<0) hour+=24.0;
    o.hour=float(hour);
    // Seasonal tilt makes the sun rise on the east side of the arena and
    // travel west, staying at low elevation around dawn and twilight.
    const float phase=float((hour-12.0)*pi/12.0);
    o.sunDirection={-.91f*std::sin(phase),.91f*std::cos(phase),.41460825f};
    o.daylight=WeatherSmooth(-.20f,.30f,o.sunDirection.y);
    o.dusk=std::max(0.0f,1.0f-std::fabs(o.sunDirection.y-.035f)*5.35f);

    const float wave=float(.5+.5*std::sin(2*pi*(std::fmod(seconds,264.0)/264.0+
                                   (mapIndex==1 ? -.09 : mapIndex==2 ? -.16 : -.25))));
    const float cycle=WeatherSmooth(.26f,.89f,wave);
    float thick{},wet{},mist{},gust{};
    switch (preset) {
    case WeatherPreset::Clear: thick=.12f; wet=0; mist=.04f; gust=.13f; break;
    case WeatherPreset::Overcast: thick=.82f; wet=0; mist=.32f; gust=.40f; break;
    case WeatherPreset::Rain: thick=.91f; wet=.72f; mist=.56f; gust=.59f; break;
    case WeatherPreset::Storm: thick=1.0f; wet=1.0f; mist=.72f; gust=1.0f; break;
    case WeatherPreset::Fog: thick=.53f; wet=0; mist=1.0f; gust=.14f; break;
    case WeatherPreset::Cycle:
    default:
        thick=.20f+.77f*cycle;
        wet=WeatherSmooth(.58f,.96f,wave)*(mapIndex==1 ? .86f : .65f);
        mist=.10f+.61f*cycle;
        gust=.16f+.64f*cycle;
        break;
    }
    const float pause=float(std::fmod(seconds,12.7));
    const float pulse=pause<.14f ? std::max(0.0f,1.0f-pause/.14f)
        : std::max(0.0f,1.0f-std::fabs(pause-.27f)/.075f)*.38f;
    o.lightning=allowFlashes&&wet>.88f&&seconds>1.0?pulse:0.0f;
    o.rain=wet;
    o.cloudCover=thick;
    const float bearing=.3f+mapIndex*.81f+float(std::sin(std::fmod(seconds,144.0)*2*pi/144.0))*.38f;
    o.wind={std::cos(bearing)*(1.9f+6.6f*gust),std::sin(bearing)*(1.9f+6.6f*gust)};
    const Color temperate=mapIndex==1 ? Color{134,170,174,255}
                         : mapIndex==2 ? Color{189,176,154,255} : Color{153,175,161,255};
    const Color gray=WeatherMix(temperate,{97,115,131,255},thick*.69f);
    const Color sunset=WeatherMix(gray,{206,127,81,255},o.dusk*.38f*(1.0f-thick*.68f));
    o.fogColor=WeatherMix({19,28,47,255},sunset,o.daylight);
    if (o.lightning>0) o.fogColor=WeatherMix(o.fogColor,{133,158,198,255},o.lightning*.60f);
    o.fogDensity=(mapIndex==1?.0049f:.0031f)+mist*.012f;
    return o;
}

} // namespace flart
