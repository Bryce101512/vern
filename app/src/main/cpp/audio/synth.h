// Guns are recordings of real ones (see tools/gun_recordings.py). Every other
// sound is calculated when the game starts.
// Struck objects are modelled as a few ringing tones plus a burst of noise,
// which is roughly how real ones work.
#pragma once

#include <cstdint>
#include <vector>

namespace vern {

inline constexpr int kSampleRate = 48000;

enum class Sound : uint8_t {
    StepAsphalt, StepConcrete, StepGrass, StepWater, Land,
    Grab, LadderGrab, LedgeGrab, Throw,
    HitCrate, HitAmmoBox, HitCan, HitBottle, HitBall,
    Bird, Join, Leave, MicOn, MicOff, Key, Crash, Door, Repair, Glass,
    ShotPistol, ShotRifle, ShotShotgun, ShotHeavy, MagazineOut, MagazineIn, Rack, DryFire, Casing,
    RifleOut, RifleIn, RifleRack, ShellIn, Pump,
    Blast, RocketLaunch, RocketIn, Pin, Lever, SmokeHiss, Cannon, Breech, Crunch,
    HitWall, HitMetal, HitDirt, Ping, Whiz, Confirm, Hurt, Down, Taken, Lost, Victory, Defeat,
    Count
};

class SoundBank {
public:
    SoundBank();
    int variants(Sound s) const { return int(sounds_[size_t(s)].size()); }
    const std::vector<float>& get(Sound s, int variant) const { return sounds_[size_t(s)][size_t(variant)]; }

private:
    std::vector<std::vector<float>> sounds_[size_t(Sound::Count)];
};

}  // namespace vern
