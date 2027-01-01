// Turns sounds placed in the world into what each ear hears. Works on plain
// numbers, so tests can listen to it without any audio hardware.
//
// Each source reaches the two ears at slightly different times, loudnesses and
// brightnesses, which is how people tell direction. Distance thins the highs,
// walls muffle, and buildings around you answer with an echo.
#pragma once

#include <array>
#include <memory>

#include "../core/math.h"
#include "ring.h"
#include "synth.h"

namespace vern {

inline constexpr int kMaxSpeakers = 8;  // players who can talk

struct PlayOptions {
    Vec3 position;
    float gain = 1, pitch = 1;
    float blocked = 0;        // 0 in the open, 1 fully behind a wall
    bool inHead = false;      // interface sounds: no position
    float echo = 1;           // how strongly buildings answer: a gunshot rings down the whole street
};

struct Surroundings {
    float enclosure = 0;      // 0 open field, 1 buildings all round
    float wallDistance = 20;  // metres, sets how late the echo is
    float wind = 0.5f;        // 0 to 1
    float city = 1;           // distant rumble, 0 to 1
    Vec3 leaves;              // nearest tree
    float leavesGain = 0;
};

struct EngineSound {
    Vec3 position;
    float rpm = 0;            // 0 is off
    float load = 0;           // how hard it is working, 0 to 1
    float skid = 0;           // tyres sliding, 0 to 1
    float speed = 0;          // metres per second, for road noise
    float blocked = 0;
    float health = 1;         // a damaged engine misses beats and rattles
};

struct RotorSound {
    Vec3 position;            // the hub
    float speed = 0;          // 0 stopped, 1 normal
    float load = 0;           // 1 in a hover; more makes the blades slap
    float engine = 0;         // health while it runs, 0 when off
    float blocked = 0;
};

struct TankSound {
    Vec3 position;            // the engine
    float rpm = 0;            // share of the most; 0 is off
    float load = 0;
    float tracks = 0;         // metres per second
    float turret = 0;         // its motor, 0 to 1
    float blocked = 0;
};

// The helicopter's miniguns: a roar, not single shots. Close by it drowns out
// everything else, voices included.
struct MinigunSound {
    Vec3 position;
    float spin = 0;           // of the barrels, 0 to 1
    bool firing = false;
    float blocked = 0;
};

class Mixer {
public:
    Mixer();
    ~Mixer();

    // From the game thread.
    void setListener(Pose head);
    void setSurroundings(const Surroundings& s);
    void play(Sound sound, const PlayOptions& options);
    void setEngine(const EngineSound& e);
    void setTank(const TankSound& t);
    void setRotor(const RotorSound& r);
    void setMinigun(const MinigunSound& m);
    void deafen(float amount);  // 0 to 1: muffled, with a ringing that fades
    void setSpeaker(int speaker, Vec3 position, float blocked);
    void pushSpeech(int speaker, const float* samples, int count);  // mono, 48 kHz

    // From the audio thread. Interleaved left and right.
    void render(float* out, int frames);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace vern
