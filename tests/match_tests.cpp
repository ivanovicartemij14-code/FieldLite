#include "Match.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

using namespace fieldlite;

namespace {

int failed = 0;
void Check(bool condition, const std::string& message) {
    if (!condition) { ++failed; std::cerr << "FAIL: " << message << '\n'; }
}

CapturePointState Point(int owner = -1) {
    CapturePointState p{};
    p.name = "Central Yard";
    p.position = {0, 0, 0};
    p.radius = 9;
    p.owner = owner;
    p.influence = owner == 0 ? 1.0f : (owner == 1 ? -1.0f : 0.0f);
    return p;
}

BotState Bot(Team team, float x = 0) {
    BotState b{};
    b.team = team;
    b.position = {x, 0, 0};
    b.spawn = b.position;
    return b;
}

void TestBlueCapturesNeutral() {
    MatchState match({Point()}, {MatchMode::Battle, 100, 4.0f, 4.0f, 60});
    match.Tick(4.2f, {100, 0, 100}, false, {Bot(Team::Blue)});
    Check(match.Points()[0].owner == 0, "uncontested blue soldiers capture a neutral flag");
    Check(match.Points()[0].influence >= 0.99f, "captured point reaches full blue influence");
}

void TestContestedFlagDoesNotMove() {
    MatchState match({Point()}, {MatchMode::Battle, 100, 4.0f, 4.0f, 60});
    match.Tick(20.0f, {100, 0, 100}, false, {Bot(Team::Blue), Bot(Team::Red)});
    Check(match.Points()[0].owner == -1 && match.Points()[0].influence == 0,
          "equal enemies in capture radius stall a flag");
}

void TestDistantUnitsDoNotCapture() {
    MatchState match({Point()}, {MatchMode::Battle, 100, 4.0f, 4.0f, 60});
    match.Tick(15.0f, {100, 0, 100}, false, {Bot(Team::Blue, 40)});
    Check(match.Points()[0].influence == 0, "units outside flag radius cannot capture it");
}

void TestOwnerNeutralizesBeforeSwitching() {
    MatchState match({Point(1)}, {MatchMode::Battle, 100, 4.0f, 4.0f, 60});
    match.Tick(4.2f, {100, 0, 100}, false, {Bot(Team::Blue)});
    Check(match.Points()[0].owner == -1, "enemy flag first becomes neutral");
    match.Tick(4.2f, {100, 0, 100}, false, {Bot(Team::Blue)});
    Check(match.Points()[0].owner == 0, "then flag becomes blue");
}

void TestControlAdvantageDrainsTickets() {
    std::vector<CapturePointState> p{Point(0), Point(0), Point(1)};
    MatchState match(std::move(p), {MatchMode::Battle, 100, 4.0f, 3.0f, 60});
    match.Tick(9.5f, {100, 0, 100}, false, {});
    Check(match.RedTickets() < 100, "majority control drains opposite tickets");
    Check(match.BlueTickets() == 100, "majority side keeps its tickets");
}

void TestTicketDeathAndVictory() {
    MatchState match({Point()}, {MatchMode::Battle, 2, 4.0f, 10.0f, 60});
    match.RecordDeath(Team::Red);
    Check(match.RedTickets() == 1, "red death costs one red ticket");
    match.RecordDeath(Team::Red);
    Check(match.Winner() == 0, "blue wins when red tickets reach zero");
    match.RecordDeath(Team::Red);
    Check(match.RedTickets() == 0, "ticket count never becomes negative");
}

void TestSkirmishScoreLimit() {
    MatchState match({}, {MatchMode::Skirmish, 100, 4.0f, 4.0f, 2});
    match.RecordDeath(Team::Red);
    Check(match.Winner() == -1, "one kill is not an early win");
    match.RecordDeath(Team::Red);
    Check(match.Winner() == 0, "skirmish ends at frag limit");
}

void TestFriendlyFlagSpawn() {
    auto friendly = Point(0);
    friendly.position = {11, 0, 4};
    MatchState match({friendly}, {MatchMode::Battle, 100, 4.0f, 4.0f, 60});
    const Vec3 where = match.FriendlySpawn(Team::Blue, 0, {0, 0, -40});
    Check(where.x == 11 && where.z == 4, "player can choose owned flag as respawn location");
    const Vec3 enemyFallback = match.FriendlySpawn(Team::Red, 0, {0, 0, 40});
    Check(enemyFallback.z == 40, "enemy-owned flag cannot be used as spawn");
}

void TestOutcomeReasonsAndFreshMatch() {
    MatchState frag({}, {MatchMode::Skirmish, 150, 7, 3, 1});
    Check(frag.Outcome().reason == MatchEndReason::None, "no reason during a match");
    frag.RecordDeath(Team::Blue);
    const auto score = frag.Outcome();
    Check(score.winner == 1 && score.reason == MatchEndReason::ScoreLimit &&
          score.redFrags == 1 && score.blueFrags == 0, "red won by reaching score limit");
    frag.RecordDeath(Team::Red);
    Check(frag.Outcome().blueFrags == 0, "the final score does not change after victory");

    MatchState bleed({Point(0), Point(0), Point(1)}, {MatchMode::Battle, 2, 4, 1, 60});
    bleed.Tick(2, {}, false, {});
    const auto control = bleed.Outcome();
    Check(control.winner == 0 && control.reason == MatchEndReason::ControlDrain &&
          control.blueTickets == 2 && control.redTickets == 0 &&
          control.bluePoints == 2 && control.redPoints == 1,
          "blue finished the match through control of more points");

    MatchState attrition({Point(0), Point(1)}, {MatchMode::Battle, 1, 4, 1, 60});
    attrition.RecordDeath(Team::Blue);
    Check(attrition.Outcome().reason == MatchEndReason::CasualtyDrain &&
          attrition.Outcome().winner == 1, "red won by taking the final ticket through a defeat");

    MatchState timed({Point(0), Point(1)}, {MatchMode::Battle, 20, 4, 3, 60});
    timed.Tick(10.0f, {}, false, {});
    timed.FinishOnTime();
    Check(timed.Outcome().winner == 2 && timed.Outcome().reason == MatchEndReason::TimeLimit,
          "a tied timed match ends in a draw");
    MatchState ahead({Point(0), Point(1)}, {MatchMode::Battle, 20, 4, 3, 60});
    ahead.RecordDeath(Team::Red);
    ahead.FinishOnTime();
    Check(ahead.Outcome().winner == 0 && ahead.Outcome().reason == MatchEndReason::TimeLimit,
          "higher score wins at timeout");

    MatchState fresh({Point(0), Point(1)}, {MatchMode::Battle, 1, 4, 1, 60});
    const auto reset = fresh.Outcome();
    Check(reset.winner == -1 && reset.blueTickets == 1 && reset.redTickets == 1 &&
          reset.blueFrags == 0 && reset.redFrags == 0, "a new match has clean scores");
}

void TestHardpointRotatesAndScoresOnlyUncontestedPresence() {
    auto first=Point(-1),second=Point(-1);second.position={28,0,0};
    MatchState mode({first,second},{MatchMode::Hardpoint,100,4,1,5,4});
    auto rival=BotState{};rival.team=Team::Red;rival.position={0,0,0};
    mode.RecordDeath(Team::Red);
    Check(mode.ActiveHardpoint()==0&&mode.BlueZone()==0,"kills don't score the hardpoint");
    mode.Tick(1,{0,0,0},true,{rival});
    Check(mode.Points()[0].contested&&mode.BlueZone()==0&&mode.RedZone()==0,"contested hardpoint freezes scoring");
    mode.Tick(3,{0,0,0},true,{});
    Check(mode.BlueZone()==3&&mode.ActiveHardpoint()==1,"sector rotates at its timer");
    mode.Tick(2,{28,0,0},true,{});
    Check(mode.Winner()==0&&mode.Outcome().blueZone==5,"zone time wins the match");
}

} // namespace

int main() {
    TestBlueCapturesNeutral();
    TestContestedFlagDoesNotMove();
    TestDistantUnitsDoNotCapture();
    TestOwnerNeutralizesBeforeSwitching();
    TestControlAdvantageDrainsTickets();
    TestTicketDeathAndVictory();
    TestSkirmishScoreLimit();
    TestFriendlyFlagSpawn();
    TestOutcomeReasonsAndFreshMatch();
    TestHardpointRotatesAndScoresOnlyUncontestedPresence();
    if (failed) { std::cerr << failed << " tests failed\n"; return EXIT_FAILURE; }
    std::cout << "All match tests passed\n";
    return EXIT_SUCCESS;
}
