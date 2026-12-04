#include "GameAudio.hpp"
#include <cmath>
#include <cstdio>

int main() {
    using fieldlite::SpatialAudioPlacement;
    const Vector3 at{},right{1,0,0};
    const auto near=SpatialAudioPlacement({3,0,0},at,right);
    const auto distant=SpatialAudioPlacement({48,0,0},at,right);
    const auto left=SpatialAudioPlacement({-3,0,0},at,right);
    const auto front=SpatialAudioPlacement({0,0,3},at,right);
    const auto absent=SpatialAudioPlacement({100,0,0},at,right);
    const auto spun=SpatialAudioPlacement({3,0,0},at,{-1,0,0});
    const auto overhead=SpatialAudioPlacement({0,48,0},at,right);
    if (!(near.gain>distant.gain && distant.gain>0 && absent.gain==0 &&
          near.pan>.3f && left.pan<-.3f && front.pan==0 && overhead.pan==0 &&
          overhead.gain==distant.gain && std::fabs(spun.pan+near.pan)<.001f)) {
        std::fprintf(stderr,"Spatial attenuation, stereo pan or rotation invariant failed\n");
        return 1;
    }
    return 0;
}
