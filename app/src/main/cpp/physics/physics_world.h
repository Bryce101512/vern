// Rigid bodies and the walking capsule, built on Jolt Physics. Jolt itself is
// hidden inside physics_world.cpp, so the rest of the game compiles quickly and
// never depends on it directly.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "../core/math.h"
#include "../world/scene.h"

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

    void addSolids(const std::vector<Solid>& solids);  // call once, adds the ground too

    BodyId addBox(Vec3 halfSize, Pose pose, float mass);
    BodyId addCylinder(float radius, float halfHeight, Pose pose, float mass);
    BodyId addSphere(float radius, Pose pose, float mass);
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

    // Another player's solid outline. Pushes loose objects, blocks walking.
    BodyId addOutline(Vec3 feet, float height);
    void moveOutline(BodyId id, Vec3 feet, float height, float dt);
    void removeBody(BodyId id);

    // Moves a body toward a pose with velocity, so it still collides on the way.
    void driveTo(BodyId id, Pose target, float maxSpeed, float dt);

    BodyId nearestBody(Vec3 point, float radius) const;  // kNoBody if none
    // Distance to the first thing hit, or `maxDistance`. Looks at the fixed world only if asked.
    float raycast(Vec3 origin, Vec3 direction, float maxDistance, bool staticOnly = false) const;

    void createWalker(Vec3 feet);
    void followHead(Vec3 step, float dt);  // the player really moved this far, sideways
    void walk(const WalkInput& input, float dt);
    Vec3 walkerFeet() const;
    void setWalkerFeet(Vec3 feet);
    bool walkerFits(Vec3 feet, float height) const;
    bool onGround() const;

    void step(float dt);

    // New knocks since the last call: a loose body met something at this speed.
    struct Impact { BodyId body; Vec3 position; float speed; };
    std::vector<Impact> takeImpacts();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace vern
