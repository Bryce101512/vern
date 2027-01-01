// Decides what should be heard: footsteps, knocks, wind, trees, birds, echoes
// and how walls muffle each of them. The mixer does the actual sound.
#pragma once

#include <vector>

#include "../audio/mixer.h"
#include "../net/protocol.h"
#include "../physics/physics_world.h"

namespace vern {

class Soundscape {
public:
    void start(Mixer* mixer, const PhysicsWorld* physics, std::vector<Vec3> trees);
    void update(Pose head, float dt);

    void footstep(Vec3 at, float speed, bool own);
    void worldSound(const WorldSound& s);
    void notice(Sound sound);  // interface sounds
    void play(Sound sound, Vec3 at, float gain, float pitchSpread = 0.06f, float audible = 120);
    void deafen(float amount);  // 0 to 1: an explosion went off beside you
    void speaker(int id, Vec3 at);
    void engine(EngineSound e);
    void rotor(RotorSound r);
    void tank(TankSound t);
    void minigun(MinigunSound m);

    const Surroundings& around() const { return around_; }

private:
    float blocked(Vec3 at) const;
    void survey(float dt);

    Mixer* mixer_ = nullptr;
    const PhysicsWorld* physics_ = nullptr;
    std::vector<Vec3> trees_;
    Pose head_;
    Surroundings around_;
    float walls_[16] = {};       // distance to the nearest wall in 16 directions
    int direction_ = 0;
    float nextBird_ = 4;
    float speakerBlocked_[kMaxSpeakers] = {};
    uint32_t dice_ = 99;
    float random() { dice_ = dice_ * 1664525u + 1013904223u; return float(dice_ >> 8) / 16777216.0f; }
};

}  // namespace vern
