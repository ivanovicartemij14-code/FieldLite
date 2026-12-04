#pragma once
#include "SceneDetail.hpp"
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <istream>

namespace fieldlite {
struct GraphicsPreferences {
    SceneDetail detail=SceneDetail::Medium;
    bool sunShadows=true;
    bool waterReflections=true;
    float hudScale=1, hudOpacity=.9f;
    bool hudVisible=true, minimap=true, compass=true, feed=true, cameraShake=true;
    int mouse=6, fov=76;
    float adsSensitivity=.66f;
    bool uiMotion=true,weatherFlashes=false;
    float uiScale=1.f;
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
    float scale=1, alpha=.9f, ads=.66f;
    int hud=1,map=1,compass=1,feed=1,shake=1,mouse=6;
    if(f>>scale>>alpha>>hud>>map>>compass>>feed>>shake>>mouse>>ads) {
        result.hudScale=std::isfinite(scale)?std::clamp(scale,.7f,1.3f):1.0f;
        result.hudOpacity=std::isfinite(alpha)?std::clamp(alpha,.35f,1.0f):.9f;
        result.hudVisible=hud!=0; result.minimap=map!=0; result.compass=compass!=0;
        result.feed=feed!=0; result.cameraShake=shake!=0;
        result.mouse=std::clamp(mouse,1,10);
        result.adsSensitivity=std::isfinite(ads)?std::clamp(ads,.25f,1.0f):.66f;
    }
    int motion=1; float ui=1;
    if(f>>motion>>ui) { result.uiMotion=motion!=0; result.uiScale=std::isfinite(ui)?std::clamp(ui,.85f,1.15f):1.f; }
    int fov=76; if(f>>fov) result.fov=std::clamp(fov,60,100);
    int flashes=0;if(f>>flashes)result.weatherFlashes=flashes==1;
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
                               <<' '<<int(options.waterReflections)<<' '<<options.hudScale<<' '<<options.hudOpacity
                               <<' '<<int(options.hudVisible)<<' '<<int(options.minimap)
                               <<' '<<int(options.compass)<<' '<<int(options.feed)
                               <<' '<<int(options.cameraShake)<<' '<<options.mouse
                               <<' '<<options.adsSensitivity<<' '<<int(options.uiMotion)<<' '<<options.uiScale<<' '<<options.fov<<' '<<int(options.weatherFlashes)<<'\n';
}
}
