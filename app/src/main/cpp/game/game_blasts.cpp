// The part of Game for things that blow up: taking grenades from your chest, pulling
// the pin and throwing them, smoke, rockets in flight, and what an explosion does
// around you. Fuses are the server's business; alone, we keep them ourselves.
#include <algorithm>
#include <cmath>
#include <string>

#include "../render/text.h"
#include "../world/surface.h"
#include "blast.h"
#include "game.h"

namespace vern {
namespace {

constexpr Paint kOlive{0.060f, 0.075f, 0.035f}, kSteel{0.20f, 0.20f, 0.21f, Material::Metal}, kCan{0.17f, 0.18f, 0.18f}, kBand{0.55f, 0.56f, 0.54f};
constexpr float kThrowHelp = 1.4f, kFastest = 21.0f;  // arms in VR stop short, or the controller would fly too

void drawGrenade(DrawList& out, PropKind kind, Pose at, uint8_t state) {
    const auto on = [&](Vec3 v) { return at.position + rotate(at.rotation, v); };
    const auto box = [&](Vec3 c, Vec3 half, Paint p) { out.add(Shape::RoundedBox, {on(c), at.rotation}, half, p); };
    float top = 0.030f;
    if (kind == PropKind::Frag) {
        out.add(Shape::Sphere, at, {0.034f, 0.038f, 0.034f}, kOlive);
        out.add(Shape::Cylinder, at, {0.0352f, 0.0035f, 0.0352f}, {0.45f, 0.36f, 0.05f});
    } else {
        top = 0.058f;
        out.add(Shape::Cylinder, at, {0.030f, 0.058f, 0.030f}, kCan);
        out.add(Shape::Cylinder, {on({0, 0.030f, 0}), at.rotation}, {0.0306f, 0.008f, 0.0306f}, kBand);
    }
    out.add(Shape::Cylinder, {on({0, top + 0.010f, 0}), at.rotation}, {0.012f, 0.012f, 0.012f}, kSteel);
    if (state <= kPinOut) {  // the lever
        box({0.016f, top + 0.018f, 0}, {0.017f, 0.0025f, 0.0065f}, kSteel);
        box({0.0335f, top - 0.012f, 0}, {0.0025f, 0.032f, 0.0065f}, kSteel);
    }
    if (state <= kPinIn) {   // the ring
        const Vec3 c{-0.024f, top + 0.012f, 0};
        for (int i = 0; i < 6; ++i) {
            const float a = 1.0472f * float(i), b = a + 1.0472f;
            out.limb(on(c + Vec3{std::cos(a) * 0.012f, std::sin(a) * 0.012f, 0}), on(c + Vec3{std::cos(b) * 0.012f, std::sin(b) * 0.012f, 0}), 0.0016f, 0.0016f, kSteel, false, false);
        }
    }
}

// Where along a to b does it enter this box? 2 if it does not.
float enters(Vec3 a, Vec3 b, Vec3 lo, Vec3 hi) {
    float in = 0, out = 1;
    const float from[3] = {a.x, a.y, a.z}, way[3] = {b.x - a.x, b.y - a.y, b.z - a.z}, l[3] = {lo.x, lo.y, lo.z}, h[3] = {hi.x, hi.y, hi.z};
    for (int k = 0; k < 3; ++k) {
        if (std::fabs(way[k]) < 1e-6f) { if (from[k] < l[k] || from[k] > h[k]) return 2; continue; }
        const float s = (l[k] - from[k]) / way[k], t = (h[k] - from[k]) / way[k];
        in = std::max(in, std::min(s, t));
        out = std::min(out, std::max(s, t));
    }
    return in <= out ? in : 2;
}

}  // namespace

// Two on the left of your chest, the smoke on the right.
Pose Game::chestPose(int which) const {
    constexpr Vec3 kPlaces[kGrenadesEach] = {{-0.135f, 0.275f, -0.125f}, {-0.055f, 0.275f, -0.145f}, {0.100f, 0.275f, -0.140f}};
    return belt_ * Pose{kPlaces[which], yawRotation(which == 2 ? 0.5f : -0.3f)};
}

bool Game::isGrenadeBody(BodyId body) const {
    for (size_t i = kFirstGrenade; i < props_.size(); ++i) if (props_[i].body == body) return true;
    return false;
}

void Game::useGrenades(float dt) {
    const auto sound = [&](WorldSoundKind kind, Vec3 at, float strength) {
        const WorldSound s{kind, at, strength};
        sound_.worldSound(s);
        online_.send(s);
    };
    bool pulls[2];
    for (int i = 0; i < 2; ++i) {
        const bool down = player_.hand(i).trigger > (fingerWas_[i] ? 0.35f : 0.6f);
        pulls[i] = down && !fingerWas_[i];
        fingerWas_[i] = down;
    }

    // Off your chest and into the hand.
    for (int i = 0; i < 2; ++i) {
        const HandState& h = player_.hand(i);
        if (!freshGrip_[i] || down_ || !h.tracked || h.held != kNoBody || h.climbing || h.busy || carrying_[i] >= 0) continue;
        int best = -1;
        float nearest = 0.13f;
        for (int k = 0; k < kGrenadesEach; ++k) {
            const float d = length(chestPose(k).position - h.pose.position);
            if (d < nearest && online_.state(grenadeOf(online_.myId(), k)) == kReady) { nearest = d; best = k; }
        }
        if (best < 0) continue;
        const size_t prop = grenadeOf(online_.myId(), best);
        if (!online_.nudge(prop)) continue;
        const Pose held{h.pose.position + rotate(h.pose.rotation, {0, 0, -0.045f}), h.pose.rotation * handToGun()};
        player_.give(i, props_[prop].body, held, physics_);
        online_.setState(prop, kPinIn);
        pulls[i] = false;  // a finger already on the trigger does not count
    }

    for (size_t k = kFirstGrenade; k < props_.size(); ++k) {
        if (!online_.isOurs(k)) { thrownBy_[k - kFirstGrenade] = -1; continue; }
        const BodyId body = props_[k].body;
        if (online_.serverState(k) == kSmoking && online_.state(k) == kLit) online_.setState(k, kSmoking);
        const uint8_t state = online_.state(k);
        int hand = -1;
        for (int i = 0; i < 2; ++i) if (player_.hand(i).held == body) hand = i;
        const Pose at = physics_.pose(body);
        int8_t& was = thrownBy_[k - kFirstGrenade];
        if (hand >= 0) {
            was = int8_t(hand);
            if (state != kPinIn) continue;
            // The trigger finger flicks the pin out, or the other hand pulls it.
            const HandState& o = player_.hand(1 - hand);
            const bool other = freshGrip_[1 - hand] && o.held == kNoBody && !o.busy && length(o.pose.position - (at * Pose{{0, 0.045f, 0}, {}}).position) < 0.12f;
            if (!pulls[hand] && !other) continue;
            online_.setState(k, kPinOut);
            sound(WorldSoundKind::Pin, at.position, 1);
            keyBuzz_[hand] = 0.6f;
            if (other) keyBuzz_[1 - hand] = 0.6f;
            effects_.loosePart(at.position + Vec3{0, 0.05f, 0}, at.rotation, {0.012f, 0.0015f, 0.012f}, kSteel, physics_);
            continue;
        }
        if (was >= 0) {  // it has just left our hand
            Vec3 v = physics_.velocity(body);
            if (const float speed = length(v); speed > 2.5f) physics_.setVelocity(body, v * (std::min(speed * kThrowHelp, kFastest) / speed), physics_.spin(body));
            was = -1;
        }
        if (state == kPinOut) {
            online_.setState(k, kLit);
            fuse_[k - kFirstGrenade] = props_[k].kind == PropKind::Frag ? kFuse : kSmokeFuse;
            sound(WorldSoundKind::Lever, at.position, 1);
            effects_.loosePart(at.position, at.rotation, {0.003f, 0.032f, 0.0065f}, kSteel, physics_);
            ++thrown_;
        }
    }
    if (!online_.joined()) soloGrenades(dt);

    // Smoke.
    effects_.clearClouds();
    for (size_t k = kFirstGrenade; k < props_.size(); ++k) {
        float& age = smokeAge_[k - kFirstGrenade];
        if (online_.state(k) != kSmoking) { age = 0; continue; }
        const Vec3 at = online_.propPose(k).position;
        if (age == 0) sound_.play(Sound::SmokeHiss, at, 1.5f, 0.05f, 90);
        age += dt;
        effects_.cloud(at, cloudStrength(age, kSmokeSeconds - age), age);
    }
}

// Playing without a server: the fuses are ours.
void Game::soloGrenades(float dt) {
    const auto away = [&](size_t k) {
        player_.takeAway(props_[k].body);
        online_.setState(k, kRefilling);
        fuse_[k - kFirstGrenade] = kRefillSeconds;
        physics_.setMotion(props_[k].body, true, false);
        physics_.teleport(props_[k].body, props_[k].home);
    };
    for (size_t k = kFirstGrenade; k < props_.size(); ++k) {
        float& fuse = fuse_[k - kFirstGrenade];
        const uint8_t state = online_.state(k);
        if (state == kReady || state == kPinIn || state == kPinOut || (fuse -= dt) > 0) continue;
        if (state == kRefilling) { online_.setState(k, kReady); continue; }
        if (state == kLit && props_[k].kind == PropKind::SmokeGrenade) { online_.setState(k, kSmoking); fuse = kSmokeSeconds; continue; }
        const BlastNet b{BlastKind::Grenade, kNobody, 0xff, physics_.pose(props_[k].body).position};
        away(k);
        if (state == kLit) showBlast(b);
    }
}

// ----------------------------------------------------------------- rockets

void Game::launchRocket(const ShotNet& s, int shooter) {
    Rocket r;
    r.position = s.from;
    r.shell = GunKind(s.gun) == GunKind::Cannon;
    r.velocity = s.direction * (r.shell ? kShellSpeed : 34.0f);
    r.shooter = shooter;
    Seat seat = shooter < 0 ? Seat(player_.seat()) : Seat::None;
    for (const auto& o : online_.others()) if (o->id == shooter) seat = Seat(o->state.seat);
    if (seat != Seat::None) r.ignore = vehicleOf(seat);
    rockets_.push_back(r);
}

void Game::flyRockets(float dt) {
    for (const BlastNet& b : online_.takeBlasts()) {
        if (b.kind != BlastKind::Grenade) {  // that one has arrived
            size_t nearest = rockets_.size();
            float least = 1e9f;
            for (size_t i = 0; i < rockets_.size(); ++i)
                if (const float d = length(rockets_[i].position - b.position); rockets_[i].shooter == b.by && rockets_[i].shell == (b.kind == BlastKind::Shell) && d < least) { least = d; nearest = i; }
            if (nearest < rockets_.size()) rockets_.erase(rockets_.begin() + long(nearest));
        }
        showBlast(b);
    }
    for (Rocket& r : rockets_) {
        if (r.ended) { r.age += dt; continue; }
        r.age += dt;
        if (r.shell) r.velocity = r.velocity + Vec3{0, -9.81f * dt, 0};
        else r.velocity = normalize(r.velocity) * std::min(length(r.velocity) + 170.0f * dt, kRocketSpeed) + Vec3{0, -2.2f * dt, 0};
        const Vec3 from = r.position, to = from + r.velocity * dt;
        const PhysicsWorld::Strike wall = physics_.bullet(from, to, r.ignore < props_.size() ? props_[r.ignore].body : kNoBody);
        float nearest = wall.body != kNoBody ? wall.share : 1.0f;
        bool hit = wall.body != kNoBody;
        uint8_t struck = 0xff;
        if (hit && !wall.fixed) for (size_t i = 0; i < props_.size(); ++i) if (props_[i].body == wall.body) struck = uint8_t(i);
        // Cabins are open at the sides, but a rocket that gets inside goes no further.
        for (size_t i = 0; i < props_.size(); ++i) {
            if (!isCar(props_[i].kind) || i == r.ignore || i == kTank) continue;
            const Pose car = online_.propPose(i);
            if (length(car.position - from) > 12) continue;
            const CarModel& model = physics_.carModel(props_[i].body);
            if (const float share = enters((inverse(car) * Pose{from, {}}).position, (inverse(car) * Pose{to, {}}).position, model.coreLo, model.coreHi); share < nearest) { nearest = share; hit = true; struck = uint8_t(i); }
        }
        float s = 1;
        int part = 0;
        for (const auto& o : online_.others())
            if (o->id != r.shooter && o->state.health && meets(from, to, o->space, o->state.head, o->avatar, o->state.seat != 0, &s, &part) && s < nearest) { nearest = s; hit = true; struck = 0xff; }
        const Vec3 at = mix(from, to, nearest);
        if (!r.shell) effects_.rocketTrail(from, at, &r.trail);
        r.position = at;
        if (!hit && r.age < kRocketSeconds) continue;
        r.ended = true;
        if (r.shooter >= 0) continue;  // whoever fired it says where it went off
        const BlastNet b{r.shell ? BlastKind::Shell : BlastKind::Rocket, uint8_t(online_.myId()), struck, hit && wall.body != kNoBody && nearest == wall.share ? at + wall.normal * 0.10f : at};
        online_.blast(b);
        showBlast(b);
        if (struck == kHeli || struck == kJeep || struck == kTank) sound_.notice(Sound::Confirm);
        r.age = 99;
    }
    rockets_.erase(std::remove_if(rockets_.begin(), rockets_.end(), [](const Rocket& r) { return r.age > (r.ended ? 7.0f : 90.0f) || (r.ended && r.shooter < 0); }), rockets_.end());
}

// Everything an explosion does here: the sight and sound of it, and a push to what we look after.
void Game::showBlast(const BlastNet& b) {
    const bool rocket = b.kind != BlastKind::Grenade, shell = b.kind == BlastKind::Shell;
    const BlastSpec& spec = blastSpec(b.kind);
    const Vec3 ear = player_.head().position;
    const float far = length(ear - b.position);
    effects_.explosion(b.position, shell ? 1.75f : rocket ? 1.30f : 0.95f, rocket, surfaceAt(b.position), physics_);
    sound_.play(Sound::Blast, b.position, shell ? 19.0f : rocket ? 15.0f : 11.0f, 0.07f, 1200);
    if (far < 16) {
        sound_.deafen(0.95f * std::pow(1 - far / 16, 1.3f));
        keyBuzz_[0] = keyBuzz_[1] = 1;
        rumble_ = std::max(rumble_, 0.15f + 0.45f * (1 - far / 16));
    }
    const float below = physics_.raycast(b.position + Vec3{0, 0.2f, 0}, {0, -1, 0}, 2.0f, true) - 0.2f;
    if (below < 1.2f && surfaceAt(b.position) != Surface::Water) {
        if (scorches_.size() >= 14) scorches_.pop_front();
        scorches_.push_back({b.position - Vec3{0, below - 0.011f, 0}, (shell ? 3.2f : rocket ? 2.3f : 1.5f) * (1 - 0.4f * below)});
    }
    for (Target& t : targets_)
        if (length(t.base + Vec3{0, 1, 0} - b.position) < spec.reach * 0.9f) t.down = 2.6f;
    for (size_t i = 0; i < props_.size(); ++i) {
        if (!online_.isOurs(i) || (isGrenade(props_[i].kind) && isStowed(online_.state(i)))) continue;
        bool carried = false;  // what you hold or wear stays with you
        for (int h = 0; h < 2; ++h) carried |= player_.hand(h).held == props_[i].body;
        for (int w : worn_) carried |= w >= 0 && guns_[size_t(w)].prop == i;
        if (!carried && !(i == kTank && !rocket)) blastProp(physics_, props_[i].body, props_[i].kind, b);
        if (i == kTank) online_.wearAlone(2, tankWear(physics_.pose(props_[i].body), b, b.struck == i));
        else if (const int motor = motorOf(i); motor >= 0) online_.wearAlone(motor, blastWear(physics_, props_[i].body, b, b.struck == i));
    }
}

// ------------------------------------------------------------------- looks

void Game::drawBlasts(float dt) {
    if (rumble_ > 0) {
        rumble_ -= dt;
        for (float& k : keyBuzz_) k = std::max(k, clampf(rumble_ * 2.5f, 0, 1));
    }
    const Vec3 eye = player_.head().position;
    for (const Scorch& s : scorches_)
        if (length(s.at - eye) < 90) draw_.shadow(s.at, s.size, s.size, {1, 0, 0}, 0.88f);
    draw_.sun = bodySun_;
    draw_.ambient = bodyAmbient_;
    if (!down_)
        for (int k = 0; k < kGrenadesEach; ++k)
            if (online_.state(grenadeOf(online_.myId(), k)) == kReady) drawGrenade(draw_, props_[grenadeOf(online_.myId(), k)].kind, chestPose(k), kReady);
    for (size_t k = kFirstGrenade; k < props_.size(); ++k) {
        const uint8_t state = online_.state(k);
        if (isStowed(state)) continue;
        const Prop& p = props_[k];
        const Pose at = online_.propPose(k);
        const float far = length(at.position - eye);
        if (far > 60) continue;
        draw_.sun = p.sun;
        draw_.ambient = p.ambient;
        drawGrenade(draw_, p.kind, at, state);
        bool inHand = false;
        for (int i = 0; i < 2; ++i) inHand |= player_.hand(i).held == p.body;
        const Vec3 away = at.position - eye, right = normalize(cross(flat(away) + Vec3{0.001f, 0, 0}, {0, 1, 0}));
        if (inHand && thrown_ < 3 && (state == kPinIn || state == kPinOut))
            drawText(draw_, state == kPinIn ? "TRIGGER PULLS THE PIN" : "THROW IT", at.position + Vec3{0, 0.13f, 0}, right, {0, 1, 0}, 0.016f, {1.0f, 0.55f, 0.06f, Material::Glow});
        if (!inHand) {
            const float drop = physics_.raycast(at.position, {0, -1, 0}, 2.0f, true);
            draw_.shadow(at.position + Vec3{0, 0.008f - drop, 0}, 0.055f, 0.055f, {1, 0, 0}, 0.5f * clampf(1 - drop, 0, 1));
            if (state == kLit && p.kind == PropKind::Frag && far < 10)  // get away from it
                drawText(draw_, "!", at.position + Vec3{0, 0.30f, 0}, right, {0, 1, 0}, 0.10f + far * 0.012f, {1.0f, 0.10f, 0.03f, Material::Glow});
        }
    }
    draw_.sun = draw_.ambient = 1;
    for (const Rocket& r : rockets_) {
        if (r.ended) continue;
        const Vec3 way = normalize(r.velocity);
        if (r.shell) {  // a streak
            const float thick = 0.05f + length(r.position - eye) * 0.0010f;
            draw_.limb(r.position, r.position - way * std::min(7.0f, r.age * 120), thick, thick * 0.25f, {1.0f, 0.45f, 0.14f, Material::Glow});
            continue;
        }
        draw_.limb(r.position - way * 0.05f, r.position - way * 0.45f, 0.034f, 0.026f, kOlive);
        const float flame = 0.5f + 0.25f * std::sin(r.age * 190);
        const float thick = 0.045f + length(r.position - eye) * 0.0008f;
        draw_.limb(r.position - way * 0.45f, r.position - way * (0.55f + flame), thick, thick * 0.3f, {1.0f, 0.60f, 0.22f, Material::Glow});
    }
    draw_.smoke = effects_.smokeAt(eye);

    // On your wrist, under the rest.
    const HandState& left = player_.hand(0);
    const Vec3 toHand = left.shown.position - eye;
    if (left.tracked && length(toHand) < 0.52f && dot(normalize(toHand), rotate(player_.head().rotation, {0, 0, -1})) > 0.80f) {
        const Vec3 right = normalize(cross(toHand, {0, 1, 0})), up = normalize(cross(right, toHand)), at = left.shown.position + up * 0.078f;
        int frags = 0;
        for (int k = 0; k < kGrenadesEach - 1; ++k) frags += online_.state(grenadeOf(online_.myId(), k)) == kReady;
        drawText(draw_, "GRENADES " + std::to_string(frags) + "  SMOKE " + std::to_string(online_.state(grenadeOf(online_.myId(), kGrenadesEach - 1)) == kReady), at, right, up, 0.010f,
                 {0.60f, 0.63f, 0.60f, Material::Glow});
    }
}

}  // namespace vern
