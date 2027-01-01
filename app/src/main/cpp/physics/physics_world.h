// Rigid bodies and the walking capsule, built on Jolt Physics. Jolt itself is
// hidden inside physics_world.cpp, so the rest of the game compiles quickly and
// never depends on it directly.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "../core/math.h"
#include "../world/scene.h"
#include "car_model.h"

namespace vern {

using BodyId = uint32_t;
inline constexpr BodyId kNoBody = 0xffffffffu;

struct WalkInput {
    Vec3 velocity;          // metres per second. Vertical part is used only while climbing.
    bool jump = false;
    bool climbing = false;  // hanging from the hands: no gravity
    float height = 1.8f;    // body height, follows the real head
};

class PhysicsWorld {
public:
    PhysicsWorld();
    ~PhysicsWorld();
    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    // The fixed parts of the map, prepared once and then shared: a server with
    // twenty rooms needs only one copy.
    struct Map;
    static std::shared_ptr<const Map> makeMap(const std::vector<Solid>& solids, const CountryHills& land);
    void addMap(const std::shared_ptr<const Map>& map);

    BodyId addBox(Vec3 halfSize, Pose pose, float mass);
    BodyId addCylinder(float radius, float halfHeight, Pose pose, float mass);
    BodyId addSphere(float radius, Pose pose, float mass);
    // Like addBox, but while someone holds it, it passes through everything: a gun must go where you aim it.
    BodyId addGun(Vec3 halfSize, Pose pose, float mass);
    void passPeople(BodyId id);  // thrown from right beside your body, it must not bounce off you
    Pose pose(BodyId id) const;
    Vec3 velocity(BodyId id) const;
    void setVelocity(BodyId id, Vec3 linear, Vec3 angular);
    void teleport(BodyId id, Pose pose);
    Vec3 spin(BodyId id) const;
    bool asleep(BodyId id) const;
    bool touching(BodyId a, BodyId b) const;  // during the last step
    std::vector<BodyId> walkerTouches() const;

    // Who moves this body? Held things ignore the player's own capsule. Without
    // gravity it goes only where it is put (carried, or moved by someone else).
    void setMotion(BodyId id, bool held, bool gravity);
    // Puts a body somewhere at rest, without waking it if nothing changed.
    void place(BodyId id, Pose pose);

    // Like place(), for something large that others see moving.
    void placeMoving(BodyId id, Pose pose, Vec3 linear, Vec3 angular);

    // A four-wheel-drive car with springs, tyres, an engine and a gearbox.
    // setMotion(id, false, gravity) without gravity switches all that off, for while someone else drives it.
    struct VehicleState {
        float spring[4] = {};   // distance from the mount to the wheel's centre
        float slip = 0;         // 0 rolling cleanly, 1 tyres sliding
        float rpm = 0;
        int gear = 0;           // -1 reverse, 0 between gears
        float speed = 0;        // forward, metres per second
        int wheelsDown = 0;
    };
    BodyId addJeep(Pose pose);
    BodyId addHelicopter(Pose pose);  // flown by physics/helicopter.h
    BodyId addTank(Pose pose);
    void driveTracks(BodyId id, float left, float right, float brake);  // each track, -1 to 1
    struct TrackState {
        float speed[2] = {};    // of the left and right track over the ground, metres per second
        float spring[2][8] = {};
        float rpm = 0;          // share of the most, 0 to 1
        bool down = false;      // on its tracks
    };
    TrackState tracks(BodyId id) const;
    // A car with nobody in it gives way under the tank instead of stopping it.
    void setCrushable(BodyId car, bool on);
    // Presses down whatever part of the car the tank has driven onto. Returns how much gave way, in metres of metal.
    float flatten(BodyId car, BodyId tank, float dt);
    BodyId addSedan(Pose pose);  // parked: it can be shoved, rolled and wrecked, but not driven

    // Bodywork. Crumpling is worked out only by whoever runs the car; everyone
    // else is told its shape.
    void setCrumple(BodyId id, bool on);
    const SoftBody& metal(BodyId id) const;
    const CarModel& carModel(BodyId id) const;
    void setMetal(BodyId id, const std::vector<Vec3>& moved);  // empty: as new
    void mendMetal(BodyId id, float amount);
    // An explosion nearby pushes the metal in by up to this many metres, all at once.
    void dent(BodyId id, Vec3 from, float deep);
    float metalDistance(BodyId id, Vec3 from) const;  // to the nearest part of a car
    float crumpleMicroseconds() const;  // spent on bending metal in the last step

    void drive(BodyId id, float throttle, float steer, float brake, float handbrake);  // throttle below 0 is reverse
    VehicleState vehicle(BodyId id) const;
    void setTyreGrip(BodyId id, int wheel, float grip);  // 1 good, less when flat

    // Another player's solid outline. Pushes loose objects, blocks walking.
    BodyId addOutline(Vec3 feet, float height);
    void moveOutline(BodyId id, Vec3 feet, float height, float dt);
    void removeBody(BodyId id);

    // Moves a body toward a pose with velocity, so it still collides on the way.
    void driveTo(BodyId id, Pose target, float maxSpeed, float dt);

    BodyId nearestBody(Vec3 point, float radius) const;  // kNoBody if none
    // Distance to the first thing hit, or `maxDistance`. Looks at the fixed world only if asked.
    float raycast(Vec3 origin, Vec3 direction, float maxDistance, bool staticOnly = false) const;

    // What a bullet going from one point to another meets first. Players are not included.
    struct Strike {
        BodyId body = kNoBody;  // kNoBody if nothing
        bool fixed = false;     // part of the map
        float share = 1;        // how far along the way
        Vec3 position, normal;
    };
    Strike bullet(Vec3 from, Vec3 to, BodyId ignore = kNoBody) const;
    void push(BodyId id, Vec3 at, Vec3 impulse);

    void createWalker(Vec3 feet);
    void followHead(Vec3 step, float dt);  // the player really moved this far, sideways
    void walk(const WalkInput& input, float dt);
    Vec3 walkerFeet() const;
    void setWalkerFeet(Vec3 feet);
    bool walkerFits(Vec3 feet, float height) const;
    bool onGround() const;

    void step(float dt);

    // New knocks since the last call: a loose body met something at this speed.
    struct Impact {
        BodyId body;
        Vec3 position;
        float speed;
        Vec3 into;     // direction the body was pushed in
        float weight;  // how heavy the other thing is beside it: 1 a wall, near 0 a tin can
    };
    std::vector<Impact> takeImpacts();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace vern
