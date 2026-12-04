#pragma once
#include "SceneDetail.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <istream>

namespace fieldlite {
struct GraphicsPreferences {
    SceneDetail detail=SceneDetail::Medium;
    bool sunShadows=true;
    bool waterReflections=true;
};

inline std::filesystem::path PreferencesFile() {
    namespace fs = std::filesystem;
#ifdef _WIN32
    if (const char* d = std::getenv("LOCALAPPDATA"); d && *d) return fs::path(d)/"FieldLite"/"graphics.cfg";
#else
    if (const char* d = std::getenv("XDG_CONFIG_HOME"); d && *d) return fs::path(d)/"FieldLite"/"graphics.cfg";
    if (const char* d = std::getenv("HOME"); d && *d) return fs::path(d)/".config"/"FieldLite"/"graphics.cfg";
#endif
    return {};
}

inline GraphicsPreferences ReadGraphicsPreferences(std::istream& f) {
    GraphicsPreferences result;
    int index=1,shadow=1,water=1;
    if (f>>index) result.detail=PresetFromIndex(index);
    if ((f>>shadow) && (shadow==0 || shadow==1)) result.sunShadows=shadow!=0;
    if ((f>>water) && (water==0 || water==1)) result.waterReflections=water!=0;
    return result;
}
inline GraphicsPreferences LoadGraphicsPreferences() {
    std::ifstream f(PreferencesFile());
    return ReadGraphicsPreferences(f);
}
inline void SaveGraphicsPreferences(const GraphicsPreferences& options) {
    const auto path=PreferencesFile();
    if (path.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(),ec);
    if (!ec) std::ofstream(path)<<PresetIndex(options.detail)<<' '<<int(options.sunShadows)
                               <<' '<<int(options.waterReflections)<<'\n';
}
}
