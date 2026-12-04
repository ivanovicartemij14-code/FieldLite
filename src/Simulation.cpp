#include "Simulation.hpp"
#include "Maps.hpp"
#include "Weapons.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace fieldlite {
namespace {

constexpr float kPlayerRadius = 0.44f;
constexpr float kBotRadius = 0.44f;
constexpr float kBotRespawnSeconds = 4.0f;

float Dot(Vec3 a, Vec3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }

float RaySphere(Vec3 origin, Vec3 direction, Vec3 center, float radius) {
    const Vec3 offset = Subtract(origin, center);
    const float b = Dot(offset, direction);
    const float c = Dot(offset, offset) - radius*radius;
    const float discriminant = b*b - c;
    if (discriminant < 0.0f) return std::numeric_limits<float>::infinity();
    const float t1 = -b - std::sqrt(discriminant);
    const float t2 = -b + std::sqrt(discriminant);
    if (t1 >= 0) return t1;
    return t2 >= 0 ? t2 : std::numeric_limits<float>::infinity();
}

float RayBox(Vec3 origin, Vec3 direction, const Obstacle& box) {
    const float infinity = std::numeric_limits<float>::infinity();
    const Vec3 min = Subtract(box.center, Scale(box.size, 0.5f));
    const Vec3 max = Add(box.center, Scale(box.size, 0.5f));
    const float o[] = {origin.x, origin.y, origin.z};
    const float d[] = {direction.x, direction.y, direction.z};
    const float lo[] = {min.x, min.y, min.z};
    const float hi[] = {max.x, max.y, max.z};
    float nearT = 0.0f;
    float farT = infinity;
    for (int axis = 0; axis < 3; ++axis) {
        if (std::fabs(d[axis]) < 0.00001f) {
            if (o[axis] < lo[axis] || o[axis] > hi[axis]) return infinity;
            continue;
        }
        float t1 = (lo[axis] - o[axis]) / d[axis];
        float t2 = (hi[axis] - o[axis]) / d[axis];
        if (t1 > t2) std::swap(t1, t2);
        nearT = std::max(nearT, t1);
        farT = std::min(farT, t2);
        if (nearT > farT) return infinity;
    }
    return nearT;
}

Vec3 BotChest(const BotState& bot) { return Add(bot.position, {0.0f, 1.05f, 0.0f}); }

float RayBot(Vec3 origin, Vec3 direction, const BotState& bot) {
    const float x = bot.position.x;
    const float z = bot.position.z;
    const float ground=bot.position.y;
    float hit = RaySphere(origin, direction, {x, ground+1.92f, z}, 0.37f);
    const Obstacle hitboxes[] = {
        {{x, ground+1.1f, z}, {0.75f, 1.1f, 0.47f}},
        {{x-0.23f, ground+0.35f, z}, {0.26f, 0.73f, 0.34f}},
        {{x+0.23f, ground+0.35f, z}, {0.26f, 0.73f, 0.34f}},
        {{x-0.5f, ground+1.07f, z}, {0.28f, 0.75f, 0.35f}},
        {{x+0.5f, ground+1.07f, z}, {0.28f, 0.75f, 0.35f}},
        {{x, ground+2.22f, z}, {0.77f, 0.16f, 0.6f}}
    };
    for (const auto& part : hitboxes) hit = std::min(hit, RayBox(origin, direction, part));
    return hit;
}

int TeamIndex(Team team) { return team == Team::Blue ? 0 : 1; }

} // namespace

Vec3 Add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 Subtract(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 Scale(Vec3 a, float f) { return {a.x*f, a.y*f, a.z*f}; }
float Length(Vec3 v) { return std::sqrt(Dot(v, v)); }
Vec3 Normalize(Vec3 v) {
    const float len = Length(v);
    return len < 0.00001f ? Vec3{} : Scale(v, 1.0f/len);
}
Vec3 HorizontalForward(float yawRadians) {
    return {std::sin(yawRadians), 0.0f, std::cos(yawRadians)};
}
Vec3 HorizontalRight(float yawRadians) {
    // The raylib camera looking along +Z has screen-right towards -X.
    return {-std::cos(yawRadians), 0.0f, std::sin(yawRadians)};
}
float YawAfterMouse(float yawRadians, float deltaX, float sensitivity) {
    return yawRadians - deltaX*sensitivity;
}

Simulation::Simulation(Scenario scenario)
    : player_(scenario.player), bots_(std::move(scenario.bots)), obstacles_(std::move(scenario.obstacles)), mapHalfSize_(std::max(5.0f, scenario.mapHalfSize)), floor_(std::move(scenario.floor)) {
    for (int i = 0; i < WeaponCount(); ++i) {
        const auto& spec = GetWeaponSpec(static_cast<WeaponId>(i));
        weaponAmmo_[static_cast<size_t>(i)] = {spec.magazine, spec.reserve};
    }
    if (player_.weaponIndex < 0 || player_.weaponIndex >= WeaponCount()) player_.weaponIndex = 0;
    weaponAmmo_[static_cast<size_t>(player_.weaponIndex)] = {player_.ammo, player_.reserve};
    respawnPoint_ = player_.position;
    diverseBots_=scenario.diverseBots;
    std::array<unsigned,2> nextSlot{};
    for (auto& bot : bots_) bot.objectiveSlot=nextSlot[static_cast<size_t>(TeamIndex(bot.team))]++;
    if (diverseBots_) {
        for (size_t i=0;i<bots_.size();++i) {
            bots_[i].weaponIndex=7+static_cast<int>((i*11)%(kGameWeaponCount-7));
            bots_[i].ammo=GetWeaponSpec(static_cast<WeaponId>(bots_[i].weaponIndex)).magazine;
        }
    }
}

Simulation Simulation::CreateDefault() {
    Scenario s;
    s.player.position = {0.0f, 1.65f, -32.0f};
    // Twin lanes, concrete barricades and staggered crates.
    s.obstacles = {
        {{-17, 2.0f, -8}, {9, 4, 3}}, {{17, 2.0f, 8}, {9, 4, 3}},
        {{-12, 1.5f, 11}, {4, 3, 4}}, {{12, 1.5f, -11}, {4, 3, 4}},
        {{-1, 1.2f, 3}, {5, 2.4f, 3}}, {{5, 1.2f, -5}, {3, 2.4f, 5}},
        {{-29, 2.0f, 19}, {5, 4, 9}}, {{29, 2.0f, -19}, {5, 4, 9}},
        {{-26, 1.3f, -18}, {3, 2.6f, 3}}, {{25, 1.3f, 20}, {3, 2.6f, 3}}
    };
    for (int i = 0; i < 4; ++i) {
        BotState ally;
        ally.team = Team::Blue;
        ally.position = {-16.0f + i*7.0f, 0, -29.0f + (i%2)*3.0f};
        ally.spawn = ally.position;
        ally.fireCooldown = 0.3f + 0.15f*i;
        ally.strafePhase = i*1.7f;
        s.bots.push_back(ally);
    }
    for (int i = 0; i < 7; ++i) {
        BotState enemy;
        enemy.team = Team::Red;
        enemy.position = {-27.0f + i*9.0f, 0, 29.0f - (i%2)*4.0f};
        enemy.spawn = enemy.position;
        enemy.fireCooldown = 0.7f + 0.17f*i;
        enemy.strafePhase = i*1.3f;
        s.bots.push_back(enemy);
    }
    return Simulation(std::move(s));
}

bool Simulation::Collides(float x, float z, float radius) const {
    if (x < -mapHalfSize_+radius || x > mapHalfSize_-radius || z < -mapHalfSize_+radius || z > mapHalfSize_-radius) return true;
    for (const auto& box : obstacles_) {
        const float halfX = box.size.x*0.5f;
        const float halfZ = box.size.z*0.5f;
        const float nearestX = std::clamp(x, box.center.x-halfX, box.center.x+halfX);
        const float nearestZ = std::clamp(z, box.center.z-halfZ, box.center.z+halfZ);
        const float dx = x-nearestX;
        const float dz = z-nearestZ;
        if (dx*dx + dz*dz < radius*radius) return true;
    }
    return false;
}

bool Simulation::BodyBlocks(Vec3 from,Vec3 to,float radius,int actor) const {
    // Translation may always reduce overlap, which makes respawn/teleport overlap escapable.
    const bool player=actor==-1;
    const bool verticallyClear=player_.position.y-GroundAt(player_.position.x,player_.position.z)>=3.65f;
    if (player && (!playerBodyEnabled_ || verticallyClear)) return false;
    const auto overlaps=[&](Vec3 target,float targetRadius) {
        const float reach=radius+targetRadius;
        const float nx=to.x-target.x, nz=to.z-target.z;
        if (nx*nx+nz*nz>=reach*reach) return false;
        const float ox=from.x-target.x, oz=from.z-target.z;
        return nx*nx+nz*nz<ox*ox+oz*oz+0.000001f;
    };
    if (!player && playerBodyEnabled_ && !verticallyClear && player_.health>0 &&
        overlaps(player_.position,kPlayerRadius)) return true;
    for (size_t i=0;i<bots_.size();++i)
        if (static_cast<int>(i)!=actor && bots_[i].health>0 &&
            overlaps(bots_[i].position,kBotRadius)) return true;
    return false;
}

Vec3 Simulation::TryMove(Vec3 position, Vec3 delta, float radius, int bodyActor) const {
    const int steps = std::max(1, static_cast<int>(std::ceil(std::max(std::fabs(delta.x), std::fabs(delta.z)) / 0.22f)));
    const float dx = delta.x/steps;
    const float dz = delta.z/steps;
    for (int i = 0; i < steps; ++i) {
        if (dx!=0 && !Collides(position.x+dx,position.z,radius) &&
            !BodyBlocks(position,{position.x+dx,position.y,position.z},radius,bodyActor)) position.x+=dx;
        if (dz!=0 && !Collides(position.x,position.z+dz,radius) &&
            !BodyBlocks(position,{position.x,position.y,position.z+dz},radius,bodyActor)) position.z+=dz;
    }
    return position;
}

bool Simulation::CanOccupy(float x,float z) const { return !Collides(x,z,kPlayerRadius); }

void Simulation::MovePlayer(Vec3 delta) {
    if (player_.health <= 0) return;
    player_.position = TryMove(player_.position, delta, kPlayerRadius,-1);
}

void Simulation::SetPlayerPosition(Vec3 location) {
    if (player_.health > 0) player_.position = location;
}

void Simulation::SetPlayerElevation(float metersAboveGround) {
    if (player_.health <= 0) return;
    player_.position.y = GroundAt(player_.position.x,player_.position.z)+1.65f + std::clamp(metersAboveGround, -1.2f, 3.2f);
}

void Simulation::NoteShot(Vec3 origin,int weapon,bool quiet,bool local) {
    shotEvents_[shotEventId_++%shotEvents_.size()]={origin,weapon,quiet,local};
}
void Simulation::DamageStructure(size_t i,float amount) {
    if(i>=obstacles_.size()||obstacles_[i].structure<=0||amount<=0) return;
    if((obstacles_[i].structure-=amount)>0)return;
    const auto at=obstacles_[i].center;
    coverEvents_[coverEventId_%coverEvents_.size()]={at,coverEventId_+1};++coverEventId_;
    obstacles_.erase(obstacles_.begin()+static_cast<std::ptrdiff_t>(i));
    for(auto& bot:bots_)bot.navigationCooldown=0;
}
float Simulation::NearestCoverHit(Vec3 origin,Vec3 direction,float limit,int* collider) const {
    float hit=limit;
    if(collider)*collider=-1;
    for(size_t i=0;i<obstacles_.size();++i) {
        const float h=RayBox(origin,direction,obstacles_[i]);
        if(h<hit){hit=h;if(collider)*collider=static_cast<int>(i);}
    }
    // Ground horizon can block both fire and bot sight. Sample at bounded
    // distance intervals, then refine only when a crossing is found.
    if(floor_) {
        const int steps=std::clamp(static_cast<int>(std::ceil(hit/4.f)),1,52);
        float lo=0;
        for(int i=1;i<=steps;++i) {
            float hi=hit*i/steps;
            const auto v=Add(origin,Scale(direction,hi));
            if(v.y<=GroundAt(v.x,v.z)-.04f) {
                for(int k=0;k<6;++k) {
                    const float mid=(lo+hi)*.5f;
                    const auto m=Add(origin,Scale(direction,mid));
                    if(m.y<=GroundAt(m.x,m.z)-.04f)hi=mid;else lo=mid;
                }
                if(collider)*collider=-1;
                return hi;
            }
            lo=hi;
        }
    }
    return hit;
}

Vec3 Simulation::TraceWorld(Vec3 origin,Vec3 direction,float limit)const {
    const auto ray=Normalize(direction);
    return Add(origin,Scale(ray,NearestCoverHit(origin,ray,std::clamp(limit,0.f,300.f))));
}

bool Simulation::LineOfSight(Vec3 start, Vec3 end) const {
    const Vec3 between = Subtract(end, start);
    const float distance = Length(between);
    if (distance < 0.0001f) return true;
    return NearestCoverHit(start, Scale(between, 1.0f/distance), distance) >= distance-0.001f;
}

bool Simulation::ReloadPlayer() {
    const auto spec=ApplyGameAttachments(static_cast<WeaponId>(player_.weaponIndex),player_.options,false);
    if (player_.health <= 0 || player_.reloadTime > 0 || player_.ammo >= spec.magazine || player_.reserve <= 0) return false;
    player_.reloadTime = spec.reloadSeconds;
    return true;
}

void Simulation::SelectWeapon(int index) {
    if (index < 0 || index >= WeaponCount() || player_.weaponIndex == index) return;
    weaponAmmo_[static_cast<size_t>(player_.weaponIndex)] = {player_.ammo, player_.reserve};
    player_.weaponIndex = index;
    player_.options=weaponOptions_[static_cast<size_t>(index)];
    const auto ammo = weaponAmmo_[static_cast<size_t>(index)];
    player_.ammo = ammo.ammo;
    player_.reserve = ammo.reserve;
    player_.reloadTime = 0.0f;
    player_.fireCooldown = 0.0f;
}

WeaponOptions Simulation::OptionsFor(int index) const {
    return index>=0 && index<WeaponCount()?weaponOptions_[static_cast<size_t>(index)]:WeaponOptions{};
}
void Simulation::EquipOptions(WeaponOptions options) {
    if (ClassOf(static_cast<WeaponId>(player_.weaponIndex))==WeaponClass::Launcher) {
        options.optic=Optic::Iron;
        options.quiet=options.grip=options.largeMag=false;
    }
    options.paint=std::clamp(options.paint,0,3);
    const auto i=static_cast<size_t>(player_.weaponIndex);
    player_.options=options;
    weaponOptions_[i]=options;
    const int cap=ApplyGameAttachments(static_cast<WeaponId>(player_.weaponIndex),options,false).magazine;
    if (player_.ammo>cap) {player_.reserve+=player_.ammo-cap; player_.ammo=cap;}
    player_.reloadTime=0;
    weaponAmmo_[i]={player_.ammo,player_.reserve};
}
void Simulation::RecordCombatEvent(Team team,bool attackerPlayer,bool victimPlayer,int victim) {
    ++combatId_;
    feed_[static_cast<size_t>((combatId_-1)%16)]={combatId_,team,attackerPlayer,victimPlayer,victim};
}
void Simulation::HurtPlayer(float amount,Vec3 source) {
    if(player_.health<=0 || amount<=0) return;
    damageSource_=source;
    player_.health=std::max(0.0f,player_.health-amount);
    if(player_.health<=0){
        player_.respawnTime=3.0f;
        ++score_.playerDeaths;
        ++score_.red;
        RecordCombatEvent(Team::Red,false,true,-1);
    }
}

void Simulation::SetTeamObjective(Team team, Vec3 location) {
    const auto index=static_cast<size_t>(TeamIndex(team));
    teamObjectiveCounts_[index]=std::isfinite(location.x) && std::isfinite(location.z) ? 1u : 0u;
    teamObjectives_[index][0]=location;
}

void Simulation::SetTeamObjectives(Team team,const std::vector<Vec3>& locations) {
    const auto index=static_cast<size_t>(TeamIndex(team));
    auto& count=teamObjectiveCounts_[index];
    count=0;
    for (const Vec3 p : locations) {
        if (!std::isfinite(p.x) || !std::isfinite(p.z)) continue;
        teamObjectives_[index][count++]=p;
        if (count==teamObjectives_[index].size()) break;
    }
}

void Simulation::ClearTeamObjective(Team team) { teamObjectiveCounts_[static_cast<size_t>(TeamIndex(team))]=0; }
void Simulation::SetRespawnPoint(Vec3 location) { respawnPoint_ = location; }

void Simulation::ClearSquadOrders() {
    for (auto& bot : bots_) bot.hasSquadOrder = false;
}

int Simulation::CommandSquad(Vec3 location, float maxRadius, int maxFollowers) {
    ClearSquadOrders();
    if (!std::isfinite(maxRadius) || maxRadius <= 0 || maxFollowers <= 0) return 0;
    std::vector<std::pair<float, size_t>> nearby;
    for (size_t i = 0; i < bots_.size(); ++i) {
        const auto& bot = bots_[i];
        if (bot.team != Team::Blue || bot.health <= 0) continue;
        const Vec3 difference = Subtract(bot.position, player_.position);
        const float distance = std::sqrt(difference.x*difference.x+difference.z*difference.z);
        if (distance <= maxRadius) nearby.emplace_back(distance, i);
    }
    std::sort(nearby.begin(), nearby.end());
    const int recruited = std::min(maxFollowers, static_cast<int>(nearby.size()));
    for (int i = 0; i < recruited; ++i) {
        auto& bot = bots_[nearby[static_cast<size_t>(i)].second];
        bot.hasSquadOrder = true;
        bot.squadObjective = location;
        if (recruited > 1) {
            // Fan out around the marker, retaining the exact marker as fallback.
            for (int attempt = 0; attempt < 8; ++attempt) {
                const float angle = 6.2831853f*static_cast<float>(i)/recruited + .39f*attempt;
                const Vec3 slot = Add(location,{2.4f*std::cos(angle), 0, 2.4f*std::sin(angle)});
                if (!Collides(slot.x,slot.z,kBotRadius)) {
                    bot.squadObjective=slot;
                    break;
                }
            }
        }
        bot.navigationCooldown = 0.0f;
    }
    return recruited;
}

void Simulation::DamageBot(int index, float damage, Team attacker, bool isPlayer) {
    auto& bot = bots_[static_cast<size_t>(index)];
    if (bot.health <= 0 || bot.team == attacker) return;
    bot.health = std::max(0.0f, bot.health-damage);
    if (bot.health == 0.0f) {
        bot.respawnTime = kBotRespawnSeconds;
        if (attacker == Team::Blue) ++score_.blue;
        else ++score_.red;
        RecordCombatEvent(attacker,isPlayer,false,index);
        if (isPlayer) ++score_.playerKills;
    }
}

int Simulation::NearestVehicle(Vec3 origin,Vec3 direction,Team attacker,float& maxDistance) const {
    int index=-1;
    for(size_t i=0;i<vehicleTargets_.size();++i) {
        const auto& v=vehicleTargets_[i];
        if(!v.active||v.team==attacker)continue;
        const float d=RaySphere(origin,direction,v.center,v.radius);
        if(d<maxDistance){maxDistance=d;index=static_cast<int>(i);}
    }
    return index;
}

ShotResult Simulation::FirePlayer(Vec3 origin,Vec3 direction,bool aiming) {
    ShotResult result{};
    if (player_.health <= 0 || player_.ammo <= 0 || player_.fireCooldown > 0 || player_.reloadTime > 0) return result;
    const Vec3 ray = Normalize(direction);
    if (Length(ray) < 0.001f) return result;
    const auto spec=ApplyGameAttachments(static_cast<WeaponId>(player_.weaponIndex),player_.options,aiming);
    --player_.ammo;
    player_.fireCooldown = spec.fireInterval;
    result.fired = true;
    NoteShot(origin,player_.weaponIndex,player_.options.quiet,true);
    if (spec.projectileSpeed > 0.0f) {
        const Vec3 scatter = ApplySpread(ray, spec, ++shotCounter_);
        ProjectileState projectile;
        projectile.position = origin;
        projectile.velocity = Scale(scatter, spec.projectileSpeed);
        projectile.damage = spec.damage;
        projectile.splashRadius = spec.splashRadius;
        projectile.remainingLife = spec.range/spec.projectileSpeed;
        projectiles_.push_back(projectile);
        result.impact = Add(origin, Scale(scatter, 2.0f));
        return result;
    }

    const int pellets = std::max(1, spec.pellets);
    for (int pellet = 0; pellet < pellets; ++pellet) {
        const Vec3 scatter = ApplySpread(ray, spec, ++shotCounter_);
        int cover=-1;
        float nearest = NearestCoverHit(origin, scatter, spec.range,&cover);
        int vehicle=NearestVehicle(origin,scatter,Team::Blue,nearest);
        const Vec3 impact = Add(origin,Scale(scatter,nearest));
        int hitIndex=-1;
        for (size_t i = 0; i < bots_.size(); ++i) {
            const auto& bot = bots_[i];
            if (bot.team != Team::Red || bot.health <= 0) continue;
            const float hit = RayBot(origin, scatter, bot);
            if (hit < nearest) {
                nearest = hit;
                hitIndex=static_cast<int>(i);vehicle=-1;
            }
        }
        if (pellet == 0) result.impact = impact;
        if (hitIndex >= 0) {
            result.hit = true;
            result.hitBotIndex = hitIndex;
            result.impact = Add(origin, Scale(scatter, nearest));
            DamageBot(hitIndex, spec.damage, Team::Blue, true);
            result.killed = result.killed || bots_[static_cast<size_t>(hitIndex)].health <= 0;
        } else if(vehicle>=0) {
            vehicleDamage_[vehicle]+=spec.damage;
            result.hit=true;result.hitVehicleIndex=vehicle;result.impact=impact;
        } else if(cover>=0) DamageStructure(static_cast<size_t>(cover),spec.damage);
    }
    return result;
}

ShotResult Simulation::FireVehicleWeapon(Vec3 origin, Vec3 direction, float damage,
                                         float blastRadius, Team attacker) {
    ShotResult result;
    if (!std::isfinite(damage) || damage <= 0 || !std::isfinite(blastRadius) || blastRadius < 0) return result;
    const Vec3 ray = Normalize(direction);
    if (Length(ray) < 0.001f) return result;
    result.fired = true;
    NoteShot(origin,blastRadius>0?6:4,false,attacker==Team::Blue);
    if (blastRadius > 0) {
        ProjectileState rocket;
        rocket.position = origin;
        rocket.velocity = Scale(ray, 55.0f);
        rocket.damage = damage;
        rocket.splashRadius = blastRadius;
        rocket.team = attacker;
        rocket.remainingLife = 3.6f;
        projectiles_.push_back(rocket);
        result.impact = Add(origin, Scale(ray, 1.5f));
        return result;
    }
    int cover=-1;
    float nearest = NearestCoverHit(origin, ray, 200.0f,&cover);
    int vehicle=NearestVehicle(origin,ray,attacker,nearest);
    int botHit = -1;
    for (size_t i = 0; i < bots_.size(); ++i) {
        if (bots_[i].team == attacker || bots_[i].health <= 0) continue;
        const float distance = RayBot(origin, ray, bots_[i]);
        if (distance < nearest) {
            nearest = distance;
            botHit = static_cast<int>(i);vehicle=-1;
        }
    }
    bool playerHit=false;
    if(attacker==Team::Red&&player_.health>0){
        const float hit=RaySphere(origin,ray,Add(player_.position,{0,-.5f,0}),.65f);
        if(hit<nearest){nearest=hit;playerHit=true;botHit=vehicle=-1;}
    }
    result.impact=Add(origin,Scale(ray,nearest));
    if(playerHit){
        HurtPlayer(damage,origin);result.hit=true;result.killed=player_.health<=0;
    }else if(botHit>=0) {
        result.hit=true;result.hitBotIndex=botHit;
        DamageBot(botHit,damage,attacker,attacker==Team::Blue);
        result.killed=bots_[botHit].health<=0;
    }else if(vehicle>=0){
        vehicleDamage_[vehicle]+=damage;result.hit=true;result.hitVehicleIndex=vehicle;
    }else if(cover>=0)DamageStructure(static_cast<size_t>(cover),damage);
    return result;
}

void Simulation::TickProjectiles(float dt) {
    for (auto& explosion : explosions_) explosion.age += dt;
    explosions_.erase(std::remove_if(explosions_.begin(), explosions_.end(), [](const ExplosionState& x) {
        return x.age >= 0.75f;
    }), explosions_.end());

    for (size_t i = 0; i < projectiles_.size();) {
        auto& projectile = projectiles_[i];
        const float distance = Length(projectile.velocity)*dt;
        const Vec3 direction = Normalize(projectile.velocity);
        float impactDistance = NearestCoverHit(projectile.position, direction, distance);
        bool impact=impactDistance<distance;
        if(NearestVehicle(projectile.position,direction,projectile.team,impactDistance)>=0)impact=true;
        const auto next=Add(projectile.position,Scale(projectile.velocity,dt));
        if (next.y <= GroundAt(next.x,next.z)) {
            impact = true;
            impactDistance = std::min(impactDistance, distance);
        }
        for (const auto& bot : bots_) {
            if (bot.team == projectile.team || bot.health <= 0) continue;
            const float contact = RayBot(projectile.position, direction, bot);
            if (contact < impactDistance && contact <= distance) {
                impactDistance = contact;
                impact = true;
            }
        }
        projectile.position = Add(projectile.position, Scale(direction, impactDistance));
        projectile.remainingLife -= dt;
        if (impact || projectile.remainingLife <= 0) {
            explosions_.push_back({projectile.position,0,projectile.splashRadius,++blastSerial_});
            for(size_t j=obstacles_.size();j>0;--j) {
                const auto& box=obstacles_[j-1];
                if(box.structure<=0)continue;
                const auto sep=Subtract(projectile.position,box.center);
                const Vec3 miss{std::max(0.f,std::fabs(sep.x)-box.size.x*.5f),
                                std::max(0.f,std::fabs(sep.y)-box.size.y*.5f),
                                std::max(0.f,std::fabs(sep.z)-box.size.z*.5f)};
                const float d=Length(miss);
                if(d<projectile.splashRadius)DamageStructure(j-1,projectile.damage*(1.f-d/projectile.splashRadius));
            }
            if (projectile.team == Team::Red && player_.health > 0) {
                const float fromPlayer = Length(Subtract(player_.position, projectile.position));
                if (fromPlayer < projectile.splashRadius) {
                    HurtPlayer(projectile.damage*(1.0f-fromPlayer/projectile.splashRadius),projectile.position);
                }
            }
            for (size_t botIndex = 0; botIndex < bots_.size(); ++botIndex) {
                const float fromCenter = Length(Subtract(BotChest(bots_[botIndex]), projectile.position));
                if (fromCenter < projectile.splashRadius && bots_[botIndex].team != projectile.team) {
                    const float fraction = 1.0f-fromCenter/projectile.splashRadius;
                    DamageBot(static_cast<int>(botIndex), projectile.damage*(0.3f+0.7f*fraction), projectile.team, projectile.team == Team::Blue);
                }
            }
            projectiles_.erase(projectiles_.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
}

void Simulation::Tick(float seconds) {
    if (!std::isfinite(seconds) || seconds <= 0) return;
    float remaining = std::min(seconds, 8.0f);
    while (remaining > 0.000001f) {
        const float step = std::min(remaining, 0.04f);
        TickSmall(step);
        remaining -= step;
    }
}

void Simulation::TickSmall(float dt) {
    simulationTime_ += dt;
    TickProjectiles(dt);
    player_.fireCooldown = std::max(0.0f, player_.fireCooldown-dt);
    if (player_.reloadTime > 0) {
        player_.reloadTime -= dt;
        if (player_.reloadTime <= 0) {
            player_.reloadTime = 0;
            const int magazine=ApplyGameAttachments(static_cast<WeaponId>(player_.weaponIndex),player_.options,false).magazine;
            const int transfer = std::min(magazine-player_.ammo, player_.reserve);
            player_.ammo += transfer;
            player_.reserve -= transfer;
        }
    }
    if (player_.health <= 0) {
        player_.respawnTime -= dt;
        if (player_.respawnTime <= 0) {
            player_.health = 100;
            player_.position = respawnPoint_;
            const auto spec=ApplyGameAttachments(static_cast<WeaponId>(player_.weaponIndex),player_.options,false);
            player_.ammo = spec.magazine;
            player_.reserve = spec.reserve;
            weaponAmmo_[static_cast<size_t>(player_.weaponIndex)] = {player_.ammo, player_.reserve};
            player_.fireCooldown = 0;
            player_.reloadTime = 0;
            player_.respawnTime = 0;
        }
    }

    for (size_t i = 0; i < bots_.size(); ++i) {
        auto& bot = bots_[i];
        if (bot.health <= 0) {
            bot.respawnTime -= dt;
            if (bot.respawnTime <= 0) {
                bot.position = bot.spawn;
                bot.health = 100;
                bot.fireCooldown = 0.5f;
                bot.respawnTime = 0;
                bot.botReload=0;
                bot.awarenessCooldown=0;
                bot.reactionTime=0;
                bot.trackedEnemy=bot.pursuedEnemy=-1;
                bot.navigationCooldown=0;
                if(diverseBots_) bot.ammo=GetWeaponSpec(static_cast<WeaponId>(bot.weaponIndex)).magazine;
            }
            continue;
        }
        bot.fireCooldown = std::max(0.0f, bot.fireCooldown-dt);
        const auto& botKit=GetWeaponSpec(static_cast<WeaponId>(bot.weaponIndex));
        if(bot.botReload>0) {
            bot.botReload=std::max(0.0f,bot.botReload-dt);
            if(bot.botReload==0) bot.ammo=botKit.magazine;
        }
        constexpr int kPlayerTarget=-2, kNoTarget=-1;
        const Vec3 eye = Add(bot.position, {0, 1.4f, 0});
        const float maxEngagement=diverseBots_?std::clamp(botKit.range*.27f,13.0f,48.0f):37.0f;
        const auto teamIndex=static_cast<size_t>(TeamIndex(bot.team));
        const unsigned objectiveCount=teamObjectiveCounts_[teamIndex];
        const bool hasObjective=bot.hasSquadOrder || objectiveCount>0;
        const auto validEnemy=[&](int target) {
            return target==kPlayerTarget ? bot.team==Team::Red && player_.health>0 :
                target>=0 && static_cast<size_t>(target)<bots_.size() && bots_[target].team!=bot.team && bots_[target].health>0;
        };
        const auto targetPosition=[&](int target) {
            return target==kPlayerTarget ? Vec3{player_.position.x,std::max(.16f,player_.position.y-.4f),player_.position.z}
                                         : BotChest(bots_[target]);
        };
        bot.awarenessCooldown -= dt;
        bot.reactionTime = std::max(0.0f, bot.reactionTime-dt);
        if (bot.awarenessCooldown<=0 || (bot.trackedEnemy!=kNoTarget && !validEnemy(bot.trackedEnemy))) {
            int closest=kNoTarget, visible=kNoTarget;
            float closest2=std::numeric_limits<float>::infinity();
            const float awarenessRange=hasObjective ? std::min(maxEngagement,24.0f) : maxEngagement;
            float visual2=awarenessRange*awarenessRange;
            const auto consider=[&](int candidate) {
                const Vec3 point=targetPosition(candidate);
                const Vec3 delta=Subtract(point,eye);
                const float distance2=Dot(delta,delta);
                if (distance2<closest2) { closest2=distance2; closest=candidate; }
                if (distance2<visual2 && LineOfSight(eye,point)) { visual2=distance2; visible=candidate; }
            };
            if (validEnemy(kPlayerTarget)) consider(kPlayerTarget);
            for (size_t other=0; other<bots_.size(); ++other)
                if (validEnemy(static_cast<int>(other))) consider(static_cast<int>(other));
            if (visible!=bot.trackedEnemy)
                bot.reactionTime=.14f+.025f*static_cast<float>(i%5);
            bot.trackedEnemy=visible;
            bot.pursuedEnemy=closest;
            bot.awarenessCooldown=.16f+.018f*static_cast<float>(i%7);
        }

        const bool engageEnemy=validEnemy(bot.trackedEnemy) &&
            (!hasObjective || Length(Subtract(targetPosition(bot.trackedEnemy),eye))<24.0f);
        const bool pursuingObjective=hasObjective && !engageEnemy;
        if (!engageEnemy && !pursuingObjective && !validEnemy(bot.pursuedEnemy)) continue;
        const int enemy=engageEnemy ? bot.trackedEnemy : bot.pursuedEnemy;
        const Vec3 target=pursuingObjective
            ? (bot.hasSquadOrder ? bot.squadObjective : teamObjectives_[teamIndex][bot.objectiveSlot%std::max(1u,objectiveCount)])
            : targetPosition(enemy);
        const Vec3 flatDelta={target.x-bot.position.x,0,target.z-bot.position.z};
        const float flatDistance=Length(flatDelta);
        const float spacing = !diverseBots_ ? 9.5f : ClassOf(static_cast<WeaponId>(bot.weaponIndex))==WeaponClass::Precision
                                             ? 13.0f : ClassOf(static_cast<WeaponId>(bot.weaponIndex))==WeaponClass::Shotgun
                                             ? 6.0f : 9.0f;
        Vec3 velocity{};
        const Vec3 goalDiff={target.x-bot.navigationGoal.x,0,target.z-bot.navigationGoal.z};
        if (flatDistance>(pursuingObjective ? 1.1f : engageEnemy ? spacing : 1.0f)) {
            bot.navigationCooldown-=dt;
            if (bot.navigationCooldown<=0 || Dot(goalDiff,goalDiff)>16.0f) {
                bot.navigationDirection=NavigateTowards(bot.position,target,obstacles_,mapHalfSize_,kBotRadius);
                bot.navigationGoal=target;
                bot.navigationCooldown=.31f+.023f*static_cast<float>(i%7);
            }
            velocity=Scale(bot.navigationDirection,pursuingObjective ? 4.6f : 3.9f);
        } else if (engageEnemy && flatDistance>.1f) {
            const Vec3 right=Normalize({-flatDelta.z,0,flatDelta.x});
            const float strafe=std::sin(simulationTime_*.95f+bot.strafePhase+static_cast<float>(i)*.47f);
            velocity=Scale(right,1.8f*strafe);
            if (flatDistance<spacing*.53f && bot.botReload<=0)
                velocity=Add(velocity,Scale(Normalize(flatDelta),-1.6f));
        }

        Vec3 separation{};
        int neighbors=0;
        for (size_t other=0; other<bots_.size(); ++other) {
            if (other==i || bots_[other].team!=bot.team || bots_[other].health<=0) continue;
            const Vec3 away=Subtract(bot.position,bots_[other].position);
            const float sq=away.x*away.x+away.z*away.z;
            if (sq>=2.89f) continue;
            const float distance=std::sqrt(sq);
            const Vec3 axis=distance>.001f ? Vec3{away.x/distance,0,away.z/distance} : Vec3{i<other ? -1.0f : 1.0f,0,0};
            separation=Add(separation,Scale(axis,(1.7f-distance)/1.7f));
            ++neighbors;
        }
        // Keep the side step subordinate to route following in tight passages.
        if (neighbors) velocity=Add(velocity,Scale(separation,2.65f/std::sqrt(static_cast<float>(neighbors))));
        bot.position=TryMove(bot.position,Scale(velocity,dt),kBotRadius,static_cast<int>(i));
        if(floor_)bot.position.y=GroundAt(bot.position.x,bot.position.z);

        if (!engageEnemy || bot.fireCooldown>0 || bot.botReload>0 || bot.reactionTime>0 || !validEnemy(enemy)) continue;
        const Vec3 newEye=Add(bot.position,{0,1.4f,0});
        const Vec3 shotTarget=targetPosition(enemy);
        const Vec3 shotDelta=Subtract(shotTarget,newEye);
        if (Dot(shotDelta,shotDelta)>maxEngagement*maxEngagement || !LineOfSight(newEye,shotTarget)) continue;
        bot.fireCooldown=diverseBots_ ? std::clamp(.65f+botKit.fireInterval*.55f,.71f,1.35f)
                                        +.08f*static_cast<float>(i%4)
                                      :.85f+.13f*static_cast<float>(i%4);
        const float balance=diverseBots_?std::clamp(botKit.damage*.23f+
            (botKit.pellets>1?4.7f:0.0f),7.3f,14.4f):13.0f;
        if(diverseBots_ && --bot.ammo<=0) bot.botReload=botKit.reloadSeconds*.7f;
        NoteShot(newEye,bot.weaponIndex,false,false);
        if(enemy==kPlayerTarget) HurtPlayer(diverseBots_?balance*.77f:9.0f,newEye);
        else DamageBot(enemy,balance,bot.team,false);
    }
}

} // namespace fieldlite
