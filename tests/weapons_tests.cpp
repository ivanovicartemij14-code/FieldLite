#include "Weapons.hpp"
#include "ViewmodelCatalog.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <set>
#include <string>
#include <array>
#include <tuple>

using namespace fieldlite;

namespace {

int failures = 0;

void Check(bool condition, const std::string& message) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

float Dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

float Magnitude(Vec3 v) {
    return std::sqrt(Dot(v, v));
}

bool Near(float a, float b, float tolerance = 0.00001f) {
    return std::fabs(a - b) < tolerance;
}

void TestSevenPlayableWeapons() {
    Check(WeaponCount() == 67, "catalog adds thirty original arcade profiles without removing the previous thirty-seven");
    const WeaponId ids[] = {WeaponId::Rifle, WeaponId::SMG, WeaponId::Pistol,
                            WeaponId::Sniper, WeaponId::LMG, WeaponId::Shotgun,
                            WeaponId::Launcher};
    std::set<std::string> names;
    for (WeaponId id : ids) {
        const WeaponSpec& weapon = GetWeaponSpec(id);
        Check(weapon.name != nullptr && weapon.name[0] != '\0',
              "each weapon has a readable name");
        if (weapon.name) names.insert(weapon.name);
        Check(weapon.magazine > 0, "each weapon has a usable magazine");
        Check(weapon.reserve >= weapon.magazine, "each weapon starts with reserve ammunition");
        Check(weapon.damage > 0.0f, "each weapon can inflict damage");
        Check(weapon.fireInterval > 0.0f, "each weapon has positive shot interval");
        Check(weapon.reloadSeconds > 0.0f, "each weapon has positive reload duration");
        Check(weapon.range > 0.0f, "each weapon has positive effective range");
        Check(weapon.spreadRadians >= 0.0f && weapon.spreadRadians < 0.5f,
              "each weapon has a plausible spread cone");
        Check(weapon.pellets > 0, "each weapon fires at least one pellet or projectile");
        Check(weapon.projectileSpeed >= 0.0f, "projectile speed is nonnegative");
        Check(weapon.splashRadius >= 0.0f, "splash radius is nonnegative");
    }
    Check(names.size() == 7, "every weapon has a distinct name");
}

void TestNewLoadouts() {
    std::set<std::string> names, originalArt, art;
    std::set<std::tuple<int,float,float,float,float,float,int,bool>> arcadeSignatures;
    std::array<int,7> classCounts{};
    for(int id=0;id<WeaponCount();++id) {
        const auto key=static_cast<WeaponId>(id);
        const auto& spec=GetWeaponSpec(key);
        names.insert(spec.name);
        if(id<37) originalArt.insert(kViewKeys[id]);
        else {
            art.insert(kViewKeys[id]);
            ++classCounts[static_cast<std::size_t>(ClassOf(key))];
            arcadeSignatures.emplace(spec.magazine,spec.damage,spec.fireInterval,spec.reloadSeconds,
                                     spec.range,spec.spreadRadians,spec.pellets,spec.automatic);
        }
        Simulation s=Simulation::CreateDefault();
        s.SelectWeapon(id);
        const int before=s.Player().ammo;
        const auto shot=s.FirePlayer(s.Player().position,{0,0,1});
        Check(shot.fired&&s.Player().ammo==before-1,"every profile consumes a round");
        WeaponOptions o; o.largeMag=true; o.optic=Optic::Dot; o.grip=true; o.quiet=true;
        const auto tuned=ApplyGameAttachments(key,o,true);
        s.EquipOptions(o);
        const int total=s.Player().ammo+s.Player().reserve;
        Check(s.ReloadPlayer(),"modified profile reloads");
        s.Tick(tuned.reloadSeconds+.06f);
        Check(s.Player().ammo==tuned.magazine&&s.Player().ammo+s.Player().reserve==total,
              "modifiers change capacity without spawning ammunition");
        if(id!=6) Check(tuned.magazine>spec.magazine&&tuned.spreadRadians<spec.spreadRadians,
                        "capacity and aiming modifiers affect the game");
    }
    Check(int(names.size())==WeaponCount(),"all named profiles are unique");
    Check(art.size()==30&&!art.count(""),"thirty distinct art keys for the expansion");
    for(const auto& key:art) Check(!originalArt.count(key),"expansion art does not reuse an old art key");
    Check(arcadeSignatures.size()==30,"expansion arcade profiles have unique gameplay values");
    for(std::size_t i=0;i<6;++i) Check(classCounts[i]>0,"every regular role has expansion entries");
}

void TestWeaponRolesAreDistinct() {
    const auto& rifle = GetWeaponSpec(WeaponId::Rifle);
    const auto& smg = GetWeaponSpec(WeaponId::SMG);
    const auto& pistol = GetWeaponSpec(WeaponId::Pistol);
    const auto& sniper = GetWeaponSpec(WeaponId::Sniper);
    const auto& lmg = GetWeaponSpec(WeaponId::LMG);
    const auto& shotgun = GetWeaponSpec(WeaponId::Shotgun);
    const auto& launcher = GetWeaponSpec(WeaponId::Launcher);

    Check(rifle.automatic && smg.automatic && lmg.automatic,
          "rifle, SMG and LMG support sustained fire");
    Check(!pistol.automatic && !sniper.automatic && !shotgun.automatic && !launcher.automatic,
          "precision and heavy weapons require distinct trigger presses");
    Check(smg.fireInterval < rifle.fireInterval && smg.range < rifle.range,
          "SMG trades range for fire rate");
    Check(sniper.range > rifle.range && sniper.damage > rifle.damage &&
              sniper.spreadRadians < rifle.spreadRadians,
          "sniper trades towards precision, range and damage");
    Check(lmg.magazine > rifle.magazine && lmg.reloadSeconds > rifle.reloadSeconds,
          "LMG trades reload time for a larger magazine");
    Check(shotgun.pellets > 1 && shotgun.range < rifle.range,
          "shotgun fires several short-range pellets");
    Check(launcher.splashRadius > 0.0f && launcher.projectileSpeed > 0.0f &&
              launcher.magazine < pistol.magazine,
          "launcher fires a limited number of explosive projectiles");
    Check(rifle.pellets == 1 && sniper.pellets == 1 && launcher.pellets == 1,
          "single-shot weapons don't unexpectedly multiply projectiles");
}

void TestSpreadIsDeterministicAndSeedSensitive() {
    const auto& smg = GetWeaponSpec(WeaponId::SMG);
    const Vec3 forward{0.3f, 0.4f, 0.5f};
    const Vec3 a = ApplySpread(forward, smg, 123456u);
    const Vec3 b = ApplySpread(forward, smg, 123456u);
    const Vec3 c = ApplySpread(forward, smg, 123457u);
    Check(a.x == b.x && a.y == b.y && a.z == b.z,
          "same forward direction and seed produce identical spread");
    Check(!Near(a.x, c.x, 0.0000001f) || !Near(a.y, c.y, 0.0000001f) ||
              !Near(a.z, c.z, 0.0000001f),
          "different seeds can produce different firing directions");
}

void TestSpreadIsNormalizedAndBounded() {
    const WeaponId ids[] = {WeaponId::Rifle, WeaponId::SMG, WeaponId::Pistol,
                            WeaponId::Sniper, WeaponId::LMG, WeaponId::Shotgun,
                            WeaponId::Launcher};
    const Vec3 input{3.0f, -4.0f, 12.0f};
    const Vec3 unitInput{3.0f / 13.0f, -4.0f / 13.0f, 12.0f / 13.0f};
    for (WeaponId id : ids) {
        const auto& spec = GetWeaponSpec(id);
        for (unsigned int seed = 0; seed < 512; ++seed) {
            const Vec3 shot = ApplySpread(input, spec, seed);
            Check(Near(Magnitude(shot), 1.0f, 0.00001f),
                  "spread always returns a normalized direction");
            Check(Dot(shot, unitInput) >= std::cos(spec.spreadRadians) - 0.00001f,
                  "shot direction stays inside specified cone");
        }
    }
}

void TestSpreadHandlesVerticalAndZeroCone() {
    WeaponSpec noSpread = GetWeaponSpec(WeaponId::Rifle);
    noSpread.spreadRadians = 0.0f;
    const Vec3 forward = ApplySpread({0.0f, 0.0f, 25.0f}, noSpread, 42u);
    Check(Near(forward.x, 0.0f) && Near(forward.y, 0.0f) && Near(forward.z, 1.0f),
          "zero-spread weapon preserves input direction after normalization");

    const Vec3 up = ApplySpread({0.0f, 1.0f, 0.0f}, GetWeaponSpec(WeaponId::Shotgun), 42u);
    Check(Near(Magnitude(up), 1.0f) &&
              Dot(up, {0.0f, 1.0f, 0.0f}) >=
                  std::cos(GetWeaponSpec(WeaponId::Shotgun).spreadRadians) - 0.00001f,
          "spread works for a vertical firing direction");

    const Vec3 zero = ApplySpread({0.0f, 0.0f, 0.0f}, noSpread, 42u);
    Check(Near(Magnitude(zero), 1.0f),
          "zero-length input still produces a safe unit direction");
}

} // namespace

int main() {
    TestSevenPlayableWeapons();
    TestWeaponRolesAreDistinct();
    TestNewLoadouts();
    TestSpreadIsDeterministicAndSeedSensitive();
    TestSpreadIsNormalizedAndBounded();
    TestSpreadHandlesVerticalAndZeroCone();
    if (failures) {
        std::cerr << failures << " weapon assertions failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All weapon tests passed\n";
    return EXIT_SUCCESS;
}
