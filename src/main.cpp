#include "Simulation.hpp"
#include "DemoTimeline.hpp"
#include "FireInputGate.hpp"
#include "SceneDetail.hpp"
#include "GraphicsPreferences.hpp"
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

constexpr Color kBlue{75, 137, 224, 255};
constexpr Color kRed{227, 89, 78, 255};
constexpr Color kGold{246, 203, 102, 255};
constexpr Color kWhite{243, 247, 246, 255};
constexpr Color kMuted{163, 185, 200, 255};
constexpr Color kPanel{26, 43, 60, 242};

enum class Screen { Title, Setup, Loadout, Playing, Paused, Settings, Results };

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

bool UiButton(Rectangle r, const char* label, bool selected = false, int size = 23) {
    const Vector2 mouse = GetMousePosition();
    const bool hovered = CheckCollisionPointRec(mouse, r);
    const Color base = selected ? Color{69, 123, 172, 247} : hovered ? Color{57, 86, 113, 250} : kPanel;
    DrawRectangleRounded(r, 0.12f, 6, base);
    DrawRectangleRoundedLinesEx(r, 0.12f, 6, selected ? 2.6f : 1.2f,
                                selected ? kGold : hovered ? kWhite : Color{108, 134, 154, 180});
    DrawText(label, static_cast<int>(r.x + (r.width - MeasureText(label, size))*0.5f),
             static_cast<int>(r.y + (r.height-size)*0.5f), size, kWhite);
    return hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

void SmallLabel(const char* text, int x, int y, int size = 17, Color color = kMuted) {
    DrawText(text, x, y, size, color);
}

void Panel(Rectangle r) {
    DrawRectangleRounded(r, 0.035f, 8, kPanel);
    DrawRectangleRoundedLinesEx(r, 0.035f, 8, 1.0f, {118, 154, 179, 99});
}

void DrawBackdrop(int w, int h) {
    DrawRectangleGradientV(0, 0, w, h, {79, 140, 177, 255}, {16, 35, 51, 255});
    const float sx = static_cast<float>(w)/1600.0f;
    const float sy = static_cast<float>(h)/900.0f;
    DrawTriangle({0, 675*sy}, {380*sx, 320*sy}, {740*sx, 675*sy}, {50, 78, 93, 255});
    DrawTriangle({310*sx, 680*sy}, {845*sx, 370*sy}, {1220*sx, 680*sy}, {44, 70, 83, 255});
    DrawTriangle({980*sx, 680*sy}, {1460*sx, 290*sy}, {w*1.0f, 680*sy}, {36, 60, 73, 255});
    DrawRectangleGradientV(0, static_cast<int>(h*0.61f), w, static_cast<int>(h*0.4f),
                           {24, 45, 53, 180}, {10, 19, 27, 255});
    DrawRectangle(0, h-7, w, 7, kGold);
}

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
    int mapIndex = 0;
    int botCount = 12;
    f::MatchSettings rules{};
    float timeLimit = 0; // 0 means no time limit
};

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
          map(f::MakeMapPreset(setup.mapIndex)),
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
            sim.SetTeamObjective(f::Team::Blue, ClosestObjective(f::Team::Blue));
            sim.SetTeamObjective(f::Team::Red, ClosestObjective(f::Team::Red));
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
    DrawCube({0, -0.046f, 0}, 9.4f, 0.08f, halfSize*2.0f, {125, 131, 127, 255});
    DrawCube({0, -0.045f, 0}, halfSize*2.0f, 0.08f, 8.0f, {117, 127, 127, 255});
    gAtmosphere.DrawGround(flart::Surface::Asphalt,{0,-.002f,0},{9.4f,halfSize*2},7);
    gAtmosphere.DrawGround(flart::Surface::Asphalt,{0,-.002f,0},{halfSize*2,8.0f},7);

    for (int i = -static_cast<int>(halfSize/6); i <= static_cast<int>(halfSize/6); ++i) {
        DrawCube({0, -0.001f, i*6.0f}, 0.16f, 0.015f, 2.3f, {234, 213, 131, 255});
        DrawCube({i*6.0f, -0.001f, 0}, 2.3f, 0.015f, 0.15f, {234, 213, 131, 255});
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
        LoadTroops();
    }
    bool DrawNative(const char* key, Vector3 position) const {
        if (!enabled) return false;
        const auto it = items.find(key);
        if (it == items.end()) return false;
        gSun.DrawModelLit(it->second.model,position,1.0f,WHITE);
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
    if (!gImportedAssets.DrawFitted("yard", {0,-0.133f,0}, {2*half,0.013f,2*half}))
        DrawPlane({0,-0.133f,0},{half*2,half*2},{142,131,109,255});
    gImportedAssets.DrawNative("horizon",{0,-.133f,0});
    gAtmosphere.DrawGround(flart::Surface::Gravel,{0,-.095f,0},{half*2,half*2},7,{255,255,255,77});
    for (float x : {-8.0f,8.0f}) {
        DrawCube({x,-0.123f,0},4.18f,.016f,2*half,{105,98,87,255});
        if (detail != f::SceneDetail::Low &&
            gImportedAssets.DrawFitted("iron-track", {x,-0.112f,0}, {4.06f,0.16f,12},0,{151,129,111,255})) {
            for (int section = -4; section <= 4; ++section)
                if (section) gImportedAssets.DrawFitted("iron-track", {x,-0.112f,section*12.0f},
                                                        {4.06f,0.16f,12},0,{151,129,111,255});
        } else {
            DrawCube({x,-0.108f,0},4.06f,.045f,2*half,{105,98,87,255});
            for (float dx : {-.88f,.88f})
                DrawCube({x+dx,-.055f,0},.145f,.030f,2*half,{180,175,154,255});
            for (int z=-52; z<=52; z+=2)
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
        DrawCubeV(V(obstacle.center),V(obstacle.size),small?Tint(wall,.73f):wall);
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
                                         {0,-.14f,0},{half*2,half*2},coast?11:9))
        DrawPlane({0,-.14f,0},{half*2,half*2},coast?Color{162,158,126,255}:Color{106,143,101,255});
    if (coast) {
        if (!seaAlreadyDrawn) DrawWaterSurface(half,camera,clock,false);
        DrawCoastDressing(half,detail,clock);
        DrawCube({0, -0.12f, 0}, half*1.72f, 0.04f, half*1.72f, {178, 169, 133, 255});
        DrawCube({0, -0.10f, 0}, 11.5f, 0.05f, half*1.85f, {142, 147, 138, 255});
        DrawCube({0, -0.10f, 0}, half*1.85f, 0.05f, 12.0f, {143, 149, 140, 255});
        for (int n = -8; n <= 8; ++n) {
            DrawCube({0, -0.058f, n*5.2f}, 0.15f, 0.01f, 2.1f, kGold);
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
            DrawCube({x, -0.070f, z}, 3.2f, 0.018f, 2.7f,
                     n%2 == 0 ? Color{93, 137, 93, 255} : Color{113, 153, 102, 255});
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
        DrawCylinder({flag.position.x, 0.02f, flag.position.z}, flag.radius, flag.radius,
                     0.015f, 32, Color{color.r, color.g, color.b, 90});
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
            DrawCube({0, 1.1f, 0}, tank ? 2.85f : 2.55f, 1.15f,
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
            DrawCube({0, 1.48f, 0}, 1.9f, 1.10f, 3.9f, Tint(team, 0.72f));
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
            DrawCube({0, 1.25f, 0}, 1.02f, 0.90f, 6.2f, Tint(team, 0.79f));
            DrawCube({0, 1.28f, -0.45f}, 8.1f, 0.21f, 1.42f, Tint(team, 0.85f));
            DrawCube({0, 1.88f, 0.80f}, 0.68f, 0.48f, 1.9f, {94, 157, 179, 255});
            DrawCube({0, 1.60f, -2.74f}, 2.9f, 0.17f, 0.8f, Tint(team, 0.63f));
            DrawCube({0, 2.12f, -2.62f}, 0.15f, 1.20f, 0.72f, Tint(team, 0.63f));
            break;
        case f::VehicleType::Boat:
            DrawCube({0, 0.50f, 0}, 2.1f, 0.72f, 4.5f, Tint(team, 0.72f));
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

void DrawFirstPersonWeapon(const GameSession& game, const Camera3D& camera,
                           float yaw, float pitch, bool ads, bool muzzleFlash) {
    if (game.mounted >= 0 || game.sim.Player().health <= 0) return;
    const int id = game.sim.Player().weaponIndex;
    const f::WeaponSpec& spec = f::GetWeaponSpec(static_cast<f::WeaponId>(id));
    const f::Vec3 look{std::sin(yaw)*std::cos(pitch), std::sin(pitch),
                       std::cos(yaw)*std::cos(pitch)};
    const f::Vec3 right = f::HorizontalRight(yaw);
    f::Vec3 origin = f::Add({camera.position.x, camera.position.y, camera.position.z},
                            f::Scale(look, 0.75f));
    origin = f::Add(origin, f::Scale(right, ads ? 0.025f : 0.25f));
    origin.y -= ads ? 0.19f : 0.29f;
    const float recoil = std::max(0.0f, spec.fireInterval-game.sim.Player().fireCooldown);
    const float kick = recoil < 0.10f ? (0.10f-recoil)*0.45f : 0.0f;
    rlDisableDepthTest();
    rlPushMatrix();
    rlTranslatef(origin.x, origin.y-kick, origin.z);
    rlRotatef(yaw*RAD2DEG, 0, 1, 0);
    const float reload=spec.reloadSeconds>0
        ? std::clamp(game.sim.Player().reloadTime/spec.reloadSeconds,0.0f,1.0f) : 0.0f;
    const float reloadPose=std::sin(reload*PI);
    rlRotatef(-pitch*RAD2DEG+reloadPose*22.0f,1,0,0);
    rlTranslatef(reloadPose*.10f,-reloadPose*.25f,0);
    rlRotatef(reloadPose*22.0f,0,0,1);
    const bool longGun = id == 3 || id == 4;
    const bool pistol = id == 2;
    const bool rocket = id == 6;
    const float length = rocket ? 0.82f : longGun ? 0.78f : pistol ? 0.38f : 0.57f;
    DrawCube({0, 0.0f, 0.12f}, rocket ? 0.18f : 0.17f,
             rocket ? 0.18f : 0.15f, length, {65, 75, 80, 255});
    DrawCube({0, 0.057f, 0.35f}, rocket ? 0.19f : 0.1f, 0.04f,
             rocket ? 0.72f : 0.62f, {38, 44, 48, 255});
    DrawCube({0, -0.14f, 0.04f}, pistol ? 0.09f : 0.15f,
             pistol ? 0.24f : 0.34f, pistol ? 0.14f : 0.17f,
             {38, 45, 47, 255});
    DrawCube({0, 0.125f, 0.10f}, 0.10f, 0.11f, 0.22f,
             {45, 55, 59, 255});
    if (id == 3) {
        DrawCylinder({0, 0.17f, 0.1f}, 0.07f, 0.07f, 0.3f, 8,
                     {32, 41, 47, 255});
        DrawCube({0, 0.17f, 0.1f}, 0.07f, 0.07f, 0.29f, {40, 49, 54, 255});
    }
    // Two supporting sleeves follow the weapon to convey first-person scale.
    DrawCapsule({-0.26f, -0.30f, -0.07f}, {-0.10f, -0.13f, 0.12f},
                0.11f, 6, 3, {55, 108, 178, 255});
    DrawCapsule({0.30f, -0.32f, -0.09f}, {0.12f, -0.15f, 0.16f},
                0.11f, 6, 3, {54, 105, 173, 255});
    if (muzzleFlash) {
        DrawSphere({0, 0.0f, 0.35f+length*0.55f}, 0.13f,
                   {254, 208, 104, 255});
    }
    rlPopMatrix();
    rlEnableDepthTest();
}

void HudBar(Rectangle rect, float value, float limit, Color color) {
    DrawRectangleRounded(rect, 0.2f, 4, {12, 23, 30, 220});
    const float ratio = std::clamp(value/std::max(1.0f, limit), 0.0f, 1.0f);
    DrawRectangleRounded({rect.x+2, rect.y+2, (rect.width-4)*ratio,
                          std::max(1.0f,rect.height-4)},0.2f,4,color);
}

void DrawMinimap(const GameSession& game, int x, int y, int size) {
    DrawRectangle(x-7, y-27, size+14, size+34, {15, 26, 39, 211});
    DrawRectangle(x, y, size, size, game.map.hasWater ? Color{87, 123, 132, 255}
                                                       : Color{104, 129, 110, 255});
    const auto px = [&](float wx) { return x + (wx+game.map.halfSize)/(2*game.map.halfSize)*size; };
    const auto py = [&](float wz) { return y + (wz+game.map.halfSize)/(2*game.map.halfSize)*size; };
    for (const auto& obstacle : game.map.obstacles) {
        const float bw = obstacle.size.x/(game.map.halfSize*2)*size;
        const float bh = obstacle.size.z/(game.map.halfSize*2)*size;
        DrawRectangleRec({px(obstacle.center.x)-bw*0.5f, py(obstacle.center.z)-bh*0.5f,
                          bw, bh}, {61, 71, 78, 255});
    }
    for (const auto& point : game.match.Points()) {
        DrawCircle(static_cast<int>(px(point.position.x)), static_cast<int>(py(point.position.z)),
                   6.0f, OwnerColor(point.owner));
        DrawCircleLines(static_cast<int>(px(point.position.x)), static_cast<int>(py(point.position.z)),
                        6.6f, kWhite);
    }
    for (const auto& bot : game.sim.Bots()) {
        if (bot.health <= 0) continue;
        DrawCircle(static_cast<int>(px(bot.position.x)), static_cast<int>(py(bot.position.z)),
                   2.2f, TeamColor(bot.team));
    }
    const auto& p = game.sim.Player().position;
    DrawCircle(static_cast<int>(px(p.x)), static_cast<int>(py(p.z)), 4.6f, kGold);
    DrawRectangleLines(x, y, size, size, {229, 239, 241, 180});
    DrawText("TACTICAL MAP", x+4, y-21, 15, kWhite);
}

void DrawWorldLabels(const GameSession& game, const Camera3D& camera, int h) {
    for (const auto& flag : game.match.Points()) {
        const Vector2 location = GetWorldToScreen(
            {flag.position.x, 4.35f, flag.position.z}, camera);
        if (location.y < 50 || location.y > h-150 || location.x < 20 ||
            location.x > GetScreenWidth()-20) continue;
        const int size = 15;
        const int width = MeasureText(flag.name.c_str(), size);
        DrawRectangle(static_cast<int>(location.x-width*0.5f-8),
                      static_cast<int>(location.y-5), width+16, 22, {19, 31, 42, 190});
        DrawText(flag.name.c_str(), static_cast<int>(location.x-width*0.5f),
                 static_cast<int>(location.y-1), size, OwnerColor(flag.owner));
    }
}

void DrawHud(const GameSession& game, int w, int h, bool showHelp, bool hitmarker,
             bool ads, int nearbyVehicle) {
    const auto& player = game.sim.Player();
    const int cx = w/2, cy = h/2;
    const f::WeaponSpec& weapon = f::GetWeaponSpec(static_cast<f::WeaponId>(player.weaponIndex));
    DrawRectangleGradientV(0,0,w,78,{14,22,29,239},{14,22,29,135});
    DrawRectangle(20,17,3,33,kGold);
    DrawText("FIELDLITE",33,13,22,kWhite);
    DrawText(game.map.name.c_str(),35,43,14,kMuted);
    const bool battle = game.match.Mode() == f::MatchMode::Battle;
    const int blueScore = battle ? game.match.BlueTickets() : game.match.BlueFrags();
    const int redScore = battle ? game.match.RedTickets() : game.match.RedFrags();
    DrawText(TextFormat("%03d", blueScore), cx-152, 11, 37, kBlue);
    DrawText(battle ? "TICKETS" : "KILLS", cx-35, 24, 18, kMuted);
    DrawText(TextFormat("%03d", redScore), cx+88, 11, 37, kRed);
    int left = cx-static_cast<int>(game.match.Points().size())*18;
    for (const auto& point : game.match.Points()) {
        DrawPoly({float(left+18),63},4,9,0,OwnerColor(point.owner));
        if (point.contested) DrawPolyLinesEx({float(left+18),63},4,13,0,2.0f,kGold);
        left += 36;
    }
    if (game.config.timeLimit > 0) {
        if (!game.demoTimeline.CombatReady()) {
            const int remaining = static_cast<int>(std::ceil(game.demoTimeline.PracticeRemaining()));
            DrawText(TextFormat("PRACTICE %ds", remaining), w-285, 23, 19, kGold);
            Panel({cx-298.0f, 90, 596, 76});
            DrawText("PRACTICE: COMBAT STARTS SOON", cx-273, 104, 22, kWhite);
            SmallLabel("WASD move   /   Mouse look   /   E enter or exit a vehicle",
                       cx-273, 141, 17, kMuted);
        } else {
            const int remaining = static_cast<int>(std::ceil(std::max(0.0f,
                game.config.timeLimit-game.matchTime)));
            DrawText(TextFormat("DEMO  %d:%02d", remaining/60, remaining%60),
                     w-260, 23, 19, remaining <= 10 ? kGold : kWhite);
            if (game.matchTime < 6.0f) {
                Panel({cx-274.0f, 90, 548, 47});
                DrawText("BATTLE STARTED: HOLD MORE FLAGS", cx-248, 103, 20, kGold);
            }
        }
    }
    DrawFPS(w-100, 23);

    if (player.health > 0 && game.mounted < 0) {
        const Color color = hitmarker ? Color{250, 101, 83, 255} : kWhite;
        const int gap = ads ? 3 : 7, spread = ads ? 10 : 16;
        const Color shadow{0,0,0,170};
        DrawRectangle(cx-spread-1,cy-1,spread-gap+2,3,shadow);
        DrawRectangle(cx+gap-1,cy-1,spread-gap+2,3,shadow);
        DrawRectangle(cx-1,cy-spread-1,3,spread-gap+2,shadow);
        DrawRectangle(cx-1,cy+gap-1,3,spread-gap+2,shadow);
        if (ads) DrawCircle(cx,cy,1,color);
        DrawLine(cx-spread, cy, cx-gap, cy, color);
        DrawLine(cx+gap, cy, cx+spread, cy, color);
        DrawLine(cx, cy-spread, cx, cy-gap, color);
        DrawLine(cx, cy+gap, cx, cy+spread, color);
        if (hitmarker) {
            DrawLine(cx-13, cy-13, cx-5, cy-5, kRed);
            DrawLine(cx+13, cy-13, cx+5, cy-5, kRed);
            DrawLine(cx-13, cy+13, cx-5, cy+5, kRed);
            DrawLine(cx+13, cy+13, cx+5, cy+5, kRed);
        }
    }

    const int mapSize=std::min(172,std::max(115,h/5));
    DrawMinimap(game,22,h-122-mapSize-12,mapSize);
    const Color healthColor=player.health>55 ? Color{113,217,161,255}
                         : player.health>25 ? kGold : kRed;
    DrawRectangle(14,h-114,245,101,{14,24,34,225});
    DrawRectangle(14,h-114,3,101,healthColor);
    SmallLabel("VITALS  /  SOLDIER",28,h-105,15,kMuted);
    DrawText(TextFormat("%03d",static_cast<int>(player.health)),28,h-86,32,kWhite);
    HudBar({112.0f,h-77.0f,133.0f,9.0f},player.health,100,healthColor);
    SmallLabel(TextFormat("KILLS %d  /  DEATHS %d",game.sim.Score().playerKills,
                          game.sim.Score().playerDeaths),28,h-35,15,kMuted);

    DrawRectangle(w-289,h-114,275,101,{14,24,34,225});
    DrawRectangle(w-17,h-114,3,101,player.ammo<=5?kGold:kWhite);
    SmallLabel(player.reloadTime>0 ? "RELOADING" : weapon.name,w-274,h-105,16,kMuted);
    DrawText(TextFormat("%02d",player.ammo),w-271,h-79,39,player.ammo<=5?kGold:kWhite);
    DrawText(TextFormat("/ %03d",player.reserve),w-196,h-67,22,kMuted);
    if (player.reloadTime > 0) {
        const float fraction=1.0f-std::clamp(player.reloadTime/weapon.reloadSeconds,0.0f,1.0f);
        HudBar({float(w-271),h-30.0f,238,5},fraction,1.0f,kGold);
    } else SmallLabel("R RELOAD   /   1-7 SELECT",w-271,h-35,14,kMuted);

    if (nearbyVehicle >= 0 && game.mounted < 0) {
        DrawRectangle(cx-195, h-177, 390, 37, {18, 32, 42, 225});
        DrawText(TextFormat("E  ENTER %s", f::GetVehicleSpec(game.vehicles[nearbyVehicle].type).name),
                 cx-174, h-170, 20, kWhite);
    }
    if (game.mounted >= 0) {
        const auto& v = game.vehicles[static_cast<size_t>(game.mounted)];
        DrawRectangle(cx-222, h-155, 444, 38, {18, 32, 42, 225});
        DrawText(TextFormat("%s  |  %d HP  |  E EXIT", f::GetVehicleSpec(v.type).name,
                            static_cast<int>(v.health)), cx-199, h-149, 20, kWhite);
    }
    if (game.squadMessageTimer > 0.0f) {
        DrawRectangle(cx-193, 99, 386, 34, {14, 26, 37, 220});
        DrawText(TextFormat("SQUAD ORDER SENT TO %d ALLIES", game.lastSquadCount),
                 cx-180, 105, 17, kGold);
    }
    if (showHelp) {
        DrawRectangle(16, 89, 437, 148, {16, 31, 44, 195});
        SmallLabel("WASD MOVE     SHIFT SPRINT     CTRL CROUCH", 29, 101, 16, kWhite);
        SmallLabel("SPACE JUMP     LMB FIRE     RMB AIM", 29, 128, 16, kWhite);
        SmallLabel("E VEHICLE     MOUSE / 1-7 WEAPONS", 29, 155, 16, kWhite);
        SmallLabel("Q SQUAD ORDER     H RELEASE SQUAD", 29, 182, 16, kWhite);
        SmallLabel("ESC PAUSE     TAB SCORES     F1 HELP", 29, 209, 16, kWhite);
    }
    if (player.health <= 0) {
        DrawRectangle(0, 0, w, h, {13, 18, 23, 122});
        const char* title = "SOLDIER DOWN";
        DrawText(title, cx-MeasureText(title, 51)/2, cy-63, 51, kWhite);
        DrawText(TextFormat("Deploying in %.1fs", std::max(0.0f, player.respawnTime)),
                 cx-112, cy+9, 22, kGold);
        DrawText("Press L to change loadout after respawn", cx-214, cy+47, 18, kMuted);
    }
}

void DrawScoreboard(const GameSession& game, int w, int h) {
    const int cw = std::min(650, w-80), cx = w/2-cw/2;
    Panel({static_cast<float>(cx), 93.0f, static_cast<float>(cw), 344.0f});
    DrawText("MATCH STATUS", cx+28, 116, 31, kWhite);
    DrawText(game.match.Mode() == f::MatchMode::Battle ? "BATTLE" : "SKIRMISH",
             cx+cw-180, 124, 23, kGold);
    int blueBots = 1, redBots = 0;
    for (const auto& bot : game.sim.Bots()) {
        if (bot.health <= 0) continue;
        if (bot.team == f::Team::Blue) ++blueBots; else ++redBots;
    }
    DrawText(TextFormat("BLUE  %d alive", blueBots), cx+35, 173, 25, kBlue);
    DrawText(TextFormat("RED  %d alive", redBots), cx+cw-245, 173, 25, kRed);
    DrawText(TextFormat("KILLS %d   DEATHS %d", game.sim.Score().playerKills,
                        game.sim.Score().playerDeaths), cx+35, 218, 21, kWhite);
    SmallLabel("CONTROL POINTS", cx+35, 255, 18, kMuted);
    int y = 284;
    for (const auto& point : game.match.Points()) {
        DrawCircle(cx+43, y+8, 6, OwnerColor(point.owner));
        DrawText(point.name.c_str(), cx+60, y, 17, kWhite);
        DrawText(point.contested ? "CONTESTED" : point.owner == 0 ? "BLUE" : point.owner == 1 ? "RED" : "NEUTRAL",
                 cx+cw-154, y, 16, point.contested ? kGold : OwnerColor(point.owner));
        y += 28;
    }
    (void)h;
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

void DrawMenuHeader(const char* title, const char* subtitle, int x, int y) {
    DrawText(title, x, y, 47, kWhite);
    SmallLabel(subtitle, x+3, y+62, 20, kMuted);
    DrawRectangle(x, y+99, 122, 4, kGold);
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
    InitWindow(1600, 900, "FieldLite - Combined Arms / C++");
    if (!IsWindowReady()) {
        const char* error = "FieldLite cannot create an OpenGL window. Update the graphics driver.";
        std::fprintf(stderr, "%s\n", error);
        ShowStartupError(error);
        return EXIT_FAILURE;
    }
    gImportedAssets.Load();
    f::VisualPipeline visual;
    visual.Init();
    gAtmosphere.Load();
    gSun.Init();
    gSun.SetSunDirection({-.57f,.51f,.64f});
    f::WorldVfx vfx;
    float dustTick=0;
    SetWindowMinSize(1280, 720);
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);

    Screen screen = Screen::Title;
    Screen settingsReturn = Screen::Title;
    bool cursorDisabled = false;
    bool running = true;
    bool showHelp = false;
    int mapIndex = 0;
    int botsPerTeam = 12;
    int weaponIndex = 0;
    int spawnFlag = 0;
    int mouseSensitivity = 6;
    int fieldOfView = 76;
    auto graphics=f::LoadGraphicsPreferences();
    auto& sceneDetail=graphics.detail;
    f::MatchMode gameMode = f::MatchMode::Battle;
    std::unique_ptr<GameSession> session;
    std::vector<TroopMotion> troopMotion;
    double troopClock = 0.0;
    f::FireInputGate primaryFire;
    float yaw = 0.0f, pitch = 0.0f;
    int ignoreMouseFrames = 0;
    float jumpHeight = 0.0f, verticalSpeed = 0.0f;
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
        sunRefresh={};
        dustTick=0;
        yaw = pitch = jumpHeight = verticalSpeed = tracerTime = hitmarkerTime = 0.0f;

        camera.fovy = static_cast<float>(fieldOfView);
    };

    auto enterPlaying = [&] {
        primaryFire.BeginPlay();
        screen = Screen::Playing;
    };

    while (running && !WindowShouldClose()) {
        const int w = GetScreenWidth(), h = GetScreenHeight();
        const int cx = w/2;
        const float dt = std::clamp(GetFrameTime(), 0.0f, 0.05f);
        const bool playing = screen == Screen::Playing;
        const int preset=f::PresetIndex(sceneDetail);
        vfx.SetPreset(preset);
        if (playing) vfx.Update(dt);
        if (playing != cursorDisabled) {
            if (playing) {
                DisableCursor();
                yaw = 0.0f;
                pitch = 0.0f;
                ignoreMouseFrames = 3;
            } else EnableCursor();
            cursorDisabled = playing;
        }

        if (screen == Screen::Playing && session) {
            const bool primaryDown = primaryFire.Sample(IsMouseButtonDown(MOUSE_BUTTON_LEFT));
            auto& game = *session;
            if (IsKeyPressed(KEY_ESCAPE)) screen = Screen::Paused;
            if (IsKeyPressed(KEY_F1)) showHelp = !showHelp;
            if (IsKeyPressed(KEY_L) && game.sim.Player().health <= 0) {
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
                const float sensitivity = mouseSensitivity*0.00038f;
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
                    f::Vec3 motion{};
                    const f::Vec3 forward = f::HorizontalForward(yaw);
                    const f::Vec3 right = f::HorizontalRight(yaw);
                    if (IsKeyDown(KEY_W)) motion = f::Add(motion, forward);
                    if (IsKeyDown(KEY_S)) motion = f::Subtract(motion, forward);
                    if (IsKeyDown(KEY_D)) motion = f::Add(motion, right);
                    if (IsKeyDown(KEY_A)) motion = f::Subtract(motion, right);
                    const bool crouch = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_C);
                    const float speed = crouch ? 3.15f : IsKeyDown(KEY_LEFT_SHIFT) ? 9.2f : 6.1f;
                    game.sim.MovePlayer(f::Scale(f::Normalize(motion), dt*speed));
                    if (jumpHeight <= 0.0f && !crouch && IsKeyPressed(KEY_SPACE)) verticalSpeed = 6.7f;
                    jumpHeight = std::max(0.0f, jumpHeight+verticalSpeed*dt);
                    verticalSpeed -= 18.0f*dt;
                    if (jumpHeight <= 0.0f) verticalSpeed = 0.0f;
                    game.sim.SetPlayerElevation(jumpHeight-(crouch ? 0.52f : 0.0f));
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
                        if (next < 0) next = 6;
                        if (next > 6) next = 0;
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
                    const bool trigger = primaryDown &&
                        (weapon.automatic || IsMouseButtonPressed(MOUSE_BUTTON_LEFT));
                    if (trigger && game.demoTimeline.CombatReady()) {
                        const f::Vec3 direction{
                            std::sin(yaw)*std::cos(pitch), std::sin(pitch),
                            std::cos(yaw)*std::cos(pitch)
                        };
                        const f::Vec3 origin = game.sim.Player().position;
                        const f::ShotResult shot = game.sim.FirePlayer(origin, direction);
                        if (shot.fired) {
                            if (weapon.projectileSpeed <= 0.0f)
                                game.DamageVehicleRay(origin, direction,
                                                      weapon.damage, f::Team::Blue);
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
                if (game.match.Winner() >= 0) screen = Screen::Results;
            }
        } else if (screen == Screen::Paused && IsKeyPressed(KEY_ESCAPE)) {
            enterPlaying();
        } else if (screen == Screen::Loadout && IsKeyPressed(KEY_ESCAPE)) {
            screen = session && session->hasDeployed ? Screen::Paused : Screen::Setup;
        }

        if (session) {
            const auto& game = *session;
            const auto& player = game.sim.Player();
            camera.fovy += ((screen == Screen::Playing && game.mounted < 0 &&
                             IsMouseButtonDown(MOUSE_BUTTON_RIGHT) ? 49.0f :
                             static_cast<float>(fieldOfView))-camera.fovy)*std::min(1.0f, dt*11.0f);
            if (game.mounted >= 0) {
                const auto& vehicle = game.vehicles[static_cast<size_t>(game.mounted)];
                const f::Vec3 forward = f::HorizontalForward(vehicle.yaw);
                const f::Vec3 base = f::Add(vehicle.position, {0, 1.0f, 0});
                camera.position = V(f::Subtract(f::Add(base, {0, 5.0f, 0}), f::Scale(forward, 9.5f)));
                camera.target = V(f::Add(base, f::Scale(forward, 4.0f)));
            } else {
                camera.position = V(player.position);
                const f::Vec3 look{std::sin(yaw)*std::cos(pitch), std::sin(pitch),
                                   std::cos(yaw)*std::cos(pitch)};
                camera.target = V(f::Add(player.position, look));
            }
        }

        const bool drawWorld=session && (screen==Screen::Playing || screen==Screen::Paused ||
                                          screen==Screen::Results || screen==Screen::Loadout);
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
            EndMode3D();
            if (buffered) {
                visual.End(preset);
                BeginDrawing();
                visual.Composite(preset);
            }
            if (screen==Screen::Playing) {
                BeginMode3D(camera);
                DrawFirstPersonWeapon(game,camera,yaw,pitch,
                                      IsMouseButtonDown(MOUSE_BUTTON_RIGHT),tracerTime>0);
                EndMode3D();
            }
            if (screen == Screen::Playing) {
                DrawWorldLabels(game, camera, h);
                DrawHud(game, w, h, showHelp, hitmarkerTime > 0,
                        IsMouseButtonDown(MOUSE_BUTTON_RIGHT), NearestEnterableVehicle(game));
                if (IsKeyDown(KEY_TAB)) DrawScoreboard(game, w, h);
            } else {
                DrawRectangle(0, 0, w, h, {13, 22, 33, 170});
            }
        } else {
            DrawBackdrop(w, h);
        }

        const int pageX = std::max(40, cx-580);
        if (screen == Screen::Title) {
            DrawText("FIELDLITE", pageX, h/2-245, 76, kWhite);
            DrawText("COMBINED ARMS  //  C++ EDITION", pageX+5, h/2-161, 24, kGold);
            SmallLabel("Original low-poly single-player battlefield", pageX+5,
                       h/2-119, 23, kMuted);
            if (UiButton({static_cast<float>(pageX+5), h/2-47.0f, 352, 72},
                         "START BATTLE", true, 28)) screen = Screen::Setup;
            if (UiButton({static_cast<float>(pageX+382), h/2-47.0f, 352, 72},
                         "QUICK DEMO", false, 28)) {
                RoundConfig demo;
                demo.mapIndex = 0;
                demo.botCount = 8;
                demo.rules.startingTickets = 48;
                demo.timeLimit = 45.0f;
                newSession(demo);
                session->Deploy(-1, 0);
                enterPlaying();
            }
            SmallLabel("8s practice  /  45s battle", pageX+389, h/2+39, 19);
            if (UiButton({static_cast<float>(pageX+5), h/2+41.0f, 352, 65},
                         "SETTINGS", false, 25)) {
                settingsReturn = Screen::Title; screen = Screen::Settings;
            }
            if (UiButton({static_cast<float>(pageX+5), h/2+122.0f, 352, 65},
                         "EXIT", false, 25)) running = false;
            SmallLabel("Tactical AI  /  Capture points  /  Vehicles  /  Seven weapons",
                       pageX+5, h-75, 17, {193, 213, 223, 255});
        }
        if (screen == Screen::Setup) {
            DrawMenuHeader("MATCH CONFIGURATION", "Build your own offline battlefield", pageX,
                           std::max(45, h/2-341));
            const int x = pageX+10, y = std::max(160, h/2-211);
            Panel({static_cast<float>(x), static_cast<float>(y), 710, 438});
            SmallLabel("MAP", x+23, y+23, 22, kWhite);
            const auto mapNames = f::MapNames();
            for (int i = 0; i < static_cast<int>(mapNames.size()); ++i) {
                if (UiButton({static_cast<float>(x+25+i*218), y+62.0f, 207, 67},
                             mapNames[static_cast<size_t>(i)].c_str(), mapIndex == i, 19))
                    mapIndex = i;
            }
            SmallLabel("GAME MODE", x+23, y+148, 22, kWhite);
            if (UiButton({static_cast<float>(x+25), y+186.0f, 315, 63},
                         "BATTLE / TICKETS", gameMode == f::MatchMode::Battle, 21))
                gameMode = f::MatchMode::Battle;
            if (UiButton({static_cast<float>(x+359), y+186.0f, 315, 63},
                         "SKIRMISH / KILLS", gameMode == f::MatchMode::Skirmish, 21))
                gameMode = f::MatchMode::Skirmish;
            SmallLabel("SOLDIERS PER TEAM", x+23, y+269, 20, kWhite);
            DrawText(TextFormat("%d", botsPerTeam), x+335, y+307, 33, kGold);
            if (UiButton({static_cast<float>(x+25), y+304.0f, 70, 54}, "-", false, 32))
                botsPerTeam = std::max(4, botsPerTeam-4);
            if (UiButton({static_cast<float>(x+589), y+304.0f, 85, 54}, "+", false, 32))
                botsPerTeam = std::min(40, botsPerTeam+4);
            constexpr std::array<const char*, 3> mapNotes{
                "Town blocks and terraces around Memorial Court.",
                "Long piers link the approaches to Signal Island.",
                "Freight cars divide the Switchyard and two platforms."
            };
            SmallLabel(mapNotes[static_cast<size_t>(mapIndex)], x+23, y+378, 18, kWhite);
            SmallLabel("5 control points on every map", x+23, y+404, 15, kMuted);
            if (UiButton({static_cast<float>(x), y+462.0f, 346, 65}, "BACK", false, 24))
                screen = Screen::Title;
            if (UiButton({static_cast<float>(x+369), y+462.0f, 341, 65},
                         "CHOOSE LOADOUT", true, 24)) {
                RoundConfig setup;
                setup.mapIndex = mapIndex;
                setup.botCount = botsPerTeam;
                setup.rules.mode = gameMode;
                newSession(setup);
                spawnFlag = 0;
                screen = Screen::Loadout;
            }
        }
        if (screen == Screen::Loadout && session) {
            DrawMenuHeader("DEPLOYMENT", "Choose a weapon and a friendly spawn point",
                           pageX, 55);
            Panel({static_cast<float>(pageX), 175.0f, 650, static_cast<float>(h-260)});
            Panel({static_cast<float>(pageX+671), 175.0f, 482, static_cast<float>(h-260)});
            SmallLabel("WEAPONS", pageX+24, 197, 22, kWhite);
            const int weaponStride = std::clamp((h-365)/7, 47, 64);
            for (int i = 0; i < f::WeaponCount(); ++i) {
                const f::WeaponSpec& weapon = f::GetWeaponSpec(static_cast<f::WeaponId>(i));
                const float y = 237.0f + i*weaponStride;
                if (y+weaponStride-4 > h-119) break;
                if (UiButton({static_cast<float>(pageX+22), y, 604,
                              static_cast<float>(weaponStride-6)},
                             TextFormat("%d   %s     [%d rounds]", i+1, weapon.name,
                                        weapon.magazine), weaponIndex == i, 21)) weaponIndex = i;
            }
            SmallLabel("FRIENDLY POSITIONS", pageX+698, 197, 21, kWhite);
            int n = 0;
            for (const auto& point : session->match.Points()) {
                if (point.owner != 0) { ++n; continue; }
                const int buttonY = 242+n*62;
                if (UiButton({static_cast<float>(pageX+693), static_cast<float>(buttonY),
                              436, 53}, point.name.c_str(), spawnFlag == n, 19)) spawnFlag = n;
                ++n;
            }
            SmallLabel("Only captured blue flags can be used.", pageX+697, h-223, 18);
            if (UiButton({static_cast<float>(pageX), static_cast<float>(h-72), 330, 58},
                         "BACK", false, 23)) screen = session->hasDeployed
                             ? Screen::Paused : Screen::Setup;
            if (UiButton({static_cast<float>(pageX+769), static_cast<float>(h-72),
                          385, 58}, "DEPLOY NOW", true, 25)) {
                session->Deploy(spawnFlag, weaponIndex);
                enterPlaying();
            }
        }
        if (screen == Screen::Paused && session) {
            DrawText("PAUSED", cx-140, h/2-254, 59, kWhite);
            if (UiButton({cx-209.0f, h/2-142.0f, 418, 67}, "RESUME", true, 27))
                enterPlaying();
            if (UiButton({cx-209.0f, h/2-62.0f, 418, 63}, "CHANGE LOADOUT", false, 23))
                screen = Screen::Loadout;
            if (UiButton({cx-209.0f, h/2+13.0f, 418, 63}, "SETTINGS", false, 23)) {
                settingsReturn = Screen::Paused;
                screen = Screen::Settings;
            }
            if (UiButton({cx-209.0f, h/2+88.0f, 418, 63}, "MAIN MENU", false, 23)) {
                session.reset();
                screen = Screen::Title;
            }
        }
        if (screen == Screen::Settings) {
            DrawMenuHeader("SETTINGS", "Mouse, field of view and graphics detail", pageX, h/2-275);
            Panel({static_cast<float>(pageX),h/2-143.0f,660,465});
            SmallLabel("FIELD OF VIEW", pageX+35, h/2-110, 23, kWhite);
            DrawText(TextFormat("%d", fieldOfView), pageX+297, h/2-58, 30, kGold);
            if (UiButton({static_cast<float>(pageX+33), h/2-61.0f, 70, 57}, "-", false, 28))
                fieldOfView = std::max(60, fieldOfView-2);
            if (UiButton({static_cast<float>(pageX+542), h/2-61.0f, 80, 57}, "+", false, 28))
                fieldOfView = std::min(100, fieldOfView+2);
            SmallLabel("MOUSE SENSITIVITY", pageX+35, h/2+23, 23, kWhite);
            DrawText(TextFormat("%d / 10", mouseSensitivity), pageX+285, h/2+80, 28, kGold);
            if (UiButton({static_cast<float>(pageX+33), h/2+77.0f, 70, 57}, "-", false, 28))
                mouseSensitivity = std::max(1, mouseSensitivity-1);
            if (UiButton({static_cast<float>(pageX+542), h/2+77.0f, 80, 57}, "+", false, 28))
                mouseSensitivity = std::min(10, mouseSensitivity+1);
            static constexpr std::array<const char*,4> names{"LOW","MEDIUM","HIGH","ULTRA"};
            static constexpr std::array<const char*,4> descriptions{
                "Direct render, short detail range, fewer particles",
                "Edge smoothing and color grading",
                "Sun/Water optional, SSAO, bloom and haze",
                "Sun/Water optional, HDR and extended detail"};
            const int active=f::PresetIndex(sceneDetail);
            SmallLabel(TextFormat("GRAPHICS  /  %s",names[active]),pageX+35,h/2+154,20,kWhite);
            for (int i=0; i<4; ++i) {
                if (UiButton({float(pageX+34+i*149),h/2+192.0f,141,50},names[i],active==i,20)) {
                    sceneDetail=f::PresetFromIndex(i);
                    f::SaveGraphicsPreferences(graphics);
                }
            }
            SmallLabel(descriptions[f::PresetIndex(sceneDetail)],pageX+35,h/2+249,15,kMuted);
            if (UiButton({float(pageX+34),h/2+274.0f,284,38},
                         graphics.sunShadows?"SUN SHADOWS: ON":"SUN SHADOWS: OFF",graphics.sunShadows,16)) {
                graphics.sunShadows=!graphics.sunShadows;
                f::SaveGraphicsPreferences(graphics);
            }
            if (UiButton({float(pageX+329),h/2+274.0f,291,38},
                         graphics.waterReflections?"WATER REFLECTIONS: ON":"WATER REFLECTIONS: OFF",graphics.waterReflections,15)) {
                graphics.waterReflections=!graphics.waterReflections;
                f::SaveGraphicsPreferences(graphics);
            }
            if (UiButton({float(pageX),h/2+331.0f,660,46},"BACK",true,24))
                screen = settingsReturn;
        }
        if (screen == Screen::Results && session) {
            const auto outcome = session->match.Outcome();
            const auto& score = session->sim.Score();
            const bool blue = outcome.winner == 0;
            const bool draw = outcome.winner == 2;
            const bool battle = session->match.Mode() == f::MatchMode::Battle;
            const char* heading = draw ? "DRAW" : (blue ? "BLUE VICTORY" : "RED VICTORY");
            const char* reason = "";
            switch (outcome.reason) {
                case f::MatchEndReason::ScoreLimit: reason = "The winning team reached the score limit."; break;
                case f::MatchEndReason::ControlDrain: reason = "Control-point advantage drained the last enemy ticket."; break;
                case f::MatchEndReason::CasualtyDrain: reason = "A casualty cost the losing team its last ticket."; break;
                case f::MatchEndReason::TimeLimit:
                    reason = draw ? "Time expired with the teams tied." : "Time expired; the team ahead won.";
                    break;
                case f::MatchEndReason::None: break;
            }
            const auto centered = [&](const char* label, int y, int size, Color tint) {
                DrawText(label, cx-MeasureText(label, size)/2, y, size, tint);
            };
            const int mid = h/2;
            const int seconds = static_cast<int>(session->matchTime);
            Panel({cx-365.0f, mid-242.0f, 730, 476});
            centered(heading, mid-225, 58, draw ? kGold : (blue ? kBlue : kRed));
            centered(TextFormat("%s   /   %s   /   %d:%02d", session->map.name.c_str(),
                                battle ? "BATTLE" : "SKIRMISH", seconds/60, seconds%60),
                     mid-151, 22, kWhite);
            centered(reason, mid-114, 20, kMuted);
            for (int team = 0; team < 2; ++team) {
                const int x = cx-315+team*320;
                const Color color = team == 0 ? kBlue : kRed;
                const int frags = team == 0 ? outcome.blueFrags : outcome.redFrags;
                const int tickets = team == 0 ? outcome.blueTickets : outcome.redTickets;
                const int points = team == 0 ? outcome.bluePoints : outcome.redPoints;
                Panel({static_cast<float>(x), mid-71.0f, 310, 113});
                DrawRectangle(x+13, mid-57, 4, 83, color);
                SmallLabel(team == 0 ? "BLUE TEAM" : "RED TEAM", x+28, mid-56, 20, color);
                SmallLabel(battle ? TextFormat("TICKETS %d  /  FLAGS %d", tickets, points)
                                  : TextFormat("%d / %d SCORE", frags, session->match.ScoreLimit()),
                           x+28, mid-19, 17, kWhite);
                if (battle) SmallLabel(TextFormat("KILLS %d", frags), x+28, mid+11, 16, kMuted);
            }
            centered(TextFormat("YOU   /   KILLS %d   /   DEATHS %d",
                                score.playerKills, score.playerDeaths), mid+65, 24, kWhite);
            if (UiButton({cx-315.0f, mid+124.0f, 310, 62}, "REMATCH", true, 28)) {
                const RoundConfig setup = session->config;
                const int flag = session->initialFlag;
                const int weapon = session->initialWeapon;
                newSession(setup);
                session->Deploy(flag, weapon);
                enterPlaying();
            } else if (UiButton({cx+5.0f, mid+124.0f, 310, 62}, "NEW BATTLE", false, 23)) {
                session.reset();
                screen = Screen::Setup;
            } else if (IsKeyPressed(KEY_ESCAPE)) {
                session.reset();
                screen = Screen::Title;
            }
            centered("ESC  MAIN MENU", mid+201, 16, kMuted);
        }
        EndDrawing();
    }
    if (cursorDisabled) EnableCursor();
    visual.Unload();
    gAtmosphere.Unload();
    gSun.Unload();
    gWater.Unload();
    gImportedAssets.Unload();
    CloseWindow();
    return EXIT_SUCCESS;
}
