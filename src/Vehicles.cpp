#include "Vehicles.hpp"

#include <algorithm>
#include <cmath>

namespace fieldlite {
namespace {

float MoveTowardZero(float value, float amount) {
    if (value > 0.0f) return std::max(0.0f, value - amount);
    if (value < 0.0f) return std::min(0.0f, value + amount);
    return 0.0f;
}

} // namespace

const VehicleSpec& GetVehicleSpec(VehicleType type) {
    static constexpr VehicleSpec specs[] = {
        {"Jeep",       18.0f, 13.0f, 1.55f, 100.0f, 16.0f, false, false},
        {"APC",        12.0f,  7.5f, 0.85f, 300.0f, 30.0f, false, false},
        {"Tank",        8.0f,  5.5f, 0.62f, 600.0f, 60.0f, false, false},
        {"Helicopter", 30.0f, 12.0f, 1.20f, 240.0f, 22.0f, true,  false},
        {"Plane",      60.0f, 17.0f, 0.70f, 200.0f, 32.0f, true,  false},
        {"Boat",       16.0f,  7.0f, 0.85f, 200.0f, 25.0f, false, true }
    };
    const int index = static_cast<int>(type);
    if (index < 0 || index >= static_cast<int>(sizeof(specs) / sizeof(specs[0]))) {
        return specs[0];
    }
    return specs[index];
}

void StepVehicle(VehicleState& state, VehicleInput input, float dt, float groundY) {
    if (!std::isfinite(dt) || dt <= 0.0f) return;

    state.gunCooldown = std::max(0.0f, state.gunCooldown - dt);
    if (state.health <= 0.0f) {
        state.speed = 0.0f;
        return;
    }
    const VehicleSpec& spec = GetVehicleSpec(state.type);
    const float requestedThrottle = std::isfinite(input.throttle)
        ? std::clamp(input.throttle, -1.0f, 1.0f) : 0.0f;
    const float throttle = state.type == VehicleType::Plane
        ? std::max(0.0f, requestedThrottle) : requestedThrottle;
    if (input.brake) {
        state.speed = MoveTowardZero(state.speed, (spec.acceleration * 2.2f + 5.0f) * dt);
    } else if (throttle == 0.0f) {
        const float drag = state.type == VehicleType::Boat
            ? 6.0f + std::fabs(state.speed) * 0.12f
            : spec.acceleration * 0.17f + std::fabs(state.speed) * 0.08f;
        state.speed = MoveTowardZero(state.speed, drag * dt);
    } else {
        state.speed = std::clamp(state.speed + throttle * spec.acceleration * dt,
                                 -spec.maxSpeed * 0.35f, spec.maxSpeed);
    }
    const float steer = std::isfinite(input.steer)
        ? std::clamp(input.steer, -1.0f, 1.0f) : 0.0f;
    const float steeringFactor = state.type == VehicleType::Helicopter
        ? 1.0f : state.speed / spec.maxSpeed;
    state.yaw -= steer * spec.turnRate * steeringFactor * dt;
    state.position.x += std::sin(state.yaw) * state.speed * dt;
    state.position.z += std::cos(state.yaw) * state.speed * dt;
    if (state.type == VehicleType::Helicopter) {
        const float lift = std::isfinite(input.lift)
            ? std::clamp(input.lift, -1.0f, 1.0f) : 0.0f;
        state.altitude = std::max(0.0f, state.altitude + lift * 7.0f * dt);
    } else if (state.type == VehicleType::Plane) {
        const float pitch = std::isfinite(input.pitch)
            ? std::clamp(input.pitch, -1.0f, 1.0f) : 0.0f;
        const float climbSpeed = std::min(std::max(0.0f, state.speed), 30.0f) * 0.65f;
        const float stallSink = std::max(0.0f, 12.0f - state.speed) * 0.5f;
        state.altitude = std::max(0.0f, state.altitude + (pitch * climbSpeed - stallSink) * dt);
    } else {
        state.altitude = 0.0f;
    }
    state.position.y = groundY + state.altitude;
}

bool NearVehicle(const VehicleState& state, Vec3 actor, float range) {
    if (!std::isfinite(range) || range < 0.0f) return false;
    const float dx = state.position.x - actor.x;
    const float dy = state.position.y - actor.y;
    const float dz = state.position.z - actor.z;
    return dx * dx + dy * dy + dz * dz <= range * range;
}

} // namespace fieldlite
