#include "Match.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace fieldlite {
namespace {

bool InsideXZ(Vec3 position, Vec3 center, float radius) {
    const float dx = position.x-center.x;
    const float dz = position.z-center.z;
    return dx*dx + dz*dz <= radius*radius;
}

} // namespace

MatchState::MatchState(std::vector<CapturePointState> flags, MatchSettings settings)
    : points_(std::move(flags)), settings_(settings) {
    settings_.startingTickets = std::max(1, settings_.startingTickets);
    settings_.captureSeconds = std::max(0.25f, settings_.captureSeconds);
    settings_.bleedInterval = std::max(0.25f, settings_.bleedInterval);
    settings_.scoreLimit = std::max(1, settings_.scoreLimit);
    blueTickets_ = settings_.startingTickets;
    redTickets_ = settings_.startingTickets;
    for (auto& point : points_) {
        point.radius = std::max(1.0f, point.radius);
        point.owner = std::clamp(point.owner, -1, 1);
        point.influence = point.owner == 0 ? 1.0f : (point.owner == 1 ? -1.0f : std::clamp(point.influence, -1.0f, 1.0f));
    }
}

MatchOutcome MatchState::Outcome() const {
    MatchOutcome result{Winner(), endReason_, blueTickets_, redTickets_, blueFrags_, redFrags_};
    for (const auto& point : points_) {
        if (point.owner == 0) ++result.bluePoints;
        else if (point.owner == 1) ++result.redPoints;
    }
    return result;
}

void MatchState::FinishOnTime() {
    if (Winner() != -1) return;
    const bool skirmish = settings_.mode == MatchMode::Skirmish;
    const int blue = skirmish ? blueFrags_ : blueTickets_;
    const int red = skirmish ? redFrags_ : redTickets_;
    timedWinner_ = blue == red ? 2 : (blue > red ? 0 : 1);
    endReason_ = MatchEndReason::TimeLimit;
}

int MatchState::Winner() const {
    if (timedWinner_ >= 0) return timedWinner_;
    if (settings_.mode == MatchMode::Skirmish) {
        if (blueFrags_ >= settings_.scoreLimit) return 0;
        if (redFrags_ >= settings_.scoreLimit) return 1;
        return -1;
    }
    if (redTickets_ <= 0) return 0;
    if (blueTickets_ <= 0) return 1;
    return -1;
}

void MatchState::RecordDeath(Team victim) {
    if (Winner() != -1) return;
    if (victim == Team::Red) {
        ++blueFrags_;
        if (settings_.mode == MatchMode::Battle) redTickets_ = std::max(0, redTickets_-1);
    } else {
        ++redFrags_;
        if (settings_.mode == MatchMode::Battle) blueTickets_ = std::max(0, blueTickets_-1);
    }
    if (Winner() != -1) endReason_ = settings_.mode == MatchMode::Skirmish
        ? MatchEndReason::ScoreLimit : MatchEndReason::CasualtyDrain;
}

void MatchState::Tick(float dt, Vec3 playerPosition, bool playerAlive, const std::vector<BotState>& bots) {
    if (!std::isfinite(dt) || dt <= 0.0f || Winner() != -1) return;
    const float frame = std::min(dt, 60.0f);
    int blueFlags = 0;
    int redFlags = 0;
    for (auto& flag : points_) {
        flag.bluePresence = 0;
        flag.redPresence = 0;
        if (playerAlive && InsideXZ(playerPosition, flag.position, flag.radius)) ++flag.bluePresence;
        for (const auto& bot : bots) {
            if (bot.health <= 0 || !InsideXZ(bot.position, flag.position, flag.radius)) continue;
            if (bot.team == Team::Blue) ++flag.bluePresence;
            else ++flag.redPresence;
        }
        const int difference = flag.bluePresence - flag.redPresence;
        flag.contested = flag.bluePresence > 0 && flag.redPresence > 0;
        if (difference != 0) {
            const float speed = 1.0f + 0.28f*static_cast<float>(std::min(4, std::abs(difference)-1));
            const float previous = flag.influence;
            flag.influence = std::clamp(flag.influence + (difference > 0 ? 1.0f : -1.0f)*speed*frame/settings_.captureSeconds, -1.0f, 1.0f);
            // Neutralize first; keep old owner until the influence crosses zero.
            if (flag.owner == 0 && previous > 0 && flag.influence <= 0) flag.owner = -1;
            if (flag.owner == 1 && previous < 0 && flag.influence >= 0) flag.owner = -1;
            if (flag.influence >= 0.9999f) flag.owner = 0;
            if (flag.influence <= -0.9999f) flag.owner = 1;
        }
        if (flag.owner == 0) ++blueFlags;
        else if (flag.owner == 1) ++redFlags;
    }

    if (settings_.mode == MatchMode::Battle && !points_.empty()) {
        bleedAccumulator_ += frame;
        const int ticks = static_cast<int>(bleedAccumulator_/settings_.bleedInterval);
        if (ticks > 0) {
            bleedAccumulator_ -= ticks*settings_.bleedInterval;
            if (blueFlags > redFlags) redTickets_ = std::max(0, redTickets_-ticks);
            if (redFlags > blueFlags) blueTickets_ = std::max(0, blueTickets_-ticks);
            if (Winner() != -1) endReason_ = MatchEndReason::ControlDrain;
        }
    }
}

Vec3 MatchState::FriendlySpawn(Team team, size_t flagIndex, Vec3 fallback) const {
    if (flagIndex >= points_.size()) return fallback;
    const int owner = team == Team::Blue ? 0 : 1;
    return points_[flagIndex].owner == owner ? points_[flagIndex].position : fallback;
}

} // namespace fieldlite
