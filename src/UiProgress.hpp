#pragma once
#include "GraphicsPreferences.hpp"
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
}
