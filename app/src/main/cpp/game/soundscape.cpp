#include "soundscape.h"

#include <algorithm>
#include <cmath>

#include "../world/surface.h"

namespace vern {
namespace {

constexpr float kFar = 45.0f;  // walls further than this do not echo noticeably

struct Recipe { Sound sound; float gain, pitchSpread; };
Recipe recipeFor(WorldSoundKind kind) {
    switch (kind) {
        case WorldSoundKind::Grab: return {Sound::Grab, 0.6f, 0.10f};
        case WorldSoundKind::LadderGrab: return {Sound::LadderGrab, 0.8f, 0.06f};
        case WorldSoundKind::LedgeGrab: return {Sound::LedgeGrab, 0.8f, 0.08f};
        case WorldSoundKind::Throw: return {Sound::Throw, 0.8f, 0.10f};
        case WorldSoundKind::Land: return {Sound::Land, 0.9f, 0.06f};
        case WorldSoundKind::HitCrate: return {Sound::HitCrate, 1.5f, 0.08f};
        case WorldSoundKind::HitAmmoBox: return {Sound::HitAmmoBox, 1.3f, 0.07f};
        case WorldSoundKind::HitCan: return {Sound::HitCan, 1.1f, 0.08f};
        case WorldSoundKind::HitBottle: return {Sound::HitBottle, 1.1f, 0.06f};
        case WorldSoundKind::HitBall: return {Sound::HitBall, 1.2f, 0.06f};
        case WorldSoundKind::Crash: return {Sound::Crash, 2.6f, 0.08f};
        case WorldSoundKind::Repair: return {Sound::Repair, 0.9f, 0.09f};
        case WorldSoundKind::MagazineOut: return {Sound::MagazineOut, 0.55f, 0.03f};
        case WorldSoundKind::MagazineIn: return {Sound::MagazineIn, 0.60f, 0.03f};
        case WorldSoundKind::Rack: return {Sound::Rack, 0.65f, 0.03f};
        case WorldSoundKind::RifleOut: return {Sound::RifleOut, 0.55f, 0.03f};
        case WorldSoundKind::RifleIn: return {Sound::RifleIn, 0.65f, 0.03f};
        case WorldSoundKind::RifleRack: return {Sound::RifleRack, 0.70f, 0.03f};
        case WorldSoundKind::ShellIn: return {Sound::ShellIn, 0.60f, 0.05f};
        case WorldSoundKind::Pump: return {Sound::Pump, 0.80f, 0.04f};
        case WorldSoundKind::Pin: return {Sound::Pin, 0.7f, 0.04f};
        case WorldSoundKind::Lever: return {Sound::Lever, 0.9f, 0.05f};
        case WorldSoundKind::RocketIn: return {Sound::RocketIn, 0.8f, 0.03f};
        case WorldSoundKind::Breech: return {Sound::Breech, 1.1f, 0.03f};
        case WorldSoundKind::Crunch: return {Sound::Crunch, 3.4f, 0.10f};
        case WorldSoundKind::DryFire: return {Sound::DryFire, 0.5f, 0.03f};
        case WorldSoundKind::Glass: return {Sound::Glass, 1.6f, 0.10f};
        case WorldSoundKind::Door: return {Sound::Door, 0.9f, 0.05f};
    }
    return {Sound::Grab, 0.5f, 0.1f};
}

}  // namespace

void Soundscape::start(Mixer* mixer, const PhysicsWorld* physics, std::vector<Vec3> trees) {
    mixer_ = mixer;
    physics_ = physics;
    trees_ = std::move(trees);
    for (float& w : walls_) w = kFar;
}

// 0 in plain view, 1 fully hidden. Two rays, so an edge muffles halfway.
float Soundscape::blocked(Vec3 at) const {
    const Vec3 way = at - head_.position;
    const float d = length(way);
    if (d < 0.6f) return 0;
    const auto hidden = [&](Vec3 target) {
        const Vec3 w = target - head_.position;
        const float l = length(w);
        return physics_->raycast(head_.position, w, l - 0.15f, true) < l - 0.16f ? 0.5f : 0.0f;
    };
    return hidden(at + Vec3{0, 0.05f, 0}) + hidden(at + Vec3{0, 0.9f, 0});
}

// Feels out the space one direction per frame: where are the walls?
void Soundscape::survey(float dt) {
    const float a = 6.2831853f * float(direction_) / 16.0f;
    walls_[direction_] = physics_->raycast(head_.position, {std::sin(a), 0.10f, std::cos(a)}, kFar, true);
    direction_ = (direction_ + 1) % 16;
    float closed = 0, nearest = 0, weight = 0;
    for (float w : walls_) {
        const float share = 1.0f - clampf(w / kFar, 0, 1);
        closed += std::sqrt(share);
        nearest += w * share;
        weight += share;
    }
    around_.enclosure = clampf(closed / 16.0f * 1.25f, 0, 1);
    if (weight > 0.01f) around_.wallDistance += (std::max(nearest / weight, 3.0f) - around_.wallDistance) * easing(3.0f, dt);
    around_.wind = clampf(0.42f + head_.position.y * 0.035f, 0, 1);  // windier on the roofs

    around_.leavesGain = 0;
    float best = 30.0f;
    for (Vec3 tree : trees_) {
        const float d = length(tree - head_.position);
        if (d < best) { best = d; around_.leaves = tree; around_.leavesGain = 1; }
    }
}

void Soundscape::update(Pose head, float dt) {
    if (!mixer_) return;
    head_ = head;
    mixer_->setListener(head);
    survey(dt);
    mixer_->setSurroundings(around_);

    nextBird_ -= dt;
    if (nextBird_ < 0 && !trees_.empty()) {
        nextBird_ = 3.0f + random() * 14.0f;
        PlayOptions o;
        o.position = trees_[size_t(random() * float(trees_.size())) % trees_.size()] + Vec3{random() - 0.5f, 0.6f, random() - 0.5f};
        o.gain = 1.1f;
        o.pitch = 0.9f + random() * 0.25f;
        o.blocked = blocked(o.position);
        mixer_->play(Sound::Bird, o);
    }
}

void Soundscape::footstep(Vec3 at, float speed, bool own) {
    if (!mixer_ || length(at - head_.position) > 60.0f) return;
    const Surface s = surfaceAt(at);
    PlayOptions o;
    o.position = at;
    // Your own steps sit lower: you notice other people's more than yours.
    o.gain = clampf(0.25f + speed * 0.20f, 0.2f, 1.1f) * (own ? 0.55f : 1.15f);
    o.pitch = 0.93f + random() * 0.14f;
    o.blocked = own ? 0 : blocked(at);
    mixer_->play(s == Surface::Asphalt ? Sound::StepAsphalt : s == Surface::Concrete ? Sound::StepConcrete : s == Surface::Water ? Sound::StepWater : Sound::StepGrass, o);
}

void Soundscape::worldSound(const WorldSound& s) {
    if (!mixer_ || length(s.position - head_.position) > 120.0f) return;
    const Recipe r = recipeFor(s.kind);
    PlayOptions o;
    o.position = s.position;
    o.gain = r.gain * mixf(0.12f, 1.0f, s.strength);
    // Hard knocks sound slightly brighter than soft ones.
    o.pitch = (1.0f + (random() * 2 - 1) * r.pitchSpread) * mixf(0.94f, 1.05f, s.strength);
    o.blocked = blocked(s.position);
    mixer_->play(r.sound, o);
}

void Soundscape::play(Sound sound, Vec3 at, float gain, float pitchSpread, float audible) {
    if (!mixer_ || length(at - head_.position) > audible) return;
    PlayOptions o;
    o.position = at;
    o.gain = gain;
    o.pitch = 1.0f + (random() * 2 - 1) * pitchSpread;
    o.blocked = blocked(at);
    if (sound == Sound::ShotPistol || sound == Sound::ShotRifle || sound == Sound::ShotShotgun || sound == Sound::RocketLaunch) o.echo = 2.6f;
    if (sound == Sound::Blast || sound == Sound::Cannon) { o.echo = 3.2f; o.blocked *= 0.6f; }  // it comes round corners
    mixer_->play(sound, o);
}

void Soundscape::deafen(float amount) { if (mixer_) mixer_->deafen(amount); }

void Soundscape::notice(Sound sound) {
    if (!mixer_) return;
    PlayOptions o;
    o.inHead = true;
    mixer_->play(sound, o);
}

void Soundscape::speaker(int id, Vec3 at) {
    if (!mixer_ || id < 0 || id >= kMaxSpeakers) return;
    speakerBlocked_[id] += (blocked(at) - speakerBlocked_[id]) * 0.12f;
    mixer_->setSpeaker(id, at, speakerBlocked_[id]);
}

void Soundscape::minigun(MinigunSound m) {
    if (!mixer_) return;
    m.blocked = m.spin > 0.01f ? blocked(m.position) : 0;
    mixer_->setMinigun(m);
}

void Soundscape::tank(TankSound t) {
    if (!mixer_) return;
    t.blocked = t.rpm > 0 || t.tracks > 0.1f ? blocked(t.position) : 0;
    mixer_->setTank(t);
}

void Soundscape::rotor(RotorSound r) {
    if (!mixer_) return;
    r.blocked = r.speed > 0.02f ? blocked(r.position) : 0;
    mixer_->setRotor(r);
}

void Soundscape::engine(EngineSound e) {
    if (!mixer_) return;
    e.blocked = blocked(e.position);
    mixer_->setEngine(e);
}

}  // namespace vern
