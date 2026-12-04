#pragma once
#include "Simulation.hpp"
#include "Maps.hpp"
#include "Match.hpp"
#include "DemoTimeline.hpp"
#include "Vehicles.hpp"
#include "TrainingRange.hpp"
#include "TerrainField.hpp"
#include <memory>

namespace fieldlite {

bool PointBlocked(Vec3 position,const std::vector<Obstacle>& obstacles,float radius=.6f);
struct RoundConfig {
    int mapIndex = 1;
    int botCount = 12;
    MatchSettings rules{};
    bool training=false;
    int weather=0;
    float startHour=15.f;
    float timeLimit = 0; // 0 means no time limit
};

struct GameSession {
    const RoundConfig config;
    DemoTimeline demoTimeline;
    MapPreset map;
    std::shared_ptr<const TerrainField> ground;
    Simulation sim;
    MatchState match;
    TrainingRange range;
    std::vector<VehicleState> vehicles;
    std::vector<Vec3> vehicleHeadings;
    std::vector<float> headingRefresh;
    unsigned previousBlast=0;
    float objectiveTimer = 0.0f;
    float matchTime = 0.0f;
    float squadMessageTimer = 0.0f;
    int lastSquadCount = 0;
    int lastBlueKills = 0;
    int lastRedKills = 0;
    int mounted = -1;

    bool hasDeployed = false;
    int initialFlag = -1;
    int initialWeapon = 0;


    explicit GameSession(RoundConfig setup);
    void Deploy(int flagIndex,int weaponIndex);
    Vec3 ClosestObjective(Team team) const;
    std::vector<Vec3> Fronts(Team team) const;
    void RefreshVehicleTargets();
    void UpdateVehicleDamage();
    void Tick(float dt);
    void Drive(size_t index,VehicleInput input,float dt);
    float WorldFloor(float x,float z)const{return ground->At(x,z);}
};
}
