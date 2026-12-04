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
    // Additional fictional arcade profiles, not real-world specifications.
    {"AK-74M", 32, 96, 34.0000f, 0.1390f, 1.9600f, 141.0000f, 0.0180f, 1, 0, 0, true},
    {"AK-12", 29, 87, 32.0000f, 0.1180f, 1.8500f, 138.0000f, 0.0160f, 1, 0, 0, true},
    {"M4A1", 31, 93, 30.0000f, 0.1050f, 1.6700f, 130.0000f, 0.0190f, 1, 0, 0, true},
    {"HK416", 33, 99, 33.0000f, 0.1220f, 1.8200f, 152.0000f, 0.0150f, 1, 0, 0, true},
    {"SCAR-L", 28, 84, 39.0000f, 0.1540f, 2.1300f, 158.0000f, 0.0140f, 1, 0, 0, true},
    {"AUG", 35, 105, 29.0000f, 0.1160f, 2.0500f, 149.0000f, 0.0130f, 1, 0, 0, true},
    {"FAMAS", 27, 81, 27.0000f, 0.0890f, 2.1500f, 128.0000f, 0.0260f, 1, 0, 0, true},
    {"G36C", 34, 102, 31.0000f, 0.1120f, 1.7700f, 125.0000f, 0.0210f, 1, 0, 0, true},
    {"MP5", 33, 99, 23.0000f, 0.0930f, 1.6300f, 92.0000f, 0.0260f, 1, 0, 0, true},
    {"MP7", 37, 111, 17.0000f, 0.0660f, 1.6900f, 98.0000f, 0.0310f, 1, 0, 0, true},
    {"P90", 48, 144, 19.0000f, 0.0820f, 2.2200f, 89.0000f, 0.0280f, 1, 0, 0, true},
    {"UMP45", 28, 84, 30.0000f, 0.1310f, 1.8600f, 91.0000f, 0.0240f, 1, 0, 0, true},
    {"PP-19 Vityaz", 36, 108, 22.0000f, 0.0790f, 1.9100f, 102.0000f, 0.0290f, 1, 0, 0, true},
    {"Vector", 24, 72, 18.0000f, 0.0590f, 2.0700f, 77.0000f, 0.0340f, 1, 0, 0, true},
    {"PKM", 72, 216, 27.0000f, 0.1380f, 3.8000f, 146.0000f, 0.0340f, 1, 0, 0, true},
    {"M249", 87, 261, 20.0000f, 0.0940f, 4.0000f, 155.0000f, 0.0340f, 1, 0, 0, true},
    {"RPK-74", 53, 159, 26.0000f, 0.1230f, 2.9500f, 151.0000f, 0.0290f, 1, 0, 0, true},
    {"MG3", 66, 198, 17.0000f, 0.0690f, 4.3000f, 136.0000f, 0.0470f, 1, 0, 0, true},
    {"SVD", 11, 44, 62.0000f, 0.3600f, 2.1500f, 205.0000f, 0.0070f, 1, 0, 0, false},
    {"M24", 6, 24, 89.0000f, 0.9100f, 2.5500f, 245.0000f, 0.0040f, 1, 0, 0, false},
    {"AWM", 4, 16, 105.0000f, 1.2500f, 2.8100f, 265.0000f, 0.0035f, 1, 0, 0, false},
    {"M110", 14, 56, 54.0000f, 0.3000f, 2.4000f, 198.0000f, 0.0090f, 1, 0, 0, false},
    {"SCAR-H", 13, 52, 49.0000f, 0.2510f, 2.3100f, 184.0000f, 0.0110f, 1, 0, 0, false},
    {"Remington 870", 7, 28, 14.0000f, 0.8600f, 2.3400f, 48.0000f, 0.0700f, 7, 0, 0, false},
    {"Benelli M4", 9, 36, 12.0000f, 0.4900f, 2.7000f, 44.0000f, 0.0780f, 7, 0, 0, false},
    {"Saiga-12", 11, 44, 9.0000f, 0.3170f, 2.5000f, 41.0000f, 0.0960f, 6, 0, 0, false},
    {"Glock 17", 17, 68, 23.0000f, 0.1920f, 1.2900f, 67.0000f, 0.0230f, 1, 0, 0, false},
    {"M1911", 8, 32, 41.0000f, 0.2880f, 1.5700f, 70.0000f, 0.0210f, 1, 0, 0, false},
    {"Beretta M9", 16, 64, 29.0000f, 0.2280f, 1.4300f, 74.0000f, 0.0200f, 1, 0, 0, false},
    {"Desert Eagle", 7, 28, 58.0000f, 0.4550f, 1.8900f, 89.0000f, 0.0360f, 1, 0, 0, false},
#define FIELDLITE_ITEM(name, art, role, mag, spare, power, delay, reload, range, spread, pellets, projectile, splash, automatic) \
    {name,mag,spare,power,delay,reload,range,spread,pellets,projectile,splash,automatic},
#include "ExpansionArsenal.inc"
#undef FIELDLITE_ITEM
};

constexpr int kWeaponCount = static_cast<int>(sizeof(kWeapons) / sizeof(kWeapons[0]));
static_assert(kWeaponCount==kGameWeaponCount);
constexpr WeaponClass kExpansionClasses[]={
#define FIELDLITE_ITEM(name, art, role, ...) WeaponClass::role,
#include "ExpansionArsenal.inc"
#undef FIELDLITE_ITEM
};
static_assert(sizeof(kExpansionClasses)/sizeof(kExpansionClasses[0])==kWeaponCount-37);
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

WeaponClass ClassOf(WeaponId id) {
    constexpr WeaponClass old[]={WeaponClass::Assault,WeaponClass::Submachine,WeaponClass::Sidearm,
        WeaponClass::Precision,WeaponClass::Support,WeaponClass::Shotgun,WeaponClass::Launcher};
    const int i=static_cast<int>(id);
    if(i<0||i>=kWeaponCount) return WeaponClass::Assault;
    if(i<7) return old[i];
    if(i>=37) return kExpansionClasses[i-37];
    return i<15?WeaponClass::Assault:i<21?WeaponClass::Submachine:i<25?WeaponClass::Support:
           i<30?WeaponClass::Precision:i<33?WeaponClass::Shotgun:WeaponClass::Sidearm;
}
const char* ClassName(WeaponClass c) {
    constexpr const char* names[]={"ASSAULT","SMG","SUPPORT","PRECISION","SHOTGUN","SIDEARM","HEAVY"};
    return names[static_cast<int>(c)];
}
WeaponSpec ApplyGameAttachments(WeaponId id,WeaponOptions o,bool aiming) {
    auto spec=GetWeaponSpec(id);
    if (ClassOf(id)==WeaponClass::Launcher) return spec;
    if (o.largeMag) {spec.magazine += (spec.magazine+4)/5; spec.reloadSeconds*=1.17f;}
    if (o.grip) spec.spreadRadians*=.87f;
    if (o.quiet) {spec.range*=.86f;spec.spreadRadians*=.95f;}
    if(aiming) spec.spreadRadians *= o.optic==Optic::Scope?.60f:o.optic!=Optic::Iron?.72f:.82f;
    return spec;
}
float GameAimFov(WeaponId id,WeaponOptions o) {
    if(o.optic==Optic::Scope && ClassOf(id)!=WeaponClass::Launcher)return 33.0f;
    if(o.optic==Optic::Holographic)return 45.0f;
    return ClassOf(id)==WeaponClass::Precision?43.0f:53.0f;
}
float GameVisualKick(WeaponId id) {
    const auto& s=GetWeaponSpec(id);
    return .35f+s.damage*.0085f+s.fireInterval*.19f+(s.pellets>1?.26f:0.0f);
}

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
