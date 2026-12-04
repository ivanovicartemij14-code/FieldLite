#include "SceneDetail.hpp"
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
    return 0;
}
