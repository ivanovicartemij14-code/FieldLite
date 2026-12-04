#include "Vehicles.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>

using namespace fieldlite;

namespace {

int failures = 0;

void Check(bool condition, const std::string& message) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

void TestVehicleCatalog() {
    const VehicleType types[] = {
        VehicleType::Jeep, VehicleType::APC, VehicleType::Tank,
        VehicleType::Helicopter, VehicleType::Plane, VehicleType::Boat
    };
    for (VehicleType type : types) {
        const auto& spec = GetVehicleSpec(type);
        Check(spec.name != nullptr && spec.name[0] != '\0', "every vehicle has a name");
        Check(spec.maxSpeed > 0.0f && spec.acceleration > 0.0f && spec.turnRate > 0.0f,
              "every vehicle has usable dynamics");
        Check(spec.maxHealth > 0.0f && spec.weaponDamage > 0.0f,
              "every vehicle has health and a weapon specification");
    }
    Check(!GetVehicleSpec(VehicleType::Jeep).airborne &&
              !GetVehicleSpec(VehicleType::Jeep).waterborne,
          "jeep is a land vehicle");
    Check(GetVehicleSpec(VehicleType::Helicopter).airborne &&
              GetVehicleSpec(VehicleType::Plane).airborne,
          "helicopter and plane are aircraft");
    Check(GetVehicleSpec(VehicleType::Boat).waterborne &&
              !GetVehicleSpec(VehicleType::Boat).airborne,
          "boat operates on water");
    Check(GetVehicleSpec(VehicleType::Tank).maxHealth >
              GetVehicleSpec(VehicleType::Jeep).maxHealth,
          "armor can take more damage than a jeep");
}

void TestGroundThrottleMovesVehicle() {
    VehicleState jeep{};
    jeep.type = VehicleType::Jeep;
    VehicleInput input{};
    input.throttle = 1.0f;
    StepVehicle(jeep, input, 0.5f, 2.0f);
    Check(jeep.speed > 0.0f, "throttle accelerates jeep");
    Check(jeep.position.z > 0.0f && std::fabs(jeep.position.x) < 0.001f,
          "jeep drives forward along its facing");
    Check(jeep.position.y == 2.0f, "ground vehicle follows terrain height");
    Check(jeep.speed <= GetVehicleSpec(VehicleType::Jeep).maxSpeed,
          "ground vehicle respects its speed cap");
}

void TestCoastingAndBraking() {
    VehicleState coasting{};
    coasting.speed = 12.0f;
    StepVehicle(coasting, {}, 0.5f);
    Check(coasting.speed > 0.0f && coasting.speed < 12.0f,
          "vehicle loses speed when throttle is released");

    VehicleState braking{};
    braking.speed = 12.0f;
    VehicleInput brake{};
    brake.brake = true;
    StepVehicle(braking, brake, 0.5f);
    Check(braking.speed >= 0.0f && braking.speed < coasting.speed,
          "braking slows faster than rolling drag without reversing");
}

void TestSteeringFollowsMotion() {
    VehicleState stopped{};
    VehicleInput right{};
    right.steer = 1.0f;
    StepVehicle(stopped, right, 0.5f);
    Check(stopped.yaw == 0.0f, "parked jeep does not rotate in place");

    VehicleState moving{};
    moving.speed = 10.0f;
    StepVehicle(moving, right, 0.5f);
    Check(moving.yaw < 0.0f && moving.position.x < 0.0f,
          "steering right arcs a moving jeep toward screen-right");

    VehicleState reversing{};
    reversing.speed = -4.0f;
    StepVehicle(reversing, right, 0.5f);
    Check(reversing.yaw > 0.0f, "steering reverses while backing up");
}

void TestHelicopterLiftsAndHovers() {
    VehicleState heli{};
    heli.type = VehicleType::Helicopter;
    VehicleInput climb{};
    climb.throttle = 1.0f;
    climb.lift = 1.0f;
    StepVehicle(heli, climb, 1.0f, 3.0f);
    Check(heli.altitude > 0.0f && heli.position.y > 3.0f,
          "helicopter lifts above terrain on positive collective");
    Check(heli.speed > 0.0f && heli.position.z > 0.0f,
          "helicopter can translate horizontally while climbing");

    const float cruiseAltitude = heli.altitude;
    StepVehicle(heli, {}, 0.5f, 3.0f);
    Check(std::fabs(heli.altitude - cruiseAltitude) < 0.001f,
          "neutral lift holds a hovering helicopter's altitude");

    VehicleInput descend{};
    descend.lift = -1.0f;
    StepVehicle(heli, descend, 10.0f, 3.0f);
    Check(heli.altitude == 0.0f && heli.position.y == 3.0f,
          "helicopter cannot descend below terrain");
}

void TestHelicopterCanYawInHover() {
    VehicleState heli{};
    heli.type = VehicleType::Helicopter;
    heli.altitude = 5.0f;
    VehicleInput right{};
    right.steer = 1.0f;
    StepVehicle(heli, right, 0.5f);
    Check(heli.speed == 0.0f && heli.yaw < 0.0f,
          "hovering helicopter can rotate without horizontal motion");
    Check(heli.position.y == 5.0f,
          "hovering helicopter stays at set altitude while rotating");
}

void TestPlaneClimbsByPitchAtAirspeed() {
    VehicleState grounded{};
    grounded.type = VehicleType::Plane;
    VehicleInput noseUp{};
    noseUp.pitch = 1.0f;
    StepVehicle(grounded, noseUp, 0.5f);
    Check(grounded.altitude == 0.0f,
          "stationary plane cannot climb just by pitching up");

    VehicleState plane{};
    plane.type = VehicleType::Plane;
    noseUp.throttle = 1.0f;
    StepVehicle(plane, noseUp, 1.0f, 4.0f);
    Check(plane.speed > 0.0f && plane.position.z > 0.0f,
          "airplane advances through the air under engine thrust");
    Check(plane.altitude > 0.0f && plane.position.y > 4.0f,
          "airplane climbs by pitching up with sufficient forward speed");

    const float climbAltitude = plane.altitude;
    VehicleInput noseDown{};
    noseDown.pitch = -1.0f;
    StepVehicle(plane, noseDown, 0.25f, 4.0f);
    Check(plane.altitude < climbAltitude && plane.altitude >= 0.0f,
          "pitching down descends without tunneling below ground");
}

void TestPlaneHasNoReverseGear() {
    VehicleState plane{};
    plane.type = VehicleType::Plane;
    VehicleInput reverse{};
    reverse.throttle = -1.0f;
    StepVehicle(plane, reverse, 1.0f);
    Check(plane.speed == 0.0f && plane.position.z == 0.0f,
          "airplane cannot taxi backwards with negative throttle");

    plane.speed = 30.0f;
    VehicleInput brake{};
    brake.brake = true;
    StepVehicle(plane, brake, 0.25f);
    Check(plane.speed > 0.0f && plane.speed < 30.0f,
          "air brakes reduce momentum without instant stop");
}

void TestPlaneStallsWithoutAirspeed() {
    VehicleState stalled{};
    stalled.type = VehicleType::Plane;
    stalled.altitude = 10.0f;
    stalled.position.y = 10.0f;
    StepVehicle(stalled, {}, 0.5f);
    Check(stalled.altitude < 10.0f && stalled.altitude >= 0.0f &&
              stalled.position.y == stalled.altitude,
          "plane without airspeed loses altitude rather than hovering");

    VehicleState gliding{};
    gliding.type = VehicleType::Plane;
    gliding.altitude = 10.0f;
    gliding.position.y = 10.0f;
    gliding.speed = 30.0f;
    StepVehicle(gliding, {}, 0.5f);
    Check(gliding.position.z > 0.0f && gliding.altitude == 10.0f,
          "plane at cruising speed glides forward with level pitch");
}

void TestBoatDragsThroughWater() {
    VehicleState boat{};
    boat.type = VehicleType::Boat;
    boat.speed = 10.0f;
    VehicleState jeep{};
    jeep.speed = 10.0f;
    StepVehicle(boat, {}, 0.5f, -1.0f);
    StepVehicle(jeep, {}, 0.5f, -1.0f);
    Check(boat.speed > 0.0f && boat.speed < jeep.speed,
          "boat loses more speed to water resistance than jeep to rolling friction");
    Check(boat.position.y == -1.0f && boat.altitude == 0.0f,
          "boat stays on water surface");

    VehicleInput liftAndPitch{};
    liftAndPitch.lift = 1.0f;
    liftAndPitch.pitch = 1.0f;
    StepVehicle(boat, liftAndPitch, 1.0f, -1.0f);
    Check(boat.altitude == 0.0f && boat.position.y == -1.0f,
          "flight controls never make boat airborne");
}

void TestCooldownAndInvalidTimeSteps() {
    VehicleState jeep{};
    jeep.gunCooldown = 1.0f;
    jeep.speed = 8.0f;
    StepVehicle(jeep, {}, 0.25f);
    Check(std::fabs(jeep.gunCooldown - 0.75f) < 0.001f,
          "gun cooldown counts down in real simulated seconds");

    const VehicleState before = jeep;
    VehicleInput fullThrottle{};
    fullThrottle.throttle = 1.0f;
    const float invalidSteps[] = {
        -1.0f, std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::infinity(), 0.0f
    };
    for (float dt : invalidSteps) {
        StepVehicle(jeep, fullThrottle, dt, 5.0f);
        Check(jeep.speed == before.speed && jeep.position.z == before.position.z &&
                  jeep.position.y == before.position.y && jeep.yaw == before.yaw &&
                  jeep.gunCooldown == before.gunCooldown,
              "invalid, infinite, negative, or zero dt leaves vehicle unchanged");
    }
    StepVehicle(jeep, {}, 10.0f);
    Check(jeep.gunCooldown == 0.0f,
          "cooldown reaches zero without becoming negative");
}

void TestNearVehicleUsesFullThreeDimensionalDistance() {
    VehicleState heli{};
    heli.type = VehicleType::Helicopter;
    heli.position = {1.0f, 5.0f, -2.0f};
    Check(NearVehicle(heli, {1.0f, 5.0f, -2.0f}),
          "coincident actor is within interaction radius");
    Check(NearVehicle(heli, {1.0f, 8.0f, -2.0f}),
          "actor exactly at default interaction range can enter");
    Check(!NearVehicle(heli, {1.0f, 8.1f, -2.0f}),
          "actor far above vehicle is out of interaction range");
    Check(!NearVehicle(heli, {4.1f, 5.0f, -2.0f}),
          "actor too far laterally cannot enter");
    Check(!NearVehicle(heli, heli.position, -1.0f),
          "negative interaction range rejects proximity");
}

void TestDestroyedVehicleCannotDrive() {
    VehicleState wreck{};
    wreck.health = 0.0f;
    wreck.speed = 7.0f;
    wreck.position = {4.0f, 0.0f, -3.0f};
    VehicleInput drive{};
    drive.throttle = 1.0f;
    drive.steer = 1.0f;
    StepVehicle(wreck, drive, 1.0f);
    Check(wreck.speed == 0.0f && wreck.position.x == 4.0f &&
              wreck.position.z == -3.0f && wreck.yaw == 0.0f,
          "destroyed vehicle stops responding to driving controls");
}

} // namespace

int main() {
    TestVehicleCatalog();
    TestGroundThrottleMovesVehicle();
    TestCoastingAndBraking();
    TestSteeringFollowsMotion();
    TestHelicopterLiftsAndHovers();
    TestHelicopterCanYawInHover();
    TestPlaneClimbsByPitchAtAirspeed();
    TestPlaneHasNoReverseGear();
    TestPlaneStallsWithoutAirspeed();
    TestBoatDragsThroughWater();
    TestCooldownAndInvalidTimeSteps();
    TestNearVehicleUsesFullThreeDimensionalDistance();
    TestDestroyedVehicleCannotDrive();
    if (failures != 0) {
        std::cerr << failures << " vehicle tests failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All vehicle tests passed\n";
    return EXIT_SUCCESS;
}
