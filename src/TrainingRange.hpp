#pragma once

#include <array>
#include "Simulation.hpp"

namespace fieldlite {

enum class TrainingDrill { Free, Timed, Movement };
enum class TrainingTargetKind { Static, Moving, PopUp };

struct TrainingTarget {
    Vec3 center{};            // Model/score center while visible.
    Vec3 base{};              // Fixed center used to draw the lane stand.
    float radius = 0.65f;     // Outer face radius; all distances are game units.
    bool active = false;
    float flash = 0.0f;       // A short positive value on a reacted target.
    TrainingTargetKind kind = TrainingTargetKind::Static;
};

struct TrainingGate {
    Vec3 center{};
    float radius = 1.0f;
    bool needsVault = false;
    const char* label = "";
};

struct TrainingStats {
    int shots = 0;
    int hits = 0;
    int targetsHit = 0;
    int score = 0;
    int streak = 0;
    int bestStreak = 0;
    int gatesCleared = 0;
    float timeRemaining = 0.0f;
    float elapsed = 0.0f;
    bool complete = false;

    float Accuracy() const { return shots>0 ? static_cast<float>(hits)/shots : 0.0f; }
};

class TrainingRange {
public:
    static constexpr int TargetCount = 12;
    static constexpr int GateCount = 6;
    static constexpr float MapHalfSize = 46.0f;
    static constexpr float TimedLimit = 45.0f;
    static constexpr float MovementLimit = 55.0f;

    TrainingRange() { Start(TrainingDrill::Free); }
    static Scenario MakeScenario();
    static Vec3 Spawn() { return {0,1.65f,-34.0f}; }

    void Start(TrainingDrill drill);
    void Restart() { Start(drill_); }
    void Tick(float dt, Vec3 playerPosition, bool vaulting);
    int RegisterShot(Vec3 origin,const ShotResult& shot,bool projectile=false);
    int RegisterBlast(Vec3 point,float radius);

    TrainingDrill Drill() const { return drill_; }
    const TrainingStats& Stats() const { return stats_; }
    const std::array<TrainingTarget,TargetCount>& Targets() const { return targets_; }
    const std::array<TrainingGate,GateCount>& Gates() const { return gates_; }

private:
    void RefreshTargets(float dt);
    void React(int index, float centrality);
    void HitAttempt();

    TrainingDrill drill_ = TrainingDrill::Free;
    TrainingStats stats_{};
    std::array<TrainingTarget,TargetCount> targets_{};
    std::array<TrainingGate,GateCount> gates_{};
    std::array<float,TargetCount> respawn_{};
    int pendingProjectiles_ = 0;
};

} // namespace fieldlite
