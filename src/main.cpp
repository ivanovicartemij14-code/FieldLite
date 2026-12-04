#include "Simulation.hpp"
#include "DemoTimeline.hpp"
#include "FireInputGate.hpp"
#include "SceneDetail.hpp"
#include "GraphicsPreferences.hpp"
#include "UiTheme.hpp"
#include "UiProgress.hpp"
#include "ArsenalPreview.hpp"
#include "CombatHud.hpp"
#include "PlayerMovement.hpp"
#include "ViewmodelMotion.hpp"
#include "ViewmodelCatalog.hpp"
#include "GameAudio.hpp"
#include "VisualPipeline.hpp"
#include "WorldVfx.hpp"
#include "WorldAtmosphere.hpp"
#include "SunShadows.hpp"
#include "WaterReflection.hpp"
#include "raymath.h"
#include "StartupError.hpp"
#include "Maps.hpp"
#include "Match.hpp"
#include "Weapons.hpp"
#include "Vehicles.hpp"

#include "raylib.h"
#include "rlgl.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <map>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace f = fieldlite;

constexpr Color kBlue=flui::Blue, kRed=flui::Red, kGold=flui::Sand, kWhite=flui::Ink, kMuted=flui::Muted;
enum class Screen { Title, Setup, Loadout, Arsenal, Playing, Paused, Settings, Results, Career, Loading };

Vector3 V(f::Vec3 p) { return {p.x, p.y, p.z}; }

Color Tint(Color value, float multiplier) {
    return {
        static_cast<unsigned char>(std::clamp(value.r * multiplier, 0.0f, 255.0f)),
        static_cast<unsigned char>(std::clamp(value.g * multiplier, 0.0f, 255.0f)),
        static_cast<unsigned char>(std::clamp(value.b * multiplier, 0.0f, 255.0f)),
        value.a
    };
}

Color TeamColor(f::Team team) { return team == f::Team::Blue ? kBlue : kRed; }
Color OwnerColor(int owner) { return owner == 0 ? kBlue : owner == 1 ? kRed : kMuted; }

using flui::Text;
using flui::Width;
bool UiButton(Rectangle r,const char* label,bool selected=false,int size=20) {
    return flui::Button(r,label,selected,size);
}
void SmallLabel(const char* label,int x,int y,int size=17,Color color=kMuted) {
    Text(label,x,y,size,color);
}
void Panel(Rectangle r) { flui::PanelBox(r); }

bool PointBlocked(f::Vec3 position, const std::vector<f::Obstacle>& obstacles,
                  float radius = 0.6f) {
    for (const auto& box : obstacles) {
        const float dx = std::fabs(position.x-box.center.x);
        const float dz = std::fabs(position.z-box.center.z);
        if (dx < box.size.x*0.5f+radius && dz < box.size.z*0.5f+radius) return true;
    }
    return false;
}

f::Scenario CreateScenario(const f::MapPreset& map, int botsPerTeam) {
    f::Scenario scenario;
    scenario.diverseBots=true;
    scenario.mapHalfSize = map.halfSize;
    scenario.obstacles = map.obstacles;
    scenario.player.position = f::Add(map.blueSpawn, {0, 1.65f, 0});
    for (int team = 0; team < 2; ++team) {
        const f::Vec3 base = team == 0 ? map.blueSpawn : map.redSpawn;
        const float forward = team == 0 ? 1.0f : -1.0f;
        for (int n = 0; n < botsPerTeam; ++n) {
            f::BotState bot;
            bot.team = team == 0 ? f::Team::Blue : f::Team::Red;
            // Staggered sections leave walkable gaps and avoid a shoulder-to-
            // shoulder wall of allies blocking the player's opening view.
            const int row = n/8;
            const float lateral = (n%8-3.5f)*3.0f + (row%2)*1.2f;
            bot.position = f::Add(base, {lateral, 0, forward*(row*2.8f+3.0f)});
            bot.position.x = std::clamp(bot.position.x, -map.halfSize+1, map.halfSize-1);
            bot.position.z = std::clamp(bot.position.z, -map.halfSize+1, map.halfSize-1);
            if (PointBlocked(bot.position, map.obstacles)) bot.position = base;
            bot.spawn = bot.position;
            bot.fireCooldown = 0.3f + 0.12f*(n%7);
            bot.strafePhase = 0.7f*n + static_cast<float>(team);
            scenario.bots.push_back(bot);
        }
    }
    return scenario;
}

std::vector<f::CapturePointState> CreateFlags(const f::MapPreset& map) {
    std::vector<f::CapturePointState> result;
    for (const auto& flag : map.controlPoints) {
        f::CapturePointState state;
        state.name = flag.name;
        state.position = flag.position;
        state.radius = flag.radius;
        state.owner = flag.initialOwner;
        state.influence = flag.initialOwner == 0 ? 1.0f : flag.initialOwner == 1 ? -1.0f : 0.0f;
        result.push_back(state);
    }
    return result;
}

std::vector<f::VehicleState> CreateVehicles(const f::MapPreset& map) {
    std::vector<f::VehicleState> result;
    for (int team = 0; team < 2; ++team) {
        for (int type = 0; type < 6; ++type) {
            f::VehicleState vehicle;
            vehicle.type = static_cast<f::VehicleType>(type);
            vehicle.team = team == 0 ? f::Team::Blue : f::Team::Red;
            const f::VehicleSpec& spec = f::GetVehicleSpec(vehicle.type);
            vehicle.health = spec.maxHealth;
            const f::Vec3 spawn = team == 0 ? map.blueSpawn : map.redSpawn;
            vehicle.position = f::Add(spawn, {(type-2.5f)*3.7f, 0, team == 0 ? -5.0f : 5.0f});
            vehicle.position.x = std::clamp(vehicle.position.x, -map.halfSize+3.0f, map.halfSize-3.0f);
            vehicle.position.z = std::clamp(vehicle.position.z, -map.halfSize+3.0f, map.halfSize-3.0f);
            vehicle.yaw = team == 0 ? 0.0f : PI;
            result.push_back(vehicle);
        }
    }
    return result;
}

struct RoundConfig {
    int mapIndex = 1;
    int botCount = 12;
    f::MatchSettings rules{};
    float timeLimit = 0; // 0 means no time limit
};

f::MapPreset MapForRound(const RoundConfig& setup) {
    auto map=f::MakeMapPreset(setup.mapIndex);
    if(setup.timeLimit>0.f && !map.hasWater && !map.railYard) {
        const auto spawn=map.blueSpawn;
        map.obstacles.push_back({{spawn.x+5.f,.48f,spawn.z+3.f},{2.5f,.96f,.86f}});
    }
    return map;
}

struct GameSession {
    const RoundConfig config;
    f::DemoTimeline demoTimeline;
    f::MapPreset map;
    f::Simulation sim;
    f::MatchState match;
    std::vector<f::VehicleState> vehicles;
    std::vector<f::Vec3> vehicleHeadings;
    std::vector<float> headingRefresh;
    std::vector<f::Vec3> previousExplosionPositions;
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

    explicit GameSession(RoundConfig setup)
        : config(setup), demoTimeline(setup.timeLimit > 0),
          map(MapForRound(setup)),
          sim(CreateScenario(map, setup.botCount)), match(CreateFlags(map), setup.rules),
          vehicles(CreateVehicles(map)) {
        sim.SetRespawnPoint(f::Add(map.blueSpawn, {0, 1.65f, 0}));
        vehicleHeadings.resize(vehicles.size());
        headingRefresh.resize(vehicles.size());
        for (size_t i = 0; i < headingRefresh.size(); ++i)
            headingRefresh[i] = static_cast<float>(i%5)*0.1f;
    }

    void Deploy(int flagIndex, int weaponIndex) {
        if (!hasDeployed) {
            hasDeployed = true;
            initialFlag = flagIndex;
            initialWeapon = weaponIndex;
        }
        const f::Vec3 anchor = flagIndex < 0 ? map.blueSpawn : match.FriendlySpawn(
            f::Team::Blue, static_cast<size_t>(flagIndex), map.blueSpawn);
        f::Vec3 spawn = anchor;
        // Capture-point centers contain an actual flag mast. Starting at the
        // center clips the first-person camera into the mast mesh.
        const std::array<f::Vec3, 8> positions{{
            {5, 0, -5}, {-5, 0, -5}, {5, 0, 5}, {-5, 0, 5},
            {7, 0, 0}, {-7, 0, 0}, {0, 0, -7}, {0, 0, 7}
        }};
        for (const auto& offset : positions) {
            const f::Vec3 candidate = f::Add(anchor, offset);
            if (std::fabs(candidate.x) > map.halfSize-2 ||
                std::fabs(candidate.z) > map.halfSize-2 ||
                PointBlocked(candidate, map.obstacles, 0.8f)) continue;
            bool occupied=false;
            for(const auto& v:vehicles) if(v.altitude<2.f&&v.health>0&&
               std::hypot(candidate.x-v.position.x,candidate.z-v.position.z)<3.8f) occupied=true;
            if(occupied) continue;
            spawn = candidate;
            break;
        }
        sim.SetRespawnPoint(f::Add(spawn, {0, 1.65f, 0}));
        sim.SetPlayerPosition(f::Add(spawn, {0, 1.65f, 0}));
        sim.SelectWeapon(weaponIndex);
    }

    f::Vec3 ClosestObjective(f::Team team) const {
        const f::Vec3 base = team == f::Team::Blue ? map.blueSpawn : map.redSpawn;
        f::Vec3 best = {0, 0, 0};
        float bestScore = 1.0e9f;
        for (const auto& point : match.Points()) {
            if (point.owner == (team == f::Team::Blue ? 0 : 1)) continue;
            const f::Vec3 delta = f::Subtract(point.position, base);
            const float distance = delta.x*delta.x + delta.z*delta.z;
            if (distance < bestScore) { bestScore = distance; best = point.position; }
        }
        if (bestScore == 1.0e9f && !match.Points().empty()) {
            best = match.Points()[match.Points().size()/2].position;
        }
        return best;
    }

    std::vector<f::Vec3> Fronts(f::Team team) const {
        const int ours=team==f::Team::Blue?0:1;
        const auto base=ours==0?map.blueSpawn:map.redSpawn;
        struct Ranked { float priority; f::Vec3 position; };
        std::vector<Ranked> targets;
        for(const auto& p:match.Points()){
            if(p.owner==ours&&!p.contested)continue;
            const auto v=f::Subtract(p.position,base);
            targets.push_back({std::hypot(v.x,v.z)-(p.contested?15.f:0.f),p.position});
        }
        std::stable_sort(targets.begin(),targets.end(),[](auto a,auto b){return a.priority<b.priority;});
        std::vector<f::Vec3> positions;
        for(size_t i=0;i<std::min<size_t>(3,targets.size());++i)positions.push_back(targets[i].position);
        if(positions.empty())positions.push_back(ClosestObjective(team));
        return positions;
    }

    void DamageVehicleRay(f::Vec3 start, f::Vec3 direction, float damage,
                          f::Team attacker) {
        const f::Vec3 ray = f::Normalize(direction);
        float nearest = 200.0f;
        int hit = -1;
        for (size_t i = 0; i < vehicles.size(); ++i) {
            const auto& v = vehicles[i];
            if (v.health <= 0 || v.team == attacker) continue;
            const f::Vec3 center = f::Add(v.position, {0, 1.25f, 0});
            const f::Vec3 relative = f::Subtract(center, start);
            const float projected = relative.x*ray.x + relative.y*ray.y + relative.z*ray.z;
            if (projected <= 0 || projected >= nearest) continue;
            const f::Vec3 miss = f::Subtract(relative, f::Scale(ray, projected));
            const float radius = v.type == f::VehicleType::Plane ? 3.4f :
                v.type == f::VehicleType::Tank ? 2.5f :
                v.type == f::VehicleType::Helicopter ? 2.6f : 1.9f;
            if (f::Length(miss) <= radius && sim.LineOfSight(start, center)) {
                nearest = projected;
                hit = static_cast<int>(i);
            }
        }
        if (hit >= 0) vehicles[static_cast<size_t>(hit)].health = std::max(
            0.0f, vehicles[static_cast<size_t>(hit)].health-damage);
    }

    void Tick(float dt) {
        dt = demoTimeline.Advance(dt);
        if (dt <= 0.0f) return;
        matchTime += dt;
        squadMessageTimer = std::max(0.0f, squadMessageTimer-dt);
        objectiveTimer -= dt;
        if (objectiveTimer <= 0.0f) {
            sim.SetTeamObjectives(f::Team::Blue,Fronts(f::Team::Blue));
            sim.SetTeamObjectives(f::Team::Red,Fronts(f::Team::Red));
            objectiveTimer = 1.0f;
        }
        sim.Tick(dt);
        // Projectiles are resolved by the simulation; apply their blast to
        // vehicle armor once per new explosion, including friendly fire.
        std::vector<f::Vec3> activeExplosions;
        for (const auto& blast : sim.Explosions()) {
            activeExplosions.push_back(blast.position);
            bool known = false;
            for (const auto& previous : previousExplosionPositions) {
                if (f::Length(f::Subtract(blast.position, previous)) < 0.05f) {
                    known = true;
                    break;
                }
            }
            if (known) continue;
            for (auto& vehicle : vehicles) {
                if (vehicle.health <= 0) continue;
                const float distance = f::Length(f::Subtract(vehicle.position, blast.position));
                if (distance < 6.0f) {
                    vehicle.health = std::max(0.0f, vehicle.health -
                        120.0f*(1.0f-distance/6.0f));
                }
            }
        }
        previousExplosionPositions.swap(activeExplosions);
        // Lightweight vehicle units. Blue vehicles remain accessible at their
        // base initially; red vehicles begin a flank after a short delay.
        // An unoccupied vehicle steers toward capture objectives, with a
        // grid path direction for the land vehicles.
        for (size_t vi = 0; vi < vehicles.size(); ++vi) {
            auto& vehicle = vehicles[vi];
            if (vehicle.occupied || vehicle.health <= 0.0f) continue;
            const bool friendly = vehicle.team == f::Team::Blue;
            const float activationDelay = config.timeLimit > 0 ? 16.0f : (friendly ? 24.0f : 5.0f);
            const bool dormant = matchTime < activationDelay;
            const auto& spec = f::GetVehicleSpec(vehicle.type);
            f::VehicleInput input;
            if (!dormant) {
                const f::Vec3 objective = ClosestObjective(vehicle.team);
                const f::Vec3 between = f::Subtract(objective, vehicle.position);
                const float distance = std::hypot(between.x, between.z);
                headingRefresh[vi] -= dt;
                if (headingRefresh[vi] <= 0) {
                    vehicleHeadings[vi] = spec.airborne ? f::Normalize({between.x, 0, between.z}) :
                        f::NavigateTowards(vehicle.position, objective, map.obstacles,
                                           map.halfSize, 1.5f);
                    headingRefresh[vi] = 0.55f + static_cast<float>(vi%4)*0.12f;
                }
                const f::Vec3 heading = vehicleHeadings[vi];
                if (f::Length(heading) > 0.1f && distance > 5.0f) {
                    const float desiredYaw = std::atan2(heading.x, heading.z);
                    const float error = std::remainder(desiredYaw-vehicle.yaw, 2.0f*PI);
                    input.steer = std::clamp(-error*2.1f, -1.0f, 1.0f);
                    input.throttle = std::fabs(error) > 1.45f ? 0.28f : 0.8f;
                } else input.brake = true;
                if (vehicle.type == f::VehicleType::Helicopter)
                    input.lift = vehicle.altitude < 7.0f ? 0.75f : 0.0f;
                if (vehicle.type == f::VehicleType::Plane)
                    input.pitch = vehicle.altitude < 8.0f ? 0.45f : 0.0f;
            } else input.brake = true;
            const f::Vec3 previous = vehicle.position;
            const float previousAltitude = vehicle.altitude;
            f::StepVehicle(vehicle, input, dt);
            const bool outside = std::fabs(vehicle.position.x) > map.halfSize-2.3f ||
                                 std::fabs(vehicle.position.z) > map.halfSize-2.3f;
            const bool building = vehicle.altitude < 5.0f &&
                                  PointBlocked(vehicle.position, map.obstacles, 1.7f);
            if (outside || building) {
                vehicle.position = previous;
                vehicle.altitude = previousAltitude;
                vehicle.speed *= 0.18f;
            }
            if (dormant || friendly || vehicle.gunCooldown > 0.0f) continue;
            f::Vec3 source = f::Add(vehicle.position, {0, 2.0f, 0});
            f::Vec3 target{};
            float bestDistance = 75.0f;
            if (sim.Player().health > 0) {
                target = f::Add(sim.Player().position, {0, -0.35f, 0});
                bestDistance = f::Length(f::Subtract(target, source));
            }
            for (const auto& bot : sim.Bots()) {
                if (bot.health <= 0 || bot.team != f::Team::Blue) continue;
                const f::Vec3 candidate = f::Add(bot.position, {0, 1.15f, 0});
                const float distance = f::Length(f::Subtract(candidate, source));
                if (distance < bestDistance) { target = candidate; bestDistance = distance; }
            }
            if (bestDistance < 58.0f && sim.LineOfSight(source, target)) {
                const float blast = vehicle.type == f::VehicleType::Tank ? 4.0f :
                    vehicle.type == f::VehicleType::Plane ? 2.4f : 0.0f;
                const f::Vec3 direction = f::Normalize(f::Subtract(target, source));
                sim.FireVehicleWeapon(source, direction,
                                      spec.weaponDamage, blast, f::Team::Red);
                if (blast <= 0.0f) DamageVehicleRay(source, direction,
                                                     spec.weaponDamage, f::Team::Red);
                vehicle.gunCooldown = vehicle.type == f::VehicleType::Tank ? 2.0f : 0.55f;
            }
        }
        const auto& score = sim.Score();
        while (lastBlueKills < score.blue) { match.RecordDeath(f::Team::Red); ++lastBlueKills; }
        while (lastRedKills < score.red) { match.RecordDeath(f::Team::Blue); ++lastRedKills; }
        match.Tick(dt, sim.Player().position, sim.Player().health > 0, sim.Bots());
    }
};

flart::WorldAtmosphere gAtmosphere;
flart::WaterReflection gWater;
f::SunShadows gSun;
constexpr float kSeaHeight=-.29f;

bool InView(const Camera3D& camera,Vector3 position,float extent,float aspect) {
    Vector3 d=Vector3Subtract(position,camera.position);
    const Vector3 forward=Vector3Normalize(Vector3Subtract(camera.target,camera.position));
    const Vector3 right=Vector3Normalize(Vector3CrossProduct(forward,camera.up));
    const Vector3 up=Vector3CrossProduct(right,forward);
    const float z=Vector3DotProduct(d,forward);
    if (z<-extent) return false;
    const float vertical=std::tan(camera.fovy*DEG2RAD*.5f);
    const float depth=std::max(0.0f,z);
    return std::fabs(Vector3DotProduct(d,right))<=depth*vertical*aspect+extent*1.6f &&
           std::fabs(Vector3DotProduct(d,up))<=depth*vertical+extent*1.6f;
}

void DrawRoad(float halfSize) {
    // Render road arms as disjoint patches: overlapping equal-depth quads flicker.
    const auto road=[](Vector3 center,Vector2 size,float repeat) {
        if(!gAtmosphere.DrawGround(flart::Surface::Asphalt,center,size,repeat))
            DrawPlane(center,size,{121,126,126,255});
    };
    road({0,-.04f,0},{9.4f,halfSize*2},5.5f);
    for(float side:{-1.f,1.f})
        road({side*(halfSize+4.7f)*.5f,-.04f,0},{halfSize-4.7f,8.0f},5.5f);

    for (int i = -static_cast<int>(halfSize/6); i <= static_cast<int>(halfSize/6); ++i) {
        if(i==0)continue;
        DrawCube({0, -0.022f, i*6.0f}, 0.16f, 0.004f, 2.3f, {211,191,126,255});
        DrawCube({i*6.0f, -0.022f, 0}, 2.3f, 0.004f, 0.15f, {211,191,126,255});
    }
}

// Procedural decorative scenery (no external assets).
// Optional imported model renderer. Missing packs leave the procedural renderer intact.
struct ImportedAsset {
    Model model{};
    bool loaded = false;
    BoundingBox bounds{};
};
struct ImportedAssets {
    std::map<std::string, ImportedAsset> items;
    bool enabled = true;
    static std::string FindFirst(const std::string& dir) {
        namespace fs = std::filesystem;
        std::error_code ec;
        if (!fs::exists(dir, ec)) return {};
        for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
             it != end && !ec; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            std::string ext = it->path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c){return std::tolower(c);});
            if (ext == ".glb" || ext == ".gltf" || ext == ".obj") return it->path().string();
        }
        return {};
    }
    void LoadPack(const char* directory, const char* label, const char* const* names, size_t count) {
        size_t loaded = 0;
        for (size_t i = 0; i < count; ++i) {
            const char* name = names[i];
            const std::string relative = std::string("assets/") + directory + "/" + name + ".glb";
            std::string filename = std::string(GetApplicationDirectory()) + relative;
            if (!FileExists(filename.c_str())) filename = relative;
            if (!FileExists(filename.c_str())) continue;
            ImportedAsset asset;
            asset.model = LoadModel(filename.c_str());
            asset.loaded = asset.model.meshCount > 0;
            if (asset.loaded) {
                asset.bounds = GetModelBoundingBox(asset.model);
                items[name] = asset;
                ++loaded;
            } else {
                UnloadModel(asset.model);
                TraceLog(LOG_WARNING, "ASSETS: Could not load %s", filename.c_str());
            }
        }
        TraceLog(LOG_INFO, "%s: %d models loaded", label, static_cast<int>(loaded));
    }
    void LoadTroops() {
        std::array<std::string,62> keys{};
        std::array<const char*,62> names{};
        constexpr std::array<const char*,6> groups{"idle","walk","run","fire","reload","death"};
        constexpr std::array<int,6> counts{2,6,8,4,5,6};
        size_t i=0;
        for (const char* team : {"blue","red"})
            for (size_t group=0; group<groups.size(); ++group)
                for (int j=0; j<counts[group]; ++j) {
                    keys[i]=std::string(team)+"-"+groups[group]+"-"+std::to_string(j);
                    names[i]=keys[i].c_str();
                    ++i;
                }
        LoadPack("troops", "TROOPS", names.data(), names.size());
    }
    void Load() {
        const char* nature[] = {"tree_default", "tree_cone", "tree_oak", "tree_detailed",
            "plant_bush", "plant_bushLarge", "rock_largeA", "rock_largeB",
            "rock_smallA", "grass_large", "stump_round", "log", "plant_flatTall"};
        const char* iron[] = {"boxcar-rust", "boxcar-teal", "depot", "warehouse", "cargo",
            "barrier", "gantry", "track", "yard", "horizon"};
        LoadPack("nature", "NATURE KIT", nature, std::size(nature));
        LoadPack("iron", "IRON JUNCTION", iron, std::size(iron));
        const char* importedScenery[] = {
            "granite-hall","granite-shop","iron-depot","iron-warehouse","water-tower",
            "iron-boxcar","iron-car-red","iron-car-blue","iron-track",
            "granite-rock-a","granite-rock-b","granite-tree","granite-tree-tall","granite-timber",
            "tidal-dock","tidal-rock","factory-crate","factory-long-crate","factory-crane",
            "tidal-container-a","tidal-container-b","tidal-container-c","tidal-pile",
            "tidal-tug","tidal-buoy","tidal-ship"};
        LoadPack("scenery", "KENNEY SCENERY", importedScenery, std::size(importedScenery));
        for(const char* item:f::kViewKeys)
            if(item && *item && !items.count(item)) LoadPack("viewmodels","VIEWMODEL",&item,1);
        LoadTroops();
    }
    bool DrawNative(const char* key,Vector3 position,Color tint=WHITE) const {
        if (!enabled) return false;
        const auto it = items.find(key);
        if (it == items.end()) return false;
        gSun.DrawModelLit(it->second.model,position,1.0f,tint);
        return true;
    }
    bool DrawFitted(const char* key, Vector3 position, Vector3 size, float yaw = 0.0f,
                    Color tint = WHITE) const {
        if (!enabled) return false;
        const auto it = items.find(key);
        if (it == items.end()) return false;
        const ImportedAsset& asset = it->second;
        const auto& b = asset.bounds;
        const Vector3 extent{b.max.x-b.min.x, b.max.y-b.min.y, b.max.z-b.min.z};
        if (extent.x <= 0.0001f || extent.y <= 0.0001f || extent.z <= 0.0001f)
            return false;
        rlPushMatrix();
        rlTranslatef(position.x, position.y, position.z);
        rlRotatef(yaw, 0, 1, 0);
        rlScalef(size.x/extent.x, size.y/extent.y, size.z/extent.z);
        rlTranslatef(-(b.min.x+b.max.x)*0.5f, -b.min.y, -(b.min.z+b.max.z)*0.5f);
        gSun.DrawModelLit(asset.model,{0,0,0},1.0f,tint);
        rlPopMatrix();
        return true;
    }
    bool Draw(const char* key,Vector3 position,float yawDegrees,float desiredHeight,Color tint,float wind=0) const {
        if (!enabled) return false;
        auto it = items.find(key);
        if (it == items.end() || !it->second.loaded) return false;
        const Model& model = it->second.model;
        const BoundingBox& box = it->second.bounds;
        const float height = box.max.y-box.min.y;
        if (height <= 0.0001f) return false;
        const float scale = desiredHeight/height;
        // Translate mesh's base to the world ground before applying the model transform.
        rlPushMatrix();
        rlTranslatef(position.x, position.y, position.z);
        rlRotatef(wind, 0, 0, 1);
        rlRotatef(yawDegrees, 0, 1, 0);
        rlScalef(scale, scale, scale);
        rlTranslatef(-(box.min.x+box.max.x)*0.5f, -box.min.y, -(box.min.z+box.max.z)*0.5f);
        gSun.DrawModelLit(model,{0,0,0},1.0f,tint);
        rlPopMatrix();
        return true;
    }
    void Unload() {
        for (auto& [key, asset] : items) if (asset.loaded) UnloadModel(asset.model);
        items.clear();
    }
};
ImportedAssets gImportedAssets;

void DrawPineTree(Vector3 base, float scale) {
    DrawCylinder({base.x, 1.1f*scale, base.z}, 0.24f*scale, 0.32f*scale,
                 2.2f*scale, 7, {106, 81, 59, 255});
    DrawCylinder({base.x, 2.7f*scale, base.z}, 0.1f, 1.55f*scale, 3.5f*scale,
                 7, {71, 111, 72, 255});
    DrawCylinder({base.x, 3.7f*scale, base.z}, 0.07f, 1.1f*scale, 2.5f*scale,
                 7, {80, 134, 77, 255});
    DrawCylinder({base.x, 4.55f*scale, base.z}, 0.04f, 0.66f*scale, 1.7f*scale,
                 7, {93, 148, 85, 255});
}

bool FitScenery(const char* key, const f::Obstacle& obstacle, float yaw = 0.0f,
                Color tint = WHITE) {
    Vector3 size = V(obstacle.size);
    if (std::fabs(std::sin(yaw*DEG2RAD)) > .5f) std::swap(size.x, size.z);
    const auto& p = obstacle.center;
    return gImportedAssets.DrawFitted(key, {p.x,p.y-obstacle.size.y*.5f,p.z}, size, yaw, tint);
}

bool DrawImportedCover(const f::Obstacle& o, bool coast) {
    const bool sideways = o.size.x > o.size.z;
    if (o.size.y<1.1f) return FitScenery("barrier",o,sideways?90:0,{223,223,202,255});
    if (coast) {
        const float span = std::max(o.size.x,o.size.z);
        if (span >= 11.0f) {
            const char* key = o.center.x < 0 ? "tidal-container-a" : "tidal-container-b";
            return FitScenery(key,o,sideways?90:0,{224,224,220,255});
        }
        if (span >= 7.0f)
            return FitScenery(o.size.y < 3.0f ? "tidal-container-c" : "iron-warehouse",o,
                              o.size.y < 3.0f ? (sideways?90:0) : (sideways?0:90),
                              {225,224,214,255});
        return FitScenery("tidal-pile",o,o.center.z < 0 ? 180 : 0,{232,227,217,255});
    }
    if (o.size.y >= 3.0f)
        return FitScenery(sideways ? "granite-hall" : "granite-shop",o,sideways?0:90,
                          {230,228,214,255});
    if (o.size.x >= 5.0f)
        return FitScenery("granite-rock-a",o,0,{203,207,199,255});
    return FitScenery("factory-crate",o,o.center.x<0 ? 0 : 90,{207,204,192,255});
}

void DrawCoastDressing(float h,f::SceneDetail detail,double clock=0,bool geometryOnly=false) {
    const Vector3 tugSize{4.7f,5.6f,10.6f};
    const float t=float(clock);
    gImportedAssets.DrawFitted("tidal-tug",{-31+.9f*std::sin(t*.19f),-.34f+.09f*std::sin(t*.71f),-h-9},
                               tugSize,90,{234,221,202,255});
    gImportedAssets.DrawFitted("tidal-ship",{35,-.67f+.05f*std::sin(t*.42f),h+11},
                               {7.4f,7.8f,26},90,{216,222,215,255});
    for (float direction : {-1.0f,1.0f}) {
        // Painted aprons sit within existing flat ground; offshore docks remain decorative.
        if (!geometryOnly) {
            if (!gAtmosphere.DrawGround(flart::Surface::Concrete,{direction*33,-.082f,direction*(h-5.0f)},
                                         {30,8.5f},8,{226,221,202,255}))
                DrawCube({direction*33,-.105f,direction*(h-5.0f)},30,.045f,8.5f,{122,129,124,255});
            DrawCube({direction*33,-.070f,direction*(h-.78f)},30,.022f,.46f,{174,162,129,255});
        }
        for (int i=0; i<3; ++i) {
            gImportedAssets.DrawFitted("tidal-dock",{direction*(27.0f+5.5f*i),-1.6f,direction*(h+1.9f)},
                                       {5.4f,1.65f,7.3f},0,{207,193,170,255});
        }
        gImportedAssets.DrawFitted("tidal-buoy",{direction*41,-.52f+.12f*std::sin(t*1.35f+direction),
                                                -direction*(h+7)},{1.05f,2.1f,1.05f});
        gImportedAssets.DrawFitted("tidal-rock",{direction*(h+2.7f),-.45f,-direction*24},
                                   {11,3.8f,7.8f},0,{214,221,209,255});
    }
    for (float side : {-1.0f,1.0f}) {
        for (int i=0;i<3;++i) {
            const float x=side*(21.0f+8.5f*i), z=side*(h+2.7f);
            DrawCylinder({x,.35f,z},.12f,.18f,1.4f,6,{71,82,82,255});
            DrawSphereEx({x,1.78f,z},.14f,6,5,i%2?Color{249,181,99,255}:Color{210,234,225,255});
        }
    }
    if (!geometryOnly && detail != f::SceneDetail::Low) {
        for (int i=0; i<50; ++i) {
            const float edge= (i&1)?1.0f:-1.0f;
            const float x=std::sin(i*7.42f)*h*1.14f;
            const float z=edge*(h+2.3f+9.2f*std::fabs(std::cos(i*6.6f)));
            DrawCube({x,-.26f,z},2.1f+(i%7)*.4f,.02f,.10f,{161,194,190,255});
        }
    }
}

void DrawGraniteDressing(float h, f::SceneDetail detail) {
    rlPushMatrix();
    rlScalef(h/54.0f,1,h/54.0f);
    gImportedAssets.DrawNative("horizon",{0,-.17f,0});
    rlPopMatrix();
    gImportedAssets.DrawFitted("water-tower",{-33,-.14f,h+5},{4.2f,11.5f,4.2f},
                               20,{220,217,201,255});
    if (detail != f::SceneDetail::Low) {
        for (int i=0; i<12; ++i) {
            const float side=i%2==0?1.0f:-1.0f;
            const float x=side*(h*.87f + std::sin(i*12.7f)*3.1f);
            const float z=std::cos(i*6.43f)*h*.86f;
            gImportedAssets.DrawFitted(i%3==0?"granite-timber":"granite-rock-b",{x,-.14f,z},
                                       {2.1f,1.15f,1.7f},i*19.0f,{212,214,201,255});
        }
    }
}

void DrawRailYardGround(float half, f::SceneDetail detail) {
    // All tracks and perimeter landmarks are decoration, not simulation objects.
    if(!gAtmosphere.DrawGround(flart::Surface::Gravel,{0,-.14f,0},{half*2,half*2},5.7f,{240,231,211,255}))
        DrawPlane({0,-.14f,0},{half*2,half*2},{142,131,109,255});
    rlPushMatrix();rlScalef(half/54.f,1,half/54.f);
    gImportedAssets.DrawNative("horizon",{0,-.17f,0});
    rlPopMatrix();
    for (float x : {-8.0f,8.0f}) {
        DrawCube({x,-0.123f,0},4.18f,.016f,2*half,{105,98,87,255});
        if (detail != f::SceneDetail::Low &&
            gImportedAssets.DrawFitted("iron-track", {x,-0.112f,0}, {4.06f,0.16f,12},0,{151,129,111,255})) {
            for (int section = -int(half/12); section <= int(half/12); ++section)
                if (section) gImportedAssets.DrawFitted("iron-track", {x,-0.112f,section*12.0f},
                                                        {4.06f,0.16f,12},0,{151,129,111,255});
        } else {
            DrawCube({x,-0.108f,0},4.06f,.045f,2*half,{105,98,87,255});
            for (float dx : {-.88f,.88f})
                DrawCube({x+dx,-.055f,0},.145f,.030f,2*half,{180,175,154,255});
            for (int z=-int(half-2); z<=int(half-2); z+=2)
                DrawCube({x,-.078f,float(z)},2.98f,.025f,.30f,{121,101,77,255});
        }
    }
    // Outside the movement bounds: skyline features only.
    gImportedAssets.DrawFitted("gantry", {-50,-.14f,half+8}, {23,13,5});
    if (detail != f::SceneDetail::Low) {
        gImportedAssets.DrawFitted("gantry", {50,-.14f,-half-8}, {23,13,5}, 180, {221,220,218,255});
        gImportedAssets.DrawFitted("factory-crane", {-48,-.14f,-half-3}, {6.5f,7.8f,5.5f},90,
                                   {219,201,180,255});
    }

}

bool DrawRailProp(const f::Obstacle& obstacle) {
    const float x = obstacle.center.x, z = obstacle.center.z;
    const char* key = nullptr;
    if (std::fabs(x) < 11.0f) {
        key = z < -15.0f ? "iron-boxcar" : (x < 0 ? "iron-car-red" : "iron-car-blue");
        if (FitScenery(key,obstacle,z < 0 ? 180.0f : 0.0f,{228,220,204,255})) return true;
        key = x < 0 ? "boxcar-rust" : "boxcar-teal";
    } else if (obstacle.size.y >= 4.0f) {
        const bool wide = obstacle.size.x > obstacle.size.z;
        if (FitScenery(wide?"iron-depot":"iron-warehouse",obstacle,wide?0:90,
                        {218,218,206,255})) return true;
        key = wide ? "depot" : "warehouse";
    } else if (std::fabs(x) > 30.0f) key = "barrier"; // Custom profile matches this cover.
    else {
        if (FitScenery("factory-long-crate",obstacle,90,{221,214,198,255})) return true;
        key = "cargo";
    }
    return FitScenery(key,obstacle,z < 0 ? 180.0f : 0.0f);
}

void DrawArenaCover(const f::Obstacle& obstacle,bool coast,bool rail,bool trim) {
        if (rail ? DrawRailProp(obstacle) : DrawImportedCover(obstacle,coast)) return;
        const float x=obstacle.center.x,z=obstacle.center.z;
        const bool small=obstacle.size.y<3.0f;
        const bool freight=rail && std::fabs(x)<11.0f;
        const Color wall=freight?Color{154,83,55,255}:coast?Color{160,158,149,255}:Color{141,145,147,255};
        const Color tone=small?Tint(wall,.83f):wall;
        if(!gAtmosphere.DrawCladBox(freight?flart::Surface::Asphalt:flart::Surface::Concrete,
                                   V(obstacle.center),V(obstacle.size),tone,3.8f))
            DrawCubeV(V(obstacle.center),V(obstacle.size),tone);
        if (!small && !freight && trim) {
            const float front=z+obstacle.size.z*.5f+.013f;
            DrawCube({x,1.15f,front},1.5f,2.2f,.028f,{78,93,107,255});
        }
}
void DrawWaterSurface(float half,const Camera3D* camera,double clock,bool reflected) {
    const Vector2 ocean{half*4.6f,half*4.6f};
    if (!(reflected && camera && gWater.Draw({0,kSeaHeight,0},ocean,
                  GetScreenWidth(),GetScreenHeight(),*camera,clock)) &&
        !gAtmosphere.DrawGround(flart::Surface::Water,{0,kSeaHeight,0},ocean,11,WHITE,clock))
        DrawPlane({0,kSeaHeight,0},ocean,{76,139,152,255});
}

void DrawArena(const GameSession& game,f::SceneDetail detail,const Camera3D* camera=nullptr,
               double clock=0,bool seaAlreadyDrawn=false) {
    const auto budget = f::BudgetFor(detail);
    const bool coast = game.map.hasWater;
    const bool rail = game.map.railYard;
    const float half = game.map.halfSize;
    if (!rail && !gAtmosphere.DrawGround(coast?flart::Surface::Concrete:flart::Surface::Grass,
                                         {0,-.14f,0},{half*2,half*2},coast?6.0f:7.0f))
        DrawPlane({0,-.14f,0},{half*2,half*2},coast?Color{162,158,126,255}:Color{106,143,101,255});
    if (coast) {
        if (!seaAlreadyDrawn) DrawWaterSurface(half,camera,clock,false);
        DrawCoastDressing(half,detail,clock);
        const auto quay=[](Vector3 p,Vector2 s,float repeat) {
            if(!gAtmosphere.DrawGround(flart::Surface::Asphalt,p,s,repeat,{180,196,190,255}))
                DrawPlane(p,s,{141,148,138,255});
        };
        const float reach=half*.925f;
        quay({0,-.062f,0},{11.5f,reach*2},6.0f);
        for(float side:{-1.f,1.f})
            quay({side*(reach+5.75f)*.5f,-.062f,0},{reach-5.75f,12.f},6.0f);
        for (int n=-int(reach/5.2f); n<=int(reach/5.2f); ++n) {
            if(n!=0) DrawCube({0,-.039f,n*5.2f},0.15f,.004f,2.1f,kGold);
        }
    } else if (rail) {
        DrawRailYardGround(half, detail);
    } else {
        DrawGraniteDressing(half,detail);
        DrawRoad(half);
        for (int n = 0; n < budget.groundPatchSamples; ++n) {
            const float x = std::sin(n*24.7f)*half*0.90f;
            const float z = std::cos(n*17.3f)*half*0.90f;
            if (std::fabs(x) < 7.0f || std::fabs(z) < 6.0f) continue;
            gAtmosphere.DrawGround(flart::Surface::Grass,{x,-.085f,z},{3.2f,2.7f},7.0f,
                                   n%2==0?Color{211,225,199,147}:Color{236,248,225,132});
        }
    }
    const float aspect=float(GetScreenWidth())/std::max(1,GetScreenHeight());
    for (const auto& obstacle:game.sim.Obstacles()) {
        if (camera && !InView(*camera,V(obstacle.center),f::Length(obstacle.size)*.55f,aspect)) continue;
        DrawArenaCover(obstacle,coast,rail,budget.buildingTrim);
    }
    for (int i = 0; i < budget.treeSamples; ++i) {
        const float x = std::sin(i*8.912f)*half*0.95f;
        const float z = std::cos(i*4.667f)*half*0.95f;
        if (coast) {
            if (std::fabs(x) > half*.84f && i%3==0)
                gImportedAssets.DrawFitted("tidal-rock",{x,-.15f,z},{3,0.85f,2.1f},i*17.0f,{192,195,181,255});
            continue;
        }
        if (rail ? (std::fabs(x) < half*.80f && std::fabs(z) < half*.83f)
                 : (std::fabs(x) < 15.0f && std::fabs(z) < 15.0f)) continue;
        const f::Vec3 pos{x, 0, z};
        if (PointBlocked(pos,game.map.obstacles) ||
            (camera && !InView(*camera,{x,2.4f,z},4.0f,aspect))) continue;
        if (rail) {
            const float scale = .54f+(i%5)*.11f;
            DrawCylinder({x,0,z},.12f,.18f,1.9f*scale,7,{102,85,66,255});
            DrawCylinder({x,1.0f*scale,z},.03f,1.44f*scale,2.1f*scale,8,{78,102,83,255});
            DrawCylinder({x,1.92f*scale,z},.02f,1.10f*scale,2.15f*scale,8,{92,115,91,255});
            DrawCylinder({x,2.76f*scale,z},.02f,.76f*scale,2.16f*scale,8,{111,132,103,255});
            continue;
        }
        if (!coast &&
            gImportedAssets.Draw(i%2==0?"granite-tree":"granite-tree-tall",{x,0,z},i*43.0f,
                                 4.2f+(i%5)*.5f,{180,196,156,255},
                                 f::PresetIndex(detail)>=2 ? 1.4f*std::sin(float(clock)*1.38f+i*.65f) : 0)) continue;
        if (!gImportedAssets.Draw((i%4==0?"tree_cone":i%4==1?"tree_default":i%4==2?"tree_oak":"tree_detailed"), {x,0,z}, i*43.0f, 4.2f+(i%5)*0.5f, WHITE))
            DrawPineTree({x, 0, z}, 0.70f+(i%5)*0.12f);
    }
    if (!rail && !coast && detail != f::SceneDetail::Low) {
        for (unsigned i=0; i<budget.scenerySamples/3; ++i) {
            const float x=std::sin(i*13.9f)*half*.96f;
            const float z=std::cos(i*8.14f)*half*.94f;
            if (std::fabs(x)<12 || std::fabs(z)<8 ||
                PointBlocked({x,0,z},game.map.obstacles,1.3f)) continue;
            const float scale=.49f+(i%7)*.084f;
            gImportedAssets.DrawFitted(i%3==0?"granite-rock-a":"granite-rock-b",{x,-.14f,z},
                                       {scale,.38f*scale,scale},i*39.0f,{175,188,172,255});
        }
    }
    for (const auto& flag : game.match.Points()) {
        const Color color = OwnerColor(flag.owner);
        // Preserve the detailed surface instead of tinting an entire solid disc.
        for(int edge=0;edge<40;++edge) {
            const float a=edge*2.0f*PI/40,b=(edge+.72f)*2.0f*PI/40;
            DrawLine3D({flag.position.x+std::cos(a)*flag.radius,.015f,flag.position.z+std::sin(a)*flag.radius},
                       {flag.position.x+std::cos(b)*flag.radius,.015f,flag.position.z+std::sin(b)*flag.radius},
                       Fade(color,.55f));
        }
        DrawCylinder({flag.position.x, 1.85f, flag.position.z}, 0.07f, 0.08f,
                     3.7f, 8, {213, 222, 224, 255});
        const float x = flag.position.x, z = flag.position.z;
        DrawTriangle3D({x, 3.65f, z}, {x+1.5f, 3.15f, z}, {x, 2.78f, z}, color);
        DrawSphere({x, 3.73f, z}, 0.15f, {239, 228, 172, 255});
    }
}

// Detailed procedural low-poly infantry model, assembled from shaded primitives.
// No external copyrighted assets or textures are required.

struct TroopMotion {
    f::Vec3 last{};
    float yaw=0, gait=0, speed=0, deadFor=0, poseClock=9, lastCooldown=0;
    int visualShots=0;
    bool valid=false, dead=false, cosmeticReload=false;

    void Update(const f::BotState& bot,float dt) {
        if (bot.health<=0) {
            if (!dead) deadFor=0;
            dead=true;
            deadFor+=dt;
            return;
        }
        if (!valid || dead) {
            const bool revived=dead;
            *this={};
            last=bot.position;
            yaw=bot.team==f::Team::Red ? 180.0f : 0.0f;
            gait=std::fabs(bot.strafePhase);
            valid=true;
            lastCooldown=bot.fireCooldown;
            if (revived) return;
        }
        if (dt<=0) return;
        const float dx=bot.position.x-last.x,dz=bot.position.z-last.z;
        last=bot.position;
        const float distance=std::hypot(dx,dz);
        speed=distance<1.4f ? distance/dt : 0;
        if (speed>.35f) {
            yaw+=std::remainder(std::atan2(dx,dz)*RAD2DEG-yaw,360.0f)*std::min(dt*15,1.0f);
            gait=std::fmod(gait+distance*1.35f,64.0f);
        }
        poseClock+=dt;
        if (bot.fireCooldown>lastCooldown+.09f) {
            poseClock=0;
            cosmeticReload=(++visualShots%7==0);
        }
        lastCooldown=bot.fireCooldown;
    }
};

bool DrawImportedSoldier(const f::BotState& bot,double time,const TroopMotion& motion) {
    const char* pose="idle";
    int frame=static_cast<int>(time*1.1+std::fabs(bot.strafePhase))%2;
    if (bot.health<=0) { pose="death"; frame=std::min(5,int(motion.deadFor*7.82f)); }
    else if (motion.poseClock<.29f) { pose="fire"; frame=std::min(3,int(motion.poseClock*13.8f)); }
    else if (motion.cosmeticReload && motion.poseClock<.91f) {
        pose="reload"; frame=std::min(4,int((motion.poseClock-.29f)*8.06f));
    } else if (motion.speed>=2.9f) { pose="run"; frame=int(motion.gait*2.0f)%8; }
    else if (motion.speed>.35f) { pose="walk"; frame=int(motion.gait*2.0f)%6; }
    const char* key=TextFormat("%s-%s-%d",bot.team==f::Team::Blue?"blue":"red",pose,frame);
    rlPushMatrix();
    rlTranslatef(bot.position.x,0,bot.position.z);
    rlRotatef(motion.yaw,0,1,0);
    const bool drawn = gImportedAssets.DrawNative(key,{0,0,0});
    rlPopMatrix();
    return drawn;
}

void DrawSoldier(const f::BotState& bot, double time) {
    if (bot.health <= 0) return;
    const float x = bot.position.x, z = bot.position.z;
    const Color cloth = TeamColor(bot.team);
    const Color armor = Tint(cloth, 0.63f);
    const Color seam{38, 47, 53, 255};
    const Color metal{67, 78, 82, 255};
    const float stride = 0.18f*std::sin(static_cast<float>(time)*7.5f + bot.strafePhase);
    // Boots, knee pads and separate trouser segments.
    for (int side : {-1, 1}) {
        float sx=x+side*0.21f;
        float step=side*stride;
        DrawCapsule({sx,0.85f,z}, {sx+side*0.025f,0.28f,z+step}, 0.17f, 7, 4, Tint(cloth,0.78f));
        DrawSphereEx({sx,0.59f,z+step*0.55f},0.19f,8,5,armor);
        DrawCube({sx,0.14f,z+step+0.09f},0.33f,0.23f,0.54f,seam);
        DrawCube({sx,0.78f,z+0.12f},0.25f,0.17f,0.14f,armor);
    }
    // Tapered jacket, ballistic vest and segmented protective plates.
    DrawCylinder({x,1.26f,z},0.34f,0.45f,0.91f,8,cloth);
    DrawCube({x,1.28f,z+0.22f},0.69f,0.76f,0.17f,armor);
    DrawCube({x,1.47f,z+0.32f},0.54f,0.20f,0.04f,Tint(cloth,0.85f));
    DrawCube({x,1.18f,z+0.32f},0.54f,0.24f,0.04f,Tint(cloth,0.70f));
    DrawCube({x,0.91f,z},0.82f,0.14f,0.54f,seam);
    for (int side : {-1,1}) {
        const float sx=x+side*0.44f;
        DrawSphereEx({sx,1.56f,z},0.22f,8,5,armor);
        DrawCapsule({sx,1.47f,z},{sx+side*0.055f,1.01f,z+0.25f},0.14f,8,4,cloth);
        DrawSphereEx({sx+side*0.055f,1.02f,z+0.25f},0.15f,7,5,seam);
        DrawCube({sx,1.13f,z+0.29f},0.20f,0.22f,0.19f,metal);
        DrawCube({x+side*0.37f,1.26f,z-0.31f},0.19f,0.47f,0.19f,armor);
    }
    // Neck, face, angular helmet, visor and ear protection.
    DrawCylinder({x,1.82f,z},0.15f,0.16f,0.25f,8,{178,145,119,255});
    DrawSphereEx({x,2.04f,z},0.32f,10,7,{214,177,147,255});
    DrawSphereEx({x,2.23f,z-0.035f},0.385f,10,5,Tint(cloth,0.67f));
    DrawCube({x,2.18f,z+0.23f},0.72f,0.105f,0.30f,armor);
    DrawCube({x,2.055f,z+0.31f},0.53f,0.16f,0.095f,{31,48,56,255});
    for(int side : {-1,1}) DrawCube({x+side*0.32f,2.04f,z},0.11f,0.24f,0.27f,seam);
    // Rifle with barrel, handguard, magazine, sights and stock.
    DrawCube({x+0.14f,1.22f,z+0.43f},0.18f,0.19f,0.85f,metal);
    DrawCube({x+0.14f,1.24f,z+0.95f},0.09f,0.08f,0.40f,seam);
    DrawCube({x+0.14f,1.05f,z+0.45f},0.13f,0.28f,0.18f,seam);
    DrawCube({x+0.14f,1.34f,z+0.52f},0.07f,0.12f,0.14f,{145,151,139,255});
    DrawCube({x+0.14f,1.20f,z+0.05f},0.16f,0.18f,0.35f,seam);
}


// FieldLite 0.5: enhanced procedural vehicle details (original geometry).
static void DrawVehicleFinish(f::VehicleType type,Color team,double /*time*/) {
    const Color dark{36,43,48,255};
    const Color trim{105,116,112,255};
    const Color glass{89,148,170,255};
    if (type==f::VehicleType::Jeep) {
        for (int side : {-1,1}) {
            DrawCube({side*0.82f,0.84f,1.38f},0.22f,0.19f,0.12f,{245,222,157,255});
            DrawCube({side*0.81f,0.83f,-1.62f},0.26f,0.17f,0.09f,{185,57,51,255});
            DrawCube({side*0.96f,1.32f,0.26f},0.14f,0.16f,0.30f,dark);
        }
        DrawCube({0,0.77f,1.66f},1.80f,0.15f,0.16f,dark);
        for (int n=-3;n<=3;n++) DrawCube({n*0.20f,0.94f,1.64f},0.095f,0.24f,0.03f,dark);
    } else if(type==f::VehicleType::Tank || type==f::VehicleType::APC) {
        for(int side : {-1,1}) {
            for(int i=-3;i<=3;i++) {
                float z=i*0.58f;
                DrawCylinderEx({side*1.86f,0.50f,z},{side*1.91f,0.50f,z},0.31f,0.31f,9,trim);
                DrawCylinderEx({side*1.92f,0.50f,z},{side*1.94f,0.50f,z},0.13f,0.13f,8,dark);
            }
            DrawCube({side*1.12f,1.53f,-1.10f},0.31f,0.15f,0.75f,trim);
            DrawCube({side*0.86f,1.20f,2.32f},0.28f,0.16f,0.12f,{202,176,110,255});
        }
        DrawCube({0,2.43f,0.02f},0.60f,0.13f,0.60f,dark);
        DrawCube({0,2.46f,0.09f},0.32f,0.16f,0.33f,glass);
    } else if(type==f::VehicleType::Helicopter) {
        for(int side : {-1,1}) {
            DrawCube({side*0.98f,1.43f,0.12f},0.08f,0.42f,1.25f,dark);
            DrawCube({side*0.65f,0.55f,1.18f},0.10f,0.90f,0.12f,trim);
            DrawCube({side*0.65f,0.55f,-1.13f},0.10f,0.90f,0.12f,trim);
        }
        DrawCube({0,1.72f,-4.39f},1.45f,0.10f,0.20f,trim);
        DrawCube({0,1.82f,-3.9f},0.13f,1.00f,0.55f,Tint(team,0.70f));
    } else if(type==f::VehicleType::Plane) {
        for(int side : {-1,1}) {
            DrawCube({side*3.54f,1.30f,-0.45f},0.40f,0.12f,1.10f,{189,67,56,255});
            DrawCube({side*1.28f,0.91f,-0.36f},0.56f,0.30f,1.62f,dark);
        }
        DrawCube({0,1.17f,3.09f},0.18f,0.13f,0.22f,dark);
    } else if(type==f::VehicleType::Boat) {
        for(int side : {-1,1}) {
            DrawCube({side*0.96f,0.88f,0},0.13f,0.15f,3.80f,trim);
            DrawCube({side*0.75f,0.36f,1.98f},0.14f,0.13f,0.15f,{224,215,167,255});
        }
        DrawCube({0,1.65f,-0.40f},0.06f,0.80f,0.06f,dark);
    }
}
void DrawHull(Vector3 center,float w,float h,float l,Color color) {
    // Keep game vehicle silhouettes; replace the flat primary hull fill.
    if(!gAtmosphere.DrawCladBox(flart::Surface::Concrete,center,{w,h,l},color,3.1f))
        DrawCube(center,w,h,l,color);
}

void DrawVehicle(const f::VehicleState& vehicle, double time) {
    if (vehicle.health <= 0) return;
    const Color team = TeamColor(vehicle.team);
    rlPushMatrix();
    rlTranslatef(vehicle.position.x, vehicle.position.y, vehicle.position.z);
    rlRotatef(vehicle.yaw*RAD2DEG, 0, 1, 0);
    switch (vehicle.type) {
        case f::VehicleType::Jeep:
            DrawCube({0, 0.76f, 0}, 1.9f, 0.62f, 3.25f, Tint(team, 0.78f));
            DrawCube({0, 1.24f, -0.30f}, 1.8f, 0.67f, 1.60f, {75, 95, 105, 255});
            DrawCube({0, 1.32f, 0.53f}, 1.56f, 0.39f, 0.11f, {151, 185, 194, 255});
            for (int side : {-1, 1}) for (int end : {-1, 1}) {
                DrawCylinderEx({side*1.0f, 0.48f, end*1.06f},
                               {side*1.22f, 0.48f, end*1.06f}, 0.49f, 0.49f, 10,
                               {33, 37, 41, 255});
            }
            break;
        case f::VehicleType::APC:
        case f::VehicleType::Tank: {
            const bool tank = vehicle.type == f::VehicleType::Tank;
            DrawHull({0, 1.1f, 0}, tank ? 2.85f : 2.55f, 1.15f,
                     tank ? 4.7f : 4.4f, Tint(team, 0.68f));
            for (int side : {-1, 1}) {
                DrawCube({side*1.52f, 0.56f, 0}, 0.62f, 0.83f, 4.35f,
                         {48, 58, 61, 255});
                for (int end = -1; end <= 1; ++end) {
                    DrawCylinderEx({side*1.55f, 0.52f, end*1.30f},
                                   {side*1.85f, 0.52f, end*1.30f}, 0.52f, 0.52f, 10,
                                   {35, 41, 43, 255});
                }
            }
            DrawCylinder({0, 2.0f, 0}, tank ? 1.05f : 0.82f,
                         tank ? 1.0f : 0.55f, 0.72f, 10, Tint(team, 0.84f));
            DrawCube({0, 2.12f, 1.8f}, tank ? 0.32f : 0.25f, 0.32f,
                     tank ? 3.7f : 2.6f, {53, 64, 67, 255});
            break;
        }
        case f::VehicleType::Helicopter:
            DrawHull({0, 1.48f, 0}, 1.9f, 1.10f, 3.9f, Tint(team, 0.72f));
            DrawSphereEx({0, 1.73f, 1.17f}, 1.02f, 9, 6, {98, 155, 167, 255});
            DrawCube({0, 1.55f, -2.95f}, 0.30f, 0.36f, 3.2f, Tint(team, 0.65f));
            DrawCube({0, 2.60f, 0}, 0.18f, 0.36f, 0.16f, {67, 73, 79, 255});
            rlPushMatrix();
            rlTranslatef(0, 2.80f, 0);
            rlRotatef(static_cast<float>(time)*1500.0f, 0, 1, 0);
            DrawCube({0, 0, 0}, 0.22f, 0.09f, 7.1f, {51, 59, 62, 255});
            DrawCube({0, 0, 0}, 7.1f, 0.09f, 0.22f, {51, 59, 62, 255});
            rlPopMatrix();
            for (int side : {-1, 1}) DrawCube({side*0.78f, 0.50f, 0}, 0.13f, 0.13f, 3.8f,
                                                {67, 71, 71, 255});
            break;
        case f::VehicleType::Plane:
            DrawHull({0, 1.25f, 0}, 1.02f, 0.90f, 6.2f, Tint(team, 0.79f));
            DrawCube({0, 1.28f, -0.45f}, 8.1f, 0.21f, 1.42f, Tint(team, 0.85f));
            DrawCube({0, 1.88f, 0.80f}, 0.68f, 0.48f, 1.9f, {94, 157, 179, 255});
            DrawCube({0, 1.60f, -2.74f}, 2.9f, 0.17f, 0.8f, Tint(team, 0.63f));
            DrawCube({0, 2.12f, -2.62f}, 0.15f, 1.20f, 0.72f, Tint(team, 0.63f));
            break;
        case f::VehicleType::Boat:
            DrawHull({0, 0.50f, 0}, 2.1f, 0.72f, 4.5f, Tint(team, 0.72f));
            DrawCube({0, 0.91f, -0.46f}, 1.75f, 0.70f, 1.4f, {80, 101, 114, 255});
            DrawCube({0, 1.30f, -0.39f}, 1.36f, 0.32f, 0.07f, {155, 195, 209, 255});
            DrawCube({0, 1.15f, 0.72f}, 0.12f, 0.12f, 1.5f, {39, 48, 51, 255});
            break;
    }
    DrawVehicleFinish(vehicle.type, team, time);
    rlPopMatrix();
}

void DrawProjectiles(const GameSession& game) {
    for (const auto& projectile : game.sim.Projectiles()) {
        DrawSphereEx(V(projectile.position),.11f,5,5,kGold);
        const f::Vec3 tail=f::Subtract(projectile.position,f::Scale(f::Normalize(projectile.velocity),1.1f));
        DrawLine3D(V(projectile.position),V(tail),{250,191,93,255});
    }
}

// Infer visible material from the existing impact point without changing the trace.
void AddShotLook(f::WorldVfx& vfx,const GameSession& game,const f::ShotResult& shot,
                 f::Vec3 from,f::Vec3 direction,bool traveling) {
    const Vector3 muzzle=V(f::Add(from,f::Scale(direction,.95f)));
    vfx.Muzzle(muzzle,V(direction));
    if (traveling) return;
    Vector3 impact=V(shot.impact);
    vfx.Tracer(muzzle,impact,{254,205,127,255});
    if (shot.hit) return;
    Vector3 normal{};
    float error=.31f;
    bool found=false;
    const auto& map=game.map;
    f::ImpactSurface mat=f::ImpactSurface::Ground;
    for (const auto& o:map.obstacles) {
        const Vector3 q=Vector3Subtract(impact,V(o.center));
        const Vector3 e=Vector3Scale(V(o.size),.5f);
        if (std::fabs(q.x)>e.x+.21f || std::fabs(q.y)>e.y+.21f || std::fabs(q.z)>e.z+.21f) continue;
        const float d[]={std::fabs(std::fabs(q.x)-e.x),std::fabs(std::fabs(q.y)-e.y),std::fabs(std::fabs(q.z)-e.z)};
        int k=d[1]<d[0]?1:0; if (d[2]<d[k]) k=2;
        if (d[k]>=error) continue;
        error=d[k]; found=true;
        normal=k==0?Vector3{std::copysign(1.0f,q.x),0,0}:k==1?Vector3{0,std::copysign(1.0f,q.y),0}
                                                       :Vector3{0,0,std::copysign(1.0f,q.z)};
        const bool crate=o.size.y<2.8f && std::max(o.size.x,o.size.z)<7.0f;
        const bool container=(map.railYard && std::fabs(o.center.x)<11.0f) ||
                             (map.hasWater && std::max(o.size.x,o.size.z)>=11.0f);
        mat=crate?f::ImpactSurface::Wood:container?f::ImpactSurface::Metal:f::ImpactSurface::Concrete;
    }
    if (!found && direction.y<-.01f && from.y>0.0f) {
        const float distance=from.y/-direction.y;
        const auto ground=f::Add(from,f::Scale(direction,distance));
        if (distance<f::Length(f::Subtract(shot.impact,from)) &&
            std::fabs(ground.x)<map.halfSize && std::fabs(ground.z)<map.halfSize) {
            impact=V(ground);
            normal={0,1,0};
            found=true;
        }
    }
    if (found) vfx.Impact(impact,normal,mat);
}

struct GameCasings {
    struct Sprite { Vector3 p{},v{}; float age=4,roll=0; };
    std::array<Sprite,20> sprites{};
    size_t index=0;
    void Spawn(Vector3 p,Vector3 r,Vector3 forward) {
        auto& e=sprites[index++%sprites.size()];
        e.p=Vector3Add(p,Vector3Add(Vector3Scale(r,.22f),Vector3Scale(forward,.64f)));
        e.v=Vector3Add(Vector3Scale(r,1.53f),{0,1.15f,0});e.age=0;e.roll=float(index%13);
    }
    void Update(float dt) {
        for(auto& e:sprites) if(e.age<.95f){
            e.age+=dt;e.v.y-=5.4f*dt;e.p=Vector3Add(e.p,Vector3Scale(e.v,dt));
            if(e.p.y<.03f){e.p.y=.03f;e.v={0,0,0};}
        }
    }
    void Draw() const {
        for(const auto& e:sprites) if(e.age<.95f){
            const float a=e.age*18.0f+e.roll;
            const Vector3 d{.034f*std::cos(a),.030f*std::sin(a),.019f};
            DrawCylinderEx(e.p,Vector3Add(e.p,d),.012f,.012f,5,{206,169,83,255});
        }
    }
};

const char* OpticLabel(f::Optic optic) {
    switch (optic) {
        case f::Optic::Dot:return "DOT";
        case f::Optic::Holographic:return "HOLO";
        case f::Optic::Scope:return "SCOPE";
        default:return "IRON";
    }
}

int WeaponTab(int id) {
    constexpr int ends[]={7,15,21,25,30,33,37};
    for(int i=0;i<7;++i)if(id<ends[i])return i;
    return 0;
}
int AttachmentCount(const f::WeaponOptions& k) {
    return int(k.optic!=f::Optic::Iron)+int(k.quiet)+int(k.grip)+int(k.largeMag);
}
bool SameKit(const f::WeaponOptions& a,const f::WeaponOptions& b) {
    return a.optic==b.optic&&a.quiet==b.quiet&&a.grip==b.grip&&a.largeMag==b.largeMag&&a.paint==b.paint;
}
std::string LowerAscii(std::string text) {
    for(char& c:text) c=char(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

// Preview mounts are sampled against the actual stylized mesh once per
// weapon, in preview space. Do not mix bounds of one proxy with another.
struct PreviewMounts {
    Vector3 sight{0,.10f,.09f},grip{0,-.055f,.62f},mag{0,-.18f,-.08f},front{0,.08f,1.18f};
};
PreviewMounts SamplePreviewMounts(const Model& model,Vector3 position,float scale,bool rotated) {
    auto transform=MatrixMultiply(model.transform,MatrixMultiply(MatrixScale(scale,scale,scale),
                                     MatrixTranslate(position.x,position.y,position.z)));
    if(rotated)transform=MatrixMultiply(transform,MatrixRotateY(PI*.5f));
    const auto hit=[&](Ray ray){
        RayCollision best{};best.distance=100.f;
        for(int i=0;i<model.meshCount;++i){
            const auto one=GetRayCollisionMesh(ray,model.meshes[i],transform);
            if(one.hit&&one.distance<best.distance)best=one;
        }
        return best;
    };
    const auto seat=[&](Vector3 fallback,bool above) {
        for(float offset:{0.f,.1f,-.1f,.2f,-.2f,.34f,-.34f})
            for(float x:{0.f,.02f,-.02f,.06f,-.06f}) {
                const auto p=hit({{x,above?2.f:-2.f,fallback.z+offset},{0,above?-1.f:1.f,0}});
                if(p.hit)return Vector3{0,p.point.y,p.point.z};
            }
        return fallback;
    };
    PreviewMounts mounts;
    mounts.sight=seat(mounts.sight,true);
    mounts.grip=seat(mounts.grip,false);
    mounts.mag=seat(mounts.mag,false);
    RayCollision outer{};
    for(int i=-5;i<=12;++i){
        const auto p=hit({{0,.032f*i,2.1f},{0,0,-1}});
        if(p.hit&&(!outer.hit||p.point.z>outer.point.z+.005f))outer=p;
    }
    if(outer.hit)mounts.front=outer.point;
    return mounts;
}
void DrawPreviewKit(f::WeaponOptions kit,const PreviewMounts& m) {
    const Color anodized{100,124,134,255}, trim{136,154,158,255};
    const Color glass{96,190,183,255};
    const auto top=m.sight;
    if(kit.optic!=f::Optic::Iron){
        DrawCube(Vector3Add(top,{0,.025f,0}),.19f,.095f,.37f,trim);
        if(kit.optic==f::Optic::Scope) {
            const Vector3 a=Vector3Add(top,{0,.15f,-.27f}), b=Vector3Add(top,{0,.15f,.27f});
            DrawCylinderEx(a,b,.114f,.101f,14,anodized);
            DrawCylinderEx(Vector3Add(a,{0,0,-.016f}),a,.078f,.078f,14,glass);
        } else {
            const float span=kit.optic==f::Optic::Holographic?.16f:.12f;
            DrawCube(Vector3Add(top,{0,.25f,0}),span*2+.047f,.045f,.22f,anodized);
            for(float side:{-1.f,1.f})
                DrawCube(Vector3Add(top,{side*span,.155f,0}),.047f,.19f,.22f,anodized);
            DrawSphereEx(Vector3Add(top,{0,.17f,-.059f}),.023f,6,6,{199,120,112,255});
        }
    }
    if(kit.quiet){
        const auto tip=Vector3Add(m.front,{0,0,.37f});
        DrawCylinderEx(Vector3Add(m.front,{0,0,-.10f}),tip,.092f,.094f,14,anodized);
        DrawCylinderEx(tip,Vector3Add(tip,{0,0,.007f}),.064f,.064f,14,{51,64,69,255});
    }
    if(kit.grip)
        DrawCapsule(Vector3Add(m.grip,{0,.015f,0}),Vector3Add(m.grip,{0,-.24f,-.035f}),.076f,9,3,anodized);
    if(kit.largeMag){
        DrawCube(Vector3Add(m.mag,{0,-.085f,0}),.137f,.26f,.24f,anodized);
        DrawCube(Vector3Add(m.mag,{0,-.213f,0}),.160f,.052f,.267f,trim);
    }
}

void DrawFirstPersonWeapon(const GameSession& game,const Camera3D& camera,float yaw,float pitch,
                           const f::ViewmodelPose& pose,bool muzzleFlash) {
    const auto& player=game.sim.Player();
    if(game.mounted>=0 || player.health<=0) return;
    const int id=player.weaponIndex;
    const auto kit=player.options;
    constexpr float scales[]={.44f,.67f,.83f,.89f,1.02f};
    const float size=scales[f::ViewmodelScaleRank(id)];
    const float aim=pose.aimBlend;
    const f::Vec3 look{std::sin(yaw)*std::cos(pitch),std::sin(pitch),std::cos(yaw)*std::cos(pitch)};
    const f::Vec3 right=f::HorizontalRight(yaw);
    auto origin=f::Add(f::Vec3{camera.position.x,camera.position.y,camera.position.z},f::Scale(look,.77f+pose.z*f::GameVisualKick(static_cast<f::WeaponId>(id))));
    origin=f::Add(origin,f::Scale(right,.25f*(1.f-aim)+.012f*aim+pose.x));
    origin.y-=.30f-.125f*aim-pose.y;
    rlPushMatrix();
    rlTranslatef(origin.x,origin.y,origin.z);
    rlRotatef(yaw*RAD2DEG+pose.yaw,0,1,0);
    rlRotatef(-pitch*RAD2DEG+pose.pitch*f::GameVisualKick(static_cast<f::WeaponId>(id)),1,0,0);
    rlRotatef(pose.roll,0,0,1);
    const Color paints[]={{238,238,238,255},{175,192,154,255},{187,210,231,255},{221,171,126,255}};
    const Color tint=paints[std::clamp(kit.paint,0,3)];
    rlPushMatrix(); rlScalef(size,size,size);
    const bool modeled=gImportedAssets.DrawNative(f::kViewKeys[id],{0,0,0},tint);
    rlPopMatrix();
    if (!modeled) {
        DrawCube({0,.01f,0},.17f,.18f,size,tint);
        DrawCube({0,-.10f,-.10f},.12f,.18f,.18f,{49,57,62,255});
    }
    // Attachment silhouettes are stylized cosmetics, aligned to the game mesh.
    if (kit.optic!=f::Optic::Iron) {
        const Color optic{41,52,54,255};
        if (kit.optic==f::Optic::Scope) {
            DrawCylinderEx({0,.116f,-.17f},{0,.116f,.12f},.058f,.042f,9,optic);
            DrawCylinderEx({0,.116f,-.178f},{0,.116f,-.17f},.047f,.047f,9,{86,151,157,255});
        } else {
            const float wide=kit.optic==f::Optic::Holographic?.13f:.095f;
            DrawCube({0,.16f,-.067f},wide,.018f,.08f,optic);
            DrawCube({-wide*.5f,.105f,-.067f},.017f,.106f,.08f,optic);
            DrawCube({wide*.5f,.105f,-.067f},.017f,.106f,.08f,optic);
            DrawSphereEx({0,.121f,-.106f},.006f,5,4,{255,137,68,255});
        }
    }
    if (kit.quiet) DrawCylinderEx({0,.01f,size*.48f},{0,.01f,size*.69f},.041f,.039f,10,{55,60,65,255});
    if (kit.grip) DrawCapsule({0,-.04f,size*.23f},{0,-.15f,size*.21f},.032f,6,3,{64,68,67,255});
    if (kit.largeMag) DrawCube({0,-.112f,-.02f},.072f,.122f,.12f,{47,55,61,255});
    // Authored first-person glove and sleeve geometry.
    const Color cloth{53,96,138,255},glove{32,39,43,255};
    const float reload=player.reloadTime>0?.16f*std::sin(PI*
        player.reloadTime/f::ApplyGameAttachments(static_cast<f::WeaponId>(id),kit,false).reloadSeconds):0;
    DrawCapsule({-.29f,-.29f,-.17f},{-.084f,-.10f-reload,.16f},.072f,7,3,cloth);
    DrawCapsule({ .28f,-.28f,-.16f},{.071f,-.09f,-.08f},.075f,7,3,cloth);
    DrawCube({-.067f,-.077f-reload,.186f},.127f,.09f,.12f,glove);
    DrawCube({.04f,-.078f,-.073f},.115f,.11f,.095f,glove);
    for(int i=0;i<3;++i)
        DrawCapsule({-.047f+i*.022f,-.073f-reload,.205f},{-.047f+i*.022f,-.019f-reload,.211f},
                    .0115f,5,2,{48,56,60,255});
    if(id!=6) DrawCube({.04f,.052f,-.062f-pose.action*.045f},.054f,.017f,.098f,{89,102,107,255});
    if(muzzleFlash && !kit.quiet)
        DrawSphereEx({0,0,size*.53f},.071f,7,4,{255,216,139,220});
    rlPopMatrix();
}

void DrawMinimap(const GameSession& game,Rectangle area,float opacity) {
    if(area.width<10)return;
    const auto color=[opacity](Color c){return Fade(c,opacity);};
    const int x=int(area.x),y=int(area.y),size=int(area.width);
    DrawRectangle(x,y,size,size,color({23,31,37,240}));
    const auto px=[&](float v){return x+(v+game.map.halfSize)/(2*game.map.halfSize)*size;};
    const auto py=[&](float v){return y+(v+game.map.halfSize)/(2*game.map.halfSize)*size;};
    for (const auto& ob:game.map.obstacles) {
        const float bw=ob.size.x/(2*game.map.halfSize)*size,bh=ob.size.z/(2*game.map.halfSize)*size;
        DrawRectangleRec({px(ob.center.x)-bw*.5f,py(ob.center.z)-bh*.5f,bw,bh},color({62,72,78,255}));
    }
    for (const auto& point:game.match.Points())
        DrawPoly({px(point.position.x),py(point.position.z)},4,4.2f,0,color(OwnerColor(point.owner)));
    for (const auto& bot:game.sim.Bots()) if(bot.health>0&&bot.team==f::Team::Blue)
        DrawCircle(int(px(bot.position.x)),int(py(bot.position.z)),2.f,color(kBlue));
    const auto& p=game.sim.Player().position;
    DrawCircle(int(px(p.x)),int(py(p.z)),3.3f,color(kGold));
}

void DrawWorldLabels(const GameSession& game, const Camera3D& camera, int h) {
    for (const auto& flag : game.match.Points()) {
        const Vector2 location = GetWorldToScreen(
            {flag.position.x, 4.35f, flag.position.z}, camera);
        if (location.y < 50 || location.y > h-150 || location.x < 20 ||
            location.x > GetScreenWidth()-20) continue;
        const int size = 15;
        const int width = Width(flag.name.c_str(), size);
        DrawRectangle(static_cast<int>(location.x-width*0.5f-8),
                      static_cast<int>(location.y-5), width+16, 22, {19, 31, 42, 190});
        Text(flag.name.c_str(), static_cast<int>(location.x-width*0.5f),
                 static_cast<int>(location.y-1), size, OwnerColor(flag.owner));
    }
}

void DrawHud(const GameSession& game,int w,int h,bool showHelp,f::CombatHud& hud,
             const f::GraphicsPreferences& ui,float dt,float yaw,const f::MovementFrame& move,
             float hit,float damage,bool single,int nearbyVehicle) {
    const auto& player=game.sim.Player();
    const auto& ops=player.options;
    const auto& weapon=f::GetWeaponSpec(static_cast<f::WeaponId>(player.weaponIndex));
    const auto attached=f::ApplyGameAttachments(static_cast<f::WeaponId>(player.weaponIndex),ops,move.aiming);
    const bool battle=game.match.Mode()==f::MatchMode::Battle;
    const std::string equip=std::string(move.prone?"PRONE":move.sliding?"SLIDE":move.tactical?"TACTICAL SPRINT":
            move.sprinting?"SPRINT":move.crouched?"CROUCH":game.mounted>=0?"VEHICLE":OpticLabel(ops.optic))+
             (ops.quiet?" / QUIET":"")+(ops.grip?" / GRIP":"")+(ops.largeMag?" / EXT":"");
    f::CombatHudSettings settings{ui.hudScale,ui.hudOpacity,ui.hudVisible,ui.minimap,ui.compass,ui.feed,ui.uiMotion};
    f::CombatHudFrame frame;
    frame.width=w;frame.height=h;frame.dt=dt;frame.yawRadians=yaw;frame.health=player.health;
    frame.reticleSpread=std::clamp(3.2f+attached.spreadRadians*280.f+move.speed*.75f+
                                  (hit>.10f?1.8f:0.f),3.f,25.f);
    frame.damage=damage;frame.ads=move.aimBlend;frame.hit=std::clamp(hit/.16f,0.f,1.f);
    frame.reloading=player.reloadTime>0;frame.reloadProgress=1.f-std::clamp(player.reloadTime/attached.reloadSeconds,0.f,1.f);
    frame.ammo=player.ammo;frame.reserve=player.reserve;
    frame.automatic=weapon.automatic&&!single;
    frame.fireMode=frame.automatic?"AUTO":"SEMI";
    frame.blueScore=battle?game.match.BlueTickets():game.match.BlueFrags();
    frame.redScore=battle?game.match.RedTickets():game.match.RedFrags();
    frame.scoreLabel=battle?"TICKETS":"KILLS";
    frame.mapName=game.map.name.c_str();frame.weaponName=weapon.name;frame.equipment=equip.c_str();
    hud.Draw(frame,settings);
    if (!ui.hudVisible) return;
    DrawMinimap(game,hud.MinimapRect(frame,settings),ui.hudOpacity);
    const auto& points=game.match.Points();
    if(!points.empty()) {
        const float sc=std::min(w/1280.f,h/720.f)*ui.hudScale;
        const float x=w*.5f-(points.size()*22.f-3.f)*sc*.5f, y=(ui.compass?80:45)*sc;
        for(size_t i=0;i<points.size();++i) {
            const auto& p=points[i];
            const float dx=x+22.f*sc*i;
            const int fs=std::max(9,int(11*sc));
            DrawRectangleRec({dx,y,19*sc,17*sc},Fade({22,28,33,240},ui.hudOpacity));
            const Color tint=Fade(p.contested?kGold:OwnerColor(p.owner),ui.hudOpacity);
            char key[]={char('A'+i),0};
            flui::Center(key,int(dx+9.5f*sc),int(y+1*sc),fs,tint,true);
            DrawRectangleRec({dx,y+16*sc,19*sc,std::max(1.f,sc)},tint);
        }
    }
    if (damage>.10f) {
        const auto src=game.sim.DamageSource();
        const float bearing=std::atan2(src.x-player.position.x,src.z-player.position.z);
        const float delta=std::remainder(yaw-bearing,2.f*PI);
        const Vector2 direction{std::sin(delta),-std::cos(delta)};
        const Vector2 at{w*.5f+direction.x*56,h*.5f+direction.y*56};
        DrawTriangle({at.x-direction.y*6,at.y+direction.x*6},
                     {at.x+direction.y*6,at.y-direction.x*6},
                     {at.x+direction.x*10,at.y+direction.y*10},Fade(kRed,damage*ui.hudOpacity));
    }
    if (showHelp) {
        Panel({30,104,475,118});
        SmallLabel("SHIFT sprint  /  LEFT ALT tactical sprint",42,116,17,kWhite);
        SmallLabel("CTRL crouch  /  Z prone  /  X sprint-slide  /  SPACE vault",42,142,15,kWhite);
        SmallLabel("B fire mode  /  I inspect  /  R reload  /  TAB scoreboard",42,168,15,kWhite);
        SmallLabel("F1 help  /  ESC pause  /  E vehicle",42,194,16,kWhite);
    }
    if (nearbyVehicle>=0&&game.mounted<0)
        Text(TextFormat("E  ENTER %s",f::GetVehicleSpec(game.vehicles[nearbyVehicle].type).name),
                 w/2-135,h-104,17,kWhite);

    if (game.config.timeLimit>0&&!game.demoTimeline.CombatReady())
        Text(TextFormat("PRACTICE  %ds",int(std::ceil(game.demoTimeline.PracticeRemaining()))),w/2-83,int(126*std::max(1.f,ui.hudScale)),18,kGold);

}

void DrawScoreboard(const GameSession& game, int w, int h) {
    const int x=w/2-360,y=h/2-244;
    Panel({float(x),float(y),720,488});
    Text("LIVE / MATCH REPORT",x+26,y+20,14,flui::Steel,true);
    Text("Scoreboard",x+24,y+43,36);
    int alive[]={game.sim.Player().health>0?1:0,0};
    for (const auto& bot:game.sim.Bots()) if(bot.health>0) ++alive[bot.team==f::Team::Blue?0:1];
    const bool battle=game.match.Mode()==f::MatchMode::Battle;
    for(int team=0;team<2;++team) {
        const int col=x+26+team*342;
        const Color color=team==0?kBlue:kRed;
        flui::Rect({float(col),float(y+105),326,82},{34,45,54,255});
        Text(team==0?"Blue team":"Red team",col+15,y+115,19,color);
        Text(TextFormat("%d active",alive[team]),col+15,y+146,15,kMuted);
        const int total=battle?(team==0?game.match.BlueTickets():game.match.RedTickets()):
                                (team==0?game.match.BlueFrags():game.match.RedFrags());
        Text(TextFormat("%d",total),col+243,y+127,30,color);
    }
    const auto& personal=game.sim.Score();
    Text(TextFormat("YOU    %d eliminations    /    %d deaths",personal.playerKills,personal.playerDeaths),x+27,y+210,17);
    Text("OBJECTIVE",x+27,y+258,14,flui::Steel,true);
    Text("STATUS",x+532,y+258,14,flui::Steel,true);
    int line=y+285;
    for(const auto& point:game.match.Points()) {
        flui::Rule(x+27,line,665);
        Text(point.name.c_str(),x+29,line+6,16);
        Text(point.contested?"Contested":point.owner==0?"Blue controlled":point.owner==1?"Red controlled":"Neutral",
             x+532,line+6,15,point.contested?kGold:OwnerColor(point.owner));
        line+=32;
    }
}

int NearestEnterableVehicle(const GameSession& game) {
    if (game.sim.Player().health <= 0) return -1;
    for (size_t i = 0; i < game.vehicles.size(); ++i) {
        const auto& vehicle = game.vehicles[i];
        if (vehicle.team == f::Team::Blue && vehicle.health > 0 && !vehicle.occupied &&
            f::NearVehicle(vehicle, game.sim.Player().position, 4.0f)) return static_cast<int>(i);
    }
    return -1;
}

} // namespace

namespace {

void PrepareReflectedScene(const GameSession& game,const Camera3D& camera,int w,int h,double clock,int preset=3) {
    if (!gWater.Begin(w,h,camera,kSeaHeight,preset>=3?.50f:.36f)) return;
    ClearBackground({127,162,165,255});
    gAtmosphere.DrawSky(gWater.Width(),gWater.Height(),flart::Biome::Tidal,gWater.Camera(),clock,true);
    gWater.BeginScene();
    const float half=game.map.halfSize;
    DrawCoastDressing(half,f::SceneDetail::Medium,clock,true);
    // Only the coast props reasonably close to the visible reflective edge.
    for (const auto& obstacle:game.sim.Obstacles()) {
        if (std::max(std::fabs(obstacle.center.x),std::fabs(obstacle.center.z))>half*.31f)
            DrawArenaCover(obstacle,true,false,false);
    }
    gWater.End();
}

struct SunRefresh {
    Vector3 focus{};
    double stamp=-10;
    int preset=0;
};
SunRefresh sunRefresh;

void PrepareSunMap(const GameSession& game,const Camera3D& camera,int preset,
                   const std::vector<TroopMotion>& motion,double clock) {
    const auto& map=game.map;
    const Vector3 d=Vector3Normalize(Vector3Subtract(camera.target,camera.position));
    const Vector3 focus{std::clamp(camera.position.x+d.x*15,-map.halfSize,map.halfSize),1,
                        std::clamp(camera.position.z+d.z*15,-map.halfSize,map.halfSize)};
    const double interval=preset>=3 ? 1.0/28.0 : 1.0/22.0;
    if (gSun.HasMap() && sunRefresh.preset==preset && clock>=sunRefresh.stamp &&
        clock-sunRefresh.stamp<interval && Vector3DistanceSqr(focus,sunRefresh.focus)<2.2f*2.2f) return;
    if (!gSun.BeginShadowMap(focus,preset)) return;
    sunRefresh={focus,clock,preset};
    for (const auto& obstacle:game.sim.Obstacles())
        if (Vector3DistanceSqr(V(obstacle.center),focus)<69.0f*69.0f)
            DrawArenaCover(obstacle,map.hasWater,map.railYard,false);
    if (map.hasWater) DrawCoastDressing(map.halfSize,f::SceneDetail::Low,clock,true);
    if (map.railYard) {
        gImportedAssets.DrawFitted("gantry",{-50,-.14f,map.halfSize+8},{23,13,5});
        gImportedAssets.DrawFitted("gantry",{50,-.14f,-map.halfSize-8},{23,13,5},180);
    }
    if (!map.hasWater) {
        const auto budget=f::BudgetFor(f::PresetFromIndex(preset));
        for (int i=0;i<budget.treeSamples;++i) {
            const float x=std::sin(i*8.912f)*map.halfSize*.95f;
            const float z=std::cos(i*4.667f)*map.halfSize*.95f;
            if (map.railYard ? (std::fabs(x)<map.halfSize*.80f && std::fabs(z)<map.halfSize*.83f)
                : (std::fabs(x)<15.0f && std::fabs(z)<15.0f)) continue;
            if (PointBlocked({x,0,z},map.obstacles) ||
                Vector3DistanceSqr({x,2,z},focus)>57.0f*57.0f) continue;
            if (!map.railYard)
                gImportedAssets.Draw(i%2==0?"granite-tree":"granite-tree-tall",{x,0,z},i*43.0f,
                    4.2f+(i%5)*.5f,WHITE,1.4f*std::sin(float(clock)*1.38f+i*.65f));
            else DrawCylinder({x,.5f,z},.05f,1.08f,3.8f,6,WHITE);
        }
    }
    for (const auto& v:game.vehicles)
        if (Vector3DistanceSqr(V(v.position),focus)<43.0f*43.0f) DrawVehicle(v,clock);
    const auto& bots=game.sim.Bots();
    for (size_t i=0;i<bots.size();++i) {
        const auto& bot=bots[i];
        const Vector3 p=V(bot.position);
        if (Vector3DistanceSqr(p,focus)>41.0f*41.0f || bot.health<=0) continue;
        if (preset==3 && i<motion.size() && Vector3DistanceSqr(p,camera.position)<19.0f*19.0f)
            DrawImportedSoldier(bot,clock,motion[i]);
        else {
            DrawCapsule({p.x,.35f,p.z},{p.x,1.51f,p.z},.23f,4,2,WHITE);
            DrawSphereEx({p.x,1.75f,p.z},.26f,5,4,WHITE);
        }
    }
    gSun.EndShadowMap();
}

} // namespace

int main() {
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(1600, 900, "FieldLite - Crosswind");
    if (!IsWindowReady()) {
        const char* error = "FieldLite cannot create an OpenGL window. Update the graphics driver.";
        std::fprintf(stderr, "%s\n", error);
        ShowStartupError(error);
        return EXIT_FAILURE;
    }
    flui::Init();
    gImportedAssets.Load();
    f::VisualPipeline visual;
    visual.Init();
    gAtmosphere.Load();
    gSun.Init();
    gSun.SetSunDirection({-.57f,.51f,.64f});
    f::WorldVfx vfx;
    GameCasings casings;
    float dustTick=0;
    SetWindowMinSize(1280, 720);
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);

    Screen screen = Screen::Title;
    Screen settingsReturn = Screen::Title;
    bool cursorDisabled = false;
    bool running = true;
    bool showHelp = false;
    int mapIndex = 1;
    int botsPerTeam = 12;
    int weaponIndex = 0;
    int spawnFlag = -1;
    int compareWeapon=-1;
    bool arsenalCompare=false,searchFocus=false;
    std::string weaponSearch;
    int arsenalOffset=0;
    float kitPulse=1;
    const auto selectWeapon=[&](int i) {
        if(i==weaponIndex)return;
        compareWeapon=weaponIndex;weaponIndex=i;kitPulse=0;
    };
    flui::KitBank savedKit=flui::LoadKits();
    flui::Career career=flui::LoadCareer();
    Screen shownScreen=Screen::Loading;
    float screenAge=0;
    bool mapOnly=false;
    int loadFrames=0;
    bool loadDirect=false;
    RoundConfig pendingRound;
    std::unique_ptr<GameSession> menuScene;
    int menuSceneMap=-1;
    double menuClock=0;
    auto graphics=f::LoadGraphicsPreferences();
    auto& fieldOfView=graphics.fov;
    auto& sceneDetail=graphics.detail;
    auto& mouseSensitivity=graphics.mouse;
    f::PlayerMovement locomotion;
    f::MovementFrame move{};
    f::CombatHud combatHud;
    f::ArsenalPreview arsenalPreview;
    std::array<PreviewMounts,f::kGameWeaponCount> previewMounts{};
    std::array<bool,f::kGameWeaponCount> previewMountsReady{};
    RenderTexture2D equipmentTarget{};
    f::GameAudio audio;
    audio.Init();
    f::ViewmodelMotion viewMotion;
    f::ViewmodelPose viewPose{};
    bool prone=false,hudSettingsPage=false;
    int armorTab=0;
    f::WeaponOptions options{};
    std::array<bool,f::kGameWeaponCount> singleMode{};
    unsigned seenCombat=0;
    float lastHealth=100,damagePulse=0;
    bool lastMounted=false,wasAlive=true;
    int previousWeapon=-1;
    f::MatchMode gameMode = f::MatchMode::Battle;
    std::unique_ptr<GameSession> session;
    std::vector<TroopMotion> troopMotion;
    double troopClock = 0.0;
    f::FireInputGate primaryFire;
    float yaw = 0.0f, pitch = 0.0f;
    int ignoreMouseFrames = 0;

    float tracerTime = 0.0f, hitmarkerTime = 0.0f;

    Camera3D camera{};
    camera.up = {0, 1, 0};
    camera.fovy = 76.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    auto newSession = [&](RoundConfig setup) {
        session = std::make_unique<GameSession>(setup);
        troopMotion.assign(session->sim.Bots().size(), {});
        troopClock = 0.0;
        vfx.Reset();
        casings={};
        sunRefresh={};
        dustTick=0;
        yaw=pitch=tracerTime=hitmarkerTime=0;
        locomotion.Reset(); move={}; viewMotion.Reset(); viewPose={};
        combatHud.Reset(); seenCombat=0; lastHealth=100; damagePulse=0;
        prone=false; wasAlive=true; lastMounted=false; previousWeapon=-1;

        camera.fovy = static_cast<float>(fieldOfView);
    };

    auto enterPlaying = [&] {
        primaryFire.BeginPlay();
        screen = Screen::Playing;
    };

    while (running && !WindowShouldClose()) {
        const int w = GetScreenWidth(), h = GetScreenHeight();
        flui::SetupCanvas(w,h);
        flui::scale*=std::clamp(graphics.uiScale,.90f,1.10f);
        flui::margin=(w-1280*flui::scale)*.5f;
        const float dt = std::clamp(GetFrameTime(), 0.0f, 0.05f);
        const bool playing = screen == Screen::Playing;
        bool viewFired=false;
        Vector2 lookForView{};
        if (playing) damagePulse=std::max(0.f,damagePulse-dt*1.65f);
        const int preset=f::PresetIndex(sceneDetail);
        vfx.SetPreset(preset);
        if(playing){vfx.Update(dt);casings.Update(dt);}
        if (playing != cursorDisabled) {
            if (playing) {
                DisableCursor();
                ignoreMouseFrames = 3;
            } else EnableCursor();
            cursorDisabled = playing;
        }

        if (screen == Screen::Playing && session) {
            const bool primaryDown = primaryFire.Sample(IsMouseButtonDown(MOUSE_BUTTON_LEFT));
            auto& game = *session;
            if (IsKeyPressed(KEY_ESCAPE)) screen = Screen::Paused;
            game.sim.SetPlayerBodyEnabled(game.mounted<0);
            if (IsKeyPressed(KEY_F1)) showHelp = !showHelp;
            if (IsKeyPressed(KEY_L) && game.sim.Player().health <= 0) {
                weaponIndex=game.sim.Player().weaponIndex;
                options=game.sim.OptionsFor(weaponIndex);
                armorTab=0;
                screen = Screen::Loadout;
            }
            tracerTime = std::max(0.0f, tracerTime-dt);
            hitmarkerTime = std::max(0.0f, hitmarkerTime-dt);
            if (screen == Screen::Playing) {
                Vector2 mouse = GetMouseDelta();
                if (ignoreMouseFrames > 0) {
                    mouse = {0, 0};
                    --ignoreMouseFrames;
                }
                mouse.x = std::clamp(mouse.x, -70.0f, 70.0f);
                mouse.y = std::clamp(mouse.y, -70.0f, 70.0f);
                const float sensitivity = mouseSensitivity*.00038f*
                    (1.f-move.aimBlend*(1.f-graphics.adsSensitivity));
                lookForView={-mouse.x*sensitivity*RAD2DEG,-mouse.y*sensitivity*RAD2DEG};
                yaw = f::YawAfterMouse(yaw, mouse.x, sensitivity);
                pitch = std::clamp(pitch-mouse.y*sensitivity, -1.40f, 1.40f);

                if (game.mounted >= 0) {
                    auto& vehicle = game.vehicles[static_cast<size_t>(game.mounted)];
                    f::VehicleInput input;
                    if (IsKeyDown(KEY_W)) input.throttle += 1.0f;
                    if (IsKeyDown(KEY_S)) input.throttle -= 1.0f;
                    if (IsKeyDown(KEY_A)) input.steer -= 1.0f;
                    if (IsKeyDown(KEY_D)) input.steer += 1.0f;
                    if (IsKeyDown(KEY_SPACE)) input.lift += 1.0f;
                    if (IsKeyDown(KEY_LEFT_CONTROL)) input.lift -= 1.0f;
                    input.pitch = input.lift;
                    input.brake = IsKeyDown(KEY_LEFT_SHIFT);
                    const f::Vec3 previous = vehicle.position;
                    const float previousAltitude = vehicle.altitude;
                    f::StepVehicle(vehicle, input, dt);
                    const bool outside = std::fabs(vehicle.position.x) > game.map.halfSize-2.3f ||
                                         std::fabs(vehicle.position.z) > game.map.halfSize-2.3f;
                    const bool building = vehicle.altitude < 5.0f &&
                                          PointBlocked(vehicle.position, game.map.obstacles, 1.7f);
                    if (outside || building) {
                        vehicle.position = previous;
                        vehicle.altitude = previousAltitude;
                        vehicle.speed *= 0.16f;
                    }
                    game.sim.SetPlayerPosition({vehicle.position.x, 1.65f+vehicle.altitude,
                                                vehicle.position.z});
                    if (IsKeyPressed(KEY_E)) {
                        vehicle.occupied = false;
                        const f::Vec3 offset{std::cos(vehicle.yaw)*3.6f, 1.65f,
                                             -std::sin(vehicle.yaw)*3.6f};
                        game.sim.SetPlayerPosition(f::Add(vehicle.position, offset));
                        game.mounted = -1;
                    }
                    if (game.mounted >= 0 && game.demoTimeline.CombatReady() &&
                        primaryDown && vehicle.gunCooldown <= 0.0f) {
                        const f::VehicleSpec& spec = f::GetVehicleSpec(vehicle.type);
                        const f::Vec3 direction = f::HorizontalForward(vehicle.yaw);
                        const f::Vec3 origin = f::Add(vehicle.position,
                                                      f::Add({0, 1.7f, 0}, f::Scale(direction, 2.5f)));
                        const float blast = vehicle.type == f::VehicleType::Tank ? 5.2f :
                            vehicle.type == f::VehicleType::Helicopter ? 2.5f :
                            vehicle.type == f::VehicleType::Plane ? 2.4f : 0.0f;
                        const f::ShotResult shot = game.sim.FireVehicleWeapon(
                            origin, direction, spec.weaponDamage, blast, f::Team::Blue);
                        if (shot.fired) {
                            if (blast <= 0.0f) game.DamageVehicleRay(origin, direction,
                                spec.weaponDamage, f::Team::Blue);
                            vehicle.gunCooldown = vehicle.type == f::VehicleType::Tank ? 1.8f :
                                vehicle.type == f::VehicleType::APC ? 0.33f : 0.18f;
                            AddShotLook(vfx,game,shot,origin,direction,blast>0.0f);
                            tracerTime = 0.10f;
                            if (shot.hit) hitmarkerTime = 0.16f;
                        }
                    }
                } else if (game.sim.Player().health > 0) {
                    f::MovementInput input{};
                    input.forward=f::HorizontalForward(yaw);
                    const f::Vec3 right=f::HorizontalRight(yaw);
                    if (IsKeyDown(KEY_W)) input.wish=f::Add(input.wish,input.forward);
                    if (IsKeyDown(KEY_S)) input.wish=f::Subtract(input.wish,input.forward);
                    if (IsKeyDown(KEY_D)) input.wish=f::Add(input.wish,right);
                    if (IsKeyDown(KEY_A)) input.wish=f::Subtract(input.wish,right);
                    if (IsKeyPressed(KEY_Z)) prone=!prone;
                    input.prone=prone;
                    input.sprint=IsKeyDown(KEY_LEFT_SHIFT);
                    input.tactical=IsKeyDown(KEY_LEFT_ALT);
                    input.crouch=IsKeyDown(KEY_LEFT_CONTROL)||IsKeyDown(KEY_C);
                    input.slide=IsKeyDown(KEY_X);
                    input.jumpPressed=IsKeyPressed(KEY_SPACE);
                    input.aiming=IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
                    move=locomotion.Step(dt,input,game.sim.Player().position,game.sim.Obstacles(),game.map.halfSize);
                    if (move.overridesPosition) game.sim.SetPlayerPosition(move.vaultPosition);
                    else {
                        game.sim.MovePlayer(move.displacement);
                        auto p=game.sim.Player().position;
                        p.y=1.65f+move.eyeOffset;
                        game.sim.SetPlayerPosition(p);
                    }
                    if (IsKeyPressed(KEY_R)) game.sim.ReloadPlayer();
                    if (IsKeyPressed(KEY_H)) game.sim.ClearSquadOrders();
                    if (IsKeyPressed(KEY_Q)) {
                        const f::Vec3 direction{
                            std::sin(yaw)*std::cos(pitch), std::sin(pitch),
                            std::cos(yaw)*std::cos(pitch)
                        };
                        f::Vec3 command = game.ClosestObjective(f::Team::Blue);
                        if (direction.y < -0.01f) {
                            const float groundDistance = -game.sim.Player().position.y/direction.y;
                            if (groundDistance > 0 && groundDistance < 100.0f) {
                                command = f::Add(game.sim.Player().position,
                                                 f::Scale(direction, groundDistance));
                                command.x = std::clamp(command.x,
                                                       -game.map.halfSize+1, game.map.halfSize-1);
                                command.z = std::clamp(command.z,
                                                       -game.map.halfSize+1, game.map.halfSize-1);
                            }
                        }
                        game.lastSquadCount = game.sim.CommandSquad(command);
                        game.squadMessageTimer = 2.7f;
                    }
                    for (int i = 0; i < 7; ++i) {
                        if (IsKeyPressed(KEY_ONE+i)) game.sim.SelectWeapon(i);
                    }
                    const float wheel = GetMouseWheelMove();
                    if (std::fabs(wheel) > 0.01f) {
                        int next = game.sim.Player().weaponIndex+(wheel < 0 ? 1 : -1);
                        next=(next+f::WeaponCount())%f::WeaponCount();
                        game.sim.SelectWeapon(next);
                    }
                    if (IsKeyPressed(KEY_E)) {
                        const int nearest = NearestEnterableVehicle(game);
                        if (nearest >= 0) {
                            game.mounted = nearest;
                            game.vehicles[static_cast<size_t>(nearest)].occupied = true;
                        }
                    }
                    const f::WeaponSpec& weapon = f::GetWeaponSpec(
                        static_cast<f::WeaponId>(game.sim.Player().weaponIndex));
                    const int equipped=game.sim.Player().weaponIndex;
                    if (weapon.automatic && IsKeyPressed(KEY_B)) singleMode[equipped]=!singleMode[equipped];
                    const bool trigger=primaryDown &&
                        ((weapon.automatic&&!singleMode[equipped])||IsMouseButtonPressed(MOUSE_BUTTON_LEFT));
                    if (trigger&&!move.vaulting&&!move.sliding&&!move.tactical&&game.demoTimeline.CombatReady()) {
                        const f::Vec3 direction{
                            std::sin(yaw)*std::cos(pitch), std::sin(pitch),
                            std::cos(yaw)*std::cos(pitch)
                        };
                        const f::Vec3 origin = game.sim.Player().position;
                        const f::ShotResult shot = game.sim.FirePlayer(origin,direction,move.aiming);
                        if (shot.fired) {
                            if (weapon.projectileSpeed <= 0.0f)
                                game.DamageVehicleRay(origin, direction,
                                                      weapon.damage, f::Team::Blue);
                            viewFired=true;
                            audio.Play(equipped,game.sim.Player().options.quiet);
                            if(equipped!=6) casings.Spawn(V(origin),V(f::HorizontalRight(yaw)),V(direction));
                            AddShotLook(vfx,game,shot,origin,direction,weapon.projectileSpeed>0.0f);
                            tracerTime = 0.085f;
                            if (shot.hit) hitmarkerTime = 0.16f;
                        }
                    }
                }
                game.Tick(dt);
                for (const auto& blast:game.sim.Explosions())
                    if (blast.age==0.0f) vfx.Explosion(V(blast.position));
                dustTick-=dt;
                if (dustTick<=0) {
                    dustTick=preset==0?.14f:.08f;
                    for (const auto& vehicle:game.vehicles) {
                        const auto& spec=f::GetVehicleSpec(vehicle.type);
                        if (!spec.waterborne && vehicle.altitude<.8f && std::fabs(vehicle.speed)>1.3f)
                            vfx.VehicleDust(V(vehicle.position),std::fabs(vehicle.speed)/11.0f);
                    }
                }
                if (game.config.timeLimit > 0 && game.matchTime >= game.config.timeLimit)
                    game.match.FinishOnTime();
                if (game.match.Winner() >= 0) {
                    const auto& score=game.sim.Score();
                    career.rounds++;
                    career.wins+=game.match.Winner()==0;
                    career.kills+=score.playerKills;career.deaths+=score.playerDeaths;
                    flui::SaveCareer(career);
                    screen=Screen::Results;
                }
            }
        } else if (screen == Screen::Paused && IsKeyPressed(KEY_ESCAPE)) {
            enterPlaying();
        } else if ((screen==Screen::Loadout||screen==Screen::Arsenal)&&searchFocus&&IsKeyPressed(KEY_ESCAPE)) {
            searchFocus=false;
        } else if (screen == Screen::Loadout && IsKeyPressed(KEY_ESCAPE)) {
            screen = session && session->hasDeployed ? Screen::Paused : Screen::Setup;
        } else if (IsKeyPressed(KEY_ESCAPE)) {
            if(screen==Screen::Settings) screen=settingsReturn;
            else if(screen==Screen::Arsenal||screen==Screen::Career||screen==Screen::Setup) screen=Screen::Title;
        }

        if (session) {
            const auto& game = *session;
            const auto& player = game.sim.Player();
            const bool alive=player.health>0;
            const bool mounted=game.mounted>=0;
            if (alive!=wasAlive || mounted!=lastMounted) {
                locomotion.Reset(); move={}; viewMotion.Reset(); prone=false;
                wasAlive=alive; lastMounted=mounted;
            }
            if (player.health<lastHealth) damagePulse=1;
            lastHealth=player.health;
            for (unsigned i=std::max(seenCombat+1,game.sim.LastCombatEvent()>15?game.sim.LastCombatEvent()-15:1u);
                 i<=game.sim.LastCombatEvent();++i) {
                const auto& event=game.sim.CombatFeed()[(i-1)%16];
                const std::string actor=event.attackerIsPlayer?"YOU":event.attacker==f::Team::Blue?"BLUE SQUAD":"RED SQUAD";
                const std::string victim=event.victimIsPlayer?"YOU":
                    std::string(event.attacker==f::Team::Blue?"RED ":"BLUE ")+std::to_string(event.victimBot+1);
                combatHud.AddFeed(actor.c_str(),victim.c_str(),TeamColor(event.attacker));
            }
            seenCombat=game.sim.LastCombatEvent();
            const auto wi=static_cast<f::WeaponId>(player.weaponIndex);
            const auto loadout=f::ApplyGameAttachments(wi,player.options,false);
            const float blend=mounted?0.f:move.aimBlend;
            camera.fovy+=((float(fieldOfView)+(f::GameAimFov(wi,player.options)-fieldOfView)*blend)
                           -camera.fovy)*std::min(1.0f,dt*11.f);
            f::ViewmodelInput motion{};
            motion.speed=std::clamp(move.speed/10.f,0.f,1.f);
            motion.lookYaw=lookForView.x; motion.lookPitch=lookForView.y;
            motion.reloading=player.reloadTime>0.f;
            motion.reload=1.f-std::clamp(player.reloadTime/loadout.reloadSeconds,0.f,1.f);
            motion.aiming=move.aiming; motion.crouching=move.crouched||move.prone;
            motion.grounded=!move.vaulting&&move.eyeOffset<=.09f;
            motion.fired=viewFired;
            motion.equipped=player.weaponIndex!=previousWeapon;
            motion.inspect=playing&&!mounted&&IsKeyPressed(KEY_I);
            if(playing) viewPose=viewMotion.Update(dt,motion);
            previousWeapon=player.weaponIndex;
            if (game.mounted >= 0) {
                const auto& vehicle = game.vehicles[static_cast<size_t>(game.mounted)];
                const f::Vec3 forward = f::HorizontalForward(vehicle.yaw);
                const f::Vec3 base = f::Add(vehicle.position, {0, 1.0f, 0});
                camera.position = V(f::Subtract(f::Add(base, {0, 5.0f, 0}), f::Scale(forward, 9.5f)));
                camera.target = V(f::Add(base, f::Scale(forward, 4.0f)));
            } else {
                camera.position=V(player.position);
                if (graphics.cameraShake) camera.position.y+=move.bob-move.landing;
                const f::Vec3 look{std::sin(yaw)*std::cos(pitch), std::sin(pitch),
                                   std::cos(yaw)*std::cos(pitch)};
                camera.target=Vector3Add(camera.position,V(look));
            }
        }

        if (screen==Screen::Loading && ++loadFrames>=8) {
            newSession(pendingRound);
            spawnFlag=-1;
            if(loadDirect) {
                session->Deploy(spawnFlag,weaponIndex);
                session->sim.EquipOptions(savedKit[weaponIndex]);
                const auto p=session->sim.Player().position;
                yaw=std::atan2(-p.x,-p.z);
                enterPlaying();
            } else {
                options=savedKit[weaponIndex];
                screen=Screen::Loadout;
            }
        }
        if(screen!=shownScreen) {
            shownScreen=screen;screenAge=0;flui::states.clear();
            if(screen==Screen::Arsenal||screen==Screen::Loadout){
                weaponSearch.clear();searchFocus=false;
                armorTab=WeaponTab(weaponIndex);arsenalOffset=0;kitPulse=1;
            }
        }
        else screenAge+=dt;
        flui::Animate(graphics.uiMotion,dt,screenAge,screen!=Screen::Playing);
        kitPulse=std::min(1.f,kitPulse+dt*4.f);
        if(screen==Screen::Arsenal||screen==Screen::Loadout) {
            const Rectangle view=flui::Physical({382,260,451,204});
            arsenalPreview.Prepare(view,weaponIndex,!graphics.uiMotion,dt,[&]{
                const Color finishes[]={WHITE,{146,162,136,255},{175,192,209,255},{199,169,131,255}};
                const auto tint=finishes[std::clamp(int(options.paint),0,3)];
                const auto it=gImportedAssets.items.find(f::kViewKeys[weaponIndex]);
                if(it!=gImportedAssets.items.end()){
                    const auto& item=it->second;
                    const Vector3 extent=Vector3Subtract(item.bounds.max,item.bounds.min);
                    const Vector3 center=Vector3Scale(Vector3Add(item.bounds.min,item.bounds.max),.5f);
                    const float sf=2.6f/std::max({.001f,extent.x,extent.y,extent.z});
                    Vector3 pos=Vector3Scale(center,-sf);
                    const bool rotated=extent.x>extent.z&&extent.x>extent.y;
                    if(rotated){
                        rlPushMatrix();rlRotatef(90,0,1,0);DrawModel(item.model,pos,sf,tint);rlPopMatrix();
                    } else DrawModel(item.model,pos,sf,tint);
                    if(!previewMountsReady[weaponIndex]){
                        previewMounts[weaponIndex]=SamplePreviewMounts(item.model,pos,sf,rotated);
                        previewMountsReady[weaponIndex]=true;
                    }
                    DrawPreviewKit(options,previewMounts[weaponIndex]);
                } else if(weaponIndex==6) {
                    // Same stylized tube silhouette as the legacy arcade launcher.
                    DrawCylinderEx({0,0,-1.2f},{0,0,1.2f},.155f,.145f,14,{107,117,91,255});
                    DrawCylinderEx({0,0,1.1f},{0,0,1.3f},.182f,.182f,14,{151,158,147,255});
                    DrawCube({0,-.25f,.2f},.16f,.31f,.23f,{59,63,59,255});
                    DrawPreviewKit(options,PreviewMounts{});
                }
            });
        } else arsenalPreview.Suspend();
        const bool drawWorld=session && (screen==Screen::Playing || screen==Screen::Paused ||
                                          screen==Screen::Results || screen==Screen::Loadout ||
                                          (screen==Screen::Settings && settingsReturn==Screen::Paused));
        if (drawWorld) {
            const auto& map=session->map;
            visual.SetAtmosphere(map.hasWater?Color{134,170,174,255}:map.railYard?Color{189,176,154,255}
                                                               :Color{153,175,161,255},
                                 map.hasWater?.006f:.0038f,camera.fovy);
        }
        const bool doSun=drawWorld && graphics.sunShadows && preset>=2;
        const bool doReflect=drawWorld && graphics.waterReflections && preset>=2 &&
                             session->map.hasWater && camera.position.y>kSeaHeight;
        if (doReflect) PrepareReflectedScene(*session,camera,w,h,troopClock,preset);
        if (!doSun) sunRefresh={};
        if (doSun) PrepareSunMap(*session,camera,preset,troopMotion,troopClock);
        if(drawWorld&&screen==Screen::Playing&&session->mounted<0&&session->sim.Player().health>0){
            const float factor=std::min(1.f,1600.f/w);
            const int vw=std::max(2,int(w*factor)), vh=std::max(2,int(h*factor));
            if(equipmentTarget.texture.width!=vw||equipmentTarget.texture.height!=vh){
                if(equipmentTarget.id)UnloadRenderTexture(equipmentTarget);
                equipmentTarget=LoadRenderTexture(vw,vh);
                if(equipmentTarget.id)SetTextureFilter(equipmentTarget.texture,TEXTURE_FILTER_BILINEAR);
            }
            if(equipmentTarget.id){
                BeginTextureMode(equipmentTarget);ClearBackground(BLANK);BeginMode3D(camera);
                DrawFirstPersonWeapon(*session,camera,yaw,pitch,viewPose,tracerTime>0);
                EndMode3D();EndTextureMode();
            }
        }
        const bool buffered=drawWorld && visual.Begin(w,h,preset);
        if (!buffered) BeginDrawing();
        if (drawWorld) {
            const auto& game = *session;
            ClearBackground(game.map.hasWater ? Color{140, 185, 205, 255}
                                                   : Color{142, 192, 218, 255});
            gAtmosphere.DrawSky(w,h,game.map.railYard?flart::Biome::Rail:
                                    game.map.hasWater?flart::Biome::Tidal:flart::Biome::Granite,
                                camera,GetTime(),preset>0);
            BeginMode3D(camera);
            const float aspect=float(w)/std::max(1,h);
            // The reflective material uses its own shader; keep it outside the sun receiver pass.
            if (game.map.hasWater) DrawWaterSurface(game.map.halfSize,&camera,troopClock,doReflect);
            const bool sunActive=doSun && gSun.BeginReceivers();
            DrawArena(game,sceneDetail,&camera,troopClock,game.map.hasWater);
            if (f::BudgetFor(sceneDetail).softContact) {
                for (const auto& obstacle:game.map.obstacles) {
                    const auto p=V(obstacle.center);
                    if (InView(camera,p,f::Length(obstacle.size),aspect))
                        f::DrawSoftContactShadow({p.x+.64f,-.020f,p.z-.48f},
                            {obstacle.size.x*.65f,obstacle.size.z*.65f},.47f,16);
                }
                for (const auto& bot:game.sim.Bots()) {
                    if (InView(camera,V(bot.position),1.8f,aspect))
                        f::DrawSoftContactShadow({bot.position.x,-.012f,bot.position.z},
                             bot.health>0?Vector2{.71f,.49f}:Vector2{.78f,.56f},.44f,10);
                }
                for (const auto& vehicle:game.vehicles) {
                    if (InView(camera,V(vehicle.position),5,aspect))
                        f::DrawSoftContactShadow({vehicle.position.x,-.014f,vehicle.position.z},
                             {1.8f+vehicle.altitude*.05f,2.1f+vehicle.altitude*.05f},
                             std::max(.08f,.50f-vehicle.altitude*.035f),14);
                }
            }
            for (const auto& vehicle:game.vehicles) {
                if (InView(camera,V(vehicle.position),6.5f,aspect)) DrawVehicle(vehicle,GetTime());
            }
            const float animationDelta = screen == Screen::Playing ? dt : 0.0f;
            troopClock += animationDelta;
            const auto& bots = game.sim.Bots();
            troopMotion.resize(bots.size());
            for (size_t i = 0; i < bots.size(); ++i) {
                troopMotion[i].Update(bots[i],animationDelta);
                const auto& bot=bots[i];
                const auto& motion=troopMotion[i];
                const Vector3 center{bot.position.x,.95f,bot.position.z};
                if (!InView(camera,center,2.0f,aspect)) continue;
                const float lod=f::BudgetFor(sceneDetail).troopLod;
                if (Vector3DistanceSqr(camera.position,center)>lod*lod) {
                    if (bot.health<=0) continue;
                    const Color team=TeamColor(bot.team);
                    DrawCapsule({center.x,.38f,center.z},{center.x,1.22f,center.z},.23f,4,2,Tint(team,.76f));
                    DrawSphereEx({center.x,1.62f,center.z},.26f,5,4,team);
                } else if (!DrawImportedSoldier(bot,troopClock,motion)) DrawSoldier(bot,troopClock);
            }
            if (sunActive) gSun.EndReceivers();
            DrawProjectiles(game);
            vfx.Draw(camera,preset);
            casings.Draw();
            EndMode3D();
            if (buffered) {
                visual.End(preset);
                BeginDrawing();
                visual.Composite(preset);
            }
            if (screen==Screen::Playing && game.mounted<0 && game.sim.Player().health>0 && equipmentTarget.id) {
                DrawTexturePro(equipmentTarget.texture,
                    {0,0,float(equipmentTarget.texture.width),-float(equipmentTarget.texture.height)},
                    {0,0,float(w),float(h)},{0,0},0,WHITE);
            }
            if (screen == Screen::Playing) {
                DrawWorldLabels(game, camera, h);
                DrawHud(game,w,h,showHelp,combatHud,graphics,dt,yaw,move,hitmarkerTime,damagePulse,
                        singleMode[game.sim.Player().weaponIndex],NearestEnterableVehicle(game));
                if(game.sim.Player().health<=0) {
                    DrawRectangle(0,0,w,h,{10,16,22,70});
                    flui::Begin();
                    Panel({453,276,374,143});
                    flui::Center("OUT OF ACTION",640,292,15,kRed,true);
                    flui::Center(TextFormat("%.1f s",std::max(0.f,game.sim.Player().respawnTime)),640,320,36);
                    flui::Center("Auto redeploy   /   L  Loadout",640,378,17,kMuted);
                    flui::End();
                }
                if (IsKeyDown(KEY_TAB)) {flui::Begin();DrawScoreboard(game,1280,720);flui::End();}
            } else {
                DrawRectangle(0, 0, w, h, {13, 22, 33, 170});
            }
        } else {
            const int scenicMap=screen==Screen::Loading?pendingRound.mapIndex:mapIndex;
            if(scenicMap!=menuSceneMap) {
                RoundConfig scenic;scenic.mapIndex=scenicMap;scenic.botCount=0;
                menuScene=std::make_unique<GameSession>(scenic);
                menuSceneMap=scenicMap;
            }
            if(graphics.uiMotion)menuClock+=dt;
            const float drift=std::sin(float(menuClock)*.21f)*3.2f;
            const float framing=std::max(1.f,menuScene->map.halfSize/60.f);
            Camera3D vista{{-26.f*framing+drift,13.f*framing,-39.f*framing},{11.f,2.f,8.f},{0,1,0},49.f,CAMERA_PERSPECTIVE};
            ClearBackground({101,126,139,255});
            gAtmosphere.DrawSky(w,h,menuScene->map.railYard?flart::Biome::Rail:
                                   menuScene->map.hasWater?flart::Biome::Tidal:flart::Biome::Granite,
                                vista,menuClock,true);
            BeginMode3D(vista);
            DrawArena(*menuScene,f::SceneDetail::Low,&vista,menuClock);
            EndMode3D();
            DrawRectangle(0,0,w,h,{12,19,25,screen==Screen::Title?static_cast<unsigned char>(44):static_cast<unsigned char>(137)});
            DrawRectangleGradientH(0,0,w*3/4,h,{10,16,22,250},{10,16,22,0});
            DrawRectangleGradientV(0,h*2/3,w,h-h*2/3,{10,16,22,0},{10,16,22,236});
        }

        const bool menuDraw=screen!=Screen::Playing;
        if(menuDraw) flui::Begin(graphics.uiMotion?.48f+.52f*flui::Ease(screenAge/.24f):1.f);
        const auto mainButton=[&](int i,const char* label,bool emph=false){
            Rectangle r{66,300.f+i*51,304,43};
            const bool hit=flui::Button(r,label,emph,18,true);
            flui::Chevron(r.x+r.width-24,r.y+r.height*.5f);
            return hit;
        };
        if (screen == Screen::Title) {
            flui::Text("FIELDLITE  /  CROSSWIND",67,51,14,flui::Steel,true);
            Text("FIELDLITE",61,84,86);
            SmallLabel("Combined-arms sandbox",67,191,24,kWhite);
            SmallLabel("OFFLINE OPERATIONS",67,254,15,flui::Steel);
            if(mainButton(0,"Play",true)){mapOnly=false; screen=Screen::Setup;}
            if(mainButton(1,"Arsenal")){options=savedKit[weaponIndex];screen=Screen::Arsenal;}
            if(mainButton(2,"Select map")){mapOnly=true;screen=Screen::Setup;}
            if(mainButton(3,"Settings")){settingsReturn=Screen::Title;screen=Screen::Settings;}
            if(mainButton(4,"Career statistics"))screen=Screen::Career;
            if(mainButton(5,"Exit"))running=false;
            Panel({915,535,299,107});
            SmallLabel("FIELD TRAINING",935,548,13,flui::Steel);
            SmallLabel("8 s practice  /  45 s match",935,569,16,kWhite);
            if (flui::Button({935,596,258,32},"Quick Demo",false,16,true)) {
                pendingRound={};pendingRound.mapIndex=mapIndex;pendingRound.botCount=8;
                pendingRound.rules.startingTickets=48;pendingRound.timeLimit=45.f;
                loadDirect=true;loadFrames=0;screen=Screen::Loading;
            }
            flui::Rule(66,660,1148);
            SmallLabel("LOCAL PLAY     /     VERSION 0.13.0",67,674,13);
            SmallLabel(f::MapNames()[mapIndex].c_str(),974,674,13);
        }
        else if (screen==Screen::Setup) {
            flui::Header("OPERATIONS / 01",mapOnly?"Select map":"Play","Set the location and rules for a local match.");
            const auto mapNames=f::MapNames();
            static constexpr const char* overviews[]={"Town blocks & terraces","Docks & island approaches","Freight lines & platforms"};
            for(int i=0;i<int(mapNames.size());++i) {
                const float x=64.f+390*i;
                Panel({x,201,372,136});
                Text(TextFormat("SECTOR  0%d",i+1),int(x)+20,217,14,flui::Steel,true);
                if(flui::Button({x+15,244,342,51},mapNames[i].c_str(),mapIndex==i,23,true)) mapIndex=i;
                const auto dim=int(f::MakeMapPreset(i).halfSize*2);
                SmallLabel(TextFormat("%s   /   %d x %d",overviews[i],dim,dim),int(x)+20,306,15);
            }
            if(!mapOnly){
                Panel({64,360,760,201});
                Text("Rules of engagement",84,374,24);
                if(UiButton({84,419,344,52},"Battle / Tickets",gameMode==f::MatchMode::Battle,20))gameMode=f::MatchMode::Battle;
                if(UiButton({446,419,350,52},"Skirmish / Score",gameMode==f::MatchMode::Skirmish,20))gameMode=f::MatchMode::Skirmish;
                float n=float(botsPerTeam);
                if(flui::Slider({85,500,706,40},"Soldiers per team",n,4,40,9))botsPerTeam=int(n);
                Panel({846,360,370,201});
                Text("Field briefing",867,379,24);
                SmallLabel("Capture control points across the map.",869,429,17);
                SmallLabel("Deploy from a friendly sector.",869,459,17);
            }
            if(UiButton({64,620,170,49},"Back"))screen=Screen::Title;
            if(UiButton({948,620,268,49},mapOnly?"Confirm map":"Choose loadout",true)) {
                if(mapOnly) screen=Screen::Title;
                else {
                    pendingRound={};pendingRound.mapIndex=mapIndex;pendingRound.botCount=botsPerTeam;
                    pendingRound.rules.mode=gameMode;
                    loadDirect=false;loadFrames=0;screen=Screen::Loading;
                }
            }
        }
        else if (screen==Screen::Arsenal || (screen==Screen::Loadout&&session)) {
            const bool deploy=screen==Screen::Loadout;
            flui::Header(deploy?"OPERATIONS / 02":"ARMORY / FIELD EQUIPMENT",deploy?"Deployment":"Arsenal",
                         deploy?"Select your class, equipment and insertion point.":"Inspect game models and build your loadout.");
            const int rx=862;
            Panel({64,193,288,407});Panel({369,193,477,407});Panel({862,193,354,407});
            Text("Weapons",82,207,21);
            const Rectangle searchBox{81,239,253,32};
            if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
                searchFocus=CheckCollisionPointRec(flui::Mouse(),searchBox);
            if(searchFocus) {
                for(int ch=GetCharPressed();ch;ch=GetCharPressed()) {
                    if(ch>=32&&ch<=126&&weaponSearch.size()<23) {
                        weaponSearch+=char(ch);arsenalOffset=0;
                    }
                }
                if(IsKeyPressed(KEY_BACKSPACE)&&!weaponSearch.empty()){weaponSearch.pop_back();arsenalOffset=0;}
                if(IsKeyPressed(KEY_ENTER))searchFocus=false;
            }
            flui::Rect(searchBox,searchFocus?Color{46,62,73,255}:Color{32,43,52,255});
            flui::Rule(81,270,253,searchFocus?flui::Steel:flui::Edge);
            const bool caret=searchFocus&&(!graphics.uiMotion||std::fmod(GetTime(),1.)<.56);
            const auto queryLabel=weaponSearch+(caret?"|":"");
            Text(queryLabel.empty()?"Find a weapon":queryLabel.c_str(),92,246,14,weaponSearch.empty()?kMuted:kWhite);
            constexpr const char* tabs[]={"Starter","Assault","SMG","Support","Precision","Shotgun","Sidearm"};
            for(int i=0;i<7;++i) {
                if(UiButton({82.f+(i%3)*84,279.f+(i/3)*26,78,23},tabs[i],weaponSearch.empty()&&armorTab==i,12)){
                    armorTab=i;arsenalOffset=0;weaponSearch.clear();
                }
            }
            std::vector<int> matches;
            const auto query=LowerAscii(weaponSearch);
            for(int i=0;i<f::kGameWeaponCount;++i) {
                const auto& spec=f::GetWeaponSpec(static_cast<f::WeaponId>(i));
                if(query.empty()?WeaponTab(i)==armorTab:LowerAscii(spec.name).find(query)!=std::string::npos)
                    matches.push_back(i);
            }
            constexpr int rows=7;
            const int lastPage=std::max(0,int(matches.size())-rows);
            const bool overList=CheckCollisionPointRec(flui::Mouse(),{81,358,253,231});
            if(overList)arsenalOffset-=int(GetMouseWheelMove());
            arsenalOffset=std::clamp(arsenalOffset,0,lastPage);
            const auto assign=[&](int i){selectWeapon(i);options=savedKit[weaponIndex];arsenalPreview.Invalidate();};
            if(!searchFocus&&!matches.empty()&&(IsKeyPressed(KEY_UP)||IsKeyPressed(KEY_DOWN))) {
                const auto found=std::find(matches.begin(),matches.end(),weaponIndex);
                int ix=found==matches.end()?0:int(found-matches.begin())+(IsKeyPressed(KEY_DOWN)?1:-1);
                ix=std::clamp(ix,0,int(matches.size())-1);
                assign(matches[ix]);arsenalOffset=std::clamp(ix-rows+1,0,lastPage);
            }
            if(matches.empty())Text("No matches",92,382,16,kMuted);
            for(int n=0;n<rows&&n+arsenalOffset<int(matches.size());++n){
                const int i=matches[n+arsenalOffset];
                const auto& spec=f::GetWeaponSpec(static_cast<f::WeaponId>(i));
                const auto y=360.f+n*28;
                if(flui::Button({81,y,253,24},spec.name,weaponIndex==i,15,true))assign(i);
                const auto count=AttachmentCount(savedKit[i]);
                if(count>0) {
                    flui::Rect({304,y+4,21,16},{52,79,91,255});
                    flui::Center(TextFormat("%d",count),314,int(y+4),11,flui::Steel,true);
                }
            }
            if(lastPage>0){
                if(UiButton({82,562,36,24},"<",false,14))arsenalOffset=std::max(0,arsenalOffset-rows);
                if(UiButton({298,562,36,24},">",false,14))arsenalOffset=std::min(lastPage,arsenalOffset+rows);
                flui::Center(TextFormat("%d–%d / %d",arsenalOffset+1,std::min(int(matches.size()),arsenalOffset+rows),int(matches.size())),208,566,13,kMuted);
            } else SmallLabel(TextFormat("%d profiles",int(matches.size())),89,567,13);
            const auto kit=f::ApplyGameAttachments(static_cast<f::WeaponId>(weaponIndex),options,false);
            const auto oldKit=f::ApplyGameAttachments(static_cast<f::WeaponId>(std::max(0,compareWeapon)),
                                                      savedKit[std::max(0,compareWeapon)],false);
            const float selection=graphics.uiMotion?flui::Ease(kitPulse):1.f;
            Text(kit.name,387+int(9*(1-selection)),205,27,Fade(kWhite,.45f+.55f*selection));
            SmallLabel(f::ClassName(f::ClassOf(static_cast<f::WeaponId>(weaponIndex))),388,236,14,flui::Steel);
            arsenalPreview.Draw({382,260,451,204});
            if(UiButton({663,204,165,32},arsenalCompare?"Compare: on":"Compare: off",arsenalCompare,13))
                arsenalCompare=!arsenalCompare;
            f::DrawArsenalStats({383,475,448,111},kit,arsenalCompare&&compareWeapon>=0?&oldKit:nullptr);
            const auto prior=options;
            Text("Modifications",rx+16,207,21);
            flui::Center(TextFormat("%d installed",AttachmentCount(options)),rx+273,210,13,flui::Steel,true);
            SmallLabel("Optics",rx+17,241,14);
            for (int i=0;i<4;++i)
                if(UiButton({float(rx+16+i*81),266,76,29},OpticLabel(static_cast<f::Optic>(i)),int(options.optic)==i,13))
                    options.optic=static_cast<f::Optic>(i);
            if(UiButton({float(rx+16),307,103,34},"Suppressor",options.quiet,13))options.quiet=!options.quiet;
            if(UiButton({float(rx+123),307,98,34},"Grip",options.grip,13))options.grip=!options.grip;
            if(UiButton({float(rx+225),307,112,34},"Extended mag",options.largeMag,13))options.largeMag=!options.largeMag;
            SmallLabel("Finish",rx+17,352,14);
            constexpr const char* paints[]={"Gray","Forest","Ice","Sand"};
            for(int i=0;i<4;++i)
                if(UiButton({float(rx+16+i*81),376,76,29},paints[i],options.paint==i,13)){options.paint=i;arsenalPreview.Invalidate();}
            if(!SameKit(prior,options)){
                savedKit[weaponIndex]=options;flui::SaveKits(savedKit);
                arsenalPreview.Invalidate();kitPulse=0;
            }
            flui::Rule(rx+16,420,320);
            if(deploy) {
                SmallLabel("INSERTION POINT",rx+17,431,14,flui::Steel);
                int next=0;
                if(UiButton({float(rx+17),458,154,33},"Main base",spawnFlag==-1,14))spawnFlag=-1;
                ++next;
                for(size_t i=0;i<session->match.Points().size();++i) {
                    const auto& point=session->match.Points()[i];
                    if(point.owner!=0)continue;
                    if(UiButton({float(rx+17+(next%2)*161),458.f+(next/2)*38,154,33},
                                point.name.c_str(),spawnFlag==int(i),13))spawnFlag=int(i);
                    ++next;
                }
            } else {
                Text("Installed on this weapon",rx+17,438,15,flui::Steel,true);
                const char* part[]={OpticLabel(options.optic),"Suppressor","Grip","Extended mag"};
                const bool on[]={options.optic!=f::Optic::Iron,options.quiet,options.grip,options.largeMag};
                int k=0;
                for(int i=0;i<4;++i)if(on[i]) {
                    const int col=rx+17+(k%2)*159,y=464+(k/2)*31;
                    flui::Rect({float(col),float(y),149.f,25},Fade({55,80,92,255},.56f+.44f*selection));
                    Text(part[i],col+10,y+4,13,kWhite,true);++k;
                }
                if(k==0)SmallLabel("None • stock configuration",rx+17,470,14);
                SmallLabel("Setup is saved between launches.",rx+17,550,13);
            }
            if(UiButton({64,620,172,49},"Back"))screen=deploy?(session->hasDeployed?Screen::Paused:Screen::Setup):Screen::Title;
            if(deploy&&UiButton({948,620,268,49},"Deploy now",true)){
                session->Deploy(spawnFlag,weaponIndex);
                session->sim.EquipOptions(options);
                const auto p=session->sim.Player().position;
                yaw=std::atan2(-p.x,-p.z);pitch=0;
                locomotion.Reset();move={};viewMotion.Reset();prone=false;
                enterPlaying();
            }
        }
        else if (screen==Screen::Paused && session) {
            Panel({64,168,432,405});
            SmallLabel("IN MATCH",86,189,14,flui::Steel);
            Text("Paused",84,218,49);
            SmallLabel(session->map.name.c_str(),87,278,18);
            if(flui::Button({85,325,387,46},"Resume",true,20,true))enterPlaying();
            else if(flui::Button({85,381,387,43},"Change loadout",false,18,true)){
                weaponIndex=session->sim.Player().weaponIndex;
                options=session->sim.OptionsFor(weaponIndex);armorTab=0;
                screen=Screen::Loadout;
            } else if(flui::Button({85,434,387,43},"Settings",false,18,true)){
                settingsReturn=Screen::Paused;screen=Screen::Settings;
            } else if(flui::Button({85,487,387,43},"Leave match",false,18,true)) {
                session.reset();screen=Screen::Title;
            }
        }
        else if (screen==Screen::Settings) {
            flui::Header("PREFERENCES / LOCAL PROFILE","Settings","Tune the display, controls and visual accessibility.");
            Panel({64,185,1152,412});
            if(UiButton({84,204,219,43},"Graphics",!hudSettingsPage,17))hudSettingsPage=false;
            if(UiButton({314,204,219,43},"HUD & Controls",hudSettingsPage,17))hudSettingsPage=true;
            flui::Rule(84,266,1111);
            const auto save=[&]{f::SaveGraphicsPreferences(graphics);};
            if(hudSettingsPage) {
                if(flui::Slider({88,298,502,44},"Interface size",graphics.uiScale,.90f,1.10f,20))save();
                if(flui::Slider({88,355,502,44},"HUD size",graphics.hudScale,.7f,1.3f,12))save();
                if(flui::Slider({88,412,502,44},"HUD opacity",graphics.hudOpacity,.35f,1,13))save();
                if(flui::Slider({88,469,502,44},"ADS sensitivity",graphics.adsSensitivity,.25f,1,15))save();
                struct Row{const char* title;bool* enabled;};
                Row controls[]={{"HUD visible",&graphics.hudVisible},{"Minimap",&graphics.minimap},
                    {"Compass",&graphics.compass},{"Combat feed",&graphics.feed},
                    {"Camera shake",&graphics.cameraShake},{"Decorative motion",&graphics.uiMotion}};
                for(int i=0;i<6;++i)
                    if(flui::Toggle({635.f+(i%2)*281,301.f+(i/2)*60,267,45},controls[i].title,*controls[i].enabled))save();
                SmallLabel("Motion blur is not used.",637,502,15);
            } else {
                static constexpr const char* names[]={"Low","Medium","High","Ultra"};
                static constexpr const char* detail[]={"Direct render / short detail range","Edge smoothing / color grading",
                    "Ambient occlusion / bloom / haze","HDR / extended scene detail"};
                const int active=f::PresetIndex(sceneDetail);
                SmallLabel("GRAPHICS QUALITY",88,284,14,flui::Steel);
                for(int i=0;i<4;++i)
                    if(UiButton({88.f+i*129,318,119,42},names[i],active==i,17)){sceneDetail=f::PresetFromIndex(i);save();}
                SmallLabel(detail[active],89,375,15);
                if(flui::Toggle({88,433,249,42},"Sun shadows",graphics.sunShadows))save();
                if(flui::Toggle({349,433,249,42},"Water reflections",graphics.waterReflections))save();
                float v=float(mouseSensitivity);
                if(flui::Slider({644,322,522,44},"Mouse sensitivity",v,1,10,9)){mouseSensitivity=int(v);save();}
                v=float(fieldOfView);
                if(flui::Slider({644,398,522,44},"Field of view",v,60,100,20)){fieldOfView=int(v);save();}
                SmallLabel("Shadows and reflections require High or Ultra.",89,518,15);
            }
            if(UiButton({64,620,172,49},"Back",true))screen=settingsReturn;
        }
        else if(screen==Screen::Career) {
            flui::Header("PERSONNEL / LOCAL PROFILE","Career statistics","Only completed local matches count towards this record.");
            const char* labels[]={"MATCHES","VICTORIES","ELIMINATIONS","DEATHS"};
            const int values[]={career.rounds,career.wins,career.kills,career.deaths};
            for(int i=0;i<4;++i) {
                const float x=64.f+i*292;
                Panel({x,240,274,175});
                SmallLabel(labels[i],int(x)+20,262,16,flui::Steel);
                Text(TextFormat("%d",values[i]),int(x)+19,293,59);
            }
            if(UiButton({64,620,172,49},"Back"))screen=Screen::Title;
        }
        else if(screen==Screen::Loading) {
            Panel({64,446,559,165});
            SmallLabel("OPERATIONS / PREPARING SESSION",84,465,14,flui::Steel);
            Text(f::MapNames()[pendingRound.mapIndex].c_str(),82,495,39);
            flui::Rect({85,560,515,4},flui::Edge);
            flui::Rect({85,560,82,4},flui::Steel);
            SmallLabel("Preparing map, teams and objectives…",85,577,15);
        }
        else if (screen == Screen::Results && session) {
            const auto outcome=session->match.Outcome();
            const auto& score=session->sim.Score();
            const bool draw=outcome.winner==2, blue=outcome.winner==0;
            const bool battle=session->match.Mode()==f::MatchMode::Battle;
            flui::Header("AFTER ACTION / MATCH REPORT",draw?"Draw":(blue?"Blue victory":"Red victory"),session->map.name.c_str());
            const int seconds=int(session->matchTime);
            SmallLabel(TextFormat("%s   /   %02d:%02d",battle?"BATTLE":"SKIRMISH",seconds/60,seconds%60),66,196,15,flui::Steel);
            for(int team=0;team<2;++team) {
                const int x=64+586*team;
                const Color c=team==0?kBlue:kRed;
                const int value=battle?(team==0?outcome.blueTickets:outcome.redTickets):
                                        (team==0?outcome.blueFrags:outcome.redFrags);
                Panel({float(x),234,566,196});
                Text(team==0?"Blue team":"Red team",x+22,252,22,c);
                Text(TextFormat("%d",value),x+22,291,54);
                SmallLabel(battle?"TICKETS":"SCORE",x+23,367,14);
                if(battle)SmallLabel(TextFormat("%d objectives held",team==0?outcome.bluePoints:outcome.redPoints),x+249,362,17);
            }
            Panel({64,451,1152,94});
            Text(TextFormat("Personal result   /   %d eliminations   /   %d deaths",score.playerKills,score.playerDeaths),87,477,24);
            if(UiButton({64,620,172,49},"Main menu")||IsKeyPressed(KEY_ESCAPE)){session.reset();screen=Screen::Title;}
            else if(UiButton({748,620,188,49},"New match")){session.reset();mapOnly=false;screen=Screen::Setup;}
            else if(UiButton({948,620,268,49},"Rematch",true)) {
                const auto config=session->config;
                const int flag=session->initialFlag,weapon=session->initialWeapon;
                newSession(config);session->Deploy(flag,weapon);
                session->sim.EquipOptions(savedKit[weapon]);
                enterPlaying();
            }
        }
        if(menuDraw)flui::End();
        EndDrawing();
    }
    if (cursorDisabled) EnableCursor();
    visual.Unload();
    gAtmosphere.Unload();
    gSun.Unload();
    gWater.Unload();
    audio.Unload();
    gImportedAssets.Unload();
    arsenalPreview.Unload();
    if(equipmentTarget.id)UnloadRenderTexture(equipmentTarget);
    flui::Shutdown();
    CloseWindow();
    return EXIT_SUCCESS;
}
