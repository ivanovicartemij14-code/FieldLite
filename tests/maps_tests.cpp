#include "Maps.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

using namespace fieldlite;

namespace {

int failures = 0;

void Check(bool condition, const std::string& message) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

float DistanceXZ(Vec3 a, Vec3 b) {
    return std::hypot(a.x - b.x, a.z - b.z);
}

bool IsClear(Vec3 point, const std::vector<Obstacle>& cover, float halfSize, float radius) {
    if (point.x < -halfSize + radius || point.x > halfSize - radius ||
        point.z < -halfSize + radius || point.z > halfSize - radius) return false;
    for (const auto& obstacle : cover) {
        const float nearestX = std::clamp(point.x, obstacle.center.x - obstacle.size.x * 0.5f,
                                          obstacle.center.x + obstacle.size.x * 0.5f);
        const float nearestZ = std::clamp(point.z, obstacle.center.z - obstacle.size.z * 0.5f,
                                          obstacle.center.z + obstacle.size.z * 0.5f);
        const float dx = point.x - nearestX;
        const float dz = point.z - nearestZ;
        if (dx*dx + dz*dz < radius*radius) return false;
    }
    return true;
}

void TestPresetCatalogAndMetadata() {
    const auto names = MapNames();
    Check(names.size() >= 2, "map catalog offers at least two original arenas");
    if (names.size() < 2) return;
    Check(names[0] != names[1], "arena names distinguish the presets");

    const auto first = MakeMapPreset(0);
    const auto second = MakeMapPreset(1);
    Check(first.name == names[0] && second.name == names[1], "preset index matches map catalog");
    Check(first.halfSize > 30 && second.halfSize > 30, "presets provide room for full-scale teams");
    Check(first.controlPoints.size() >= 5 && second.controlPoints.size() >= 5,
          "both arenas include at least five capture flags");
    Check(first.obstacles.size() >= 5 && second.obstacles.size() >= 5,
          "each arena has solid cover to navigate around");
    Check(first.hasWater != second.hasWater, "map environments differ in their water feature");
    Check(first.blueSpawn.x != second.blueSpawn.x || first.blueSpawn.z != second.blueSpawn.z,
          "maps do not reuse one team's spawn coordinates");

    for (const MapPreset* map : {&first, &second}) {
        Check(IsClear(map->blueSpawn, map->obstacles, map->halfSize, 0.45f),
              map->name + " blue spawn avoids cover and boundaries");
        Check(IsClear(map->redSpawn, map->obstacles, map->halfSize, 0.45f),
              map->name + " red spawn avoids cover and boundaries");
        Check(DistanceXZ(map->blueSpawn, map->redSpawn) > 45.0f,
              map->name + " opposing spawns are significantly separated");
        int blueFlags = 0;
        int redFlags = 0;
        for (const auto& flag : map->controlPoints) {
            Check(!flag.name.empty() && flag.radius >= 4.0f,
                  map->name + " flags are named with useful capture radii");
            Check(IsClear(flag.position, map->obstacles, map->halfSize, 0.45f),
                  map->name + " capture flag is not buried in solid cover");
            Check(flag.initialOwner >= -1 && flag.initialOwner <= 1,
                  map->name + " flags have valid initial ownership");
            blueFlags += flag.initialOwner == 0;
            redFlags += flag.initialOwner == 1;
        }
        Check(blueFlags >= 1 && redFlags >= 1,
              map->name + " assigns a home objective to each team");
    }
    Check(MakeMapPreset(-1).name == first.name && MakeMapPreset(100).name == first.name,
          "invalid map indices use a safe deterministic default");
}

void TestExpandedSectorsAndRoutes() {
    const auto names = MapNames();
    constexpr float oldHalf[] = {76,87,82};
    constexpr float requiredHalf[] = {88,100,95};
    Check(names.size() == 3 && names.back() == "Iron Junction",
          "three original arenas remain in the catalog");
    if (names.size()!=3) return;
    for (int i=0; i<3; ++i) {
        const auto map=MakeMapPreset(i);
        const float former=oldHalf[i];
        Check(map.name==names[static_cast<size_t>(i)],"expanded layout keeps its catalog index");
        Check(map.halfSize==requiredHalf[i] && map.halfSize>=1.14f*former && map.halfSize<=1.24f*former,
              map.name+" has materially larger bounds without unbounded wilderness");
        Check(map.controlPoints.size()==7,map.name+" has seven active objectives");
        Check(map.obstacles.size()>=44,map.name+" has meaningful additional sightline cover");
        Check((i==1)==map.hasWater && (i==2)==map.railYard,
              map.name+" keeps its water/rail identity and render selection");
        for (size_t j=0;j<map.obstacles.size();++j) {
            const auto& a=map.obstacles[j];
            const bool inside=std::fabs(a.center.x)+a.size.x*.5f < map.halfSize &&
                              std::fabs(a.center.z)+a.size.z*.5f < map.halfSize;
            Check(inside,map.name+" solid cover remains inside the playable bounds");
            for (size_t k=j+1;k<map.obstacles.size();++k) {
                const auto& b=map.obstacles[k];
                const bool distinct=std::fabs(a.center.x-b.center.x) >= (a.size.x+b.size.x)*.5f-.01f ||
                                    std::fabs(a.center.z-b.center.z) >= (a.size.z+b.size.z)*.5f-.01f;
                Check(distinct,map.name+" solid cover footprints do not overlap");
            }
        }
        if(map.hasWater) for(float side : {-1.f,1.f}) {
            for(float z=-map.halfSize+2.3f;z<=map.halfSize-2.3f;z+=.5f)
                Check(IsClear({side*(map.halfSize-2.3f),0,z},map.obstacles,map.halfSize,1.9f),
                      map.name+" full-length outer boat lanes stay clear");
        }
        for (const Vec3 base : {map.blueSpawn,map.redSpawn}) {
            Check(IsClear(base,map.obstacles,map.halfSize,1.3f),
                  map.name+" team base is clear of cover and boundary");
            Check(std::max(std::fabs(base.x),std::fabs(base.z))>=former-10.f,
                  map.name+" team deployment serves the expanded sectors");
            for (const auto& flag : map.controlPoints) {
                for (float radius : {0.45f,1.2f}) {
                    Vec3 position=base;
                    bool routeClear=true;
                    constexpr float stepSize=.45f;
                    for (int step=0; step<760 && DistanceXZ(position,flag.position)>.60f; ++step) {
                        const Vec3 direction=NavigateTowards(position,flag.position,
                            map.obstacles,map.halfSize,radius);
                        if (DistanceXZ(direction,{})<.0001f) break;
                        position.x+=stepSize*direction.x;
                        position.z+=stepSize*direction.z;
                        routeClear &= IsClear(position,map.obstacles,map.halfSize,radius);
                    }
                    Check(routeClear && DistanceXZ(position,flag.position)<=.60f,
                          map.name+" both infantry and vehicle-width paths reach "+flag.name);
                }
            }
        }
        if (map.controlPoints.size()==7) {
            for (size_t j=5;j<7;++j) {
                const auto& outer=map.controlPoints[j];
                Check(outer.initialOwner==-1 &&
                     std::max(std::fabs(outer.position.x),std::fabs(outer.position.z))>=former*.94f,
                     map.name+" annex objective is neutral and makes the expanded sector worth visiting");
            }
        }
    }
}

void TestTerrainProfiles() {
    const MapPreset flat;
    Check(MapGroundHeight(flat,17,-8)==0.0f,"synthetic/legacy presets keep a flat floor");
    const TerrainStyle styles[]={TerrainStyle::GraniteRidge,TerrainStyle::TidalQuays,
                                 TerrainStyle::IronEmbankments};
    const float minimumPeak[]={3.2f,1.3f,1.8f};
    const float maximumGrade[]={.90f,.65f,.63f};
    for (int i=0;i<3;++i) {
        const auto m=MakeMapPreset(i);
        Check(m.terrain==styles[i],m.name+" has a distinct authored terrain style");
        Check(m.landmarks.size()>=2,m.name+" has at least two authored landmark anchors");
        Check(m.terrainPadHeights.size()==m.obstacles.size(),m.name+" precomputes each structural pad");
        float maxGrade=0.0f,peak=0.0f,maxAsymmetry=0.0f;
        constexpr float cell=1.0f;
        for (float x=-m.halfSize;x<m.halfSize;x+=cell) {
            for (float z=-m.halfSize;z<m.halfSize;z+=cell) {
                const float y=MapGroundHeight(m,x,z);
                const float grade=std::hypot(MapGroundHeight(m,x+cell,z)-y,
                                              MapGroundHeight(m,x,z+cell)-y)/cell;
                peak=std::max(peak,y);
                maxGrade=std::max(maxGrade,grade);
                maxAsymmetry=std::max(maxAsymmetry,std::fabs(y-MapGroundHeight(m,-x,-z)));
            }
        }
        Check(peak>=minimumPeak[i],m.name+" contains meaningfully elevated accessible routes");
        Check(maxGrade<=maximumGrade[i],m.name+" graded passes contain no sudden terrain cliffs");
        Check(maxAsymmetry<.0002f,m.name+" terrain retains balanced mirrored elevations");
        Check(MapGroundHeight(m,0,0)<.001f&&MapGroundHeight(m,m.halfSize,40)==0.0f,
              m.name+" central road and outer boundary remain at the base level");
        const auto onGround=[&](Vec3 p) {
            return std::fabs(p.y-MapGroundHeight(m,p.x,p.z)) < .0002f;
        };
        Check(onGround(m.blueSpawn)&&onGround(m.redSpawn),m.name+" both spawns match terrain");
        for (const auto& flag:m.controlPoints)
            Check(onGround(flag.position),m.name+" flag "+flag.name+" matches terrain");
        for (const auto& mark:m.landmarks)
            Check(onGround(mark.position),m.name+" landmark bases match terrain");
        for (const auto& cover:m.obstacles)
            for (float dx : {-.5f,.5f}) for (float dz : {-.5f,.5f})
                Check(onGround({cover.center.x+dx*cover.size.x,cover.center.y-cover.size.y*.5f,
                                cover.center.z+dz*cover.size.z}),
                      m.name+" all four cover corners land on one level structural pad");
    }
}

void TestDirectAndDegenerateNavigation() {
    const std::vector<Obstacle> empty;
    const Vec3 step = NavigateTowards({-8, 7, -4}, {8, -2, 8}, empty, 20);
    Check(std::fabs(step.x - 0.8f) < 0.0001f && std::fabs(step.z - 0.6f) < 0.0001f,
          "unobstructed direction follows the shortest direct path");
    Check(std::fabs(step.y) < 0.0001f, "navigation is horizontal regardless of input elevations");
    Check(DistanceXZ(NavigateTowards({2, 0, 3}, {2, 5, 3}, empty, 20), {}) < 0.0001f,
          "identical XZ positions require no movement");
    const Vec3 towardsEdge = NavigateTowards({9.2f, 0, 0}, {100, 0, 6}, empty, 10, 0.5f);
    Check(towardsEdge.x > 0 && towardsEdge.z > 0,
          "out-of-bounds destinations are clamped inside the playable arena");
    Check(IsClear({9.2f + 0.2f * towardsEdge.x, 0, 0.2f * towardsEdge.z}, empty, 10, 0.5f),
          "navigation does not steer a small step outside the arena boundary");
}

void TestDetourAroundCover() {
    const float radius = 0.45f;
    const float halfSize = 20.0f;
    const std::vector<Obstacle> cover = {{{0, 1.5f, 0}, {4, 3, 12}}};
    const Vec3 goal{14, 0, 0};
    Vec3 position{-14, 0, 0};
    const Vec3 first = NavigateTowards(position, goal, cover, halfSize, radius);
    Check(std::fabs(first.z) > 0.05f, "wall forces an initial detour away from the blocked direct line");
    bool enteredObstacle = false;
    bool leftBounds = false;
    bool attainedGoal = false;
    for (int step = 0; step < 360; ++step) {
        if (DistanceXZ(position, goal) < 0.6f) { attainedGoal = true; break; }
        const Vec3 direction = NavigateTowards(position, goal, cover, halfSize, radius);
        const float length = std::hypot(direction.x, direction.z);
        Check(length < 0.0001f || std::fabs(length - 1.0f) < 0.001f,
              "navigation direction is zero or a unit vector");
        if (length < 0.0001f) break;
        position.x += 0.35f * direction.x;
        position.z += 0.35f * direction.z;
        if (!IsClear(position, cover, halfSize + 100, radius)) enteredObstacle = true;
        if (position.x < -halfSize + radius || position.x > halfSize - radius ||
            position.z < -halfSize + radius || position.z > halfSize - radius) leftBounds = true;
    }
    Check(!enteredObstacle, "repeated steering never intersects inflated wall geometry");
    Check(!leftBounds, "A* route stays inside world boundaries");
    Check(attainedGoal || DistanceXZ(position, goal) < 0.6f,
          "repeated navigation arrives at the goal on the other side of cover");
}

void TestImpassableBarrierAndBlockedGoal() {
    const std::vector<Obstacle> barrier = {{{0, 1.5f, 0}, {2, 3, 40}}};
    const Vec3 impossible = NavigateTowards({-10, 0, 0}, {10, 0, 0}, barrier, 20, 0.45f);
    Check(std::hypot(impossible.x, impossible.z) < 0.0001f,
          "unreachable goal across a sealed barrier returns a stop direction");

    const std::vector<Obstacle> crate = {{{4, 1, 4}, {4, 2, 4}}};
    const Vec3 inside = NavigateTowards({-5, 0, -5}, {4, 0, 4}, crate, 20);
    Check(std::hypot(inside.x, inside.z) < 0.0001f,
          "navigation never aims for a goal embedded in solid cover");
}

} // namespace

int main() {
    TestPresetCatalogAndMetadata();
    TestExpandedSectorsAndRoutes();
    TestTerrainProfiles();
    TestDirectAndDegenerateNavigation();
    TestDetourAroundCover();
    TestImpassableBarrierAndBlockedGoal();
    if (failures) {
        std::cerr << failures << " map tests failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All map and navigation tests passed\n";
    return EXIT_SUCCESS;
}
