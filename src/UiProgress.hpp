#pragma once
#include "GraphicsPreferences.hpp"
#include "Simulation.hpp"
#include <array>
namespace flui {
struct Career {
    int rounds=0, wins=0, kills=0, deaths=0;
};
inline Career ReadCareer(std::istream& f) {
    Career c;
    if(!(f>>c.rounds>>c.wins>>c.kills>>c.deaths)) return {};
    if(c.rounds<0||c.wins<0||c.wins>c.rounds||c.kills<0||c.deaths<0) return {};
    return c;
}
inline Career LoadCareer() {
    const auto path=fieldlite::PreferencesFile();
    if(path.empty()) return {};
    std::ifstream f(path.parent_path()/"career.cfg");
    return ReadCareer(f);
}
inline void SaveCareer(const Career& c) {
    auto root=fieldlite::PreferencesFile();
    if(root.empty()) return;
    root=root.parent_path();
    std::error_code ec;
    std::filesystem::create_directories(root,ec);
    if(!ec)std::ofstream(root/"career.cfg")<<c.rounds<<' '<<c.wins<<' '<<c.kills<<' '<<c.deaths<<'\n';
}
using KitBank=std::array<fieldlite::WeaponOptions,fieldlite::kGameWeaponCount>;
inline KitBank ReadKits(std::istream& f) {
    KitBank kits{};
    int idx=0,optic=0,quiet=0,grip=0,mag=0,paint=0;
    while(f>>idx>>optic>>quiet>>grip>>mag>>paint) {
        if(idx<0||idx>=int(kits.size())||optic<0||optic>3||paint<0||paint>3||
           (quiet!=0&&quiet!=1)||(grip!=0&&grip!=1)||(mag!=0&&mag!=1))continue;
        kits[idx]={static_cast<fieldlite::Optic>(optic),quiet!=0,grip!=0,mag!=0,paint};
    }
    return kits;
}
inline KitBank LoadKits() {
    const auto path=fieldlite::PreferencesFile();
    if(path.empty()) return {};
    std::ifstream f(path.parent_path()/"loadouts.cfg");
    return ReadKits(f);
}
inline void SaveKits(const KitBank& kits) {
    const auto path=fieldlite::PreferencesFile();
    if(path.empty())return;
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(),ec);
    if(ec)return;
    std::ofstream out(path.parent_path()/"loadouts.cfg");
    for(size_t i=0;i<kits.size();++i) {
        const auto& k=kits[i];
        out<<i<<' '<<int(k.optic)<<' '<<k.quiet<<' '<<k.grip<<' '<<k.largeMag<<' '<<k.paint<<'\n';
    }
}
}
