#include "Maps.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>
#include <utility>

namespace fieldlite {
namespace {

constexpr float kGridCellSize = 1.5f;
constexpr float kEpsilon = 0.00001f;

bool FiniteXZ(Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.z);
}

float DistanceXZ(Vec3 a, Vec3 b) {
    return std::hypot(a.x - b.x, a.z - b.z);
}

Vec3 UnitDirection(Vec3 from, Vec3 to) {
    const float dx = to.x - from.x;
    const float dz = to.z - from.z;
    const float distance = std::hypot(dx, dz);
    return distance < kEpsilon ? Vec3{} : Vec3{dx / distance, 0.0f, dz / distance};
}

bool WithinWorld(Vec3 point, float limit) {
    return point.x >= -limit && point.x <= limit &&
           point.z >= -limit && point.z <= limit;
}

bool Occupied(Vec3 point, const std::vector<Obstacle>& obstacles, float radius) {
    for (const auto& obstacle : obstacles) {
        const float hx = std::fabs(obstacle.size.x) * 0.5f;
        const float hz = std::fabs(obstacle.size.z) * 0.5f;
        const float nearestX = std::clamp(point.x, obstacle.center.x - hx, obstacle.center.x + hx);
        const float nearestZ = std::clamp(point.z, obstacle.center.z - hz, obstacle.center.z + hz);
        const float dx = point.x - nearestX;
        const float dz = point.z - nearestZ;
        if (dx * dx + dz * dz < radius * radius) return true;
    }
    return false;
}

// Liang-Barsky slab test against an AABB expanded by the character radius.
// Expanding the corners as well as the sides is conservative and keeps all
// accepted steering segments clear of a circular character's collision shape.
bool SegmentTouchesExpandedBox(Vec3 from, Vec3 to, const Obstacle& obstacle, float radius) {
    const float hx = std::fabs(obstacle.size.x) * 0.5f + radius;
    const float hz = std::fabs(obstacle.size.z) * 0.5f + radius;
    const float minX = obstacle.center.x - hx;
    const float maxX = obstacle.center.x + hx;
    const float minZ = obstacle.center.z - hz;
    const float maxZ = obstacle.center.z + hz;

    const float starts[2] = {from.x, from.z};
    const float deltas[2] = {to.x - from.x, to.z - from.z};
    const float lows[2] = {minX, minZ};
    const float highs[2] = {maxX, maxZ};
    float nearT = 0.0f;
    float farT = 1.0f;
    for (int axis = 0; axis < 2; ++axis) {
        if (std::fabs(deltas[axis]) < kEpsilon) {
            if (starts[axis] < lows[axis] || starts[axis] > highs[axis]) return false;
            continue;
        }
        float t1 = (lows[axis] - starts[axis]) / deltas[axis];
        float t2 = (highs[axis] - starts[axis]) / deltas[axis];
        if (t1 > t2) std::swap(t1, t2);
        nearT = std::max(nearT, t1);
        farT = std::min(farT, t2);
        if (nearT > farT) return false;
    }
    return true;
}

bool SegmentClear(Vec3 from, Vec3 to, const std::vector<Obstacle>& obstacles,
                  float worldLimit, float radius) {
    if (!WithinWorld(from, worldLimit) || !WithinWorld(to, worldLimit)) return false;
    for (const auto& obstacle : obstacles) {
        if (SegmentTouchesExpandedBox(from, to, obstacle, radius)) return false;
    }
    return true;
}

struct Grid {
    int width;
    float minCoordinate;
    float step;
    std::vector<unsigned char> blocked;

    explicit Grid(float worldLimit, const std::vector<Obstacle>& obstacles, float radius)
        : width(std::max(2, static_cast<int>(std::ceil(2.0f * worldLimit / kGridCellSize)))),
          minCoordinate(-worldLimit), step(2.0f * worldLimit / width),
          blocked(static_cast<size_t>(width * width), 0) {
        for (int z = 0; z < width; ++z) {
            for (int x = 0; x < width; ++x) {
                const Vec3 point = Center(x, z);
                blocked[static_cast<size_t>(z * width + x)] = Occupied(point, obstacles, radius);
            }
        }
    }

    int CoordinateToIndex(float coordinate) const {
        return std::clamp(static_cast<int>((coordinate - minCoordinate) / step), 0, width - 1);
    }

    Vec3 Center(int x, int z) const {
        return {minCoordinate + (x + 0.5f) * step,
                0.0f, minCoordinate + (z + 0.5f) * step};
    }

    Vec3 Center(int index) const { return Center(index % width, index / width); }

    int ClosestVisible(Vec3 anchor, const std::vector<Obstacle>& obstacles,
                       float limit, float radius) const {
        const int cx = CoordinateToIndex(anchor.x);
        const int cz = CoordinateToIndex(anchor.z);
        int best = -1;
        float bestDistance = std::numeric_limits<float>::infinity();
        // Grid-cell centers can be too near a wall even if the exact point is
        // free; inspect adjacent cells rather than treating that as no route.
        for (int dz = -3; dz <= 3; ++dz) {
            for (int dx = -3; dx <= 3; ++dx) {
                const int x = cx + dx;
                const int z = cz + dz;
                if (x < 0 || z < 0 || x >= width || z >= width) continue;
                const int index = z * width + x;
                if (blocked[static_cast<size_t>(index)]) continue;
                const Vec3 center = Center(index);
                const float distance = DistanceXZ(anchor, center);
                if (distance < bestDistance && SegmentClear(anchor, center, obstacles, limit, radius)) {
                    bestDistance = distance;
                    best = index;
                }
            }
        }
        return best;
    }
};

MapPreset GraniteDivide() {
    MapPreset map;
    map.name = "Granite Divide";
    map.halfSize = 50.0f;
    map.blueSpawn = {0, 0, -41};
    map.redSpawn = {0, 0, 41};
    map.obstacles = {
        {{-19, 2, -28}, {10, 4, 5}}, {{19, 2, -28}, {10, 4, 5}},
        {{-19, 2, 28}, {10, 4, 5}}, {{19, 2, 28}, {10, 4, 5}},
        {{-10, 2, -13}, {5, 4, 8}}, {{10, 2, 13}, {5, 4, 8}},
        {{-9, 2, 14}, {5, 4, 8}}, {{9, 2, -14}, {5, 4, 8}},
        {{-26, 1.3f, 11}, {6, 2.6f, 6}}, {{26, 1.3f, -11}, {6, 2.6f, 6}},
        {{-6, 1.2f, 2}, {4, 2.4f, 4}}, {{6, 1.2f, -2}, {4, 2.4f, 4}}
    };
    map.controlPoints = {
        {"South Station", {0, 0, -32}, 9, 0},
        {"West Terrace", {-29, 0, -5}, 9, -1},
        {"Memorial Court", {0, 0, 0}, 9, -1},
        {"East Terrace", {29, 0, 5}, 9, -1},
        {"North Station", {0, 0, 32}, 9, 1}
    };
    return map;
}

MapPreset TidalCauseway() {
    MapPreset map;
    map.name = "Tidal Causeway";
    map.halfSize = 58.0f;
    map.blueSpawn = {-43, 0, -42};
    map.redSpawn = {43, 0, 42};
    map.hasWater = true;
    // Broad piers and offset bulkheads create long lines of cover in a
    // diagonal layout, rather than the paired town blocks of Granite Divide.
    map.obstacles = {
        {{-21, 1.5f, -31}, {4, 3, 16}}, {{-31, 1.5f, -12}, {17, 3, 4}},
        {{-9, 1.5f, -22}, {4, 3, 13}}, {{-12, 1.2f, 15}, {15, 2.4f, 4}},
        {{9, 1.5f, 22}, {4, 3, 13}}, {{21, 1.5f, 31}, {4, 3, 16}},
        {{31, 1.5f, 12}, {17, 3, 4}}, {{12, 1.2f, -15}, {15, 2.4f, 4}},
        {{-36, 1.8f, 28}, {7, 3.6f, 10}}, {{36, 1.8f, -28}, {7, 3.6f, 10}},
        {{-4, 1.1f, 7}, {7, 2.2f, 3}}, {{4, 1.1f, -7}, {7, 2.2f, 3}}
    };
    map.controlPoints = {
        {"Blue Landing", {-40, 0, -32}, 9, 0},
        {"Western Jetty", {-29, 0, 13}, 9, -1},
        {"Signal Island", {0, 0, 0}, 10, -1},
        {"Eastern Jetty", {29, 0, -13}, 9, -1},
        {"Red Landing", {40, 0, 32}, 9, 1}
    };
    return map;
}

MapPreset IronJunction() {
    MapPreset map;
    map.name = "Iron Junction";
    map.halfSize = 54.0f;
    map.blueSpawn = {0, 0, -44};
    map.redSpawn = {0, 0, 44};
    map.railYard = true;
    // Open tracks in the center; offset freight cars define two side lanes.
    map.obstacles = {
        {{-8, 1.5f, -23}, {4, 3, 14}}, {{8, 1.5f, 23}, {4, 3, 14}},
        {{8, 1.5f, -11}, {4, 3, 13}}, {{-8, 1.5f, 11}, {4, 3, 13}},
        {{-29, 2.0f, -20}, {13, 4, 7}}, {{29, 2.0f, 20}, {13, 4, 7}},
        {{26, 2.0f, -23}, {8, 4, 11}}, {{-26, 2.0f, 23}, {8, 4, 11}},
        {{-38, 1.0f, 8}, {4, 2, 10}}, {{38, 1.0f, -8}, {4, 2, 10}},
        {{-14, 1.0f, -3}, {4, 2, 5}}, {{14, 1.0f, 3}, {4, 2, 5}},
        {{-12, 1.5f, -36}, {5, 3, 5}}, {{12, 1.5f, 36}, {5, 3, 5}}
    };
    map.controlPoints = {
        {"South Depot", {0, 0, -35}, 8, 0},
        {"West Platform", {-29, 0, 0}, 8, -1},
        {"Switchyard", {0, 0, 0}, 9, -1},
        {"East Platform", {29, 0, 0}, 8, -1},
        {"North Depot", {0, 0, 35}, 8, 1}
    };
    return map;
}

} // namespace

MapPreset MakeMapPreset(int index) {
    if (index == 1) return TidalCauseway();
    if (index == 2) return IronJunction();
    return GraniteDivide();
}

std::vector<std::string> MapNames() {
    return {"Granite Divide", "Tidal Causeway", "Iron Junction"};
}

Vec3 NavigateTowards(Vec3 start, Vec3 goal, const std::vector<Obstacle>& obstacles,
                     float halfSize, float radius) {
    if (!FiniteXZ(start) || !FiniteXZ(goal) || !std::isfinite(halfSize) ||
        !std::isfinite(radius) || radius < 0.0f || halfSize <= radius) return {};

    const float worldLimit = halfSize - radius;
    if (!WithinWorld(start, worldLimit) || Occupied(start, obstacles, radius)) return {};
    goal.x = std::clamp(goal.x, -worldLimit, worldLimit);
    goal.z = std::clamp(goal.z, -worldLimit, worldLimit);
    if (Occupied(goal, obstacles, radius)) return {};
    if (DistanceXZ(start, goal) < kEpsilon) return {};
    if (SegmentClear(start, goal, obstacles, worldLimit, radius)) {
        return UnitDirection(start, goal);
    }

    const Grid grid(worldLimit, obstacles, radius);
    const int source = grid.ClosestVisible(start, obstacles, worldLimit, radius);
    const int destination = grid.ClosestVisible(goal, obstacles, worldLimit, radius);
    if (source < 0 || destination < 0) return {};

    const int cellCount = grid.width * grid.width;
    const float infinity = std::numeric_limits<float>::infinity();
    std::vector<float> distance(static_cast<size_t>(cellCount), infinity);
    std::vector<int> parent(static_cast<size_t>(cellCount), -1);
    struct QueueEntry {
        float priority;
        int index;
        bool operator>(const QueueEntry& other) const {
            if (priority == other.priority) return index > other.index;
            return priority > other.priority;
        }
    };
    std::priority_queue<QueueEntry, std::vector<QueueEntry>, std::greater<QueueEntry>> open;
    distance[static_cast<size_t>(source)] = 0.0f;
    open.push({DistanceXZ(grid.Center(source), grid.Center(destination)), source});

    const int offsets[8][2] = {
        {-1, 0}, {1, 0}, {0, -1}, {0, 1},
        {-1, -1}, {-1, 1}, {1, -1}, {1, 1}
    };
    bool found = false;
    while (!open.empty()) {
        const QueueEntry current = open.top();
        open.pop();
        const Vec3 center = grid.Center(current.index);
        if (current.priority > distance[static_cast<size_t>(current.index)] +
                                   DistanceXZ(center, grid.Center(destination)) + 0.0001f) continue;
        if (current.index == destination) { found = true; break; }

        const int currentX = current.index % grid.width;
        const int currentZ = current.index / grid.width;
        for (const auto& offset : offsets) {
            const int x = currentX + offset[0];
            const int z = currentZ + offset[1];
            if (x < 0 || z < 0 || x >= grid.width || z >= grid.width) continue;
            const int neighbor = z * grid.width + x;
            if (grid.blocked[static_cast<size_t>(neighbor)]) continue;
            if (offset[0] && offset[1]) {
                if (grid.blocked[static_cast<size_t>(currentZ * grid.width + x)] ||
                    grid.blocked[static_cast<size_t>(z * grid.width + currentX)]) continue;
            }
            const Vec3 next = grid.Center(neighbor);
            if (!SegmentClear(center, next, obstacles, worldLimit, radius)) continue;
            const float candidate = distance[static_cast<size_t>(current.index)] + DistanceXZ(center, next);
            if (candidate >= distance[static_cast<size_t>(neighbor)] - 0.00001f) continue;
            distance[static_cast<size_t>(neighbor)] = candidate;
            parent[static_cast<size_t>(neighbor)] = current.index;
            open.push({candidate + DistanceXZ(next, grid.Center(destination)), neighbor});
        }
    }
    if (!found) return {};

    std::vector<int> route;
    for (int cursor = destination; cursor >= 0; cursor = parent[static_cast<size_t>(cursor)]) {
        route.push_back(cursor);
        if (cursor == source) break;
    }
    if (route.empty() || route.back() != source) return {};

    // String-pull over the A* waypoints. This avoids grid zigzags and makes
    // repeatedly re-planned steering stable as the character walks forward.
    Vec3 waypoint = grid.Center(source);
    bool visibleWaypoint = false;
    for (const int index : route) { // destination first = furthest along route
        const Vec3 candidate = grid.Center(index);
        if (SegmentClear(start, candidate, obstacles, worldLimit, radius)) {
            waypoint = candidate;
            visibleWaypoint = true;
            break;
        }
    }
    return visibleWaypoint ? UnitDirection(start, waypoint) : Vec3{};
}

} // namespace fieldlite
