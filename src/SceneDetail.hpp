#pragma once

namespace fieldlite {

enum class SceneDetail { Low=0, Medium=1, Standard=Medium, High=2, Ultra=3 };

struct SceneBudget {
    int groundPatchSamples;
    int treeSamples;
    unsigned scenerySamples;
    bool buildingTrim;
    float troopLod;
    bool softContact;
};
constexpr SceneBudget BudgetFor(SceneDetail detail) {
    switch (detail) {
        case SceneDetail::Low: return {0, 12, 42, false, 25.0f, false};
        case SceneDetail::Medium: return {50, 28, 150, true, 39.0f, true};
        case SceneDetail::High: return {80, 46, 220, true, 58.0f, true};
        case SceneDetail::Ultra: return {112, 62, 290, true, 85.0f, true};
    }
    return {50, 28, 150, true, 39.0f, true};
}
constexpr int PresetIndex(SceneDetail detail) { return static_cast<int>(detail); }
constexpr SceneDetail PresetFromIndex(int index) {
    return index>=0 && index<=3 ? static_cast<SceneDetail>(index) : SceneDetail::Medium;
}

} // namespace fieldlite
