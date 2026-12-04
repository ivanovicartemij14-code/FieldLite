#pragma once

#include "Simulation.hpp"

namespace fieldlite {

enum class WeaponId { Rifle=0,SMG,Pistol,Sniper,LMG,Shotgun,Launcher };
enum class WeaponClass { Assault, Submachine, Support, Precision, Shotgun, Sidearm, Launcher };
WeaponClass ClassOf(WeaponId id);
const char* ClassName(WeaponClass category);
float GameVisualKick(WeaponId id);


struct WeaponSpec {
    const char* name;
    int magazine;
    int reserve;
    float damage;
    float fireInterval;
    float reloadSeconds;
    float range;
    float spreadRadians;
    int pellets;
    float projectileSpeed;
    float splashRadius;
    bool automatic;
};

const WeaponSpec& GetWeaponSpec(WeaponId id);
WeaponSpec ApplyGameAttachments(WeaponId id,WeaponOptions options,bool aiming);
float GameAimFov(WeaponId id,WeaponOptions options);
int WeaponCount();

// Seeded, deterministic direction within the weapon's spread cone.
// Returns a unit vector; a zero forward vector falls back to +Z.
Vec3 ApplySpread(Vec3 forward, const WeaponSpec& spec, unsigned int seed);

} // namespace fieldlite
