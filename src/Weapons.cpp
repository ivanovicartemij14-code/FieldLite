#include "Weapons.hpp"

#include <cmath>
#include <cstdint>

namespace fieldlite {
namespace {

// Original, approximate arcade balance values: not extracted from another game.
constexpr WeaponSpec kWeapons[] = {
    // Name             mag  spare damage delay reload range cone    pellets speed splash auto
    {"Assault Rifle",    30, 120,  36.0f, 0.13f, 1.65f, 145.0f, 0.012f, 1,  0.0f, 0.0f, true},
    {"SMG",              40, 160,  14.0f, 0.07f, 1.60f,  90.0f, 0.032f, 1,  0.0f, 0.0f, true},
    {"Pistol",           15,  60,  27.0f, 0.22f, 1.35f,  80.0f, 0.022f, 1,  0.0f, 0.0f, false},
    {"Sniper Rifle",      5,  30,  92.0f, 1.10f, 2.50f, 280.0f, 0.003f, 1,  0.0f, 0.0f, false},
    {"LMG",              80, 240,  19.0f, 0.10f, 4.20f, 160.0f, 0.040f, 1,  0.0f, 0.0f, true},
    {"Shotgun",           8,  48,  10.0f, 0.78f, 2.80f,  48.0f, 0.085f, 8,  0.0f, 0.0f, false},
    {"Rocket Launcher",   1,   8, 120.0f, 1.20f, 3.00f, 185.0f, 0.012f, 1, 48.0f, 5.5f, false},
};

constexpr int kWeaponCount = static_cast<int>(sizeof(kWeapons) / sizeof(kWeapons[0]));
constexpr float kTwoPi = 6.2831853071795864769f;

float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

Vec3 Cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x};
}

Vec3 Unit(Vec3 v) {
    const float squared = Dot(v, v);
    if (!(squared > 0.0f) || !std::isfinite(squared)) return {0.0f, 0.0f, 1.0f};
    const float invLength = 1.0f / std::sqrt(squared);
    return {v.x * invLength, v.y * invLength, v.z * invLength};
}

std::uint32_t NextRandom(std::uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

float Random01(std::uint32_t& state) {
    // Top 24 bits map to [0, 1), the precision of a 32-bit float mantissa.
    return static_cast<float>(NextRandom(state) >> 8) * (1.0f / 16777216.0f);
}

} // namespace

const WeaponSpec& GetWeaponSpec(WeaponId id) {
    const int index = static_cast<int>(id);
    return kWeapons[index >= 0 && index < kWeaponCount ? index : 0];
}

int WeaponCount() { return kWeaponCount; }

Vec3 ApplySpread(Vec3 forward, const WeaponSpec& spec, unsigned int seed) {
    const Vec3 axis = Unit(forward);
    if (!(spec.spreadRadians > 0.0f) || !std::isfinite(spec.spreadRadians)) return axis;

    // A local PRNG gives identical trajectories without global RNG state.
    std::uint32_t state = static_cast<std::uint32_t>(seed) ^ 0x9E3779B9u;
    if (state == 0u) state = 0xA341316Cu;
    const float azimuth = kTwoPi * Random01(state);
    const float deviation = spec.spreadRadians * std::sqrt(Random01(state));

    // Use a nonparallel reference axis so vertical shots are stable too.
    const Vec3 reference = std::fabs(axis.y) < 0.99f
                               ? Vec3{0.0f, 1.0f, 0.0f}
                               : Vec3{1.0f, 0.0f, 0.0f};
    const Vec3 tangent = Unit(Cross(reference, axis));
    const Vec3 bitangent = Cross(axis, tangent);

    const float radial = std::sin(deviation);
    const float axial = std::cos(deviation);
    return Unit({axis.x * axial + radial * (tangent.x * std::cos(azimuth) + bitangent.x * std::sin(azimuth)),
                 axis.y * axial + radial * (tangent.y * std::cos(azimuth) + bitangent.y * std::sin(azimuth)),
                 axis.z * axial + radial * (tangent.z * std::cos(azimuth) + bitangent.z * std::sin(azimuth))});
}

} // namespace fieldlite
