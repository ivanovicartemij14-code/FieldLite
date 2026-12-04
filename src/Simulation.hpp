#pragma once

#include <array>
#include <functional>
#include <vector>

namespace fieldlite {

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

Vec3 Add(Vec3 a, Vec3 b);
Vec3 Subtract(Vec3 a, Vec3 b);
Vec3 Scale(Vec3 a, float factor);
float Length(Vec3 v);
Vec3 Normalize(Vec3 v);
Vec3 HorizontalForward(float yawRadians);
Vec3 HorizontalRight(float yawRadians);
float YawAfterMouse(float yawRadians, float deltaX, float sensitivity);

enum class Team { Blue, Red };

struct Obstacle {
    Vec3 center;
    Vec3 size;
    float structure=0; // 0 is permanent cover; positive values can be depleted.
};

inline constexpr int kGameWeaponCount=67;
enum class Optic { Iron, Dot, Holographic, Scope };
struct WeaponOptions {
    Optic optic=Optic::Iron;
    bool quiet=false, grip=false, largeMag=false;
    int paint=0;
};
struct CombatEvent {
    unsigned id=0;
    Team attacker=Team::Blue;
    bool attackerIsPlayer=false, victimIsPlayer=false;
    int victimBot=-1;
};

struct PlayerState {
    Vec3 position{0.0f, 1.65f, -32.0f}; // camera/eye position
    float health = 100.0f;
    int ammo = 30;
    int reserve = 120;
    float fireCooldown = 0.0f;
    float reloadTime = 0.0f;
    float respawnTime = 0.0f;
    int weaponIndex = 0;
    WeaponOptions options{};
};

struct BotState {
    Vec3 position{}; // feet on y=0 plane
    Vec3 spawn{};
    Team team = Team::Red;
    float health = 100.0f;
    float fireCooldown = 0.0f;
    float respawnTime = 0.0f;
    float strafePhase = 0.0f;
    float navigationCooldown = 0.0f;
    Vec3 navigationDirection{};
    bool hasSquadOrder = false;
    Vec3 squadObjective{};
    int weaponIndex=0;
    int ammo=0;
    float botReload=0;
    float awarenessCooldown=0, reactionTime=0;
    int trackedEnemy=-1; // -2: player, -1: none, nonnegative: bot index
    int pursuedEnemy=-1;
    unsigned objectiveSlot=0;
    Vec3 navigationGoal{};
};

struct ScoreState {
    int blue = 0;
    int red = 0;
    int playerKills = 0;
    int playerDeaths = 0;
};

struct Scenario {
    PlayerState player{};
    std::vector<BotState> bots;
    std::vector<Obstacle> obstacles;
    float mapHalfSize = 45.0f;
    bool diverseBots=false;
    std::function<float(float,float)> floor;
};

struct ShotResult {
    bool fired = false;
    bool hit = false;
    bool killed = false;
    int hitBotIndex = -1;
    Vec3 impact{};
    int hitVehicleIndex=-1;
};

struct ProjectileState {
    Vec3 position{};
    Vec3 velocity{};
    Team team = Team::Blue;
    float damage = 100.0f;
    float splashRadius = 5.0f;
    float remainingLife = 4.0f;
};

struct ExplosionState {
    Vec3 position{};
    float age = 0.0f;
    float radius=0;
    unsigned serial=0;
};
struct VehicleTarget {Vec3 center{};float radius=0;Team team=Team::Red;bool active=false;};
struct SoundShot { Vec3 origin{}; int weapon=0; bool quiet=false,local=false; };
struct CoverBreak { Vec3 at{}; unsigned serial=0; };

class Simulation {
public:
    explicit Simulation(Scenario scenario);
    static Simulation CreateDefault();

    void Tick(float seconds);
    void MovePlayer(Vec3 delta);
    void SetPlayerBodyEnabled(bool enabled) { playerBodyEnabled_=enabled; }
    bool CanOccupy(float x,float z) const;
    float GroundAt(float x,float z) const {return floor_?floor_(x,z):0.f;}
    void SetPlayerPosition(Vec3 location);
    void SetPlayerElevation(float metersAboveGround);
    bool ReloadPlayer();
    ShotResult FirePlayer(Vec3 origin,Vec3 direction,bool aiming=false);
    ShotResult FireVehicleWeapon(Vec3 origin, Vec3 direction, float damage,
                                 float blastRadius = 0.0f, Team attacker = Team::Blue);
    void SelectWeapon(int index);
    void ClearVehicleTargets(){vehicleTargets_.fill({});}
    void SetVehicleTarget(size_t i,VehicleTarget target){if(i<vehicleTargets_.size())vehicleTargets_[i]=target;}
    float TakeVehicleDamage(size_t i) {
        if(i>=vehicleDamage_.size())return 0;
        const float damage=vehicleDamage_[i];vehicleDamage_[i]=0;return damage;
    }
    WeaponOptions OptionsFor(int index) const;
    void EquipOptions(WeaponOptions options);
    void SetTeamObjective(Team team, Vec3 location);
    void SetTeamObjectives(Team team, const std::vector<Vec3>& locations);
    void ClearTeamObjective(Team team);
    int CommandSquad(Vec3 location, float maxRadius = 25.0f, int maxFollowers = 4);
    void ClearSquadOrders();
    void SetRespawnPoint(Vec3 location);
    bool LineOfSight(Vec3 start, Vec3 end) const;
    Vec3 TraceWorld(Vec3 origin,Vec3 direction,float limit)const;

    const PlayerState& Player() const { return player_; }
    const std::vector<BotState>& Bots() const { return bots_; }
    const std::vector<Obstacle>& Obstacles() const { return obstacles_; }
    const ScoreState& Score() const { return score_; }
    const std::array<CombatEvent,16>& CombatFeed() const { return feed_; }
    unsigned LastCombatEvent() const { return combatId_; }
    Vec3 DamageSource() const { return damageSource_; }
    const std::vector<ProjectileState>& Projectiles() const { return projectiles_; }
    const std::vector<ExplosionState>& Explosions() const { return explosions_; }
    const std::array<SoundShot,64>& ShotEvents() const {return shotEvents_;}
    unsigned LastShotEvent() const {return shotEventId_;}
    const std::array<CoverBreak,16>& CoverEvents() const {return coverEvents_;}
    unsigned LastCoverEvent() const {return coverEventId_;}

private:
    PlayerState player_;
    std::vector<BotState> bots_;
    std::vector<Obstacle> obstacles_;
    float mapHalfSize_ = 45.0f;
    std::function<float(float,float)> floor_;
    std::array<SoundShot,64> shotEvents_{};
    std::array<VehicleTarget,24> vehicleTargets_{};
    std::array<float,24> vehicleDamage_{};
    int NearestVehicle(Vec3 origin,Vec3 direction,Team attacker,float& limit) const;
    std::array<CoverBreak,16> coverEvents_{};
    unsigned shotEventId_=0,coverEventId_=0,blastSerial_=0;
    void NoteShot(Vec3 origin,int weapon,bool quiet,bool local);
    void DamageStructure(size_t index,float amount);
    bool diverseBots_=false;
    ScoreState score_;
    struct AmmoState { int ammo = 0; int reserve = 0; };
    std::array<AmmoState,kGameWeaponCount> weaponAmmo_{};
    std::array<WeaponOptions,kGameWeaponCount> weaponOptions_{};
    std::array<CombatEvent,16> feed_{};
    unsigned combatId_=0;
    Vec3 damageSource_{};
    void RecordCombatEvent(Team team,bool attackerPlayer,bool victimPlayer,int victim);
    void HurtPlayer(float amount,Vec3 source);
    std::vector<ProjectileState> projectiles_;
    std::vector<ExplosionState> explosions_;
    Vec3 respawnPoint_{0.0f, 1.65f, -32.0f};
    std::array<std::array<Vec3,3>,2> teamObjectives_{};
    std::array<unsigned,2> teamObjectiveCounts_{};
    unsigned int shotCounter_ = 0;
    float simulationTime_ = 0.0f;
    bool playerBodyEnabled_=true;

    bool Collides(float x, float z, float radius) const;
    Vec3 TryMove(Vec3 position, Vec3 delta, float radius, int bodyActor) const;
    bool BodyBlocks(Vec3 from, Vec3 to, float radius, int bodyActor) const;
    float NearestCoverHit(Vec3 origin, Vec3 direction, float limit,int* collider=nullptr) const;
    void TickSmall(float dt);
    void TickProjectiles(float dt);
    void DamageBot(int index, float damage, Team attacker, bool isPlayer);
};

} // namespace fieldlite
