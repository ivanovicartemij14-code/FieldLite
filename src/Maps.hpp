#pragma once

#include "Simulation.hpp"

#include <string>
#include <vector>

namespace fieldlite {

struct ControlPointConfig {
    std::string name;
    Vec3 position{};
    float radius = 9.0f;
    int initialOwner = -1;
};

enum class TerrainStyle { Flat, GraniteRidge, TidalQuays, IronEmbankments };
enum class LandmarkKind { RidgeOutpost, QuarryMarker, HarborSignal, DryDockHoist, RailGantry, FreightTower };

struct MapLandmark {
    LandmarkKind kind{};
    Vec3 position{};  // Base on the sampled terrain; renderer may dress this anchor.
    Vec3 extent{};
    float yawDegrees = 0.0f;
};

struct MapPreset {
    std::string name;
    float halfSize = 45.0f;
    Vec3 blueSpawn{};
    Vec3 redSpawn{};
    std::vector<Obstacle> obstacles;
    std::vector<ControlPointConfig> controlPoints;
    bool hasWater = false;
    bool railYard = false;
    TerrainStyle terrain = TerrainStyle::Flat;
    std::vector<MapLandmark> landmarks;
    std::vector<float> terrainPadHeights; // Prebaked in original obstacle order.
};

MapPreset MakeMapPreset(int index);
std::vector<std::string> MapNames();

// Continuous visual and gameplay elevation. Road/rail corridors and outer
// boundaries return zero. Solid obstacles occupy fitted level pads.
float MapGroundHeight(const MapPreset& map, float x, float z);

// Return a normalized horizontal steering direction (or zero if no safe route).
Vec3 NavigateTowards(Vec3 start, Vec3 goal, const std::vector<Obstacle>& obstacles,
                     float halfSize, float radius = 0.45f);

} // namespace fieldlite
