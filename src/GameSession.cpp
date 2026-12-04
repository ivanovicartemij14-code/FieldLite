#include "GameSession.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace fieldlite {
namespace f=fieldlite;
namespace {constexpr float PI=3.14159265358979323846f;}
bool PointBlocked(f::Vec3 position, const std::vector<f::Obstacle>& obstacles,
                  float radius) {
    for (const auto& box : obstacles) {
        const float dx = std::fabs(position.x-box.center.x);
        const float dz = std::fabs(position.z-box.center.z);
        if (dx < box.size.x*0.5f+radius && dz < box.size.z*0.5f+radius) return true;
    }
    return false;
}

f::Scenario CreateScenario(const f::MapPreset& map,const RoundConfig& setup,std::shared_ptr<const TerrainField> floor) {
    if(setup.training)return TrainingRange::MakeScenario();
    const int botsPerTeam=setup.botCount;
    f::Scenario scenario;
    scenario.diverseBots=true;
    scenario.mapHalfSize = map.halfSize;
    scenario.obstacles = map.obstacles;
    for(auto& o:scenario.obstacles)
        if(o.size.y<=2.6f&&std::max(o.size.x,o.size.z)<8.f)o.structure=65.f;
    if(!floor->Flat())scenario.floor=[floor](float x,float z){return floor->At(x,z);};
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
            bot.position.y=floor->At(bot.position.x,bot.position.z);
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

std::vector<f::VehicleState> CreateVehicles(const f::MapPreset& map,const RoundConfig& setup) {
    if(setup.training||setup.rules.mode==MatchMode::Skirmish)return {};
    if(setup.botCount<=0)return {};
    std::vector<f::VehicleState> result;
    for (int team = 0; team < 2; ++team) {
        for (int type = 0; type < 6; ++type) {
            f::VehicleState vehicle;
            vehicle.type = static_cast<f::VehicleType>(type);
            if(vehicle.type==VehicleType::Boat&&!map.hasWater)continue;
            vehicle.team = team == 0 ? f::Team::Blue : f::Team::Red;
            const f::VehicleSpec& spec = f::GetVehicleSpec(vehicle.type);
            vehicle.health = spec.maxHealth;
            const f::Vec3 spawn = team == 0 ? map.blueSpawn : map.redSpawn;
            vehicle.position = f::Add(spawn, {(type-2.5f)*3.7f, 0, team == 0 ? -5.0f : 5.0f});
            vehicle.position.x = std::clamp(vehicle.position.x, -map.halfSize+3.0f, map.halfSize-3.0f);
            vehicle.position.z = std::clamp(vehicle.position.z, -map.halfSize+3.0f, map.halfSize-3.0f);
            vehicle.yaw = team == 0 ? 0.0f : PI;
            for(float n:{0.f,3.f,-3.f,6.f,-6.f}) {
                const f::Vec3 p{vehicle.position.x,0,std::clamp(vehicle.position.z+n,-map.halfSize+3,map.halfSize-3)};
                bool clear=!PointBlocked(p,map.obstacles,1.9f);
                for(const auto& other:result)if(std::hypot(other.position.x-p.x,other.position.z-p.z)<3.6f)clear=false;
                if(clear){vehicle.position=p;break;}
            }
            vehicle.position.y=MapGroundHeight(map,vehicle.position.x,vehicle.position.z);
            if(vehicle.type==VehicleType::Boat) {
                vehicle.position={float(team==0?-1:1)*(map.halfSize-2.3f),-.29f,spawn.z+(team==0?7.f:-7.f)};
            }
            result.push_back(vehicle);
        }
    }
    return result;
}

f::MapPreset MapForRound(const RoundConfig& setup) {
    if(setup.training){
        f::MapPreset map;
        map.name="Vanguard Test Range";
        map.halfSize=TrainingRange::MapHalfSize;
        const auto spawn=TrainingRange::Spawn();
        map.blueSpawn={spawn.x,0,spawn.z};
        map.obstacles=TrainingRange::MakeScenario().obstacles;
        return map;
    }
    auto map=f::MakeMapPreset(setup.mapIndex);
    if(setup.timeLimit>0.f && !map.hasWater && !map.railYard) {
        const auto spawn=map.blueSpawn;
        map.obstacles.push_back({{spawn.x+5.f,MapGroundHeight(map,spawn.x+5.f,spawn.z+3.f)+.48f,spawn.z+3.f},{2.5f,.96f,.86f}});
    }
    return map;
}

GameSession::GameSession(RoundConfig setup)
    : config(setup), demoTimeline(setup.timeLimit > 0),
      map(MapForRound(setup)),
      ground(std::make_shared<TerrainField>(map)),
      sim(CreateScenario(map,setup,ground)), match(setup.rules.mode==MatchMode::Skirmish?std::vector<CapturePointState>{}:CreateFlags(map),setup.rules),
      vehicles(CreateVehicles(map,setup)) {
    sim.SetRespawnPoint(f::Add(map.blueSpawn, {0, 1.65f, 0}));
    vehicleHeadings.resize(vehicles.size());
    headingRefresh.resize(vehicles.size());
    for (size_t i = 0; i < headingRefresh.size(); ++i)
        headingRefresh[i] = static_cast<float>(i%5)*0.1f;
}

void GameSession::Deploy(int flagIndex, int weaponIndex) {
    if (!hasDeployed) {
        hasDeployed = true;
        initialFlag = flagIndex;
        initialWeapon = weaponIndex;
    }
    if(config.training) {
        sim.SetRespawnPoint(TrainingRange::Spawn());sim.SetPlayerPosition(TrainingRange::Spawn());
        sim.SelectWeapon(weaponIndex);return;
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
            PointBlocked(candidate, sim.Obstacles(), 0.8f)) continue;
        bool occupied=false;
        for(const auto& v:vehicles) if(v.altitude<2.f&&v.health>0&&
           std::hypot(candidate.x-v.position.x,candidate.z-v.position.z)<3.8f) occupied=true;
        if(occupied) continue;
        spawn = candidate;
        break;
    }
    spawn.y=WorldFloor(spawn.x,spawn.z);
    sim.SetRespawnPoint(f::Add(spawn, {0, 1.65f, 0}));
    sim.SetPlayerPosition(f::Add(spawn, {0, 1.65f, 0}));
    sim.SelectWeapon(weaponIndex);
}

f::Vec3 GameSession::ClosestObjective(f::Team team) const {
    if(const int p=match.ActiveHardpoint();p>=0)return match.Points()[p].position;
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

std::vector<f::Vec3> GameSession::Fronts(f::Team team) const {
    if(const int p=match.ActiveHardpoint();p>=0)return {match.Points()[p].position};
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

void GameSession::RefreshVehicleTargets(){
    sim.ClearVehicleTargets();
    for(size_t i=0;i<vehicles.size();++i){
        const auto& v=vehicles[i];
        if(v.health<=0)continue;
        const float sphere=v.type==VehicleType::Plane?2.45f:v.type==VehicleType::Tank?1.95f:
                           v.type==VehicleType::Helicopter?1.8f:1.55f;
        sim.SetVehicleTarget(i,{Add(v.position,{0,1.15f,0}),sphere,v.team,true});
    }
}
void GameSession::UpdateVehicleDamage(){
    for(size_t i=0;i<vehicles.size();++i)
        vehicles[i].health=std::max(0.f,vehicles[i].health-sim.TakeVehicleDamage(i));
}

void GameSession::Drive(size_t index,VehicleInput input,float dt) {
    auto& vehicle=vehicles[index];
    const auto previous=vehicle;
    const bool afloat=GetVehicleSpec(vehicle.type).waterborne;
    StepVehicle(vehicle,input,dt,afloat?-.29f:WorldFloor(vehicle.position.x,vehicle.position.z));
    const auto floor=WorldFloor(vehicle.position.x,vehicle.position.z);
    vehicle.position.y=afloat?-.29f:floor+vehicle.altitude;
    const auto bounds=map.halfSize+(afloat?12.f:-2.3f);
    bool blocked=std::fabs(vehicle.position.x)>bounds||std::fabs(vehicle.position.z)>bounds;
    if(afloat&&floor>-.38f)blocked=true;
    if(!afloat&&map.hasWater&&vehicle.altitude<.28f&&floor<-.40f)blocked=true;
    if(vehicle.altitude<4.2f) {
        blocked|=PointBlocked(vehicle.position,sim.Obstacles(),vehicle.type==VehicleType::Jeep?1.15f:1.75f);
        for(size_t j=0;j<vehicles.size();++j)if(j!=index&&vehicles[j].health>0){
            const auto v=Subtract(vehicle.position,vehicles[j].position);
            const auto o=Subtract(previous.position,vehicles[j].position);
            const float distance=v.x*v.x+v.z*v.z;
            if(std::fabs(v.y)<2.7f&&distance<11.f&&distance<o.x*o.x+o.z*o.z)blocked=true;
        }
    }
    if(blocked){vehicle.position=previous.position;vehicle.altitude=previous.altitude;vehicle.speed*=.19f;}
}

void GameSession::Tick(float dt) {
    dt = demoTimeline.Advance(dt);
    if (dt <= 0.0f) return;
    matchTime += dt;
    if(config.training){sim.Tick(dt);return;}
    squadMessageTimer = std::max(0.0f, squadMessageTimer-dt);
    objectiveTimer -= dt;
    if (objectiveTimer <= 0.0f) {
        sim.SetTeamObjectives(f::Team::Blue,Fronts(f::Team::Blue));
        sim.SetTeamObjectives(f::Team::Red,Fronts(f::Team::Red));
        objectiveTimer = 1.0f;
    }
    UpdateVehicleDamage();RefreshVehicleTargets();
    sim.Tick(dt);
    // Projectiles are resolved by the simulation; apply their blast to
    // vehicle armor once per new explosion, including friendly fire.
    for(const auto& blast:sim.Explosions()) {
        if(blast.serial<=previousBlast)continue;
        previousBlast=blast.serial;
        for(auto& vehicle:vehicles) if(vehicle.health>0) {
            const float distance=Length(Subtract(vehicle.position,blast.position));
            if(distance<6.f)vehicle.health=std::max(0.f,vehicle.health-120.f*(1.f-distance/6.f));
        }
    }
    // Lightweight vehicle units. Blue vehicles remain accessible at their
    // base initially; red vehicles begin a flank after a short delay.
    // An unoccupied vehicle steers toward capture objectives, with a
    // grid path direction for the land vehicles.
    for (size_t vi = 0; vi < vehicles.size(); ++vi) {
        auto& vehicle = vehicles[vi];
        if (vehicle.occupied || vehicle.health <= 0.0f || GetVehicleSpec(vehicle.type).waterborne) continue;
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
                    f::NavigateTowards(vehicle.position, objective, sim.Obstacles(),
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
        Drive(vi,input,dt);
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
            UpdateVehicleDamage();RefreshVehicleTargets();
            vehicle.gunCooldown = vehicle.type == f::VehicleType::Tank ? 2.0f : 0.55f;
        }
    }
    const auto& score = sim.Score();
    while (lastBlueKills < score.blue) { match.RecordDeath(f::Team::Red); ++lastBlueKills; }
    while (lastRedKills < score.red) { match.RecordDeath(f::Team::Blue); ++lastRedKills; }
    const auto player=sim.Player().position;
    match.Tick(dt,player,sim.Player().health>0&&mounted<0&&player.y-WorldFloor(player.x,player.z)<3.8f,sim.Bots());
}

} // namespace fieldlite
