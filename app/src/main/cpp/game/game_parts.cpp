// The part of Game that deals with what is fitted to guns, with lamps, lasers and
// telescopic sights, and with the hour of the day.
#include <algorithm>
#include <cmath>
#include <string>

#include "../render/text.h"
#include "blast.h"
#include "game.h"
#include "gun_parts.h"

namespace vern {
namespace {

// Morning, day, evening, night. What each looks like is in render/sky_light.h.
constexpr float kNight[4] = {0, 0, 0, 1}, kLampsUp[4] = {0, 0, 0.75f, 1}, kFog[4] = {0.50f, 0, 0.10f, 0.22f};  // mornings are misty

// Where each part lies on the bench, pointing away from you.
Pose benchPlace(GunPart p) {
    constexpr float along[kGunParts] = {0.10f, 0.30f, 0.52f, 0.78f, 0.98f, 1.14f, 1.30f}, up[kGunParts] = {0.007f, 0.007f, 0.010f, 0.020f, 0.016f, 0.036f, 0.027f};
    const Quat turn = yawRotation(1.5707963f);
    const Vec3 at = kPartsBench + Vec3{0, up[int(p)], along[int(p)]};
    return {at, p == GunPart::Grip ? turn * Quat{0, 0, 0.7071068f, 0.7071068f} : turn};
}

}  // namespace

void Game::followHour(float dt) {
    const int goal = online_.hour();
    if (!hourSeen_) day_.hour = goal;
    hourSeen_ = hourSeen_ || online_.joined() || online_.status() == LinkStatus::Off;
    // The sun cannot glide across the sky, so it moves while it is dark for a moment.
    const bool away = day_.hour != goal;
    hourFade_ = clampf(hourFade_ + (away ? dt : -dt) / 0.35f, 0, 1);
    if (away && hourFade_ >= 1) day_.hour = goal;
    day_.night = kNight[day_.hour];
    day_.lamps = kLampsUp[day_.hour];
    day_.fog = kFog[day_.hour];
    draw_.day = day_;
}

// How much light lamps throw on something here. Street lamps only burn when it gets dark.
float Game::lampAt(Vec3 point) const {
    float most = 0;
    for (const SceneMesh::LampSpot& l : lamps_) {
        const bool street = l.reach > 10;
        if (street && day_.lamps <= 0) continue;
        const Vec3 way = l.at - point;
        if (way.y < 0 || way.y > l.reach || std::fabs(way.x) > l.reach || std::fabs(way.z) > l.reach) continue;
        const float far = length(way);
        if (far > l.reach) continue;
        const float light = (street ? 0.75f * day_.lamps : 0.85f) * smooth01(1 - far / l.reach) * (0.4f + 0.6f * way.y / far);
        if (light > most && physics_.raycast(point + way * (0.05f / far), way, far - 0.4f, true) >= far - 0.4f) most = light;
    }
    return most;
}

// A free hand takes a part from the bench, or a sight or suppressor off a gun in the other
// hand. Held against its place on a gun, it clicks on.
void Game::useParts() {
    const auto click = [&](Vec3 at, int hand) {
        const WorldSound s{WorldSoundKind::MagazineIn, at, 0.6f};
        sound_.worldSound(s);
        online_.send(s);
        keyBuzz_[hand] = 0.6f;
    };
    const Gun* held[2] = {};
    for (const Gun& g : guns_) if (g.hand >= 0) held[g.hand] = &g;
    for (int i = 0; i < 2; ++i) {
        const HandState& h = player_.hand(i);
        const Gun* gun = held[1 - i];
        if (carrying_[i] >= kPartInHand) {
            const GunPart part = GunPart(carrying_[i] - kPartInHand);
            if (!gun || !partFits(part, gun->kind)) continue;
            GunState state = GunState::of(online_.state(gun->prop));
            const Vec3 place = (gun->pose * partPlace(part, gun->kind)).position;
            if (Fitted::of(state.parts).has(part) || length(h.pose.position - place) > 0.085f) continue;
            fitPart(*gun, part, true);
            carrying_[i] = -1;
            click(place, i);
            keyBuzz_[1 - i] = 0.4f;
            continue;
        }
        if (!freshGrip_[i] || !h.tracked || h.held != kNoBody || h.busy || carrying_[i] >= 0) continue;
        if (length(flat(h.pose.position - kPartsBench)) < 2.2f)
            for (int p = 0; p < kGunParts; ++p)
                if (length(h.pose.position - benchPlace(GunPart(p)).position) < 0.105f) {
                    carrying_[i] = kPartInHand + p;
                    click(h.pose.position, i);
                    break;
                }
        if (carrying_[i] >= 0 || !gun) continue;
        const Fitted f = Fitted::of(GunState::of(online_.state(gun->prop)).parts);
        for (GunPart p : {GunPart::Dot, GunPart::Holo, GunPart::Scope, GunPart::Suppressor}) {
            if (!f.has(p) || length(h.pose.position - (gun->pose * partPlace(p, gun->kind) * Pose{{0, p == GunPart::Suppressor ? 0.0f : 0.035f, p == GunPart::Suppressor ? -0.08f : 0}, {}}).position) > 0.075f) continue;
            fitPart(*gun, p, false);
            carrying_[i] = kPartInHand + int(p);
            click(h.pose.position, i);
            break;
        }
    }
}

void Game::fitPart(const Gun& gun, GunPart part, bool on) {
    GunState state = GunState::of(online_.state(gun.prop));
    Fitted f = Fitted::of(state.parts);
    if (on) f.add(part, gun.kind);
    else f.remove(part);
    state.parts = f.packed();
    online_.setState(gun.prop, state.packed());
}

// The gun in your hand, or else the one you carry.
const Gun* Game::gunToFit() const {
    for (const Gun& g : guns_) if (g.hand >= 0) return &g;
    for (int slot : {1, 0}) if (worn_[slot] >= 0) return &guns_[size_t(worn_[slot])];
    return nullptr;
}

// Lamps and lasers on guns, and headlights. They shine for everybody.
void Game::drawLights() {
    const Vec3 eye = player_.head().position;
    struct Lit { float far; SpotLight light; };
    std::vector<Lit> lit;
    const float night = day_.night;
    const auto lamp = [&](Pose from, Vec3 color, float reach, float half) {
        const Vec3 along = rotate(from.rotation, {0, 0, -1});
        // It does not shine through walls.
        const float clear = physics_.raycast(from.position, along, reach, true);
        lit.push_back({length(from.position - eye) - (dot(normalize(from.position + along * 8 - eye), rotate(player_.head().rotation, {0, 0, -1})) > 0 ? 20.0f : 0.0f),
                       {from.position, along, color, std::min(reach, clear + 2.5f), half}});
        // Glare when it points at you.
        const Vec3 way = eye - from.position;
        const float far = length(way), at = far > 0.5f ? dot(way * (1 / far), along) : 0;
        if (at > 0.6f && far < 120) {
            const float strong = std::pow((at - 0.6f) / 0.4f, 3.0f), size = 0.05f + far * 0.012f * (0.4f + strong);
            const auto byte = [](float v) { return uint8_t(clampf(v, 0, 1) * 255.0f); };
            draw_.puffs.push_back({{from.position.x, from.position.y, from.position.z}, size, {255, 250, 240, byte(0.15f + 0.85f * strong)}, {0, 255, 0, 0}});
        }
    };
    const auto laser = [&](Pose from, int skip) {
        const Vec3 along = rotate(from.rotation, {0, 0, -1}), end = from.position + along * 260;
        const PhysicsWorld::Strike wall = physics_.bullet(from.position, end);
        float share = wall.body != kNoBody || wall.fixed ? wall.share : 1;
        bool hit = share < 1;
        Vec3 normal = wall.normal;
        for (const auto& o : online_.others()) {
            if (o->id == skip || !o->state.health || inTank(Seat(o->state.seat))) continue;
            float s;
            int part;
            if (meets(from.position, end, o->space, o->state.head, o->avatar, o->state.seat != 0, &s, &part) && s < share) { share = s; hit = true; normal = along * -1.0f; }
        }
        const float far = share * 260;
        const Vec3 at = from.position + along * far;
        draw_.model(Model::LaserGlass, from, {{1.0f, 0.045f, 0.025f}, 0, 0}, 0, {0.0016f, 0.0016f, std::min(far, 90.0f)});
        if (!hit) return;
        const float away = length(at - eye);
        const Vec3 on = at + normal * 0.006f - normalize(at - eye) * 0.004f;
        const auto spark = [&](float size, uint8_t dense, uint8_t g) { draw_.puffs.push_back({{on.x, std::max(on.y, size * 0.6f), on.z}, size, {255, g, uint8_t(g / 2), dense}, {0, 255, 0, 0}}); };
        spark(0.010f + away * 0.0016f, 255, 70);                                       // a white-hot middle
        spark(0.034f + away * 0.0050f, uint8_t(70 + 90 * night), 10);                  // and its glow
    };
    for (const Gun& g : guns_) {
        const Fitted f = Fitted::of(GunState::of(online_.state(g.prop)).parts);
        if (!f.lightOn && !f.laserOn) continue;
        bool away = false;  // on our back or hip
        for (int slot : worn_) away |= slot >= 0 && &guns_[size_t(slot)] == &g;
        const Pose at = g.hand >= 0 ? g.pose : online_.propPose(g.prop);
        if (away || length(at.position - eye) > 160) continue;
        if (f.lightOn) lamp(at * lampOf(g.kind), {10.0f, 10.6f, 11.5f}, 55, 0.34f);
        if (f.laserOn) laser(at * laserOf(g.kind), -1);
    }
    if (day_.lamps > 0.5f) {
        for (const auto& o : online_.others()) {  // soldiers of the computer bring their own
            if (!o->state.bot || !o->state.health || length(o->state.feet - eye) > 120) continue;
            const Quat aim = o->state.hands[1].pose.rotation * handToGun();
            lamp(Pose{o->state.hands[1].pose.position - rotate(aim, gunSpec(GunKind::Rifle).grip), aim} * lampOf(GunKind::Rifle), {8, 8.5f, 9}, 45, 0.34f);
        }
        if (online_.jeep().rpm > 0) lamp(online_.propPose(kJeep) * Pose{{0, 0.85f, -2.15f}, {-0.02f, 0, 0, 1}}, {16, 15.2f, 13}, 80, 0.50f);
        if (online_.tank().rpm > 0) lamp(online_.propPose(kTank) * Pose{{0, 1.20f, -2.75f}, {-0.02f, 0, 0, 1}}, {16, 15.2f, 13}, 80, 0.50f);
        if (online_.heli().rotor > 0.2f) lamp(online_.propPose(kHeli) * Pose{{0, 0.40f, -1.9f}, {-0.20f, 0, 0, 0.98f}}, {26, 26, 27}, 140, 0.26f);
    }
    std::sort(lit.begin(), lit.end(), [](const Lit& a, const Lit& b) { return a.far < b.far; });
    for (size_t i = 0; i < std::min(lit.size(), DrawList::kMaxLights); ++i) draw_.lights.push_back(lit[i].light);
}

// Someone with an eye to a telescopic sight gets a second, narrow picture.
void Game::lookThrough() {
    for (const Gun& g : guns_) {
        if (g.hand < 0 || !Fitted::of(GunState::of(online_.state(g.prop)).parts).has(GunPart::Scope)) continue;
        const Pose seat = g.pose * partPlace(GunPart::Scope, g.kind);
        const Vec3 off = (inverse(seat * Pose{kEyepiece, {}}) * Pose{player_.head().position, {}}).position;
        if (off.z < 0.0f || off.z > 0.50f || std::hypot(off.x, off.y) > 0.13f) continue;
        draw_.scope.on = true;
        draw_.scope.from = seat * Pose{{0, kEyepiece.y, -0.12f}, {}};
    }
}

void Game::drawBench() {
    const Vec3 eye = player_.head().position;
    if (length(kPartsBench - eye) > 40) return;
    draw_.lamp = benchLamp_ = mixf(benchLamp_, lampAt(kPartsBench + Vec3{0, 0.3f, 0.7f}), 0.05f);
    draw_.ambient = 0.95f;
    for (int p = 0; p < kGunParts; ++p) {
        const Pose at = benchPlace(GunPart(p));
        drawPart(draw_, GunPart(p), at);
        if (length(at.position - eye) < 3) drawText(draw_, partName(GunPart(p)), {kPartsBench.x + 0.155f, kPartsBench.y + 0.004f, at.position.z}, {0, 0, -1}, {-0.96f, 0.28f, 0}, 0.0095f, {0.80f, 0.82f, 0.80f, Material::Glow});
    }
    if (length(kPartsBench - eye) < 5)
        drawText(draw_, "TAKE A PART AND HOLD IT TO YOUR GUN", kPartsBench + Vec3{-0.24f, 0.13f, 0.70f}, {0, 0, -1}, {-0.25f, 0.97f, 0}, 0.024f, {1.0f, 0.55f, 0.06f, Material::Glow});
}

}  // namespace vern
