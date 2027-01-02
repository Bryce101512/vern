// How smoke moves. Every cloud is made of parcels of air that are carried by the wind and
// its eddies, rise while they are hot, roll over, take in the air around them and thin out.
// Only for show, except that the cloud of a smoke grenade is the same for everybody: it is
// worked out from its age alone, so nobody sees through a cloud that blinds someone else.
#pragma once

#include <list>
#include <vector>

#include "../physics/physics_world.h"
#include "../render/smoke.h"

namespace vern {

enum class SmokeKind : uint8_t { Gun, Blast, Vehicle, Flame, Fire, Dust, Thick, Count };

struct SmokeProfile {
    Vec3 color, second;   // how much light it scatters; each parcel is somewhere between the two
    float rise;           // metres per second squared for air as warm as it can be
    float cool, burn;     // share of its warmth, and of its glow, lost each second
    float fall;           // the same for its weight: dust comes down again
    float drag;           // how soon it moves with the air, per second
    float swirl, eddy;    // speed and size of the eddies that stir it
    float spread, mix;    // growth by itself (square metres per second) and by moving through air
    float life;           // seconds
    float ragged, crisp, grain, forward, tall = 1;  // its looks: see render/smoke.h
};
const SmokeProfile& smokeProfile(SmokeKind kind);

class Smoke {
public:
    struct Parcel {
        Vec3 at, velocity;
        float radius, mass, heat, warm, age, life, tint, ragged, grain, soft;  // heat: how it glows, warm: how it rises; soft: seconds to appear
        Quat turn;
        Vec3 spin, noise, drift;
        float grow = 0;  // metres per second, for drawing it between two steps
    };
    // The ring of air that an explosion sends up. It rolls over on itself and takes the smoke along.
    struct Ring { Vec3 at; float radius = 0, strength = 0, rising = 0; };
    struct Cloud {
        SmokeKind kind = SmokeKind::Blast;
        Vec3 color[2];
        std::vector<Parcel> parcels;
        Vec3 source;
        float ground = 0, quiet = 0, size = 1;  // quiet: seconds since anything was added
        float solid = 1, age = 0;               // solid: see SmokeCloud
        float owed = 1;                         // parcels still to come, for what gives off smoke evenly
        Ring ring;
        uint32_t turnOfWalls = 0;
    };

    void update(float dt, const PhysicsWorld* physics);
    // Adds to what is to be drawn.
    void show(std::vector<SmokeCloud>* clouds, std::vector<SmokeParcel>* parcels);

    Cloud& begin(SmokeKind kind, Vec3 at, float ground);            // a new cloud
    Cloud& keepOn(SmokeKind kind, Vec3 at, float ground, float within, const Vec3* color = nullptr);  // the one that is already coming from here, or a new one
    // thick: how much light a metre of its middle swallows.
    Parcel& add(Cloud& cloud, Vec3 at, Vec3 velocity, float radius, float thick, float heat, float tint = 0);
    // Air driven down by a rotor, for this frame.
    void blow(Vec3 hub, float reach, float speed) { if (speed > 0.5f) blowers_.push_back({hub, reach, speed}); }

    // The cloud of a smoke grenade, for this frame. strength and age as in game/blast.h.
    void thick(Vec3 at, float strength, float age);
    void clearThick() { grenades_.clear(); }

    size_t parcels() const { size_t n = 0; for (const Cloud& c : clouds_) n += c.parcels.size(); return n; }
    size_t clouds() const { return clouds_.size(); }
    Vec3 airAt(Vec3 p, float ground) const;  // the wind, without eddies
    void clear() { clouds_.clear(); grenades_.clear(); }

private:
    struct Blower { Vec3 hub; float reach, speed; };
    struct Grenade { Vec3 at; float strength, age; };
    static constexpr size_t kMostParcels = 380, kMostClouds = 26, kMostEach = 56;
    void step(Cloud& c, float dt, const PhysicsWorld* physics);
    void makeRoom();
    void grenadeParcels(const Grenade& g, std::vector<SmokeParcel>* out) const;
    float random() { dice_ = dice_ * 1664525u + 1013904223u; return float(dice_ >> 8) / 16777216.0f; }
    float range(float lo, float hi) { return lo + (hi - lo) * random(); }
    Vec3 scatter(float amount) { return {range(-amount, amount), range(-amount, amount), range(-amount, amount)}; }

    std::list<Cloud> clouds_;  // a list, so that a reference to one stays good while others come and go
    std::vector<Blower> blowers_;
    std::vector<Grenade> grenades_;
    float thickSolid_[8] = {1, 1, 1, 1, 1, 1, 1, 1};
    float clock_ = 0, owed_ = 0;
    uint32_t dice_ = 90017;
};

}  // namespace vern
