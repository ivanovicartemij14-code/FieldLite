#include "Simulation.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>

using namespace fieldlite;

namespace {

int failures = 0;

void Check(bool condition, const std::string& message) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

Scenario Duel(bool wall = false) {
    Scenario s{};
    s.player.position = {0.0f, 1.65f, 0.0f};
    BotState enemy{};
    enemy.team = Team::Red;
    enemy.position = {0.0f, 0.0f, 10.0f};
    enemy.spawn = enemy.position;
    s.bots.push_back(enemy);
    if (wall) s.obstacles.push_back({{0.0f, 1.0f, 5.0f}, {3.0f, 2.0f, 1.0f}});
    return s;
}

Vec3 AimAt(const Vec3 origin, const Vec3 target) {
    return Normalize(Subtract(target, origin));
}

void TestAmmoAndCooldown() {
    auto s = Duel();
    auto target = Add(s.bots[0].position, {0.0f, 1.05f, 0.0f});
    Simulation sim(s);
    const auto direction = AimAt(sim.Player().position, target);
    const auto first = sim.FirePlayer(sim.Player().position, direction);
    Check(first.fired && first.hit, "first shot must hit unobstructed enemy");
    Check(sim.Player().ammo == 29, "first shot spends exactly one bullet");
    Check(!sim.FirePlayer(sim.Player().position, direction).fired, "fire cooldown must prevent second shot");
    Check(sim.Player().ammo == 29, "blocked shot must not spend ammo");
    sim.Tick(0.16f);
    Check(sim.FirePlayer(sim.Player().position, direction).fired, "can fire after cooldown");
}

void TestReloadAndEmptyMagazine() {
    auto s = Duel();
    s.player.ammo = 0;
    s.player.reserve = 5;
    Simulation sim(s);
    Check(!sim.FirePlayer(sim.Player().position, {0, 0, 1}).fired, "empty magazine cannot fire");
    Check(sim.ReloadPlayer(), "reload starts when reserve has rounds");
    Check(!sim.ReloadPlayer(), "cannot restart a running reload");
    sim.Tick(0.8f);
    Check(sim.Player().ammo == 0, "reload is not instantaneous");
    sim.Tick(0.9f);
    Check(sim.Player().ammo == 5 && sim.Player().reserve == 0, "reload transfers only available reserve rounds");
    Check(!sim.ReloadPlayer(), "cannot reload when reserve is exhausted");
}

void TestWallBlocksShooting() {
    auto s = Duel(true);
    Simulation sim(s);
    const Vec3 target = {0.0f, 1.05f, 10.0f};
    Check(!sim.LineOfSight(sim.Player().position, target), "solid cover blocks line of sight");
    const auto shot = sim.FirePlayer(sim.Player().position, AimAt(sim.Player().position, target));
    Check(shot.fired && !shot.hit, "cover blocks bullet damage");
    Check(sim.Bots()[0].health == 100.0f, "covered enemy stays undamaged");
}

void TestKillAndScore() {
    auto s = Duel();
    s.bots[0].health = 20.0f;
    Simulation sim(s);
    const auto direction = AimAt(sim.Player().position, {0, 1.05f, 10});
    const auto shot = sim.FirePlayer(sim.Player().position, direction);
    Check(shot.hit && shot.killed, "lethal shot reports a kill");
    Check(sim.Score().blue == 1 && sim.Score().playerKills == 1, "player kill increments blue and player scores");
    Check(sim.Bots()[0].health <= 0, "killed bot no longer alive");
}

void TestVisibleBotPartsAreHittable() {
    const fieldlite::Vec3 origin{0, 1.65f, 0};
    const fieldlite::Vec3 targets[] = {
        {0, 1.92f, 10}, // visible head
        {0, 1.1f, 10},  // torso
        {-0.23f, 0.3f, 10} // left leg
    };
    const char* descriptions[] = {"head", "torso", "leg"};
    for (int i = 0; i < 3; ++i) {
        Simulation sim(Duel());
        const auto shot = sim.FirePlayer(origin, AimAt(origin, targets[i]));
        Check(shot.hit, std::string("visible ") + descriptions[i] + " must register damage");
    }
    Simulation miss(Duel());
    const auto clearMiss = miss.FirePlayer(origin, AimAt(origin, {0, 3.8f, 10}));
    Check(clearMiss.fired && !clearMiss.hit, "shot clearly above bot must not hit");
}

void TestPlayerCollisionAndMapLimits() {
    auto s = Duel();
    s.obstacles.push_back({{0.0f, 1.0f, 2.0f}, {3.0f, 2.0f, 1.0f}});
    Simulation sim(s);
    sim.MovePlayer({0.0f, 0.0f, 5.0f});
    Check(sim.Player().position.z < 1.0f, "player cannot pass through crates");
    sim.MovePlayer({1000.0f, 0.0f, 0.0f});
    Check(sim.Player().position.x <= 44.6f, "player cannot leave arena boundary");
}

void TestBotFightingAndRespawn() {
    auto s = Duel();
    s.bots[0].position.z = 7.0f;
    s.bots[0].spawn.z = 7.0f;
    Simulation sim(s);
    sim.Tick(1.0f);
    Check(sim.Player().health < 100.0f, "enemy bot can shoot exposed player");

    auto deadScenario = Duel();
    deadScenario.bots[0].health = 0;
    deadScenario.bots[0].respawnTime = 0.2f;
    Simulation dead(deadScenario);
    dead.Tick(0.3f);
    Check(dead.Bots()[0].health == 100.0f, "dead bot respawns after timer");
}

void TestAlliesNeverDamagePlayer() {
    auto s = Duel();
    s.bots[0].team = Team::Blue;
    Simulation sim(s);
    sim.Tick(2.0f);
    Check(sim.Player().health == 100.0f, "allied bot never shoots player");
}

void TestPlayerRespawn() {
    auto s = Duel();
    s.bots.clear();
    s.player.health = 0;
    s.player.respawnTime = 0.2f;
    Simulation sim(s);
    sim.Tick(0.3f);
    Check(sim.Player().health == 100.0f, "player respawns at full health");
    Check(sim.Player().ammo == 30, "player gets new magazine on respawn");
}

void TestScreenConsistentCameraControls() {
    const Vec3 forward = HorizontalForward(0.0f);
    const Vec3 right = HorizontalRight(0.0f);
    Check(forward.z > 0.99f, "initial camera faces towards positive Z battle line");
    Check(right.x < -0.99f, "D moves towards screen-right when facing positive Z");
    const float yawAfterMouseRight = YawAfterMouse(0.0f, 100.0f, 0.002f);
    Check(HorizontalForward(yawAfterMouseRight).x < 0.0f,
          "moving mouse right rotates view towards its actual screen-right");
}

void TestJumpElevationAffectsEnemyVisibility() {
    auto s = Duel();
    s.obstacles.push_back({{0.0f, 0.85f, 5.0f}, {3.0f, 1.7f, 1.0f}});
    Simulation ground(s);
    ground.Tick(0.34f);
    Check(ground.Player().health == 100.0f, "grounded player protected behind low cover");

    Simulation jumping(s);
    jumping.SetPlayerElevation(1.2f);
    Check(jumping.Player().position.y > 2.8f, "jump updates physical player eye height");
    jumping.Tick(0.34f);
    Check(jumping.Player().health < 100.0f, "jumping above cover also exposes player to bot fire");
}

void TestWeaponsRetainTheirOwnMagazines() {
    Simulation sim(Duel());
    const Vec3 aim = AimAt(sim.Player().position, {0, 1.05f, 10});
    Check(sim.FirePlayer(sim.Player().position, aim).fired, "rifle fires a round");
    sim.SelectWeapon(1); // SMG
    Check(sim.Player().ammo == 40, "new weapon has its own initial magazine");
    Check(sim.FirePlayer(sim.Player().position, aim).fired, "SMG fires independently");
    sim.SelectWeapon(0); // rifle
    Check(sim.Player().ammo == 29, "rifle magazine is preserved across weapon switch");
    sim.SelectWeapon(1);
    Check(sim.Player().ammo == 39, "SMG cannot regain ammunition by switching away");
    sim.SelectWeapon(900);
    Check(sim.Player().weaponIndex == 1, "invalid weapon selection leaves equipped weapon unchanged");
}

void TestShotgunAndProjectileWeaponsDamage() {
    auto s = Duel();
    s.bots[0].position = {0, 0, 3};
    s.bots[0].spawn = s.bots[0].position;
    Simulation shotgun(s);
    shotgun.SelectWeapon(5);
    const Vec3 aim = AimAt(shotgun.Player().position, {0, 1.05f, 3});
    Check(shotgun.FirePlayer(shotgun.Player().position, aim).hit, "shotgun pellets hit a close enemy");
    Check(shotgun.Bots()[0].health < 70.0f, "shotgun does meaningful multi-pellet close-range damage");

    s.bots[0].position.z = 8;
    s.bots[0].spawn.z = 8;
    Simulation rocket(s);
    rocket.SelectWeapon(6);
    const auto launched = rocket.FirePlayer(rocket.Player().position, AimAt(rocket.Player().position, {0, 1.05f, 8}));
    Check(launched.fired && !launched.hit, "launcher creates a projectile rather than instant damage");
    Check(rocket.Projectiles().size() == 1, "launcher tracks a real flying projectile");
    rocket.Tick(0.25f);
    Check(rocket.Bots()[0].health < 100.0f, "rocket explosion damages nearby enemy");
}

void TestObjectiveGuidedBotAndSpawn() {
    Scenario s{};
    s.player.position = {0, 1.65f, -20};
    BotState ally{};
    ally.team = Team::Blue;
    ally.position = {0, 0, -12};
    ally.spawn = ally.position;
    s.bots.push_back(ally);
    Simulation sim(s);
    sim.SetTeamObjective(Team::Blue, {0, 0, 12});
    sim.Tick(0.5f);
    Check(sim.Bots()[0].position.z > -12, "bot advances toward team-controlled objective without enemies");

    s.player.health = 0;
    s.player.respawnTime = 0.2f;
    Simulation respawn(s);
    respawn.SetRespawnPoint({11, 1.65f, -7});
    respawn.Tick(0.3f);
    Check(respawn.Player().position.x == 11 && respawn.Player().position.z == -7,
          "player respawns at selected friendly spawn point");
}

void TestObjectiveBotNavigatesAroundBarrier() {
    Scenario scenario;
    scenario.player.position = {0, 1.65f, -27};
    scenario.obstacles = {{{0, 2, 0}, {8, 4, 5}}};
    BotState ally;
    ally.team = Team::Blue;
    ally.position = {0, 0, -12};
    ally.spawn = ally.position;
    scenario.bots.push_back(ally);
    Simulation sim(scenario);
    sim.SetTeamObjective(Team::Blue, {0, 0, 12});
    sim.Tick(8.0f);
    const auto position = sim.Bots()[0].position;
    Check(position.z > 5.0f, "objective bot finds a route around a solid wall");
    Check(std::fabs(position.x) > 0.1f || position.z > 8.0f,
          "route crosses to the far side rather than pushing forever against cover");
}

void TestVehicleGunsAreDamagingAndRespectCover() {
    auto scenario = Duel();
    scenario.bots[0].health = 50;
    Simulation sim(scenario);
    const Vec3 origin{0, 1.65f, 0};
    const auto shot = sim.FireVehicleWeapon(origin, AimAt(origin, {0, 1.05f, 10}), 70);
    Check(shot.fired && shot.hit && shot.killed, "vehicle cannon damages a visible target");
    Simulation blocked(Duel(true));
    const auto wallShot = blocked.FireVehicleWeapon(origin, AimAt(origin, {0, 1.05f, 10}), 70);
    Check(wallShot.fired && !wallShot.hit && blocked.Bots()[0].health == 100,
          "vehicle gun cannot shoot through map cover");
    Simulation rocket(Duel());
    const auto launch = rocket.FireVehicleWeapon(origin, AimAt(origin, {0, 1.05f, 10}), 120, 5);
    Check(launch.fired && rocket.Projectiles().size() == 1, "vehicle rockets become tracked projectiles");
    rocket.Tick(0.3f);
    Check(rocket.Bots()[0].health < 100, "vehicle rocket explosion damages targets");
}

void TestNearbySquadCanReceiveOrder() {
    Scenario scenario;
    scenario.player.position = {0, 1.65f, -20};
    for (int n = 0; n < 5; ++n) {
        BotState ally;
        ally.team = Team::Blue;
        ally.position = {static_cast<float>(n*2), 0, -16};
        ally.spawn = ally.position;
        scenario.bots.push_back(ally);
    }
    Simulation sim(scenario);
    Check(sim.CommandSquad({0, 0, 10}, 25.0f, 3) == 3,
          "squad command recruits up to requested number of nearby allied bots");
    int ordered = 0;
    for (const auto& bot : sim.Bots()) if (bot.hasSquadOrder) ++ordered;
    Check(ordered == 3, "squad orders leave nonselected bots independent");
    const float oldPosition = sim.Bots()[0].position.z;
    sim.Tick(0.5f);
    Check(sim.Bots()[0].position.z > oldPosition, "ordered allied squad advances to requested position");
    sim.ClearSquadOrders();
    for (const auto& bot : sim.Bots()) Check(!bot.hasSquadOrder, "squad order can be cleared");
}

void TestVisibleEnemyWinsOverHiddenCloserEnemy() {
    Scenario s;
    s.player.position={0,1.65f,10};
    s.obstacles={{{2,1.5f,0},{.5f,3,2}}};
    BotState observer;
    observer.position=observer.spawn={0,0,0};
    BotState decoy;
    decoy.team=Team::Blue;
    decoy.position=decoy.spawn={4,0,0};
    s.bots={observer,decoy};
    Simulation sim(s);
    sim.Tick(.08f);
    Check(sim.Player().health==100, "bot does not fire instantly at newly exposed player");
    sim.Tick(.40f);
    Check(sim.Player().health<100 && sim.Bots()[1].health==100,
          "bot targets visible enemy rather than closer enemy behind a wall");
}

void TestCharacterBodiesAndSeparation() {
    Scenario s;
    s.player.position={0,1.65f,0};
    BotState ally;
    ally.team=Team::Blue;
    ally.position=ally.spawn={0,0,2};
    s.bots={ally};
    Simulation sim(s);
    sim.MovePlayer({0,0,3});
    Check(sim.Player().position.z<1.2f, "on-foot player cannot pass through an active bot");
    sim.SetPlayerBodyEnabled(false);
    sim.MovePlayer({0,0,3});
    Check(sim.Player().position.z>3.5f, "seated players do not use on-foot collision");
    sim.SetPlayerBodyEnabled(true);
    sim.SetPlayerPosition({0,1.65f,2});
    sim.MovePlayer({1,0,0});
    Check(sim.Player().position.x>.95f, "player can exit an overlapping spawn");
    sim.SetPlayerPosition({0,3.8f,0});
    sim.MovePlayer({0,0,3});
    Check(sim.Player().position.z>2.95f, "sufficient vertical clearance bypasses bot bodies");

    s.player.position={0,1.65f,-20};
    s.bots.push_back(ally);
    s.bots[1].position=s.bots[1].spawn={0,0,3};
    Simulation squad(s);
    squad.SetTeamObjective(Team::Blue,{0,0,12});
    for (int n=0;n<150;++n) {
        squad.Tick(1.0f/60);
        Check(Length(Subtract(squad.Bots()[0].position,squad.Bots()[1].position))>.87f,
              "advancing bots do not enter each other's body space");
    }
    const auto front=squad.Bots()[1].position;
    Check(front.z>9, "body collision and separation still allow objective advances");
}

void TestTeamObjectiveSectors() {
    Scenario s;
    s.player.position={0,1.65f,-22};
    for (int i=0;i<3;++i) {
        BotState ally;
        ally.team=Team::Blue;
        ally.position=ally.spawn={static_cast<float>(i*3-3),0,-7};
        s.bots.push_back(ally);
    }
    const std::vector<Vec3> objectives={{-12,0,9},{0,0,12},{12,0,9}};
    Simulation sim(s);
    sim.SetTeamObjectives(Team::Blue,objectives);
    sim.Tick(5.0f);
    for (size_t i=0;i<objectives.size();++i)
        Check(Length(Subtract(sim.Bots()[i].position,objectives[i]))<1.3f,
              "team members advance to different stable objective sectors");
}

void TestBreakableCoverChangesCollisionAndSight() {
    Scenario s;
    s.player.position={0,1.65f,-7};
    s.obstacles.push_back({{0,.9f,0},{2,1.8f,1},50.f});
    s.obstacles.push_back({{8,1,0},{2,2,2},0.f});
    Simulation sim(s);
    Check(!sim.CanOccupy(0,0)&&!sim.LineOfSight({0,1,-7},{0,1,6}),"intact cover is solid and opaque");
    sim.FireVehicleWeapon({0,1,-7},{0,0,1},30,0,Team::Blue);
    Check(sim.Obstacles().size()==2,"first protected hit doesn't erase the cover");
    sim.FireVehicleWeapon({0,1,-7},{0,0,1},30,0,Team::Blue);
    Check(sim.CanOccupy(0,0)&&sim.LineOfSight({0,1,-7},{0,1,6}),"destroyed cover opens a real passage");
    Check(sim.LastCoverEvent()==1&&sim.Obstacles().size()==1,"only the breakable item emits a destruction event");
    sim.FireVehicleWeapon({8,1,-7},{0,0,1},999,0,Team::Blue);
    Check(!sim.CanOccupy(8,0)&&sim.LastCoverEvent()==1,"structural concrete remains solid");
    Check(sim.LastShotEvent()==3,"fire sound events follow actual resolved shots");
}
void TestRaisedFloorElevationAndRayOcclusion() {
    Scenario s;
    s.floor=[](float,float z){return std::max(0.f,3.f-.3f*std::fabs(z));};
    Simulation sim(s);
    sim.SetPlayerPosition({0,1.65f,0});sim.SetPlayerElevation(.15f);
    Check(std::fabs(sim.Player().position.y-4.8f)<.002f,"standing and jumping lift relative to terrain");
    Check(!sim.LineOfSight({0,1,-8},{0,1,8})&&sim.LineOfSight({0,4,-8},{0,4,8}),"hill blocks low sight but not high sight");
}

void TestUnifiedTraceCannotHitVehicleAndInfantryWithOneRay() {
    Scenario scene;
    scene.player.position={0,1.65f,-8};
    auto enemy=BotState{};enemy.team=Team::Red;enemy.position={0,0,9};enemy.spawn=enemy.position;
    scene.bots.push_back(enemy);
    Simulation sim(scene);
    sim.SetVehicleTarget(4,{{0,1.4f,1},2,Team::Red,true});
    const auto direct=sim.FireVehicleWeapon({0,1.4f,-8},{0,0,1},25,0,Team::Blue);
    Check(direct.hitVehicleIndex==4&&direct.hitBotIndex<0&&sim.Bots()[0].health==100,"the nearest vehicle blocks the infantry target");
    Check(sim.TakeVehicleDamage(4)==25&&sim.TakeVehicleDamage(4)==0,"damage events are consumed exactly once");
    const auto infantry=sim.FireVehicleWeapon({0,1.4f,4},{0,0,1},25,0,Team::Blue);
    Check(infantry.hitBotIndex==0&&infantry.hitVehicleIndex<0,"a later ray with unobstructed infantry hits that target");
}

} // namespace

int main() {
    TestAmmoAndCooldown();
    TestReloadAndEmptyMagazine();
    TestWallBlocksShooting();
    TestKillAndScore();
    TestVisibleBotPartsAreHittable();
    TestPlayerCollisionAndMapLimits();
    TestBotFightingAndRespawn();
    TestAlliesNeverDamagePlayer();
    TestPlayerRespawn();
    TestScreenConsistentCameraControls();
    TestJumpElevationAffectsEnemyVisibility();
    TestWeaponsRetainTheirOwnMagazines();
    TestShotgunAndProjectileWeaponsDamage();
    TestObjectiveGuidedBotAndSpawn();
    TestObjectiveBotNavigatesAroundBarrier();
    TestVehicleGunsAreDamagingAndRespectCover();
    TestNearbySquadCanReceiveOrder();
    TestVisibleEnemyWinsOverHiddenCloserEnemy();
    TestCharacterBodiesAndSeparation();
    TestTeamObjectiveSectors();
    TestBreakableCoverChangesCollisionAndSight();
    TestRaisedFloorElevationAndRayOcclusion();
    TestUnifiedTraceCannotHitVehicleAndInfantryWithOneRay();
    if (failures) {
        std::cerr << failures << " tests failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All simulation tests passed\n";
    return EXIT_SUCCESS;
}
