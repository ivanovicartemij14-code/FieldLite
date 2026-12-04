#pragma once

#include <algorithm>
#include <cmath>

namespace fieldlite {

class DemoTimeline {
public:
    static constexpr float kWarmupSeconds = 8.0f;
    explicit DemoTimeline(bool enabled) : practice_(enabled ? kWarmupSeconds : 0.0f) {}
    float PracticeRemaining() const { return practice_; }
    bool CombatReady() const { return practice_ <= 0.0f; }

    // Consume the practice interval first; return the portion for combat.
    float Advance(float dt) {
        if (!std::isfinite(dt) || dt <= 0.0f) return 0.0f;
        const float practiceStep = std::min(dt, practice_);
        practice_ -= practiceStep;
        return dt-practiceStep;
    }

private:
    float practice_;
};

} // namespace fieldlite
