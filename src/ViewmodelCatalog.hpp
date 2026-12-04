#pragma once
#include "Weapons.hpp"
#include <array>

namespace fieldlite {
// Original visual proxies from a CC0 game-art set. The display name indexes an
// arcade profile; the proxy is not represented as a scan of the real product.
inline constexpr std::array<const char*,kGameWeaponCount> kViewKeys{{
    "assaultrifle_1","submachinegun_1","pistol_5","sniperrifle_1","support-harrison","shotgun_shortstock","",
    "assaultrifle_5","assaultrifle_4","assaultrifle2_2","assaultrifle2_4","assaultrifle2_1","bullpup_1","bullpup_2","assaultrifle2_3",
    "submachinegun_4","submachinegun_3","bullpup_3","submachinegun_5","submachinegun_2","submachinegun_1",
    "assaultrifle_1","support-harrison","assaultrifle_3","sniperrifle_1",
    "sniperrifle_6","sniperrifle_2","sniperrifle_3","sniperrifle_5","sniperrifle_4",
    "shotgun_2","shotgun_1","shotgun_3",
    "pistol_4","pistol_1","pistol_2","pistol_6",
#define FIELDLITE_ITEM(name, art, role, ...) art,
#include "ExpansionArsenal.inc"
#undef FIELDLITE_ITEM
}};

inline int ViewmodelScaleRank(int id) {
    switch (ClassOf(static_cast<WeaponId>(id))) {
        case WeaponClass::Sidearm: return 0;
        case WeaponClass::Submachine: return 1;
        case WeaponClass::Assault: return 2;
        case WeaponClass::Shotgun: return 3;
        case WeaponClass::Precision: return 4;
        case WeaponClass::Support: return 4;
        case WeaponClass::Launcher: return 4;
    }
    return 2;
}
}
