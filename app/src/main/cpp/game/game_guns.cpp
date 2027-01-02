// The part of Game that handles guns: taking, aiming, firing, loading, putting
// them away, where the bullets go, and what it does to you to be hit.
#include <algorithm>
#include <cmath>
#include <string>

#include "displays.h"
#include "../world/surface.h"
#include "game.h"
#include "hit_test.h"

namespace vern {
namespace {

// Shortest turn that takes one direction to another.
Quat between(Vec3 from, Vec3 to) {
    from = normalize(from);
    to = normalize(to);
    const float d = dot(from, to);
    if (d < -0.999f) return {0, 1, 0, 0};
    const Vec3 c = cross(from, to);
    return normalize(Quat{c.x, c.y, c.z, 1 + d});
}

Quat about(Vec3 axis, float angle) {
    const float s = std::sin(angle * 0.5f);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(angle * 0.5f)};
}

Sound shotSound(GunKind k) { return k == GunKind::Pistol ? Sound::ShotPistol : k == GunKind::Rifle ? Sound::ShotRifle : k == GunKind::Launcher ? Sound::RocketLaunch : k == GunKind::Cannon ? Sound::Cannon : Sound::ShotShotgun; }
WorldSoundKind rackSound(GunKind k) { return k == GunKind::Pistol ? WorldSoundKind::Rack : k == GunKind::Rifle ? WorldSoundKind::RifleRack : WorldSoundKind::Pump; }
float shotGain(GunKind k) { return k == GunKind::Pistol ? 3.2f : k == GunKind::Shotgun ? 4.6f : k == GunKind::Launcher ? 7.0f : k == GunKind::Cannon ? 13.0f : 4.0f; }

}  // namespace

// Your belt, wherever you are: on foot it follows your head and turns with your
// chest; in a seat it is fixed to the seat.
Pose Game::beltPose(float dt) {
    if (const Seat seat = Seat(player_.seat()); seat != Seat::None) {
        const Pose car = online_.seatSpace(seat);
        return car * Pose{seatCushion(seat) + Vec3{0, 0.12f, 0.02f}, {}};
    }
    const Pose head = player_.head();
    const float off = angleDelta(bodyYaw_, yawOf(head.rotation));
    bodyYaw_ += off * easing(std::fabs(off) > 0.8f ? 8.0f : 2.5f, dt);
    const Quat turn = yawRotation(bodyYaw_);
    Vec3 at = head.position + rotate(head.rotation, {0, -0.05f, 0.09f}) - Vec3{0, 0.60f, 0};
    at.y = std::max(at.y, player_.feet().y + 0.30f);
    return {at, turn};
}

// Where something put away sits: 0 a pistol on the right hip, 1 a long gun on the back.
Pose Game::holster(Pose belt, int slot) const {
    const Quat down = about({1, 0, 0}, -1.5707963f);
    if (slot == 0) return belt * Pose{{0.22f, -0.10f, 0.03f}, down};
    return belt * Pose{{0.08f, 0.30f, 0.21f}, about({0, 0, 1}, 0.42f) * down};
}

void Game::useGuns(const PlayerInput& input, float dt) {
    wearGifts();
    const Pose belt = belt_ = beltPose(dt);
    const auto sound = [&](WorldSoundKind kind, Vec3 at, float strength) {
        const WorldSound s{kind, at, strength};
        sound_.worldSound(s);
        online_.send(s);
    };
    bool squeezed[2], fresh[2];
    for (int i = 0; i < 2; ++i) {
        const HandState& h = player_.hand(i);
        squeezed[i] = h.tracked && h.grip > (gripWas_[i] ? 0.35f : 0.6f);
        fresh[i] = squeezed[i] && !gripWas_[i];
        gripWas_[i] = squeezed[i];
        freshGrip_[i] = fresh[i];
        if (gunBusy_[i]) { player_.setBusy(i, false); gunBusy_[i] = false; }
    }
    const auto busy = [&](int i) { player_.setBusy(i, true); gunBusy_[i] = true; };
    useParts();
    const bool button[2] = {input.reload, input.reloadRight};
    bool releases[2];
    for (int i = 0; i < 2; ++i) { releases[i] = button[i] && !reloadWas_[i]; reloadWas_[i] = button[i]; }

    for (size_t k = 0; k < guns_.size(); ++k) {
        Gun& g = guns_[k];
        const GunSpec& spec = gunSpec(g.kind);
        const BodyId body = props_[g.prop].body;
        int hand = -1;
        for (int i = 0; i < 2; ++i) if (player_.hand(i).held == body) hand = i;
        const int slot = g.kind == GunKind::Pistol ? 0 : 1;
        const bool tube = g.kind == GunKind::Launcher;  // no magazine and no bolt: a rocket is either in it or not
        if (hand < 0) {
            if (g.hand >= 0) {  // just let go: close to your body it is put away, at arm's length it falls
                const Vec3 from = (inverse(belt) * g.pose * Pose{spec.grip, {}}).position;  // where the hand was
                const bool close = std::fabs(from.x) < 0.45f && std::fabs(from.z) < 0.40f && from.y > -0.45f && from.y < 0.75f;
                if (worn_[slot] < 0 && close && length(physics_.velocity(body)) < 2.5f && online_.mayGrab(body)) {
                    worn_[slot] = int(k);
                    physics_.setMotion(body, true, false);
                    GunState away = GunState::of(online_.state(g.prop));
                    Fitted f = Fitted::of(away.parts);
                    f.lightOn = f.laserOn = false;  // no shining out of your trousers
                    away.parts = f.packed();
                    online_.setState(g.prop, away.packed());
                    sound(WorldSoundKind::Grab, g.pose.position, 0.5f);
                }
                g.hand = g.support = g.boltHand = -1;
            }
            if (worn_[slot] == int(k)) {
                if (online_.joined() && online_.hasOther(g.prop)) { worn_[slot] = -1; continue; }
                g.pose = holster(belt, slot);
                physics_.place(body, g.pose);
            }
            g.bolt = GunState::of(online_.state(g.prop)).chambered ? 0 : g.bolt;
            continue;
        }

        // ---------------------------------------------------------- in our hand
        GunState state = GunState::of(online_.state(g.prop));
        Fitted fitted = Fitted::of(state.parts);
        const Vec3 fore = forePlace(g.kind, fitted);
        const int other = 1 - hand;
        const HandState &h = player_.hand(hand), &o = player_.hand(other);
        if (g.hand != hand) {
            if (worn_[slot] == int(k)) worn_[slot] = -1;
            g.hand = hand;
            g.support = g.boltHand = -1;
            g.pulled = true;  // a finger already on the trigger does not fire it
            g.open = !state.chambered && !spec.pump && !tube;
            g.climb = g.aside = g.shove = 0;
        }
        const bool otherFree = o.tracked && o.held == kNoBody && carrying_[other] < 0;
        Quat aim = h.pose.rotation * handToGun();
        const auto onGun = [&](Vec3 v) { return h.pose.position + rotate(aim, v - spec.grip); };
        if (!squeezed[other] || !otherFree) {
            if (g.boltHand == other && g.racked) g.boltHand = -2;  // let go of the handle: it springs forward
            else if (g.boltHand == other) g.boltHand = -1;
            g.support = -1;
        }
        if (fresh[other] && otherFree) {
            const float toFore = length(o.pose.position - onGun(fore)), toBolt = spec.pump || tube ? 9 : length(o.pose.position - onGun(spec.bolt));
            const Vec3 atBelt = (inverse(belt) * o.pose).position;
            const float side = hand == 1 ? -1.0f : 1.0f;
            const bool pouch = length(atBelt - Vec3{side * 0.13f, -0.02f, -0.12f}) < 0.19f || length(atBelt - Vec3{0, 0.02f, -0.16f}) < 0.16f;
            const bool wants = tube ? !state.chambered : spec.pump ? state.rounds < spec.rounds : !state.magazine;
            if (toBolt < 0.085f && toBolt < toFore && !(g.kind == GunKind::Pistol && state.chambered)) {
                g.boltHand = other;
                g.racked = false;
                g.pulledFrom = dot(o.pose.position - h.pose.position, rotate(aim, {0, 0, 1}));
            } else if (toFore < 0.17f) {
                g.support = other;
                g.pulledFrom = length(o.pose.position - h.pose.position);
                keyBuzz_[other] = 0.25f;
            } else if (pouch && wants) {
                carrying_[other] = int(g.kind);
                keyBuzz_[other] = 0.4f;
                sound(WorldSoundKind::Grab, o.pose.position, 0.4f);
            }
        }

        // Two hands: the barrel points from one to the other.
        float pump = 0;
        if (g.support == other) {
            const Vec3 line = o.pose.position - h.pose.position;
            const Vec3 natural = rotate(aim, fore - spec.grip);
            if (length(line) > length(natural) + 0.30f) {
                g.support = -1;
            } else {
                if (g.kind != GunKind::Pistol && length(line) > 0.10f) aim = normalize(between(natural, line) * aim);
                if (spec.pump) pump = clampf((g.pulledFrom - length(line)) / 0.075f, 0, 1);
                busy(other);
            }
        }

        // The trigger of the steadying hand is the switch of the lamp and the laser.
        const bool pressing = g.support == other && o.trigger > (switchWas_[other] ? 0.35f : 0.60f);
        if (pressing && !switchWas_[other] && (fitted.light || fitted.laser)) {
            fitted.nextSwitch();
            state.parts = fitted.packed();
            keyBuzz_[other] = 0.35f;
            sound(WorldSoundKind::DryFire, o.pose.position, 0.35f);
        }
        switchWas_[other] = pressing;

        // Recoil settles by itself, faster with both hands.
        const bool steady = g.support >= 0;
        const float settle = easing(steady ? 13.0f : 8.0f, dt);
        g.climb -= g.climb * settle;
        g.aside -= g.aside * settle;
        g.shove -= g.shove * easing(18, dt);
        const Quat kicked = aim * about({1, 0, 0}, g.climb) * about({0, 1, 0}, g.aside);
        g.pose = {h.pose.position - rotate(kicked, spec.grip) + rotate(kicked, {0, 0, g.shove}), normalize(kicked)};
        const auto at = [&](Vec3 v) { return (g.pose * Pose{v, {}}).position; };

        // ------------------------------------------------------- loading it
        const auto chamber = [&] {
            if (state.chambered || state.rounds <= 0) return;
            --state.rounds;
            state.chambered = true;
        };
        if (releases[hand]) {
            if (!state.chambered && state.rounds > 0) {  // closes the bolt on a fresh magazine, or works the pump for you
                if (spec.pump && g.racked == false && g.open) effects_.casing(at(spec.port), rotate(g.pose.rotation, {2.0f, 1.2f, 0.5f}), true, physics_);
                chamber();
                g.open = false;
                g.bolt = 0.8f;
                sound(rackSound(g.kind), at(spec.bolt), 0.8f);
                keyBuzz_[hand] = 0.5f;
            } else if (state.magazine && !spec.pump && !tube) {
                state.magazine = false;
                state.rounds = 0;
                effects_.loosePart(at(spec.well - Vec3{0, 0.10f, 0}), g.pose.rotation, {0.012f, 0.012f, 0.055f}, {0.022f, 0.023f, 0.022f}, physics_);
                sound(g.kind == GunKind::Rifle ? WorldSoundKind::RifleOut : WorldSoundKind::MagazineOut, at(spec.well), 0.8f);
                keyBuzz_[hand] = 0.35f;
            }
        }
        if (tube && carrying_[other] == int(g.kind)) {
            if (!state.chambered && length(o.pose.position - at(spec.well)) < 0.17f) {
                state.chambered = state.magazine = true;
                carrying_[other] = -1;
                sound(WorldSoundKind::RocketIn, at(spec.muzzle), 0.9f);
                keyBuzz_[0] = keyBuzz_[1] = 0.7f;
            }
        } else if (carrying_[other] == int(g.kind)) {
            const Vec3 top = o.pose.position + rotate(o.pose.rotation, {0, 0, -0.055f});
            const bool wants = spec.pump ? state.rounds < spec.rounds : !state.magazine;
            if (wants && length(top - at(spec.well)) < (spec.pump ? 0.10f : 0.085f)) {
                if (spec.pump) ++state.rounds;
                else { state.magazine = true; state.rounds = spec.rounds; }
                state.magazine = true;
                carrying_[other] = -1;
                sound(g.kind == GunKind::Shotgun ? WorldSoundKind::ShellIn : g.kind == GunKind::Rifle ? WorldSoundKind::RifleIn : WorldSoundKind::MagazineIn, at(spec.well), 0.9f);
                keyBuzz_[0] = keyBuzz_[1] = 0.5f;
            }
        }
        // The bolt, slide or pump.
        float back = g.open ? 1.0f : 0.0f;
        if (spec.pump) back = pump;
        else if (g.boltHand == other) {
            back = std::max(back, clampf((dot(o.pose.position - h.pose.position, rotate(aim, {0, 0, 1})) - g.pulledFrom) / 0.065f, 0, 1));
            busy(other);
        }
        if (back > 0.88f && !g.racked && (spec.pump || g.boltHand == other)) {
            g.racked = true;
            sound(rackSound(g.kind), at(spec.bolt), 0.9f);
            keyBuzz_[other] = 0.5f;
            if (spec.pump && g.open) effects_.casing(at(spec.port), rotate(g.pose.rotation, {2.0f, 1.2f, 0.5f}), true, physics_);
        }
        if (g.racked && (back < 0.35f || g.boltHand == -2)) {
            g.racked = false;
            g.boltHand = g.boltHand == -2 ? -1 : g.boltHand;
            if (state.rounds > 0 || state.chambered) g.open = false;
            chamber();
        }
        if (g.boltHand == -2) g.boltHand = -1;
        g.bolt = back > g.bolt ? back : std::max(back, g.bolt - dt * 14);

        // ---------------------------------------------------------- firing it
        g.cool -= dt;
        const bool trigger = h.trigger > (g.pulled ? 0.35f : 0.60f), pressed = trigger && !g.pulled;
        g.pulled = trigger;
        if (trigger && (pressed || spec.automatic) && g.cool <= 0 && !down_) {
            if (!state.chambered) {
                if (pressed) { sound(WorldSoundKind::DryFire, g.pose.position, 0.6f); keyBuzz_[hand] = 0.2f; }
            } else {
                const Vec3 along = rotate(g.pose.rotation, {0, 0, -1});
                Vec3 from = at(spec.muzzle + Vec3{0, 0, fitted.suppressor ? -kSuppressorLength : 0});
                // Never through a wall the barrel is poking into.
                const Vec3 eye = player_.head().position, reach = from - eye;
                const float clear = physics_.raycast(eye, reach, length(reach), true);
                if (clear < length(reach) - 0.01f) from = eye + normalize(reach) * std::max(0.0f, clear - 0.05f);
                dice_ = dice_ * 1664525u + 1013904223u;
                const ShotNet shot{kNobody, uint8_t(g.kind), uint8_t(dice_ >> 24), fitted.suppressor, from, along};
                spawnBullets(shot, -1);
                online_.fire(shot);
                flash(shot);
                sound_.play(shotSound(g.kind), from, shotGain(g.kind) * (shot.quiet ? 0.11f : 0.5f), 0.03f, shot.quiet ? 220 : 900);
                state.chambered = false;
                if (spec.pump) {
                    g.open = true;
                } else if (!tube) {
                    effects_.casing(at(spec.port), rotate(g.pose.rotation, {2.6f, 1.6f, 0.6f}), false, physics_);
                    chamber();
                    g.open = !state.chambered;
                }
                const float kick = (steady ? fitted.grip ? 0.30f : 0.45f : 1.0f) * (fitted.suppressor ? 0.85f : 1.0f), stray = float((dice_ >> 8) & 255) / 127.5f - 1;
                g.climb += spec.climb * kick;
                g.aside += spec.climb * kick * 0.45f * stray;
                g.shove = std::min(g.shove + spec.shove, 0.06f);
                g.bolt = 1;
                g.cool = 1.0f / spec.perSecond;
                keyBuzz_[hand] = 1;
                if (steady) keyBuzz_[other] = 0.6f;
            }
        }
        online_.setState(g.prop, state.packed());
        physics_.place(body, g.pose);
        const Quat gripTurn = conjugate(handToGun());
        player_.showHand(hand, {at(spec.grip), g.pose.rotation * gripTurn});
        if (g.support >= 0) player_.showHand(other, {at(fore + Vec3{0, g.kind == GunKind::Pistol || fitted.grip ? 0 : -0.030f, spec.pump ? g.bolt * 0.085f : 0}), o.pose.rotation});
    }

    for (int i = 0; i < 2; ++i) {
        if (carrying_[i] < 0) continue;
        if (squeezed[i]) { busy(i); continue; }
        const Pose& at = player_.hand(i).pose;
        if (carrying_[i] >= kPartInHand) effects_.loosePart(at.position, at.rotation, {0.016f, 0.016f, 0.035f}, {0.04f, 0.041f, 0.044f}, physics_);
        else if (carrying_[i] == int(GunKind::Cannon)) effects_.emptyShell(at.position, {}, at.position.y - physics_.raycast(at.position, {0, -1, 0}, 4) + 0.01f);
        else effects_.loosePart(at.position, at.rotation, {0.012f, 0.012f, 0.04f}, {0.022f, 0.023f, 0.022f}, physics_);
        carrying_[i] = -1;
    }
    std::vector<BodyId> worn;
    for (int slot = 0; slot < 2; ++slot) if (worn_[slot] >= 0) worn.push_back(props_[guns_[size_t(worn_[slot])].prop].body);
    online_.wear(std::move(worn));
}

// The miniguns on the helicopter's nose, fired with the pilot's right trigger. The
// barrels have to spin up first. Everyone hears and sees them from the shots.
void Game::useNoseGuns(float dt) {
    const HandState& h = player_.hand(1);
    const bool ready = Seat(player_.seat()) == Seat::Pilot && !fingerTaken(1) && !down_ && online_.heli().rotor > 0.3f;
    const bool wants = ready && !noseHot_ && h.trigger > 0.45f;
    sinceNose_ += dt;
    const bool others = sinceNose_ < 0.14f;  // somebody else is firing them
    noseSpin_ = clampf(noseSpin_ + (wants || others ? dt / 0.32f : -dt / 1.3f), 0, 1);
    noseTurn_ = std::fmod(noseTurn_ + noseSpin_ * 42.0f * dt, 6.2831853f);
    bool firing = others;
    noseCool_ -= dt;
    if (wants && noseSpin_ > 0.97f) {
        firing = true;
        const GunSpec& spec = gunSpec(GunKind::Nose);
        const Pose craft = online_.propPose(kHeli);
        const Vec3 along = rotate(craft.rotation, {0, 0, -1});
        for (; noseCool_ <= 0; noseCool_ += 1.0f / spec.perSecond) {
            dice_ = dice_ * 1664525u + 1013904223u;
            const ShotNet shot{kNobody, uint8_t(GunKind::Nose), uint8_t(dice_ >> 24), false, (craft * Pose{{0, 0.56f, -1.80f}, {}}).position, along};
            spawnBullets(shot, -1);
            noseFlash(shot);
            online_.fire(shot);
            noseHeat_ += 1.0f / (10.0f * spec.perSecond);  // ten seconds without a break
        }
        if (noseHeat_ >= 1) noseHot_ = true;  // let them cool
        if (online_.isOurs(kHeli)) {  // it pushes the whole machine back
            const BodyId body = props_[kHeli].body;
            physics_.setVelocity(body, physics_.velocity(body) - along * (1.6f * dt), physics_.spin(body));
        }
        keyBuzz_[0] = std::max(keyBuzz_[0], 0.7f);
        keyBuzz_[1] = 1;
    } else {
        noseCool_ = std::max(noseCool_, 0.0f);
        noseHeat_ = std::max(0.0f, noseHeat_ - dt * 0.35f);
        if (noseHeat_ < 0.3f) noseHot_ = false;
    }
    if (firing && inHelicopter(Seat(player_.seat()))) for (float& b : keyBuzz_) b = std::max(b, 0.5f);
    MinigunSound m;
    m.position = (online_.propPose(kHeli) * Pose{{0, 0.56f, -1.80f}, {}}).position;
    m.spin = noseSpin_;
    m.firing = firing;
    sound_.minigun(m);
}

// Fire and smoke from the muzzle, and the gun that did it gets hotter.
void Game::flash(const ShotNet& s) {
    const GunKind kind = GunKind(s.gun);
    if (kind == GunKind::Cannon) return cannonBlast(s);
    if (kind == GunKind::Launcher) { effects_.backblast(s.from - s.direction * 0.98f, s.direction); return; }
    if (s.quiet) effects_.muzzle(s.from, s.direction, 0.12f, 0.7f);
    else if (kind == GunKind::Shotgun) effects_.muzzle(s.from, s.direction, 1.7f, 2.0f);
    else if (kind == GunKind::Pistol) effects_.muzzle(s.from, s.direction, 0.75f, 0.8f);
    else effects_.muzzle(s.from, s.direction, 1.0f, 1.0f);
    Gun* mine = nullptr;
    float nearest = 1.2f;
    for (Gun& g : guns_) {
        const float d = length((online_.propPose(g.prop) * Pose{gunSpec(kind).muzzle, {}}).position - s.from);
        if (g.kind == kind && d < nearest) { nearest = d; mine = &g; }
    }
    if (mine) mine->heat = std::min(mine->heat + (kind == GunKind::Shotgun ? 0.45f : kind == GunKind::Pistol ? 0.22f : 0.13f), 1.4f);
}

// Smoke keeps curling out of a barrel for a few seconds after it was fired.
void Game::coolGuns(float dt) {
    if (noseHeat_ > 0.1f && sinceNose_ > 0.1f) {
        const Pose craft = online_.propPose(kHeli);
        for (float side : {-0.66f, 0.66f}) effects_.barrel((craft * Pose{{side, 0.56f, -1.80f}, {}}).position, {}, noseHeat_ * 1.5f, dt);
    }
    for (Gun& g : guns_) {
        if (g.heat < 0.03f) continue;
        g.heat *= std::exp(-dt / 2.4f);
        const Vec3 muzzle = (online_.propPose(g.prop) * Pose{gunSpec(g.kind).muzzle, {}}).position;
        if (length(muzzle - player_.head().position) < 30.0f) effects_.barrel(muzzle, {}, g.heat, dt);
    }
}

void Game::noseFlash(const ShotNet& s) {
    const Vec3 side = rotate(online_.propPose(kHeli).rotation, {0.66f, 0, 0});
    for (float k : {-1.0f, 1.0f}) {
        effects_.muzzle(s.from + side * k, s.direction, 2.1f, 0.3f);
        if (s.seed % 3 == 0) effects_.casing(s.from + side * k - s.direction * 0.5f, side * k + Vec3{0, -2.0f, 0}, false, physics_);
    }
}

// ------------------------------------------------------------------ bullets

// The scatter comes from the seed, so everybody sees the same pellets.
void Game::spawnBullets(const ShotNet& s, int shooter) {
    if (GunKind(s.gun) == GunKind::Launcher || GunKind(s.gun) == GunKind::Cannon) return launchRocket(s, shooter);
    const GunSpec& spec = gunSpec(GunKind(s.gun));
    uint32_t dice = 77u + s.seed * 7919u;
    const auto random = [&] { dice = dice * 1664525u + 1013904223u; return float(dice >> 8) / 16777216.0f; };
    const Vec3 side = normalize(cross(s.direction, std::fabs(s.direction.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0})), up = cross(side, s.direction);
    Seat seat = shooter < 0 ? Seat(player_.seat()) : Seat::None;
    for (const auto& o : online_.others()) if (o->id == shooter) seat = Seat(o->state.seat);
    for (int i = 0; i < spec.pellets; ++i) {
        if (bullets_.size() > 260) bullets_.erase(bullets_.begin());
        const float a = random() * 6.2831853f, off = std::sqrt(random()) * spec.spread;
        Bullet b;
        b.position = s.from;
        b.velocity = normalize(s.direction + side * (std::cos(a) * off) + up * (std::sin(a) * off)) * spec.speed;
        if (GunKind(s.gun) == GunKind::Nose) {  // two from each side, one after the other; every second one burns red
            b.position = b.position + side * (i & 1 ? 0.66f : -0.66f);
            b.tracer = i < 2;
            if (i >= 2) b.age = -0.5f / spec.perSecond;
        }
        b.gun = GunKind(s.gun);
        b.shooter = shooter;
        if (seat != Seat::None) b.ignore = vehicleOf(seat);
        bullets_.push_back(b);
    }
}

// Does this stretch of flight meet a person? part: 0 body, 1 head, 2 legs.
bool meets(Vec3 a, Vec3 b, Pose space, Pose headPose, const Avatar& body, bool seated, float* share, int* part) {
    const auto world = [&](Vec3 v) { return (space * Pose{v, {}}).position; };
    const Vec3 head = (space * headPose * Pose{{0, 0.02f, 0.06f}, {}}).position;
    if (length(head - a) > length(b - a) + 3) return false;
    bool any = false;
    const auto test = [&](Vec3 p, Vec3 q, float r, int which) {
        float s;
        if (passes(a, b, p, q, r, &s) && (!any || s < *share)) { any = true; *share = s; *part = which; }
    };
    test(head, head, 0.135f, 1);
    test(world(body.neck()), world(body.pelvis()), 0.19f, 0);
    if (!seated) for (int i = 0; i < 2; ++i) test(world(body.pelvis()), world(body.foot(i)) + Vec3{0, 0.08f, 0}, 0.085f, 2);
    return any;
}

void Game::flyBullets(float dt) {
    for (const ShotNet& s : online_.takeShots()) {
        spawnBullets(s, s.shooter);
        if (GunKind(s.gun) == GunKind::Nose) {  // a roar rather than single shots, see useNoseGuns
            sinceNose_ = 0;
            noseFlash(s);
            continue;
        }
        flash(s);
        sound_.play(shotSound(GunKind(s.gun)), s.from, shotGain(GunKind(s.gun)) * (s.quiet ? 0.20f : 1.0f), 0.04f, s.quiet ? 220 : 900);
    }
    const Vec3 ear = player_.head().position;
    int loud = 0;
    for (Bullet& b : bullets_) {
        b.age += dt;
        if (b.age < 0) continue;
        const Vec3 from = b.position;
        b.velocity = b.velocity * (1 - 0.25f * dt) + Vec3{0, -9.81f * dt, 0};
        const Vec3 to = from + b.velocity * dt;
        const PhysicsWorld::Strike wall = physics_.bullet(from, to, b.ignore < props_.size() ? props_[b.ignore].body : kNoBody);
        float nearest = wall.body != kNoBody ? wall.share : 1.0f;
        bool stopped = wall.body != kNoBody;
        enum { Wall, Plate, Person } what = Wall;
        size_t plate = 0;
        int victim = -1, part = 0;

        for (size_t i = 0; i < targets_.size(); ++i) {
            const Target& t = targets_[i];
            if (t.lean > 0.3f || (from.z - t.base.z) * (to.z - t.base.z) > 0) continue;
            const float s = (from.z - t.base.z) / (from.z - to.z + (from.z == to.z ? 1e-6f : 0.0f));
            const Vec3 p = mix(from, to, s);
            if (s < nearest && std::hypot(p.x - t.base.x, p.y - t.base.y - kPlateHeight) < kPlateRadius) { nearest = s; what = Plate; plate = i; stopped = true; }
        }
        float s = 1;
        int which = 0;
        for (const auto& o : online_.others())
            if (o->id != b.shooter && o->state.health && !inTank(Seat(o->state.seat)) && meets(from, to, o->space, o->state.head, o->avatar, o->state.seat != 0, &s, &which) && s < nearest) {
                nearest = s; what = Person; victim = o->id; part = which; stopped = true;
            }
        if (b.shooter >= 0 && !down_) {
            const Pose space = online_.seatSpace(Seat(player_.seat()));
            if (!inTank(Seat(player_.seat())) && meets(from, to, space, inverse(space) * player_.head(), avatar_, player_.seat() != 0, &s, &which) && s < nearest) { nearest = s; what = Person; victim = -1; stopped = true; }
            // Too close for comfort.
            const Vec3 way = to - from;
            const float along = clampf(dot(ear - from, way) / std::max(dot(way, way), 1e-6f), 0, nearest);
            const Vec3 closest = from + way * along;
            if (!b.heard && b.age > 0.02f && length(closest - ear) < 2.2f) { b.heard = true; sound_.play(Sound::Whiz, closest, 1.1f, 0.15f); }
        }
        if (!stopped) { b.position = to; continue; }

        const Vec3 at = mix(from, to, nearest);
        const bool ours = b.shooter < 0;
        b.age = 99;
        if (what == Person) {
            effects_.impact(at, normalize(from - to), 4, 1);
            bool friendly = false;  // in a match you cannot hurt your own side
            if (ours && victim >= 0 && online_.match().phase != MatchPhase::Off) for (const auto& o : online_.others()) friendly |= o->id == victim && o->state.team == online_.team();
            if (ours && victim >= 0 && !friendly) {
                online_.hit({uint8_t(victim), uint8_t(b.gun), uint8_t(part)});
                if (loud++ < 2) sound_.notice(Sound::Confirm);
            }
        } else if (what == Plate) {
            targets_[plate].down = 2.6f;
            effects_.impact(at, normalize(from - to), 1, 1);
            sound_.play(Sound::Ping, at, 1.8f, 0.05f, 250);
        } else {
            size_t prop = size_t(-1);
            if (!wall.fixed) for (size_t i = 0; i < props_.size(); ++i) if (props_[i].body == wall.body) prop = i;
            const bool metal = prop < props_.size() && (isCar(props_[prop].kind) || isGun(props_[prop].kind));
            const Surface ground = surfaceAt(at);
            const bool floor = wall.fixed && wall.normal.y > 0.7f && at.y < 0.25f;
            const int kind = metal ? 1 : floor && ground == Surface::Water ? 3 : floor && (ground == Surface::Grass || ground == Surface::Dirt) ? 2 : 0;
            if (b.gun == GunKind::Nose) effects_.minigunHit(at, wall.normal, kind);
            else effects_.impact(at, wall.normal, kind, 1);
            if (loud++ < 5) sound_.play(kind == 1 ? Sound::HitMetal : kind >= 2 ? Sound::HitDirt : Sound::HitWall, at, 1.2f, 0.12f, 90);
            if (kind < 2) {
                if (holes_.size() >= 70) holes_.pop_front();
                const Pose mark{at + wall.normal * 0.003f, between({0, 1, 0}, wall.normal)};
                holes_.push_back({prop, prop < props_.size() ? inverse(online_.propPose(prop)) * mark : mark, b.gun == GunKind::Shotgun ? 0.010f : 0.014f});
            }
            if (ours && prop < props_.size()) {
                if (prop == kJeep || prop == kHeli) {
                    online_.hit({prop == kHeli ? kHitHeli : kHitJeep, uint8_t(b.gun), 0});
                    online_.wearAlone(prop == kHeli, gunSpec(b.gun).damage / 800.0f);
                    if (loud < 3) sound_.notice(Sound::Confirm);
                } else if (!isCar(props_[prop].kind) && online_.nudge(prop)) {
                    physics_.push(wall.body, at, normalize(to - from) * (b.gun == GunKind::Shotgun ? 1.0f : 2.2f));
                }
            }
        }
    }
    bullets_.erase(std::remove_if(bullets_.begin(), bullets_.end(), [](const Bullet& b) { return b.age > (b.gun == GunKind::Nose ? 1.2f : 2.0f) || b.position.y < -20; }), bullets_.end());
    for (Target& t : targets_) {
        t.down = std::max(0.0f, t.down - dt);
        t.lean += ((t.down > 0 ? 1.0f : 0.0f) - t.lean) * easing(t.down > 0 ? 16.0f : 4.0f, dt);
    }
}

// --------------------------------------------------------------- being hit

// Returns what the player may still do: nothing, while knocked out.
PlayerInput Game::feelHealth(const PlayerInput& input, float dt) {
    const int health = online_.health();
    if (health < healthWas_) {
        pain_ = std::min(1.0f, pain_ + 0.35f + float(healthWas_ - health) / 60.0f);
        sound_.notice(Sound::Hurt);
        keyBuzz_[0] = keyBuzz_[1] = 0.8f;
    }
    if (health == 0 && healthWas_ > 0) {
        sound_.notice(Sound::Down);
        down_ = true;
        player_.drop(physics_);
        for (int& w : worn_) {  // everything you carried falls where you were
            if (w >= 0) physics_.setMotion(props_[guns_[size_t(w)].prop].body, false, true);
            w = -1;
        }
        for (Gun& g : guns_) g.hand = g.support = g.boltHand = -1;
        carrying_[0] = carrying_[1] = -1;
        if (player_.seat()) getOut(input);
    }
    const int life = online_.life();
    if (life != lifeSeen_) {  // the server wants us back at our spawn: up again, a new match, or the other side
        const bool go = life >= 0 && (lifeSeen_ >= 0 || online_.match().phase != MatchPhase::Off);
        lifeSeen_ = life;
        if (go) {
            pain_ = 0;
            player_.drop(physics_, false);
            goHome(input);
        }
    }
    if (health > 0 && down_) {
        down_ = false;
        pain_ = 0;
    }
    healthWas_ = health;
    pain_ = std::max(0.0f, pain_ - dt * 0.9f);
    dark_ += ((down_ ? 0.72f : 0.0f) - dark_) * easing(down_ ? 3.0f : 1.6f, dt);
    PlayerInput can = input;
    if (down_) {
        can.moveX = can.moveY = can.turn = can.tilt = 0;
        can.jump = can.stance = can.sprint = can.handbrake = can.reload = can.reloadRight = false;
        for (HandInput& h : can.hands) h.grip = h.trigger = 0;
    }
    return can;
}

float Game::engineHealth(bool heli) const { return std::min(carDamage(heli ? heliCar_ : 0).engine, 1 - online_.wear(heli)); }

// ------------------------------------------------------------------- looks

void Game::drawGuns() {
    draw_.hurt = clampf(std::max(pain_ * 0.9f, (1 - float(online_.health()) / 100.0f) * 0.55f), 0, 1);
    draw_.dark = std::max(dark_, hourFade_);
    draw_.lamp = bodyLamp_;
    draw_.ambient = bodyAmbient_;
    for (int i = 0; i < 2; ++i) {
        if (carrying_[i] < 0) continue;
        const Pose& hand = player_.hand(i).pose;
        if (carrying_[i] == int(GunKind::Cannon)) {  // held round the middle, pointing the way your fist does
            const Quat along = hand.rotation * handToGun() * about({1, 0, 0}, -1.5707963f);
            drawShell(draw_, {hand.position - rotate(along, {0, 0.26f, 0}), along}, false);
            continue;
        }
        if (carrying_[i] >= kPartInHand) {
            drawPart(draw_, GunPart(carrying_[i] - kPartInHand), {hand.position + rotate(hand.rotation, {0, 0, -0.030f}), hand.rotation * handToGun()});
            continue;
        }
        drawMagazine(draw_, GunKind(carrying_[i]), {hand.position + rotate(hand.rotation, {0, 0, -0.055f}), hand.rotation * handToGun()});
    }
    const Vec3 eye = player_.head().position;
    draw_.lamp = 0;
    draw_.ambient = 1;
    for (const Bullet& b : bullets_) {  // a streak of light
        if (b.age < 0.008f) continue;
        if (b.gun == GunKind::Nose) {
            if (!b.tracer) continue;
            const Vec3 way = normalize(b.velocity), side = normalize(cross(way, std::fabs(way.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}));
            const float thick = 0.013f + length(b.position - eye) * 0.00095f, half = std::min(6.0f, length(b.velocity) * b.age * 0.5f);
            draw_.add(Shape::Cube, b.position - way * half, side * thick, cross(side, way) * thick, way * half, {1.0f, 0.035f, 0.012f, Material::Glow});
            continue;
        }
        const Vec3 way = normalize(b.velocity);
        const float half = std::min(1.3f, length(b.velocity) * 0.0022f), thick = 0.003f + length(b.position - eye) * 0.00018f;
        const Vec3 side = normalize(cross(way, std::fabs(way.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}));
        draw_.add(Shape::Cube, b.position - way * half, side * thick, cross(side, way) * thick, way * half, {1.0f, 0.62f, 0.22f, Material::Glow});
    }
    draw_.lamp = 0;
    for (const BulletHole& h : holes_) {
        const Pose at = h.prop < props_.size() ? online_.propPose(h.prop) * h.place : h.place;
        if (length(at.position - eye) > 45) continue;
        draw_.add(Shape::Cylinder, at, {h.size, 0.0012f, h.size}, h.prop < props_.size() ? Paint{0.10f, 0.10f, 0.10f, Material::Metal} : Paint{0.028f, 0.026f, 0.024f});
    }
    for (size_t i = 0; i < targets_.size(); ++i) {
        const Target& t = targets_[i];
        if (length(t.base - eye) > 220) continue;
        draw_.lamp = targetLamp_[i];
        draw_.ambient = 1;
        const Quat tip = about({1, 0, 0}, -1.35f * t.lean);
        const auto on = [&](Vec3 v) { return t.base + Vec3{0, 0.62f, 0} + rotate(tip, v); };
        draw_.limb(t.base, t.base + Vec3{0, 0.62f, 0}, 0.022f, 0.022f, {0.09f, 0.09f, 0.095f}, false, true);
        draw_.add(Shape::Cylinder, {t.base + Vec3{0, 0.015f, 0}, {}}, {0.16f, 0.015f, 0.16f}, {0.09f, 0.09f, 0.095f});
        draw_.limb(on({0, 0, 0}), on({0, kPlateHeight - 0.62f - kPlateRadius + 0.02f, 0}), 0.018f, 0.018f, {0.09f, 0.09f, 0.095f}, false, false);
        const Quat face = tip * about({1, 0, 0}, 1.5707963f);
        const Vec3 middle = on({0, kPlateHeight - 0.62f, 0});
        draw_.add(Shape::Cylinder, {middle, face}, {kPlateRadius, 0.010f, kPlateRadius}, {0.62f, 0.60f, 0.55f});
        draw_.add(Shape::Cylinder, {middle, face}, {kPlateRadius * 0.66f, 0.0125f, kPlateRadius * 0.66f}, {0.55f, 0.05f, 0.03f});
        draw_.add(Shape::Cylinder, {middle, face}, {kPlateRadius * 0.30f, 0.0150f, kPlateRadius * 0.30f}, {0.62f, 0.60f, 0.55f});
    }

    // Look at the back of your left hand, as at a watch: health and what is loaded.
    const HandState& left = player_.hand(0);
    const Vec3 toHand = left.shown.position - eye;
    if (left.tracked && length(toHand) < 0.52f && dot(normalize(toHand), rotate(player_.head().rotation, {0, 0, -1})) > 0.80f) {
        const Vec3 right = normalize(cross(toHand, {0, 1, 0})), up = normalize(cross(right, toHand)), at = left.shown.position + up * 0.095f;
        const int health = online_.health();
        const Paint shown = health > 60 ? kScreenGood : health > 30 ? kScreenWarn : kScreenAlarm;
        fill(draw_, at + up * 0.0075f - cross(right, up) * 0.002f, right * 0.085f, up * 0.0365f, kScreenBack);
        drawText(draw_, "HEALTH " + std::to_string(health), at + up * 0.0245f, right, up, 0.0145f, shown);
        fill(draw_, at + up * 0.0125f - right * (0.074f * (1 - float(health) / 100)), right * (0.074f * float(health) / 100), up * 0.0012f, shown);
        for (const Gun& g : guns_) {
            if (g.hand < 0) continue;
            const GunState s = GunState::of(online_.state(g.prop));
            drawText(draw_, std::string(gunSpec(g.kind).name) + " " + std::to_string(s.rounds + s.chambered), at - up * 0.0005f, right, up, 0.0125f, kScreenText);
        }
    }
    if (down_) {
        const Quat turn = yawRotation(yawOf(player_.head().rotation));
        const Vec3 at = eye + rotate(turn, {0, 0, -1.6f}), right = rotate(turn, {1, 0, 0});
        const int by = online_.hurtBy();
        bool bot = false;
        for (const auto& o : online_.others()) bot |= o->id == by && o->state.bot;
        drawText(draw_, "KNOCKED OUT", at + Vec3{0, 0.10f, 0}, right, {0, 1, 0}, 0.11f, {4, 4, 4, Material::Glow});
        drawText(draw_, by == kNobody ? "BACK IN A MOMENT" : std::string(bot ? "BY BOT " : "BY PLAYER ") + std::to_string(by + 1) + " - BACK IN A MOMENT", at - Vec3{0, 0.07f, 0}, right, {0, 1, 0}, 0.045f, {4, 4, 4, Material::Glow});
    }
}

}  // namespace vern
