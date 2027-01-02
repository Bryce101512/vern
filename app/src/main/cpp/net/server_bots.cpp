// Computer soldiers, so that matches can be tested by one person. They take up the
// places of missing players and are sent to headsets exactly like players are, so
// nothing else needs to know about them. They leave as soon as a second person joins.
//
// Each one walks to a point worth having, looks around a few times a second, needs
// a moment to react, and fires short bursts that stray. Nothing it knows comes
// from anywhere but its own eyes, or from being shot at.
#include <algorithm>
#include <cmath>

#include "../game/blast.h"
#include "../game/hit_test.h"
#include "../game/seats.h"
#include "server_map.h"
#include "server_world.h"

namespace vern {
namespace {

constexpr float kRun = 4.3f, kWalkAiming = 1.7f;
constexpr float kSight = 95.0f;
constexpr float kBotDamage = 9.0f;      // a player's rifle does 30
constexpr float kBotRate = 9.0f;        // rounds per second within a burst
constexpr float kTurnSpeed = 5.0f;

float wrap(float a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; return a; }
Quat facing(float yaw, float pitch) { return yawRotation(yaw) * Quat{std::sin(pitch * 0.5f), 0, 0, std::cos(pitch * 0.5f)}; }

}  // namespace

void ServerWorld::removeBots() {
    for (Player& p : players_) {
        if (!p.bot) continue;
        if (p.outline != kNoBody) physics_.removeBody(p.outline);
        p = Player{};
    }
}

void ServerWorld::stepBots(float dt, double now) {
    if (!wantBots_ || !match_.on() || playerCount() != 1) { removeBots(); return; }
    int size[2] = {};
    for (const Player& p : players_) if (there(p)) ++size[p.team];
    for (int i = 0; i < kMaxPlayers; ++i) {  // four against four
        Player& p = players_[i];
        if (there(p) || p.keepUntil > now || size[0] + size[1] >= kMaxPlayers) continue;
        p = Player{};
        p.bot = true;
        p.team = size[1] < size[0] ? 1 : 0;
        ++size[p.team];
        bots_[i].dice = uint32_t(i) * 7919u + uint32_t(now * 1000.0) * 31u + 17u;
        placeBot(i, now);
    }
    nextBot_ = (nextBot_ + 1) % kMaxPlayers;  // finding a way is the expensive part: one of them per step
    for (int i = 0; i < kMaxPlayers; ++i) {
        Player& p = players_[i];
        if (!p.bot) continue;
        if (p.health <= 0) { p.state.velocity = {}; continue; }
        bots_[i].sense -= dt;
        if (bots_[i].sense <= 0) { bots_[i].sense = 0.16f; botSenses(i); }
        botWalks(i, dt);
        botShoots(i, now);
        botPose(i);
    }
}

void ServerWorld::placeBot(int id, double now) {
    Player& p = players_[id];
    Bot& b = bots_[id];
    const uint32_t dice = b.dice * 1664525u + 1013904223u;
    b = Bot{};
    b.dice = dice;
    // The held point nearest the enemy, about half the time.
    int choice = 0;
    for (int k = 0; k < kPoints; ++k) {
        const int point = p.team == kWestland ? k : kPoints - 1 - k;
        if (match_.holds(p.team, point) && !match_.net().points[point].contested) choice = point + 1;
    }
    if (b.random() < 0.45f) choice = 0;
    p.health = 100;
    p.downAt = -1;
    p.placed = true;
    p.movedAt = now;
    p.state = PlayerNet{};
    p.state.feet = spawnPlace(true, p.team, choice, b.dice >> 8);
    b.yaw = spawnYaw(true, p.team);
    b.react = b.range(0.45f, 0.95f);
    if (p.outline == kNoBody) p.outline = physics_.addOutline(p.state.feet, 1.75f);
    botPose(id);
}

// Who is in view? People on their feet in front, or close by, or who just shot it.
void ServerWorld::botSenses(int id) {
    Bot& b = bots_[id];
    const Player& me = players_[id];
    const Vec3 eyes = me.state.head.position, ahead = rotate(yawRotation(b.yaw), {0, 0, -1});
    int best = -1;
    float least = 1e9f;
    for (int i = 0; i < kMaxPlayers; ++i) {
        const Player& o = players_[i];
        if (!there(o) || !o.placed || o.health <= 0 || o.team == me.team) continue;
        const Vec3 head = (seatSpace(o.state) * o.state.head).position, way = head - eyes;
        const float far = length(way);
        if (far > kSight * (hour_ == 3 && !lampOn(i) ? 0.35f : hour_ == 2 ? 0.8f : 1.0f)) continue;  // they cannot see in the dark either
        const bool angry = i == me.hurtBy && b.lost > 1;
        if (dot(way, ahead) < 0.35f * far && far > 9 && !angry && i != b.foe) continue;
        if (!canSee(eyes, o.state) || smokeBetween(eyes, head)) continue;
        const float worth = far * (i == b.foe ? 0.6f : 1.0f);  // it does not change its mind all the time
        if (worth < least) { least = worth; best = i; }
    }
    if (best >= 0) {
        if (best != b.foe) { b.watched = b.lost < 2 ? 0.25f : 0; b.react = b.range(0.45f, 0.95f) + length(players_[best].state.feet - me.state.feet) / 90.0f; }
        b.foe = best;
        b.sees = true;
        b.lost = 0;
    } else {
        b.sees = false;
    }
    if (b.foe >= 0 && (!there(players_[b.foe]) || players_[b.foe].health <= 0 || b.lost > 4)) { b.foe = -1; b.sees = false; b.burst = 0; }
}

void ServerWorld::botWalks(int id, float dt) {
    Bot& b = bots_[id];
    Player& p = players_[id];
    PlayerNet& s = p.state;
    const NavGrid& nav = serverMap().nav;
    b.lost += dt;
    if (b.sees) b.watched += dt;

    // Which point? One that is not ours, the nearer the better; otherwise guard one.
    b.replan -= dt;
    const bool arrived = b.goal >= 0 && length(flat(s.feet - kStrongpoints[b.goal].middle)) < kPointRadius - 2 && b.next >= b.path.size();
    const bool settled = arrived && match_.holds(p.team, b.goal) && !match_.net().points[b.goal].contested;
    if (id == nextBot_ && (b.goal < 0 || (b.replan <= 0 && (!arrived || settled)) || b.stuck > 1.5f)) {
        float least = 1e9f;
        for (int k = 0; k < kPoints; ++k) {
            const float cost = length(flat(s.feet - kStrongpoints[k].middle)) * b.range(0.6f, 1.5f) + (match_.holds(p.team, k) ? 130.0f : 0.0f);
            if (cost < least) { least = cost; b.goal = k; }
        }
        std::vector<Vec3> cars;
        for (const Prop& prop : props_) if (prop.car) cars.push_back(physics_.pose(prop.body).position);
        Vec3 spot = kStrongpoints[b.goal].middle;
        for (int tries = 0; tries < 8; ++tries) {
            const float a = b.random() * 6.2831853f, r = b.range(2, kPointRadius - 2.5f);
            const Vec3 at = kStrongpoints[b.goal].middle + Vec3{std::cos(a) * r, 0, std::sin(a) * r};
            if (nav.walkable(at)) { spot = at; break; }
        }
        b.path = nav.path(s.feet, spot, b.dice, cars);
        b.next = 0;
        b.stuck = 0;
        b.replan = b.range(7, 14);
    }

    // Fighting, it moves slowly and sideways. A distant enemy does not stop it for long.
    Vec3 want;
    const bool fighting = b.foe >= 0 && b.lost < 1.2f;
    const float foeFar = b.foe >= 0 ? length(b.foeAt - s.feet) : 0;
    if (fighting) {
        b.strafeFor -= dt;
        if (b.strafeFor <= 0) { b.strafeFor = b.range(0.6f, 1.8f); b.strafe = float(int(b.random() * 3)) - 1; b.low = b.random() < 0.35f; }
        want = rotate(yawRotation(b.yaw), {1, 0, 0}) * (b.strafe * kWalkAiming);
        if (foeFar > 45 && b.next < b.path.size()) want = want * 0.5f + normalize(flat(b.path[b.next] - s.feet)) * kWalkAiming;
    } else if (b.next < b.path.size()) {
        b.low = false;
        const Vec3 way = flat(b.path[b.next] - s.feet);
        if (length(way) < 0.7f) ++b.next;
        else want = normalize(way) * kRun;
    } else {
        b.low = arrived && (b.dice & 64);
    }
    // Keep clear of cars and of each other.
    for (const Prop& prop : props_) {
        if (!prop.car) continue;
        const Vec3 away = flat(s.feet - physics_.pose(prop.body).position);
        const float d = length(away);
        const float room = &prop == &props_[kTank] ? 4.6f : 2.8f;
        if (d < room && d > 0.01f) want = want + away * ((room - d) * 3.0f / d);
    }
    for (int i = 0; i < kMaxPlayers; ++i) {
        if (i == id || !there(players_[i]) || players_[i].state.seat) continue;
        const Vec3 away = flat(s.feet - players_[i].state.feet);
        const float d = length(away);
        if (d < 1.1f && d > 0.01f) want = want + away * ((1.1f - d) * 3.0f / d);
    }
    // And away from a grenade, once they have seen it.
    bool running = false;
    for (size_t i = kFirstGrenade; i < props_.size(); ++i) {
        if (props_[i].state != kLit || props_[i].kind != PropKind::Frag || props_[i].goesOffAt - now_ > 2.6) continue;
        const Vec3 at = physics_.pose(props_[i].body).position, away = flat(s.feet - at);
        const float d = length(away);
        if (d > 7.5f || d < 0.01f || physics_.raycast(s.head.position, at - s.head.position, 9, true) < length(at - s.head.position) - 0.4f) continue;
        want = away * (kRun / d);
        running = true;
    }
    const float most = fighting && !running ? kWalkAiming * 1.5f : kRun * 1.15f;
    if (length(want) > most) want = normalize(want) * most;
    b.velocity = b.velocity + (want - b.velocity) * easing(7, dt);
    const Vec3 before = s.feet;
    const auto go = [&](Vec3 step) { if (nav.walkable(s.feet + step) || !nav.walkable(s.feet)) s.feet = s.feet + step; };
    go({b.velocity.x * dt, 0, 0});
    go({0, 0, b.velocity.z * dt});
    const Vec3 chest = s.feet + Vec3{0, 1.1f, 0};
    const float ground = s.feet.y + 1.1f - physics_.raycast(chest, {0, -1, 0}, 4, true);
    s.feet.y += clampf(ground - s.feet.y, -5 * dt, 3 * dt);
    const Vec3 moved = flat(s.feet - before) * (1 / dt);
    b.stuck = length(want) > 1 && length(moved) < 0.35f * length(want) ? b.stuck + dt : 0;
    s.velocity = moved;
    b.crouch += ((b.low ? 1.0f : 0.0f) - b.crouch) * easing(6, dt);

    // Where to look.
    float yaw = b.yaw, pitch = 0;
    if (b.foe >= 0) {
        const Player& o = players_[b.foe];
        if (b.sees) b.foeAt = (seatSpace(o.state) * o.state.head).position - Vec3{0, 0.35f, 0};
        const Vec3 way = b.foeAt - s.head.position;
        yaw = std::atan2(-way.x, -way.z);
        pitch = std::atan2(way.y, length(flat(way)));
    } else if (p.health < 100 && now_ - p.hurtAt < 1.5 && p.hurtBy < kMaxPlayers) {  // turns toward the shot
        const Vec3 way = players_[p.hurtBy].state.feet - s.feet;
        yaw = std::atan2(-way.x, -way.z);
    } else if (length(b.velocity) > 1) {
        yaw = std::atan2(-b.velocity.x, -b.velocity.z);
    } else {
        b.glanceFor -= dt;
        if (b.glanceFor <= 0) { b.glanceFor = b.range(1.2f, 3.5f); b.glance = spawnYaw(true, p.team) + b.range(-1.5f, 1.5f); }
        yaw = b.glance;
    }
    const float turn = clampf(wrap(yaw - b.yaw) * 7, -kTurnSpeed, kTurnSpeed) * dt;
    b.yaw = wrap(b.yaw + turn);
    b.pitch += clampf((pitch - b.pitch) * 7, -3, 3) * dt;
    physics_.moveOutline(p.outline, s.feet, 1.75f - 0.55f * b.crouch, dt);
}

void ServerWorld::botShoots(int id, double now) {
    Bot& b = bots_[id];
    Player& me = players_[id];
    b.cool -= 1.0f / 60;
    if (!match_.playing() || b.foe < 0 || !b.sees || b.watched < b.react || b.cool > 0) return;
    const Vec3 eyes = me.state.head.position, way = b.foeAt - eyes;
    if (std::fabs(wrap(std::atan2(-way.x, -way.z) - b.yaw)) > 0.12f) return;  // still turning
    if (b.burst <= 0) b.burst = 3 + int(b.random() * 3.99f);
    // It settles onto a target, but never quite. Anyone moving is harder.
    const Player& o = players_[b.foe];
    const float moving = length(o.state.seat ? physics_.velocity(props_[vehicleOf(Seat(o.state.seat))].body) : o.state.velocity);
    const float stray = (0.010f + 0.020f * std::exp(-(b.watched - b.react) * 0.8f)) * (1 + 0.14f * std::min(moving, 12.0f)) * (b.crouch > 0.5f ? 0.8f : 1.0f);
    const auto bell = [&] { return b.random() + b.random() + b.random() - 1.5f; };
    b.missX = bell() * stray * 1.6f;
    b.missY = bell() * stray * 1.6f;
    const GunSpec& gun = gunSpec(GunKind::Rifle);
    const Quat aim = me.state.hands[1].pose.rotation * handToGun();
    const Vec3 muzzle = me.state.hands[1].pose.position + rotate(aim, gun.muzzle - gun.grip);
    const Vec3 to = normalize(b.foeAt - muzzle), side = normalize(cross(to, {0, 1, 0})), up = cross(side, to);
    const Vec3 along = normalize(to + side * b.missX + up * b.missY);

    ShotNet shot{uint8_t(id), uint8_t(GunKind::Rifle), uint8_t(b.dice >> 24), false, muzzle, along};
    for (Player& p : players_) if (p.connected && p.toWatch.size() < kMaxShots) p.toWatch.push_back(shot);
    const Vec3 end = muzzle + along * 160;
    const PhysicsWorld::Strike wall = physics_.bullet(muzzle, end);
    float nearest = wall.body != kNoBody ? wall.share : 1;
    const bool heli = wall.body == props_[kHeli].body, jeep = wall.body == props_[kJeep].body;
    if (heli || jeep) {  // thin metal: it does harm, and some of it goes through
        wear_[heli] = std::min(1.0f, wear_[heli] + kBotDamage / (heli ? 900.0f : 700.0f));
        if (b.random() < 0.35f) nearest = std::min(1.0f, nearest + 3.0f / 160);
    }
    int victim = -1;
    bool head = false;
    for (int i = 0; i < kMaxPlayers; ++i) {
        const Player& t = players_[i];
        if (i == id || !there(t) || !t.placed || t.health <= 0 || t.team == me.team || inTank(Seat(t.state.seat))) continue;  // armour
        const Pose space = seatSpace(t.state);
        const Vec3 top = (space * t.state.head).position, feet = t.state.seat ? top - Vec3{0, 0.7f, 0} : t.state.feet + Vec3{0, 0.1f, 0};
        float s;
        if (passes(muzzle, end, top, top, 0.14f, &s) && s < nearest) { nearest = s; victim = i; head = true; }
        if (passes(muzzle, end, top - Vec3{0, 0.25f, 0}, feet, 0.20f, &s) && s < nearest) { nearest = s; victim = i; head = false; }
    }
    if (victim >= 0) hurt(victim, kBotDamage * (head ? 2.0f : 1.0f), id, now);
    b.cool = --b.burst > 0 ? 1 / kBotRate : b.range(0.5f, 1.2f);
}

// A rifle at the shoulder when there is something to aim at, lower when running.
void ServerWorld::botPose(int id) {
    const Bot& b = bots_[id];
    PlayerNet& s = players_[id].state;
    const bool ready = b.foe >= 0;
    const float tall = mixf(1.64f, 1.12f, b.crouch);
    s.onGround = true;
    s.head = {s.feet + Vec3{0, tall, 0} + rotate(yawRotation(b.yaw), {0, 0, -0.06f}), facing(b.yaw, b.pitch * 0.8f)};
    const Quat aim = facing(b.yaw + (ready ? 0.0f : 0.45f), ready ? b.pitch : -0.45f);
    const Vec3 grip = s.head.position + rotate(yawRotation(b.yaw), ready ? Vec3{0.09f, -0.17f, -0.27f} : Vec3{0.17f, -0.42f, -0.22f});
    const Quat hold = conjugate(handToGun());
    const GunSpec& gun = gunSpec(GunKind::Rifle);
    s.hands[1] = {true, {grip, aim * hold}, 1, b.cool > 0.03f && b.burst > 0 ? 1.0f : 0.2f};
    s.hands[0] = {true, {grip + rotate(aim, gun.fore - gun.grip), aim * Quat{0, 0, std::sin(0.6f), std::cos(0.6f)} * hold}, 0.9f, 0.3f};
}

}  // namespace vern
