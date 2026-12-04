#include "SceneDetail.hpp"
#include "GraphicsPreferences.hpp"
#include <sstream>
#include <iostream>

int main() {
    using namespace fieldlite;
    const auto normal = BudgetFor(SceneDetail::Standard);
    const auto low = BudgetFor(SceneDetail::Low);
    if (!(normal.groundPatchSamples == 50 && normal.treeSamples == 28 &&
          normal.scenerySamples == 150 && normal.buildingTrim)) {
        std::cerr << "standard lost the original detail budget\n";
        return 1;
    }
    if (!(low.groundPatchSamples < normal.groundPatchSamples &&
          low.treeSamples > 0 && low.treeSamples < normal.treeSamples &&
          low.scenerySamples > 0 && low.scenerySamples < normal.scenerySamples/2 &&
          !low.buildingTrim)) {
        std::cerr << "low mode must reduce decorative geometry while retaining some scenery\n";
        return 1;
    }
    const auto high = BudgetFor(SceneDetail::High);
    const auto ultra = BudgetFor(SceneDetail::Ultra);
    if (high.treeSamples <= normal.treeSamples || ultra.troopLod <= high.troopLod ||
        high.troopLod <= normal.troopLod || !ultra.softContact || low.softContact ||
        PresetFromIndex(9) != SceneDetail::Medium || PresetIndex(SceneDetail::Ultra) != 3) return 1;
    std::istringstream legacy("2");
    const auto old=ReadGraphicsPreferences(legacy);
    if (old.detail!=SceneDetail::High || !old.sunShadows || !old.waterReflections) return 1;
    std::istringstream toggles("3 0 1");
    const auto now=ReadGraphicsPreferences(toggles);
    if (now.detail!=SceneDetail::Ultra || now.sunShadows || !now.waterReflections) return 1;
    std::istringstream invalid("14 7 0");
    const auto fallback=ReadGraphicsPreferences(invalid);
    if (fallback.detail!=SceneDetail::Medium || !fallback.sunShadows || fallback.waterReflections) return 1;
    return 0;
}
