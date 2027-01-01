#include "synth.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>

namespace vern {
namespace {

constexpr float kTau = 6.28318531f;
using Wave = std::vector<float>;

struct Noise {
    uint32_t state;
    float next() {  // -1 to 1
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        return float(int32_t(state)) / 2147483648.0f;
    }
    float range(float lo, float hi) { return lo + (hi - lo) * (next() * 0.5f + 0.5f); }
};

// Two-pole filter (state variable form), stable at any setting we use.
struct Filter {
    float low = 0, band = 0;
    void run(float in, float hz, float q, float* lowOut, float* bandOut, float* highOut) {
        const float g = std::tan(3.14159265f * std::min(hz, 20000.0f) / kSampleRate), k = 1.0f / q;
        const float a = 1.0f / (1.0f + g * (g + k));
        const float v3 = in - low;
        const float v1 = a * band + g * a * v3;
        const float v2 = low + g * v1;
        band = 2 * v1 - band;
        low = 2 * v2 - low;
        if (lowOut) *lowOut = v2;
        if (bandOut) *bandOut = v1 * k;
        if (highOut) *highOut = in - k * v1 - v2;
    }
};

Wave silence(float seconds) { return Wave(size_t(seconds * kSampleRate), 0.0f); }

// A decaying tone, as if something was struck.
void ring(Wave& w, float at, float hz, float decay, float gain, float bend = 0) {
    float phase = 0;
    for (size_t i = size_t(at * kSampleRate); i < w.size(); ++i) {
        const float t = float(i) / kSampleRate - at;
        const float e = std::exp(-t / decay);
        if (e < 1e-4f) break;
        phase += hz * (1.0f + bend * std::exp(-t * 40.0f)) / kSampleRate;
        w[i] += std::sin(kTau * phase) * e * gain * std::min(1.0f, t * 4000.0f);
    }
}

// A burst of filtered noise with a soft start.
void hiss(Wave& w, Noise& n, float at, float attack, float decay, float hz, float q, float gain, bool low = false) {
    Filter f;
    for (size_t i = size_t(at * kSampleRate); i < w.size(); ++i) {
        const float t = float(i) / kSampleRate - at;
        const float e = t < attack ? t / attack : std::exp(-(t - attack) / decay);
        if (t > attack && e < 1e-4f) break;
        float l, b;
        f.run(n.next(), hz, q, &l, &b, nullptr);
        w[i] += (low ? l : b) * e * gain;
    }
}

// Tiny random clicks: gravel, grit, grass blades.
void grit(Wave& w, Noise& n, float from, float to, int count, float hz, float gain) {
    for (int i = 0; i < count; ++i) {
        const float at = n.range(from, to);
        hiss(w, n, at, 0.0004f, n.range(0.0012f, 0.004f), hz * n.range(0.6f, 1.5f), 1.4f, gain * n.range(0.2f, 1.0f));
    }
}

void finish(Wave& w, float peak) {
    float most = 1e-6f;
    for (float v : w) most = std::max(most, std::fabs(v));
    const size_t fade = std::min<size_t>(w.size(), 480);
    for (size_t i = 0; i < w.size(); ++i) {
        w[i] *= peak / most;
        if (i >= w.size() - fade) w[i] *= float(w.size() - i) / float(fade);
    }
}

// Boot: heel, then the sole rolling onto the ground.
Wave step(Noise& n, float heelHz, float heelGain, float soleHz, float soleGain, int grains, float grainHz) {
    Wave w = silence(0.30f);
    const float roll = n.range(0.055f, 0.085f);
    ring(w, 0.002f, heelHz * n.range(0.9f, 1.1f), 0.022f, heelGain, 0.5f);
    hiss(w, n, 0.002f, 0.002f, 0.016f, soleHz * 0.6f, 0.8f, soleGain);
    hiss(w, n, roll, 0.010f, 0.035f, soleHz, 0.7f, soleGain * 0.55f);
    grit(w, n, 0.004f, roll + 0.09f, grains, grainHz, soleGain * 0.5f);
    return w;
}

Wave struck(Noise& n, float seconds, std::initializer_list<float> tones, float decay, float noiseHz, float noiseGain, float noiseDecay) {
    Wave w = silence(seconds);
    float gain = 1;
    for (float hz : tones) {
        ring(w, 0.001f, hz * n.range(0.97f, 1.03f), decay * n.range(0.7f, 1.2f) * std::sqrt(*tones.begin() / hz), gain * n.range(0.6f, 1.0f));
        gain *= 0.82f;
    }
    hiss(w, n, 0.0005f, 0.0006f, noiseDecay, noiseHz, 0.8f, noiseGain);
    return w;
}

Wave chirp(Noise& n) {
    Wave w = silence(0.75f);
    const int notes = 2 + int(n.range(0, 3.99f));
    const float base = n.range(3000, 4600);
    float at = 0.01f;
    for (int k = 0; k < notes; ++k) {
        const float length = n.range(0.045f, 0.10f), rise = n.range(-900, 1300), warble = n.range(0, 250);
        float phase = 0;
        for (size_t i = size_t(at * kSampleRate); i < std::min(w.size(), size_t((at + length) * kSampleRate)); ++i) {
            const float t = (float(i) / kSampleRate - at) / length;
            phase += (base + rise * t + warble * std::sin(kTau * 45 * t * length)) / kSampleRate;
            w[i] += std::sin(kTau * phase) * std::sin(3.14159265f * std::min(t, 1.0f));
        }
        at += length + n.range(0.02f, 0.07f);
    }
    return w;
}

Wave tones(std::initializer_list<float> notes, float spacing) {
    Wave w = silence(spacing * float(notes.size()) + 0.35f);
    float at = 0.002f;
    for (float hz : notes) {
        ring(w, at, hz, 0.10f, 1.0f);
        ring(w, at, hz * 2, 0.05f, 0.25f);
        at += spacing;
    }
    return w;
}

// A shot: the crack of the muzzle, a punch in the chest, and the air settling.
Wave gunshot(Noise& n, float seconds, float punchHz, float punch, float crackHz, float crack, float tail, float tailHz) {
    Wave w = silence(seconds);
    hiss(w, n, 0.0f, 0.0002f, 0.0045f, crackHz, 0.5f, crack * 2.2f);
    hiss(w, n, 0.0005f, 0.0008f, 0.022f, crackHz * 0.45f, 0.6f, crack * 1.5f);
    ring(w, 0.0004f, punchHz * n.range(0.96f, 1.04f), 0.035f, punch * 1.6f, 1.8f);
    ring(w, 0.0004f, punchHz * 0.55f, 0.060f, punch, 1.0f);
    hiss(w, n, 0.002f, 0.004f, tail, tailHz, 0.5f, 0.50f, true);
    hiss(w, n, 0.030f, 0.030f, tail * 2.2f, tailHz * 0.45f, 0.5f, 0.28f, true);
    for (float& v : w) v = std::tanh(v * 1.7f);
    return w;
}

// Two or three hard clicks: a catch, a spring, metal seating.
Wave clicks(Noise& n, float seconds, std::initializer_list<std::pair<float, float>> hits) {
    Wave w = silence(seconds);
    for (const auto& [at, hz] : hits) {
        ring(w, at, hz * n.range(0.97f, 1.03f), 0.012f, 0.9f);
        ring(w, at, hz * 2.37f, 0.007f, 0.5f);
        hiss(w, n, at, 0.0004f, 0.007f, hz * 1.9f, 0.9f, 1.1f);
    }
    return w;
}

}  // namespace

SoundBank::SoundBank() {
    Noise n{0x1234567u};
    const auto add = [&](Sound s, Wave w, float peak) {
        finish(w, peak);
        sounds_[size_t(s)].push_back(std::move(w));
    };
    for (int i = 0; i < 6; ++i) {  // enough variety that walking does not sound like a machine
        add(Sound::StepAsphalt, step(n, 105, 1.0f, 1700, 1.3f, 14, 3800), 0.50f);
        add(Sound::StepConcrete, step(n, 130, 0.9f, 2300, 1.0f, 5, 4600), 0.50f);
        add(Sound::StepGrass, step(n, 75, 0.7f, 900, 0.8f, 46, 3000), 0.42f);
    }
    for (int i = 0; i < 3; ++i) {
        Wave w = silence(0.45f);
        ring(w, 0.001f, 62 * n.range(0.9f, 1.1f), 0.060f, 1.0f, 0.8f);
        hiss(w, n, 0.001f, 0.002f, 0.040f, 800, 0.7f, 1.2f);
        hiss(w, n, 0.030f, 0.010f, 0.060f, 2600, 0.8f, 0.30f);  // kit rattling
        add(Sound::Land, w, 0.75f);

        w = silence(0.16f);
        hiss(w, n, 0.001f, 0.006f, 0.022f, 1300, 0.7f, 1.0f);
        hiss(w, n, 0.030f, 0.008f, 0.025f, 2400, 0.8f, 0.5f);
        add(Sound::Grab, w, 0.28f);

        add(Sound::LadderGrab, struck(n, 0.7f, {318, 771, 1243, 2105, 3320}, 0.13f, 3000, 0.7f, 0.006f), 0.45f);

        w = silence(0.25f);
        ring(w, 0.001f, 150, 0.018f, 0.8f);
        hiss(w, n, 0.001f, 0.002f, 0.020f, 1500, 0.7f, 1.2f);
        hiss(w, n, 0.020f, 0.015f, 0.045f, 3300, 0.8f, 0.45f);
        add(Sound::LedgeGrab, w, 0.42f);

        w = silence(0.35f);
        Filter f;
        for (size_t k = 0; k < w.size(); ++k) {  // air moving past an arm
            const float t = float(k) / float(w.size());
            float b;
            f.run(n.next(), 350 + 900 * std::sin(3.14159265f * t), 1.6f, nullptr, &b, nullptr);
            w[k] = b * std::pow(std::sin(3.14159265f * t), 2.0f);
        }
        add(Sound::Throw, w, 0.25f);
    }
    for (int i = 0; i < 4; ++i) {
        add(Sound::HitCrate, struck(n, 0.5f, {142, 231, 356, 498, 742, 1130}, 0.045f, 1100, 1.3f, 0.012f), 0.85f);
        add(Sound::HitAmmoBox, struck(n, 0.8f, {287, 433, 812, 1377, 2240, 3560}, 0.085f, 2600, 1.0f, 0.008f), 0.75f);
        add(Sound::HitCan, struck(n, 0.5f, {1180, 1890, 2740, 4120, 5630}, 0.040f, 5200, 1.2f, 0.005f), 0.55f);
        add(Sound::HitBottle, struck(n, 0.7f, {2150, 3460, 5230, 7420, 9100}, 0.090f, 6500, 0.5f, 0.003f), 0.50f);
        Wave w = silence(0.25f);
        ring(w, 0.001f, 190 * n.range(0.95f, 1.05f), 0.030f, 1.0f, 0.6f);
        hiss(w, n, 0.001f, 0.001f, 0.010f, 1400, 0.8f, 0.5f);
        add(Sound::HitBall, w, 0.55f);
    }
    for (int i = 0; i < 8; ++i) add(Sound::Bird, chirp(n), 0.30f);
    add(Sound::Join, tones({523.3f, 784.0f}, 0.11f), 0.22f);
    add(Sound::Leave, tones({659.3f, 440.0f}, 0.11f), 0.20f);
    add(Sound::MicOn, tones({880.0f}, 0.05f), 0.16f);
    add(Sound::MicOff, tones({440.0f}, 0.05f), 0.16f);
    Wave click = silence(0.08f);
    ring(click, 0.001f, 1450, 0.010f, 1.0f);
    hiss(click, n, 0.001f, 0.0005f, 0.006f, 3200, 0.8f, 0.8f);
    add(Sound::Key, click, 0.30f);
    for (int i = 0; i < 3; ++i) {
        Wave w = struck(n, 1.1f, {71, 118, 187, 263, 411, 690, 1130}, 0.11f, 900, 2.2f, 0.050f);  // sheet metal giving way
        grit(w, n, 0.02f, 0.45f, 50, 2600, 1.1f);                                               // and bits falling off
        add(Sound::Crash, w, 0.92f);
        w = struck(n, 0.35f, {96, 173, 322}, 0.035f, 1500, 0.9f, 0.014f);
        hiss(w, n, 0.055f, 0.002f, 0.010f, 2600, 0.8f, 0.5f);
        add(Sound::Door, w, 0.50f);
    }
    for (int i = 0; i < 4; ++i) add(Sound::Repair, struck(n, 0.5f, {640, 1410, 2290, 3720}, 0.060f, 4200, 0.35f, 0.004f), 0.45f);  // spanner on a bolt
    for (int i = 0; i < 3; ++i) {  // a pane giving way, then pieces landing
        Wave w = struck(n, 0.9f, {2900, 4300, 5600, 7100}, 0.050f, 7000, 0.9f, 0.006f);
        grit(w, n, 0.03f, 0.60f, 70, 5200, 0.55f);
        add(Sound::Glass, w, 0.50f);
    }
    for (int i = 0; i < 6; ++i) add(Sound::StepWater, step(n, 60, 0.35f, 620, 1.7f, 70, 5200), 0.46f);
    for (int i = 0; i < 4; ++i) {
        add(Sound::ShotPistol, gunshot(n, 0.75f, 190, 0.9f, 3600, 1.0f, 0.070f, 1500), 0.90f);
        add(Sound::ShotRifle, gunshot(n, 0.95f, 150, 1.0f, 4300, 1.3f, 0.100f, 1300), 0.94f);
        add(Sound::ShotShotgun, gunshot(n, 1.15f, 92, 1.5f, 2500, 1.0f, 0.140f, 900), 0.94f);
        add(Sound::ShotHeavy, gunshot(n, 1.0f, 105, 1.4f, 2900, 1.1f, 0.110f, 1000), 0.94f);
        add(Sound::Casing, struck(n, 0.35f, {4200, 6900, 9300}, 0.030f, 8000, 0.3f, 0.002f), 0.20f);
        Wave w = struck(n, 0.35f, {310, 620}, 0.012f, 2600, 2.0f, 0.016f);
        grit(w, n, 0.01f, 0.20f, 26, 3800, 0.6f);
        add(Sound::HitWall, w, 0.62f);
        w = struck(n, 0.40f, {920, 2130, 3370, 5210}, 0.040f, 5200, 1.1f, 0.004f);
        add(Sound::HitMetal, w, 0.60f);
        w = silence(0.28f);
        ring(w, 0.001f, 120, 0.020f, 1.0f, 0.8f);
        hiss(w, n, 0.001f, 0.002f, 0.030f, 900, 0.7f, 1.2f);
        add(Sound::HitDirt, w, 0.50f);
        add(Sound::Ping, struck(n, 1.4f, {1320, 2480, 3950, 5480}, 0.260f, 6000, 0.5f, 0.003f), 0.60f);
        w = silence(0.30f);
        Filter f;
        for (size_t k = 0; k < w.size(); ++k) {  // passing your ear
            const float t = float(k) / float(w.size());
            float b;
            f.run(n.next(), 4600 - 3300 * t, 3.5f, nullptr, &b, nullptr);
            w[k] = b * std::exp(-t * 7.0f);
        }
        hiss(w, n, 0.0f, 0.0002f, 0.0016f, 5200, 0.6f, 1.2f);
        add(Sound::Whiz, w, 0.55f);
        add(Sound::MagazineOut, clicks(n, 0.25f, {{0.002f, 1500}, {0.055f, 820}}), 0.42f);
        add(Sound::MagazineIn, clicks(n, 0.25f, {{0.002f, 900}, {0.040f, 1350}}), 0.50f);
        add(Sound::Rack, clicks(n, 0.35f, {{0.002f, 1100}, {0.090f, 760}, {0.105f, 1650}}), 0.55f);
        w = silence(0.35f);
        ring(w, 0.001f, 78, 0.050f, 1.0f, 0.7f);
        hiss(w, n, 0.001f, 0.002f, 0.025f, 700, 0.7f, 0.9f);
        add(Sound::Hurt, w, 0.70f);
    }
    add(Sound::DryFire, clicks(n, 0.08f, {{0.001f, 2100}}), 0.32f);
    add(Sound::Confirm, tones({1480.0f}, 0.03f), 0.12f);
    add(Sound::Down, tones({196.0f, 147.0f}, 0.22f), 0.35f);
}

}  // namespace vern
