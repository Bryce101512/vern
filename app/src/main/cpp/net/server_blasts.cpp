// The server's side of grenades, rockets and explosions. Headsets throw grenades and
// fly their own rockets; the server lights the fuses, decides when something goes off
// and who is hurt by it, and throws about whatever nobody else is looking after.
#include <algorithm>
#include <cmath>
#include <utility>

#include "../game/blast.h"
#include "../game/seats.h"
#include "server_world.h"

namespace vern {

// Back out of sight: on its owner's chest, or used up for a while.
void ServerWorld::stow(Prop& prop, bool ready, double now) {
    prop.owner = kNobody;
    prop.claim = Claim::None;
    prop.state = ready ? kReady : kRefilling;
    prop.readyAt = now + kRefillSeconds;
    prop.changedAt = now;
    prop.lonely = 0;
    physics_.setMotion(prop.body, true, false);
    physics_.teleport(prop.body, prop.home);
}

void ServerWorld::light(Prop& prop, int by, double at) {
    prop.state = kLit;
    prop.thrower = uint8_t(by);
    prop.goesOffAt = at + double(prop.kind == PropKind::Frag ? kFuse : kSmokeFuse);
}

// May this player take it out, or carry on with it?
bool ServerWorld::mayTakeGrenade(int id, const Prop& prop, const PropNet& wanted) const {
    const size_t index = size_t(&prop - props_.data());
    return prop.state == kReady && grenadeOwner(index) == id && wanted.claim == Claim::Hold && (wanted.state == kPinIn || wanted.state == kPinOut) && players_[id].health > 0;
}

void ServerWorld::hearGrenade(Prop& prop, int id, const PropNet& s, double at) {
    if (s.state == kPinOut && prop.state == kPinIn) prop.state = kPinOut;
    if (prop.state == kPinOut && (s.state == kLit || s.claim != Claim::Hold)) light(prop, id, at);
    if (s.claim == Claim::Hold && prop.state == kLit) prop.thrower = uint8_t(id);  // thrown back
}

void ServerWorld::refill(int id, double now) {
    for (int k = 0; k < kGrenadesEach; ++k) {
        Prop& prop = props_[grenadeOf(id, k)];
        if (prop.state == kRefilling) { prop.state = kReady; prop.changedAt = now; }
    }
}

void ServerWorld::stepGrenades(float dt, double now) {
    for (size_t i = kFirstGrenade; i < props_.size(); ++i) {
        Prop& prop = props_[i];
        if (prop.state == kPinOut && prop.owner == kNobody) light(prop, prop.lastOwner, now);  // its owner is gone
        if (prop.state == kRefilling) {
            if (now >= prop.readyAt) { prop.state = kReady; prop.changedAt = now; }
        } else if (prop.state == kPinIn) {  // forgotten on the ground
            prop.lonely = prop.owner == kNobody ? prop.lonely + dt : 0;
            if (prop.lonely > 20) stow(prop, true, now);
        } else if (prop.state == kLit && now >= prop.goesOffAt) {
            if (prop.kind == PropKind::SmokeGrenade) {
                prop.state = kSmoking;
                prop.smokesAt = prop.changedAt = now;
                continue;
            }
            const BlastNet b{BlastKind::Grenade, prop.thrower, 0xff, physics_.pose(prop.body).position};
            stow(prop, false, now);
            blast(b, -1, now);
        } else if (prop.state == kSmoking && now - prop.smokesAt > double(kSmokeSeconds)) {
            stow(prop, false, now);
        }
    }
    for (Player& p : players_)
        p.rockets.erase(std::remove_if(p.rockets.begin(), p.rockets.end(), [&](const Player::Rocket& r) { return now - r.at > double(kRocketSeconds) + 2; }), p.rockets.end());
}

bool ServerWorld::smokeBetween(Vec3 a, Vec3 b) const {
    for (size_t i = kFirstGrenade; i < props_.size(); ++i) {
        const Prop& prop = props_[i];
        if (prop.state != kSmoking) continue;
        const float age = float(now_ - prop.smokesAt);
        if (cloudHides(a, b, physics_.pose(prop.body).position, cloudStrength(age, kSmokeSeconds - age))) return true;
    }
    return false;
}

// A headset says where its rocket ended. It must have fired one, and it must have been able to get there.
void ServerWorld::hearRockets(int id, const ClientState& in, double now) {
    Player& p = players_[id];
    for (BlastNet b : in.blasts) {
        if (b.kind != BlastKind::Rocket && b.kind != BlastKind::Shell) continue;
        for (size_t k = 0; k < p.rockets.size(); ++k) {
            const Player::Rocket r = p.rockets[k];
            if (r.shell != (b.kind == BlastKind::Shell)) continue;
            const Vec3 way = b.position - r.from;
            const float time = float(now - r.at) + 0.5f, along = dot(way, r.along), fall = (r.shell ? 6.0f : 3.0f) * time * time;
            const Vec3 off = way - r.along * along;
            if (along < -1 || along > (r.shell ? kShellSpeed : kRocketSpeed) * 1.2f * time + 6 || length(flat(off)) > 3 + along * 0.05f + fall || off.y > 3 || off.y < -3 - fall) continue;
            p.rockets.erase(p.rockets.begin() + long(k));
            b.by = uint8_t(id);
            if (b.struck < props_.size() && (!props_[b.struck].car || physics_.metalDistance(props_[b.struck].body, b.position) > 8)) b.struck = 0xff;
            blast(b, id, now);
            break;
        }
    }
}

// `except` has already seen it.
void ServerWorld::blast(const BlastNet& b, int except, double now) {
    for (int i = 0; i < kMaxPlayers; ++i)
        if (i != except && players_[i].connected && players_[i].toFeel.size() < kMaxBlasts) players_[i].toFeel.push_back(b);
    const BlastSpec& spec = blastSpec(b.kind);
    const Vec3 from = b.position + Vec3{0, 0.15f, 0};
    for (int i = 0; i < kMaxPlayers; ++i) {
        Player& who = players_[i];
        if (!there(who) || !who.placed || who.health <= 0 || (i != b.by && sameSide(i, b.by))) continue;
        const Pose space = seatSpace(who.state);
        const Vec3 head = (space * who.state.head).position, feet = who.state.seat ? head - Vec3{0, 0.8f, 0} : who.state.feet;
        const Vec3 line = feet - head;
        const float along = clampf(dot(b.position - head, line) / std::max(dot(line, line), 1e-4f), 0, 1);
        const float share = blastShare(spec, length(head + line * along - b.position));
        if (share < 0.02f || !canSee(from, who.state)) continue;
        // Armour helps those in the tank, unless it lands in their laps.
        const float cover = !who.state.seat ? 1.0f : !inTank(Seat(who.state.seat)) ? 0.5f : insideTurret(physics_.pose(props_[kTank].body), b.position) ? 1.0f : 0.22f;
        hurt(i, spec.damage * share * cover, b.by, now);
    }
    for (size_t i = 0; i < kFirstGrenade; ++i) {
        Prop& prop = props_[i];
        if (const int motor = motorOf(i); motor >= 0) {
            float& wear = wear_[motor];
            wear = std::min(1.0f, wear + (i == kTank ? tankWear(physics_.pose(prop.body), b, b.struck == i) : blastWear(physics_, prop.body, b, b.struck == i)));
            if (i == kTank && b.kind == BlastKind::Grenade) continue;  // it does not even notice
        }
        if (prop.owner != kNobody) continue;  // whoever runs it does this
        const uint32_t shape = prop.car ? physics_.metal(prop.body).version() : 0;
        if (!blastProp(physics_, prop.body, prop.kind, b)) continue;
        prop.changedAt = now;
        if (prop.car && physics_.metal(prop.body).version() != shape) showShape(i, -1);
    }
    for (size_t i = kFirstGrenade; i < props_.size(); ++i)
        if (!isStowed(props_[i].state) && props_[i].owner == kNobody) blastProp(physics_, props_[i].body, props_[i].kind, b);
}

}  // namespace vern
