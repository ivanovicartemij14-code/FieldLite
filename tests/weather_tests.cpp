#include "Weather.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace {
void require(bool ok,const char* why) {
    if (!ok) {
        std::cerr << "Weather assertion failed: " << why << '\n';
        std::exit(1);
    }
}
}
int main() {
    using namespace flart;
    const auto noon=WeatherAt(0,0,WeatherPreset::Clear,12.0f);
    const auto midnight=WeatherAt(210,0,WeatherPreset::Clear,12.0f);
    const auto wrap=WeatherAt(420,0,WeatherPreset::Clear,12.0f);
    require(noon.daylight>.99f && noon.sunDirection.y>.85f,"noon daylight");
    require(midnight.daylight<.01f && midnight.sunDirection.y<-.85f,"night darkness");
    require(std::fabs(wrap.hour-noon.hour)<.01f,"day wrap");
    require(noon.rain==0 && midnight.rain==0,"clear weather never rains");
    const auto storm=WeatherAt(20,1,WeatherPreset::Storm,12.0f);
    const auto fog=WeatherAt(20,1,WeatherPreset::Fog,12.0f);
    require(storm.rain>.99f && storm.cloudCover>.99f,"storm maximum density");
    require(fog.rain==0 && fog.fogDensity>storm.fogDensity,"fog is not rain");
    const auto a=WeatherAt(136.72,1);
    const auto b=WeatherAt(136.72,1);
    require(a.hour==b.hour && a.rain==b.rain && a.wind.x==b.wind.x,"deterministic clock");
    for(double t=0;t<=420;t+=.25) {
        const auto w=WeatherAt(t,2);
        const auto next=WeatherAt(t+.001,2);
        require(w.rain>=0 && w.rain<=1 && w.cloudCover>=0 && w.cloudCover<=1 &&
                w.daylight>=0 && w.daylight<=1,"weather ranges");
        require(std::fabs(next.rain-w.rain)<.001f&&std::fabs(next.daylight-w.daylight)<.001f,"weather continuity");
        const auto d=w.sunDirection;
        require(std::fabs(d.x*d.x+d.y*d.y+d.z*d.z-1.0f)<.001f,"unit sun direction");
    }
}
