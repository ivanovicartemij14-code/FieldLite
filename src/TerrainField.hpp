#pragma once
#include "Maps.hpp"
#include <algorithm>
#include <cmath>
namespace fieldlite {
// Rendering and physics share a baked height grid. Queries don't repeatedly
// traverse the original map's sculpted region/obstacle-pad definitions.
class TerrainField {
public:
    explicit TerrainField(const MapPreset& map):half_(map.halfSize),harbor_(map.hasWater) {
        if(map.terrain==TerrainStyle::Flat)return;
        edge_=std::max(3,int(std::ceil(half_*2))+1);
        samples_.resize(size_t(edge_)*edge_);
        for(int z=0;z<edge_;++z)for(int x=0;x<edge_;++x)
            samples_[size_t(z)*edge_+x]=Sample(map,Coordinate(x),Coordinate(z));
    }
    bool Flat() const{return samples_.empty();}
    float At(float x,float z) const {
        if(Flat())return 0;
        if(std::fabs(x)>half_||std::fabs(z)>half_)return harbor_?-.78f:0;
        const float u=(x+half_)/(2*half_)*(edge_-1),v=(z+half_)/(2*half_)*(edge_-1);
        const int a=std::min(edge_-2,int(u)),b=std::min(edge_-2,int(v));
        const auto i=size_t(b)*edge_+a;
        const float tx=u-a,tz=v-b;
        const float left=samples_[i]+(samples_[i+1]-samples_[i])*tx;
        const float right=samples_[i+edge_]+(samples_[i+edge_+1]-samples_[i+edge_])*tx;
        return left+(right-left)*tz;
    }
private:
    static float Sample(const MapPreset& map,float x,float z) {
        const auto dry=MapGroundHeight(map,x,z);
        if(!map.hasWater)return dry;
        const float coast=std::clamp((std::fabs(x)-map.halfSize+8.f)/5.f,0.f,1.f);
        return dry-(dry+.78f)*coast*coast*(3.f-2.f*coast);
    }
    float Coordinate(int i)const{return -half_+2*half_*i/(edge_-1);}
    float half_=0;
    int edge_=0;
    bool harbor_=false;
    std::vector<float> samples_;
};
}
