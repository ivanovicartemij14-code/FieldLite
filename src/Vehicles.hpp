#pragma once

#include "Simulation.hpp"

namespace fieldlite {

enum class VehicleType { Jeep = 0, APC, Tank, Helicopter, Plane, Boat };

struct VehicleSpec {
    const char* name;
    float maxSpeed;
    float acceleration;
    float turnRate;
    float maxHealth;
    float weaponDamage;
    bool airborne;
    bool waterborne;
};

struct VehicleState {
    VehicleType type = VehicleType::Jeep;
    Team team = Team::Blue;
    Vec3 position{};
    float yaw = 0.0f;
    float speed = 0.0f;
    float altitude = 0.0f;
    float health = 100.0f;
    float gunCooldown = 0.0f;
    bool occupied = false;
};

struct VehicleInput {
    float throttle = 0.0f;
    float steer = 0.0f;
    float lift = 0.0f;
    float pitch = 0.0f;
    bool brake = false;
};

const VehicleSpec& GetVehicleSpec(VehicleType type);
void StepVehicle(VehicleState& state, VehicleInput input, float dt, float groundY = 0.0f);
bool NearVehicle(const VehicleState& state, Vec3 actor, float range = 3.0f);

} // namespace fieldlite
