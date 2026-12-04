#pragma once

#include "Simulation.hpp"

#include <string>
#include <vector>

namespace fieldlite {

enum class MatchMode { Battle, Skirmish, Hardpoint };
enum class MatchEndReason { None, ScoreLimit, ControlDrain, CasualtyDrain, TimeLimit };

struct MatchOutcome {
    int winner = -1;
    MatchEndReason reason = MatchEndReason::None;
    int blueTickets = 0, redTickets = 0;
    int blueFrags = 0, redFrags = 0;
    int bluePoints = 0, redPoints = 0;
    int blueZone=0,redZone=0;
};

// Owner: -1 neutral, 0 blue, 1 red. Influence: +1 blue, -1 red.
struct CapturePointState {
    std::string name;
    Vec3 position{};
    float radius = 9.0f;
    int owner = -1;
    float influence = 0.0f;
    bool contested = false;
    int bluePresence = 0;
    int redPresence = 0;
};

struct MatchSettings {
    MatchMode mode = MatchMode::Battle;
    int startingTickets = 150;
    float captureSeconds = 7.0f;
    float bleedInterval = 3.0f;
    int scoreLimit = 60;
    float sectorSeconds=38.f;
};

class MatchState {
public:
    MatchState(std::vector<CapturePointState> flags, MatchSettings settings);

    void Tick(float dt, Vec3 playerPosition, bool playerAlive, const std::vector<BotState>& bots);
    void RecordDeath(Team victim);
    Vec3 FriendlySpawn(Team team, size_t flagIndex, Vec3 fallback) const;

    const std::vector<CapturePointState>& Points() const { return points_; }
    int BlueTickets() const { return blueTickets_; }
    int RedTickets() const { return redTickets_; }
    int BlueFrags() const { return blueFrags_; }
    int RedFrags() const { return redFrags_; }
    MatchOutcome Outcome() const;
    void FinishOnTime();
    int Winner() const; // -1 ongoing, 0 blue, 1 red, 2 draw
    MatchMode Mode() const { return settings_.mode; }
    int ScoreLimit() const { return settings_.scoreLimit; }
    int ActiveHardpoint() const;
    float HardpointRemaining() const { return settings_.sectorSeconds-sectorClock_; }
    int BlueZone() const { return static_cast<int>(zoneScore_[0]+.001f); }
    int RedZone() const { return static_cast<int>(zoneScore_[1]+.001f); }

private:
    std::vector<CapturePointState> points_;
    MatchSettings settings_;
    int blueTickets_ = 150;
    int redTickets_ = 150;
    int blueFrags_ = 0;
    int redFrags_ = 0;
    MatchEndReason endReason_ = MatchEndReason::None;
    int timedWinner_ = -1;
    float bleedAccumulator_ = 0.0f;
    float sectorClock_=0;
    size_t sectorIndex_=0;
    float zoneScore_[2]{};
    std::vector<size_t> sectorOrder_;
};

} // namespace fieldlite
