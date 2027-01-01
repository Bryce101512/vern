#include "server_world.h"

#include <algorithm>
#include <utility>

#include "../game/props.h"

namespace vern {
namespace {

constexpr double kKeepPlace = 30.0;      // seconds a dropped player's number is reserved
constexpr double kTidyAfter = 60.0;      // an empty room is reset after this long
constexpr float kMaxPlayerSpeed = 12.0f; // faster than any legitimate movement
constexpr float kMaxPropSpeed = 22.0f;

Vec3 limit(Vec3 v, float most) {
    const float l = length(v);
    return l > most ? v * (most / l) : v;
}

}  // namespace

ServerWorld::ServerWorld() {
    physics_.addSolids(buildRavenCityBlock(false).solids);
    for (const PropSpec& spec : ravenCityProps()) {
        Prop p;
        p.home = spec.home;
        p.body = addPropBody(physics_, spec);
        props_.push_back(p);
    }
}

int ServerWorld::playerCount() const {
    return int(std::count_if(std::begin(players_), std::end(players_), [](const Player& p) { return p.connected; }));
}

int ServerWorld::join(uint64_t token, double now) {
    int place = -1;
    for (int i = 0; i < kMaxPlayers; ++i) {
        const Player& p = players_[i];
        if (p.token == token && token != 0 && (p.connected || p.keepUntil > now)) { place = i; break; }
    }
    for (int i = 0; i < kMaxPlayers && place < 0; ++i)
        if (!players_[i].connected && players_[i].keepUntil <= now) place = i;
    if (place < 0) return -1;
    if (players_[place].connected) leave(place, now);  // the old connection is dead, this replaces it
    Player& p = players_[place];
    p = Player{};
    p.connected = true;
    p.token = token;
    return place;
}

void ServerWorld::leave(int id, double now) {
    Player& p = players_[id];
    if (!p.connected) return;
    p.connected = false;
    p.keepUntil = now + kKeepPlace;
    if (p.outline != kNoBody) physics_.removeBody(p.outline);
    p.outline = kNoBody;
    for (Prop& prop : props_) if (prop.owner == id) release(prop);  // it falls, or flies on
    if (playerCount() == 0) emptySince_ = now;
    tidy_ = false;
}

// ----------------------------------------------------------------- objects

void ServerWorld::release(Prop& prop) {
    prop.owner = kNobody;
    prop.claim = Claim::None;
    physics_.setMotion(prop.body, false, true);  // also wakes it, so the change is sent
}

bool ServerWorld::mayClaim(int id, const Prop& prop, const PropNet& wanted) const {
    const PlayerNet& me = players_[id].state;
    const Vec3 at = physics_.pose(prop.body).position;
    if (length(wanted.pose.position - at) > 4.0f) return false;
    if (wanted.claim == Claim::Hold) {
        if (prop.owner != kNobody && prop.claim == Claim::Hold) return false;  // already in someone's hand
        for (const HandNet& h : me.hands)
            if (h.tracked && length(h.pose.position - wanted.pose.position) < 1.2f) return true;
        return false;
    }
    if (prop.owner != kNobody) return false;
    if (length(me.feet - wanted.pose.position) < 3.5f) return true;
    for (const Prop& other : props_)  // knocked over by something this player threw
        if (other.owner == id && length(physics_.pose(other.body).position - wanted.pose.position) < 2.0f) return true;
    return false;
}

void ServerWorld::applyOwner(Prop& prop, const PropNet& s, double now) {
    const float allowed = 1.0f + kMaxPropSpeed * float(std::min(now - prop.heardAt, 1.0));
    if (length(s.pose.position - physics_.pose(prop.body).position) > std::max(allowed, 4.0f)) return;
    prop.heardAt = now;
    physics_.setMotion(prop.body, s.claim == Claim::Hold, s.claim != Claim::Hold);
    physics_.teleport(prop.body, s.pose);
    physics_.setVelocity(prop.body, limit(s.velocity, kMaxPropSpeed), limit(s.spin, 30.0f));
}

// ----------------------------------------------------------------- players

void ServerWorld::receive(int id, const ClientState& in, double now) {
    Player& p = players_[id];
    if (!p.connected) return;
    p.sequence = in.sequence;

    // Movement is run by the headset so it feels instant. The server checks it.
    PlayerNet s = in.me;
    const bool sane = std::fabs(s.feet.x) < 400 && std::fabs(s.feet.z) < 400 && s.feet.y > -5 && s.feet.y < 200 &&
                      length(flat(s.head.position - s.feet)) < 2.5f && std::fabs(s.head.position.y - s.feet.y) < 3.0f;
    const float reach = 1.5f + kMaxPlayerSpeed * float(now - p.movedAt);
    if (sane && (!p.placed || length(s.feet - p.state.feet) < reach)) {
        for (HandNet& h : s.hands)
            if (length(h.pose.position - s.head.position) > 1.8f) h.tracked = false;
        s.velocity = limit(s.velocity, kMaxPlayerSpeed);
        p.state = s;
        p.movedAt = now;
        if (!p.placed) p.outline = physics_.addOutline(s.feet, 1.7f);
        p.placed = true;
    }
    if (!p.placed) return;

    int allowance = 8;
    for (WorldSound sound : in.sounds) {
        if (allowance-- == 0) break;
        if (length(sound.position - p.state.feet) > 60.0f) continue;
        for (int i = 0; i < kMaxPlayers; ++i)
            if (i != id && players_[i].connected && players_[i].toHear.size() < 24) players_[i].toHear.push_back(sound);
    }

    bool listed[256] = {};
    for (const PropNet& n : in.props) {
        if (n.id >= props_.size()) continue;
        listed[n.id] = true;
        Prop& prop = props_[n.id];
        if (prop.owner != id) {
            if (n.claim == Claim::None || !mayClaim(id, prop, n)) continue;
            prop.owner = uint8_t(id);
            prop.heardAt = now;
        }
        prop.claim = n.claim;
        applyOwner(prop, n, now);
        if (n.claim == Claim::None) release(prop);
    }
    for (size_t i = 0; i < props_.size(); ++i)
        if (props_[i].owner == id && !listed[i]) release(props_[i]);
}

void ServerWorld::step(float dt, double now) {
    for (Player& p : players_)
        if (p.connected && p.placed)
            physics_.moveOutline(p.outline, p.state.feet, p.state.head.position.y - p.state.feet.y + 0.12f, dt);
    physics_.step(dt);
    physics_.takeImpacts();  // sounds are made by the headsets
    for (Prop& prop : props_)
        if (prop.owner != kNobody || !physics_.asleep(prop.body)) prop.changedAt = now;
    for (Prop& prop : props_)
        if (prop.owner == kNobody && propIsLost(physics_.pose(prop.body).position)) physics_.teleport(prop.body, prop.home);

    if (!tidy_ && playerCount() == 0 && now - emptySince_ > kTidyAfter) {
        for (Prop& prop : props_) { release(prop); physics_.teleport(prop.body, prop.home); }
        tidy_ = true;
    }
}

Snapshot ServerWorld::snapshotFor(int id, double now, bool everything) {
    Snapshot s;
    s.timeMs = uint32_t(uint64_t(now * 1000.0));
    s.ack = players_[id].sequence;
    for (int i = 0; i < kMaxPlayers; ++i)
        if (i != id && players_[i].connected && players_[i].placed) s.players.push_back({uint8_t(i), players_[i].state});
    s.sounds = std::exchange(players_[id].toHear, {});
    for (size_t i = 0; i < props_.size(); ++i) {
        // Keep mentioning things for a moment after they stop, so the last word is where they rest.
        if (!everything && now - props_[i].changedAt > 0.25) continue;
        PropNet n;
        n.id = uint8_t(i);
        n.claim = props_[i].claim;
        n.owner = props_[i].owner;
        n.pose = physics_.pose(props_[i].body);
        if (!physics_.asleep(props_[i].body)) {
            n.velocity = physics_.velocity(props_[i].body);
            n.spin = physics_.spin(props_[i].body);
        }
        s.props.push_back(n);
    }
    return s;
}

}  // namespace vern
