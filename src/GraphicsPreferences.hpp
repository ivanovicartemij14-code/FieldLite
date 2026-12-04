#pragma once
#include "SceneDetail.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
namespace fieldlite {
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
inline SceneDetail LoadGraphicsPreset() {
    std::ifstream f(PreferencesFile());
    int index=1;
    if (!(f>>index)) return SceneDetail::Medium;
    return PresetFromIndex(index);
}
inline void SaveGraphicsPreset(SceneDetail preset) {
    const auto path=PreferencesFile();
    if (path.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(),ec);
    if (!ec) std::ofstream(path)<<PresetIndex(preset)<<'\n';
}
}
