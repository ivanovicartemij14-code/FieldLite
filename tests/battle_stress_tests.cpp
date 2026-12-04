#include "Maps.hpp"
#include "Match.hpp"
#include "Simulation.hpp"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

using namespace fieldlite;

int main() {
    const auto map = MakeMapPreset(1);
    Scenario scenario;
    scenario.mapHalfSize = map.halfSize;
    scenario.player.position = Add(map.blueSpawn, {0.0f, 1.65f, 0.0f});
    scenario.obstacles = map.obstacles;
    for (int n = 0; n < 48; ++n) {
        BotState bot;
        bot.team = n < 24 ? Team::Blue : Team::Red;
        bot.position = bot.team == Team::Blue ? map.blueSpawn : map.redSpawn;
        bot.position.x += static_cast<float>(n % 6)*1.3f-3.2f;
        bot.position.z += static_cast<float>((n / 6) % 4)*1.3f-2.0f;
        bot.spawn = bot.position;
        bot.strafePhase = n*0.27f;
        scenario.bots.push_back(bot);
    }
    Simulation simulation(scenario);
    simulation.SetTeamObjective(Team::Blue, {0, 0, 0});
    simulation.SetTeamObjective(Team::Red, {0, 0, 0});
    std::vector<CapturePointState> points;
    for (const auto& cp : map.controlPoints) {
        points.push_back({cp.name, cp.position, cp.radius, cp.initialOwner});
    }
    MatchState match(points, {});

    const auto start = std::chrono::steady_clock::now();
    constexpr int frames=1200;
    for (int frame = 0; frame < frames; ++frame) {
        simulation.Tick(1.0f/60.0f);
        match.Tick(1.0f/60.0f, simulation.Player().position, simulation.Player().health > 0, simulation.Bots());
    }
    const auto end = std::chrono::steady_clock::now();
    const double elapsedMs = std::chrono::duration<double, std::milli>(end-start).count();
    std::cout << "48-bot, "<<frames<<"-frame CPU-only simulation: " << elapsedMs
              << " ms total, " << elapsedMs/double(frames) << " ms/frame (not a graphical FPS benchmark)\n";
    if (simulation.Bots().size() != 48 || match.Points().size() != map.controlPoints.size()) return EXIT_FAILURE;
    for (const auto& bot : simulation.Bots()) {
        if (!std::isfinite(bot.position.x) || !std::isfinite(bot.position.z)) return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
