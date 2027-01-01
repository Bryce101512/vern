// Cars that crumple. The body is a cage of points (nodes) joined by beams that
// bend for good when pushed too hard, the way BeamNG builds its cars. Nodes in
// the middle are bolted to the cabin, which stays rigid and is moved by the
// ordinary physics. Everything else can crush, fold and twist.
//
// The cage is worked out only while a car is actually crashing. A car that is
// driving or parked costs nothing, and that is what makes it fast enough for a headset.
#pragma once

#include <cstdint>
#include <vector>

#include "../core/math.h"

namespace vern {

struct SoftNode {
    Vec3 rest;
    float inverseMass = 1;  // 0: bolted to the cabin
    bool outside = false;   // can touch the world
};
struct SoftBeam {
    uint16_t a, b;
    float length;           // when new
    float yield;            // newtons before it gives way for good
};

struct Cage {
    std::vector<SoftNode> nodes;
    std::vector<SoftBeam> beams;
};

// Something a node is pressed against, in the car's own space.
struct SoftContact {
    uint16_t node;
    Vec3 point, normal;     // normal points out of the surface, toward the car
    Vec3 velocity;          // of the surface, in the car's axes but measured against the ground
    int other = -1;         // which entry of `pushes` takes the reaction; -1 for the fixed world
};

// The rigid cabin, in its own axes.
struct Chassis {
    Vec3 velocity, spin;
    Vec3 centre;            // balance point
    float inverseMass = 0;
    Vec3 inverseInertia;    // about the three axes
    Vec3 velocityAt(Vec3 p) const { return velocity + cross(spin, p - centre); }
    void push(Vec3 impulse, Vec3 at) {
        velocity = velocity + impulse * inverseMass;
        const Vec3 t = cross(at - centre, impulse);
        spin = spin + Vec3{t.x * inverseInertia.x, t.y * inverseInertia.y, t.z * inverseInertia.z};
    }
};

struct SoftPush { Vec3 impulse, twist; };  // on another body: total, and about the car's own origin

class SoftBody {
public:
    explicit SoftBody(const Cage& cage);

    // Moves the metal by one frame and pushes back on the chassis.
    void step(float dt, Chassis& chassis, std::vector<SoftContact> contacts, std::vector<SoftPush>* pushes);

    bool awake() const { return awake_ > 0; }
    void wake() { awake_ = 0.35f; }
    void rest();                          // stop moving and keep this shape

    Vec3 node(size_t i) const { return position_[i]; }
    Vec3 moved(size_t i) const { return position_[i] - cage_->nodes[i].rest; }
    bool isDented() const { return dented_; }
    uint32_t version() const { return version_; }  // changes whenever the shape does
    const Cage& cage() const { return *cage_; }

    void setShape(const std::vector<Vec3>& moved);  // from another player; empty means as new
    void mend(float amount);              // 1 fixes everything

    static constexpr int kSteps = 10;     // small steps per frame

private:
    const Cage* cage_;
    std::vector<Vec3> position_, before_, velocity_;
    std::vector<float> length_;           // of each beam now that it has been bent
    // The part of the cage being worked on this frame, packed for speed.
    struct Work { uint16_t a, b, beam; float wa, wb, most, whole, length; };
    std::vector<Work> working_;
    std::vector<uint16_t> moving_;
    std::vector<uint8_t> live_;
    struct Around { Vec3 sum; int count = 0; };
    std::vector<Around> around_;
    float awake_ = 0;
    float calm_ = 0;
    bool dented_ = false;
    uint32_t version_ = 1;
};

}  // namespace vern
