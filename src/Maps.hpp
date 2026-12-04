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

struct MapPreset {
    std::string name;
    float halfSize = 45.0f;
    Vec3 blueSpawn{};
    Vec3 redSpawn{};
    std::vector<Obstacle> obstacles;
    std::vector<ControlPointConfig> controlPoints;
    bool hasWater = false;
    bool railYard = false;
};

MapPreset MakeMapPreset(int index);
std::vector<std::string> MapNames();

// Return a normalized horizontal steering direction (or zero if no safe route).
Vec3 NavigateTowards(Vec3 start, Vec3 goal, const std::vector<Obstacle>& obstacles,
                     float halfSize, float radius = 0.45f);

} // namespace fieldlite
