#include "server_world.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "../game/blast.h"
#include "../game/gun_parts.h"
#include "../game/seats.h"
#include "../game/props.h"
#include "server_map.h"

namespace vern {
namespace {

constexpr double kKeepPlace = 30.0;      // seconds a dropped player's number is reserved
constexpr double kTidyAfter = 60.0;      // an empty room is reset after this long
constexpr float kMaxPlayerSpeed = 12.0f; // faster than any legitimate movement
constexpr float kMaxPropSpeed = 22.0f, kMaxCarSpeed = 65.0f;

Vec3 limit(Vec3 v, float most) {
    const float l = length(v);
    return l > most ? v * (most / l) : v;
}

Pose after(Pose p, Vec3 velocity, Vec3 spin, float seconds) {
    p.position = p.position + velocity * seconds;
    const float turn = length(spin) * seconds;
    if (turn > 1e-4f) {
        const Vec3 axis = spin * (std::sin(turn * 0.5f) / length(spin));
        p.rotation = normalize(Quat{axis.x, axis.y, axis.z, std::cos(turn * 0.5f)} * p.rotation);
    }
    return p;
}

}  // namespace

ServerWorld::ServerWorld() {
    physics_.addMap(serverMap().physics);
    for (const PropSpec& spec : ravenCityProps()) {
        Prop p;
        p.home = spec.home;
        p.body = addPropBody(physics_, spec);
        p.car = isCar(spec.kind);
        p.kind = spec.kind;
        if (isGun(spec.kind)) p.state = GunState::full(gunOf(spec.kind)).packed();
        if (isGrenade(spec.kind)) p.state = kReady;
        props_.push_back(p);
    }
}

int ServerWorld::playerCount() const {
    return int(std::count_if(std::begin(players_), std::end(players_), [](const Player& p) { return p.connected; }));
}

const ServerMap& serverMap() {  // the same for every room
    static const ServerMap map = [] {
        const std::vector<Solid> solids = buildRavenCity(false).solids;
        return ServerMap{PhysicsWorld::makeMap(solids, countryHills()), NavGrid(solids)};
    }();
    return map;
}

int ServerWorld::join(uint64_t token, double now) {
    removeBots();  // people first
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
    p.team = smallerTeam(place);
    p.token = token;
    for (size_t i = 0; i < props_.size(); ++i)
        if (props_[i].car && physics_.metal(props_[i].body).isDented()) p.toSee.push_back(uint8_t(i));
    refill(place, now);
    if (match_.on()) sendHome(place, now);
    return place;
}

void ServerWorld::leave(int id, double now) {
    Player& p = players_[id];
    if (!p.connected) return;
    p.connected = false;
    p.keepUntil = now + kKeepPlace;
    if (p.outline != kNoBody) physics_.removeBody(p.outline);
    p.outline = kNoBody;
    for (Prop& prop : props_) if (prop.owner == id) { prop.releasedAt = now; release(prop); }  // it falls, or flies on
    if (playerCount() == 0) emptySince_ = now;
    tidy_ = false;
}

// -------------------------------------------------------------- bent metal

void ServerWorld::showShape(size_t index, int except) {
    for (int i = 0; i < kMaxPlayers; ++i) {
        std::vector<uint8_t>& list = players_[i].toSee;
        if (i != except && players_[i].connected && std::find(list.begin(), list.end(), index) == list.end()) list.push_back(uint8_t(index));
    }
}

bool ServerWorld::receiveShape(int id, const CarShape& shape, double now) {
    if (shape.prop >= props_.size() || !props_[shape.prop].car) return false;
    Prop& prop = props_[shape.prop];
    // Only from whoever runs the car, or did until a moment ago.
    if (prop.owner != id && !(prop.owner == kNobody && prop.lastOwner == id && now - prop.releasedAt < 1.5)) return false;
    if (!shape.moved.empty() && shape.moved.size() != physics_.metal(prop.body).cage().nodes.size()) return false;
    physics_.setMetal(prop.body, shape.moved);
    showShape(shape.prop, id);
    return true;
}

std::vector<CarShape> ServerWorld::shapesFor(int id) {
    std::vector<CarShape> out;
    for (uint8_t i : std::exchange(players_[id].toSee, {})) {
        CarShape s;
        s.prop = i;
        const SoftBody& metal = physics_.metal(props_[i].body);
        if (metal.isDented()) for (size_t n = 0; n < metal.cage().nodes.size(); ++n) s.moved.push_back(metal.moved(n));
        out.push_back(std::move(s));
    }
    return out;
}

// ----------------------------------------------------------------- objects

void ServerWorld::release(Prop& prop) {
    prop.lastOwner = prop.owner;
    prop.owner = kNobody;
    prop.claim = Claim::None;
    if (&prop == &props_[kJeep]) {  // nobody at the wheel: roll to a stop and stay there
        physics_.drive(prop.body, 0, 0, 0.35f, 1);
        VehicleNet parked;
        parked.wheel = jeep_.wheel;
        jeep_ = std::move(parked);
    }
    if (&prop == &props_[kTank]) {
        physics_.driveTracks(prop.body, 0, 0);
        for (float& v : tank_.speed) v = 0;
        for (float& v : tank_.lever) v = 0;
        tank_.rpm = 0;
    }
    physics_.setMotion(prop.body, false, true);  // also wakes it, so the change is sent
}

void ServerWorld::newHelicopter(double now) {
    Prop& heli = props_[kHeli];
    wreckAlone_ = 0;
    physics_.teleport(heli.body, heli.home);
    physics_.setVelocity(heli.body, {}, {});
    physics_.setMetal(heli.body, {});
    showShape(kHeli, -1);
    heli_ = {};
    wear_[1] = 0;
    heli.changedAt = now;
}

// Asked for with the menu.
void ServerWorld::respawn(int id, uint16_t what, double now) {
    Player& p = players_[id];
    if (what & kRespawnMe) {
        p.state.seat = 0;
        p.health = 100;
        p.downAt = -1;
        p.hurtBy = kNobody;
        p.homeUntil = now + 4;
        refill(id, now);
        for (Prop& prop : props_) if (prop.owner == id && isGun(prop.kind)) prop.moved = true;  // the guns they carry come along
        if (match_.on()) arm(id, now);
    }
    if (what & kNextHour) hour_ = uint8_t((hour_ + 1) % 4);
    if (what & kStartMatch && !match_.on()) startMatch(now);
    if (what & kEndMatch && match_.on()) endMatch(now);
    if (what & kSwitchTeam && now - p.switchedAt > 2) {
        p.switchedAt = now;
        p.team = 1 - p.team;
        removeBots();  // they fill up again around the new sides
        p.state.seat = 0;
        sendHome(id, now);
    }
    if (kTestBots && what & kBotsOn && playerCount() == 1) {
        wantBots_ = true;
        if (!match_.on()) startMatch(now);
    }
    if (what & kBotsOff) { wantBots_ = false; removeBots(); }
    Prop& heli = props_[kHeli];
    if ((what & kRespawnHeli) && now - p.renewedAt > 1 && !(heli.owner != kNobody && heli.owner != id && heli.claim == Claim::Hold)) {  // not from under another pilot
        p.renewedAt = now;
        if (heli.owner != kNobody && heli.owner != id) release(heli);
        newHelicopter(now);
        heli.heardAt = now;
    }
    Prop& tank = props_[kTank];
    if ((what & kRespawnTank) && now - p.renewedAt > 1 && !(tank.owner != kNobody && tank.owner != id && tank.claim == Claim::Hold)) {
        p.renewedAt = now;
        if (tank.owner != kNobody && tank.owner != id) release(tank);
        newTank(now);
        tank.heardAt = now;
        tank.moved = true;
    }
}

bool ServerWorld::lampOn(int id) const {
    for (const Prop& p : props_) if (p.owner == id && isGun(p.kind)) { const Fitted f = Fitted::of(GunState::of(p.state).parts); if (f.lightOn || f.laserOn) return true; }
    return false;
}

bool ServerWorld::mayClaim(int id, const Prop& prop, const PropNet& wanted) const {
    const PlayerNet& me = players_[id].state;
    if (isGrenade(prop.kind) && isStowed(prop.state)) return mayTakeGrenade(id, prop, wanted);
    const Vec3 at = physics_.pose(prop.body).position;
    if (length(wanted.pose.position - at) > 4.0f || (prop.car && wanted.claim == Claim::Hold && driverOf(size_t(&prop - props_.data())) == Seat::None)) return false;
    if (prop.car && wanted.claim == Claim::Hold) return me.seat == uint8_t(driverOf(size_t(&prop - props_.data())));
    if (wanted.claim == Claim::Hold) {
        if (prop.owner != kNobody && prop.claim == Claim::Hold) return false;  // already in someone's hand
        const Pose car = seatSpace(me);
        const float reach = me.seat ? 6.0f : 1.2f;  // the car may have moved on since
        for (const HandNet& h : me.hands)
            if (h.tracked && length((car * h.pose).position - wanted.pose.position) < reach) return true;
        return false;
    }
    if (prop.owner != kNobody) return false;
    if (length(me.feet - wanted.pose.position) < 3.5f) return true;
    for (const Prop& other : props_)  // knocked over by something this player threw
        if (other.owner == id && length(physics_.pose(other.body).position - wanted.pose.position) < (other.car && prop.car ? 20.0f : other.car ? 4.5f : 2.0f)) return true;  // cars are claimed before they are hit
    return false;
}

void ServerWorld::applyOwner(Prop& prop, PropNet s, double now, float late) {
    // Messages arrive unevenly. At driving speed even 30 ms is a third of a
    // metre, which a passenger would feel, so move the car to where it is by now.
    if (prop.car) s.pose = after(s.pose, s.velocity, s.spin, late);
    const float top = prop.car ? kMaxCarSpeed : kMaxPropSpeed;
    if (isGrenade(prop.kind)) {
        if (prop.state == kReady) { prop.state = kPinIn; prop.moved = true; }  // straight into the hand
        hearGrenade(prop, prop.owner, s, now - late);
    }
    const float allowed = 1.0f + top * float(std::min(now - prop.heardAt, 1.0));
    if (length(s.pose.position - physics_.pose(prop.body).position) > std::max(allowed, 4.0f) && !prop.moved) return;
    prop.moved = false;
    prop.heardAt = now;
    prop.heard = s;
    if (isGun(prop.kind)) prop.state = s.state;
    const bool car = prop.car;  // whoever runs it works out the springs, tyres and metal
    physics_.setMotion(prop.body, !car && s.claim == Claim::Hold, !car && s.claim != Claim::Hold);
    physics_.teleport(prop.body, s.pose);
    physics_.setVelocity(prop.body, limit(s.velocity, top), limit(s.spin, 30.0f));
}

// ----------------------------------------------------------------- players

// In the car every position is relative to it, so there is little to get wrong.
void ServerWorld::receiveSeated(int id, const PlayerNet& s, double now) {
    Player& p = players_[id];
    const Vec3 eyes = seatEyes(Seat(s.seat));
    if (!p.placed || length(s.head.position - eyes) > 1.5f) return;
    if (!p.state.seat && length(p.state.feet - physics_.pose(props_[vehicleOf(Seat(s.seat))].body).position) > 6.0f) return;  // too far away to get in
    p.state = s;
    for (HandNet& h : p.state.hands)
        if (length(h.pose.position - s.head.position) > 1.8f) h.tracked = false;
    p.movedAt = now;
    if (p.outline != kNoBody) physics_.removeBody(p.outline);
    p.outline = kNoBody;
}

void ServerWorld::receive(int id, const ClientState& in, double now) {
    Player& p = players_[id];
    if (!p.connected) return;
    p.sequence = in.sequence;
    // The quickest message shows the true clock difference; any extra is delay.
    const double difference = now - in.timeMs * 0.001;
    p.clock = p.clock > 1e17 ? difference : std::min(p.clock + 0.0002, difference);
    const float late = float(std::clamp(difference - p.clock, 0.0, 0.25));

    p.spawnAt = in.spawnAt;
    if (in.ask) respawn(id, in.ask, now);

    // Movement is run by the headset so it feels instant. The server checks it.
    PlayerNet s = in.me;
    const bool wasSeated = p.state.seat != 0;
    for (int i = 0; i < kMaxPlayers; ++i)  // one person per seat, first come first served
        if (i != id && s.seat && players_[i].connected && players_[i].state.seat == s.seat) s = p.state;
    if (s.seat) {
        receiveSeated(id, s, now);
    } else if (wasSeated) {  // stepped out next to the car
        const Vec3 car = physics_.pose(props_[vehicleOf(Seat(p.state.seat))].body).position;
        if (length(s.feet - car) > 8.0f) s.feet = s.head.position = car + Vec3{2, 0, 0};
        p.state.feet = s.feet;
    }
    if (!s.seat) {
    const bool sane = std::fabs(s.feet.x) < 720 && std::fabs(s.feet.z) < 720 && s.feet.y > -5 && s.feet.y < 200 &&
                      length(flat(s.head.position - s.feet)) < 2.5f && std::fabs(s.head.position.y - s.feet.y) < 3.0f;
    const float reach = 1.5f + kMaxPlayerSpeed * float(now - p.movedAt);
    bool backHome = false;  // just got up again
    if (now < p.homeUntil)
        for (int k = 0; k <= kPoints; ++k)
            backHome |= (k == 0 || (match_.on() && match_.holds(p.team, k - 1))) && length(s.feet - spawnPlace(match_.on(), p.team, k, 0x8080)) < 15;
    if (sane && (!p.placed || backHome || length(s.feet - p.state.feet) < reach)) {
        if (backHome) p.homeUntil = -1;
        for (HandNet& h : s.hands)
            if (length(h.pose.position - s.head.position) > 1.8f) h.tracked = false;
        s.velocity = limit(s.velocity, kMaxPlayerSpeed);
        p.state = s;
        p.movedAt = now;
        if (p.outline == kNoBody) p.outline = physics_.addOutline(s.feet, 1.7f);
        p.placed = true;
    }
    }
    if (!p.placed) return;

    int allowance = 8;
    for (WorldSound sound : in.sounds) {
        if (allowance-- == 0) break;
        const Vec3 from = p.state.seat ? physics_.pose(props_[vehicleOf(Seat(p.state.seat))].body).position : p.state.feet;
        if (length(sound.position - from) > 60.0f) continue;
        for (int i = 0; i < kMaxPlayers; ++i)
            if (i != id && players_[i].connected && players_[i].toHear.size() < 24) players_[i].toHear.push_back(sound);
    }

    shoot(id, in, now);
    hearRockets(id, in, now);

    // Mending a car with a wrench: only beside it, and only while nobody drives.
    if (in.repair > 0 && in.repairing < props_.size() && props_[in.repairing].car) {
        Prop& car = props_[in.repairing];
        if (car.owner == kNobody && !p.state.seat && length(p.state.feet - physics_.pose(car.body).position) < 8.0f) {
            physics_.mendMetal(car.body, std::min(in.repair, 0.10f));
            if (in.repairing == kHeli && !physics_.metal(car.body).isDented()) heli_.rotorGone = heli_.tailGone = false;  // new blades
            car.mended = true;
            if (const int motor = motorOf(in.repairing); motor >= 0) {
                float& wear = wear_[motor];
                wear = std::max(0.0f, wear - std::min(in.repair, 0.10f) * 1.5f);
            }
        }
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
        applyOwner(prop, n, now, late);
        if (n.id == kJeep) jeep_ = in.jeep;
        if (n.id == kHeli) heli_ = in.heli;
        if (n.id == kTank) {
            for (int k = 0; k < 2; ++k) { tank_.speed[k] = in.tank.speed[k]; tank_.lever[k] = in.tank.lever[k]; }
            tank_.rpm = in.tank.rpm;
        }
        if (n.claim == Claim::None) { prop.releasedAt = now; release(prop); }
    }
    for (size_t i = 0; i < props_.size(); ++i)
        if (props_[i].owner == id && !listed[i] && now - props_[i].givenAt > 2.5) { props_[i].releasedAt = now; release(props_[i]); }
    for (uint8_t& g : p.gifts) if (g != kNoGift && (listed[g] || now - props_[g].givenAt > 2.5)) g = kNoGift;
}

// ---------------------------------------------------------------- shooting

Pose ServerWorld::seatSpace(const PlayerNet& p) const { return p.seat ? physics_.pose(props_[vehicleOf(Seat(p.seat))].body) * seatFrame(Seat(p.seat), tank_.yaw) : Pose{}; }

// Is any part of them in plain view? Generous, because they have moved a little since.
bool ServerWorld::canSee(Vec3 from, const PlayerNet& who) const {
    const Pose space = seatSpace(who);
    const Vec3 head = (space * who.head).position, up = rotate(space.rotation, {0, 1, 0});
    for (float down : {0.0f, 0.45f, 1.0f}) {
        const Vec3 way = head - up * down - from;
        const float far = length(way);
        if (far < 0.5f || physics_.raycast(from, way, far, true) > far - 0.45f) return true;
    }
    return false;
}

void ServerWorld::shoot(int id, const ClientState& in, double now) {
    Player& p = players_[id];
    if (p.health <= 0) return;
    const Vec3 eyes = (seatSpace(p.state) * p.state.head).position;
    if (Seat(p.state.seat) == Seat::Gunner && wear_[2] < 1) {
        tank_.yaw = in.tank.yaw;
        tank_.pitch = clampf(in.tank.pitch, tank::kLowest, tank::kHighest);
    }
    if (in.ask & kShellIn && inTurret(Seat(p.state.seat)) && now - tankFiredAt_ > 0.8) tank_.loaded = true;
    const auto armed = [&](uint8_t gun) {
        if (GunKind(gun) == GunKind::Cannon) return Seat(p.state.seat) == Seat::Gunner && tank_.loaded && wear_[2] < 1;
        if (GunKind(gun) == GunKind::Nose) return Seat(p.state.seat) == Seat::Pilot && props_[kHeli].owner == id;
        for (const Prop& prop : props_) if (prop.owner == id && isGun(prop.kind) && uint8_t(gunOf(prop.kind)) == gun) return true;
        return false;
    };
    for (ShotNet s : in.shots) {
        const GunSpec& gun = gunSpec(GunKind(s.gun));
        if (p.shotsLeft[s.gun] < 1 || !armed(s.gun) || length(s.from - eyes) > 7) continue;
        p.shotsLeft[s.gun] -= 1;
        p.pelletsLeft[s.gun] = std::min(p.pelletsLeft[s.gun] + float(gun.pellets), 60.0f);
        s.shooter = uint8_t(id);
        if (GunKind(s.gun) == GunKind::Launcher) p.rockets.push_back({s.from, normalize(s.direction), now, false});
        if (GunKind(s.gun) == GunKind::Cannon) {
            p.rockets.push_back({s.from, normalize(s.direction), now, true});
            tank_.loaded = false;
            tankFiredAt_ = now;
        }
        for (int i = 0; i < kMaxPlayers; ++i)
            if (i != id && players_[i].connected && players_[i].toWatch.size() < kMaxShots) players_[i].toWatch.push_back(s);
    }
    for (const HitNet& h : in.hits) {
        const GunSpec& gun = gunSpec(GunKind(h.gun));
        if (p.pelletsLeft[h.gun] < 1 || GunKind(h.gun) == GunKind::Launcher || GunKind(h.gun) == GunKind::Cannon) continue;  // rockets: see server_blasts.cpp
        p.pelletsLeft[h.gun] -= 1;
        if (h.target == kHitJeep || h.target == kHitHeli) {
            const bool heli = h.target == kHitHeli;
            if (length(physics_.pose(props_[heli ? kHeli : kJeep].body).position - eyes) < 700) wear_[heli] = std::min(1.0f, wear_[heli] + gun.damage / (heli ? 900.0f : 700.0f));
            continue;
        }
        if (h.target >= kMaxPlayers || h.target == id || sameSide(id, h.target)) continue;
        Player& who = players_[h.target];
        if (!there(who) || !who.placed || who.health <= 0 || !canSee(eyes, who.state)) continue;
        hurt(h.target, gun.damage * (h.part == 1 ? 3.0f : h.part == 2 ? 0.6f : 1.0f), id, now);
    }
}

void ServerWorld::hurt(int victim, float damage, int by, double now) {
    Player& who = players_[victim];
    if (who.health <= 0) return;
    who.health -= damage;
    who.hurtAt = now;
    who.hurtBy = uint8_t(by);
    if (who.health > 0) return;
    who.health = 0;
    who.downAt = now;
    if (by == victim || by >= kMaxPlayers) return;  // your own grenade: nobody gains by it
    players_[by].score = std::min(players_[by].score + 1, 255);
    match_.knockout(players_[by].team);
}

// ------------------------------------------------------------------ matches

int ServerWorld::smallerTeam(int except) const {
    int size[2] = {};
    for (int i = 0; i < kMaxPlayers; ++i) if (i != except && players_[i].connected) ++size[players_[i].team];
    return size[1] < size[0] ? 1 : 0;
}

// A long gun for the back and a pistol for the hip, unless they have them already.
void ServerWorld::arm(int id, double now) {
    Player& p = players_[id];
    const Vec3 at = spawnPlace(true, p.team, 0, 0x8080);
    for (int slot = 0; slot < 2; ++slot) {
        const auto fits = [&](const Prop& prop) { return isGun(prop.kind) && prop.kind != PropKind::Launcher && (prop.kind == PropKind::Pistol) == (slot == 0); };
        if (std::any_of(props_.begin(), props_.end(), [&](const Prop& prop) { return prop.owner == id && fits(prop); })) continue;
        int best = -1;
        float most = -1;
        for (size_t i = 0; i < props_.size(); ++i) {  // whichever nobody has or is near; a rifle before a shotgun
            if (props_[i].owner != kNobody || !fits(props_[i])) continue;
            float near = 60;
            const Vec3 lies = physics_.pose(props_[i].body).position;
            for (const Player& o : players_) if (there(o) && o.placed && &o != &p) near = std::min(near, length(o.state.feet - lies));
            const float worth = near + (props_[i].kind == PropKind::Rifle ? 100.0f : 0.0f);
            if (worth > most) { most = worth; best = int(i); }
        }
        if (best < 0) continue;
        Prop& prop = props_[size_t(best)];
        prop.owner = uint8_t(id);
        prop.claim = Claim::Hold;
        prop.state = GunState::full(gunOf(prop.kind)).packed();
        prop.givenAt = prop.heardAt = prop.changedAt = now;
        prop.moved = true;
        physics_.setMotion(prop.body, true, false);
        physics_.teleport(prop.body, {at + Vec3{0, 1, 0}, {}});
        p.gifts[slot] = uint8_t(best);
    }
}

void ServerWorld::sendHome(int id, double now) {
    Player& p = players_[id];
    p.health = 100;
    p.downAt = -1;
    p.hurtBy = kNobody;
    if (p.bot) return placeBot(id, now);
    ++p.life;
    p.homeUntil = now + 4;
    refill(id, now);
    if (!match_.on()) return;
    for (Prop& prop : props_) if (prop.owner == id && isGun(prop.kind)) { prop.moved = true; prop.state = GunState::full(gunOf(prop.kind)).packed(); }
    arm(id, now);
}

void ServerWorld::startMatch(double now) {
    match_.start();
    if (props_[kTank].owner == kNobody) newTank(now);
    for (Player& p : players_) p.score = 0;
    for (int i = 0; i < kMaxPlayers; ++i) if (there(players_[i])) sendHome(i, now);
}

void ServerWorld::endMatch(double now) {
    match_.stop();
    removeBots();
    if (props_[kTank].owner == kNobody) newTank(now);
    for (int i = 0; i < kMaxPlayers; ++i) if (players_[i].connected) { players_[i].score = 0; sendHome(i, now); }
}

void ServerWorld::step(float dt, double now) {
    now_ = now;
    if (match_.on()) {
        std::vector<Match::Soldier> up;
        for (const Player& p : players_)
            if (there(p) && p.placed && p.health > 0) up.push_back({p.state.seat ? seatSpace(p.state).position : p.state.feet, p.team});
        if (match_.step(dt, up)) startMatch(now);
    }
    stepGrenades(dt, now);
    stepTank(dt, now);
    if (kTestBots) stepBots(dt, now);
    for (int id = 0; id < kMaxPlayers; ++id) {
        Player& p = players_[id];
        for (size_t g = 0; g < size_t(GunKind::Count); ++g) {
            const float rate = gunSpec(GunKind(g)).perSecond * 1.2f;
            p.shotsLeft[g] = std::min(p.shotsLeft[g] + rate * dt, 2 + rate * 0.5f);
        }
        if (p.downAt >= 0) {
            if (now - p.downAt > (match_.on() ? kBackInMatch : kBackInRoam)) sendHome(id, now);
        } else if (p.health < 100 && now - p.hurtAt > 5) {
            p.health = std::min(100.0f, p.health + 14 * dt);
        }
    }
    // Guns left lying about go back where they belong.
    for (Prop& prop : props_) {
        if (!isGun(prop.kind)) continue;
        const Vec3 at = physics_.pose(prop.body).position;
        bool near = prop.owner != kNobody || (length(at - prop.home.position) < 0.6f && prop.state == GunState::full(gunOf(prop.kind)).packed());
        for (const Player& p : players_) near |= p.connected && p.placed && length((seatSpace(p.state) * p.state.head).position - at) < 12;
        prop.lonely = near ? 0 : prop.lonely + dt;
        if (prop.lonely < 40) continue;
        prop.lonely = 0;
        physics_.teleport(prop.body, prop.home);
        prop.state = GunState::full(gunOf(prop.kind)).packed();
        prop.changedAt = now;
    }
    for (Player& p : players_)
        if (p.connected && p.outline != kNoBody)
            physics_.moveOutline(p.outline, p.state.feet, p.state.head.position.y - p.state.feet.y + 0.12f, dt);
    physics_.step(dt);
    physics_.takeImpacts();  // sounds are made by the headsets
    for (Prop& prop : props_)
        if (prop.owner != kNobody || !physics_.asleep(prop.body)) prop.changedAt = now;
    for (Prop& prop : props_)
        if (prop.owner == kNobody && propIsLost(physics_.pose(prop.body).position)) {
            if (isGrenade(prop.kind)) { stow(prop, true, now); continue; }
            physics_.teleport(prop.body, prop.home);
            if (prop.car) { physics_.setMetal(prop.body, {}); showShape(size_t(&prop - props_.data()), -1); }  // a fresh one
            if (&prop == &props_[kHeli]) { heli_ = {}; wear_[1] = 0; }
            if (&prop == &props_[kJeep]) wear_[0] = 0;
            if (&prop == &props_[kTank]) newTank(now);
            if (isGun(prop.kind)) prop.state = GunState::full(gunOf(prop.kind)).packed();
        }

    // Nobody in the pilot's seat: the rotor runs down. A wreck left alone is replaced by a new one on the pad.
    Prop& heli = props_[kHeli];
    if (heli.owner == kNobody) {
        const Pose at = physics_.pose(heli.body);
        const float height = physics_.asleep(heli.body) ? 0 : skidHeight(physics_, at);
        if (height > 0.25f && heli_.rotor > 0.3f && !heli_.rotorGone) {
            const Vec3 v = physics_.velocity(heli.body), spin = physics_.spin(heli.body);
            const HeliControls c = HeliFlight::comeDown(at, v, height);
            HeliHealth health;
            health.tail = !heli_.tailGone;
            autopilot_.rotor = heli_.rotor;
            const HeliFlight::Push push = autopilot_.work(c, health, at, v, spin, height, dt);
            physics_.setVelocity(heli.body, v + push.linear * dt, spin + push.angular * dt);
            heli_.rotor = autopilot_.rotor;
            heli_.lift = c.lift;
            heli_.right = c.right;
            heli_.forward = c.forward;
        } else {
            heli_.rotor = std::max(0.0f, heli_.rotor - dt * (heli_.rotorGone ? 0.5f : 0.06f));
            heli_.lift = std::max(0.0f, heli_.lift - dt);
            heli_.right = heli_.forward = heli_.turn = 0;
        }
    }
    const Vec3 lies = physics_.pose(heli.body).position;
    bool alone = heli.owner == kNobody && (heli_.rotorGone || heli_.tailGone || wear_[1] > 0.9f || assessDamage(heliModel(), physics_.metal(heli.body)).engine < 0.1f);
    for (const Player& p : players_)
        if (p.connected && p.placed && (inHelicopter(Seat(p.state.seat)) || (!p.state.seat && length(p.state.feet - lies) < 25))) alone = false;
    wreckAlone_ = alone ? wreckAlone_ + dt : 0;
    if (wreckAlone_ > 45) {
        newHelicopter(now);
    }

    for (size_t i = 0; i < props_.size(); ++i)
        if (props_[i].mended && now - props_[i].shownAt > 0.2) {
            props_[i].mended = false;
            props_[i].shownAt = now;
            showShape(i, -1);
        }

    if (!tidy_ && playerCount() == 0 && now - emptySince_ > kTidyAfter) {
        for (Prop& prop : props_) {
            if (isGrenade(prop.kind)) { stow(prop, true, now); continue; }
            release(prop);
            physics_.teleport(prop.body, prop.home);
            if (prop.car) physics_.setMetal(prop.body, {});
            if (isGun(prop.kind)) prop.state = GunState::full(gunOf(prop.kind)).packed();
        }
        match_.stop();
        wantBots_ = false;
        for (float& w : wear_) w = 0;
        tank_ = {};
        jeep_ = {};
        heli_ = {};
        tidy_ = true;
    }
}

Snapshot ServerWorld::snapshotFor(int id, double now, bool everything) {
    Snapshot s;
    s.timeMs = uint32_t(uint64_t(now * 1000.0));
    s.ack = players_[id].sequence;
    for (int i = 0; i < kMaxPlayers; ++i)
        if (i != id && there(players_[i]) && players_[i].placed) {
            s.players.push_back({uint8_t(i), players_[i].state});
            s.players.back().state.team = uint8_t(players_[i].team);
            s.players.back().state.bot = players_[i].bot;
            s.players.back().state.health = uint8_t(std::ceil(players_[i].health));
        }
    s.yourHealth = uint8_t(std::ceil(players_[id].health));
    s.yourScore = uint8_t(players_[id].score);
    s.yourTeam = uint8_t(players_[id].team);
    s.yourLife = players_[id].life;
    for (int k = 0; k < 2; ++k) s.gifts[k] = players_[id].gifts[k];
    s.hour = hour_;
    s.bots = !kTestBots || playerCount() > 1 ? BotState::Unavailable : wantBots_ ? BotState::On : BotState::Off;
    s.match = match_.net();
    s.hurtBy = players_[id].hurtBy;
    for (int k = 0; k < kMotors; ++k) s.wear[k] = uint8_t(wear_[k] * 255.0f + 0.5f);
    s.shots = std::exchange(players_[id].toWatch, {});
    s.blasts = std::exchange(players_[id].toFeel, {});
    s.sounds = std::exchange(players_[id].toHear, {});
    s.yourSeat = players_[id].state.seat;
    s.jeep = jeep_;
    s.heli = heli_;
    s.tank = tank_;
    if (props_[kJeep].owner == kNobody) {
        const PhysicsWorld::VehicleState car = physics_.vehicle(props_[kJeep].body);
        std::copy(std::begin(car.spring), std::end(car.spring), std::begin(s.jeep.spring));
    }
    for (size_t i = 0; i < props_.size(); ++i) {
        // Keep mentioning things for a moment after they stop, so the last word is where they rest.
        if (!everything && now - props_[i].changedAt > 0.25) continue;
        PropNet n;
        n.id = uint8_t(i);
        n.claim = props_[i].claim;
        n.owner = props_[i].owner;
        n.state = props_[i].state;
        n.pose = physics_.pose(props_[i].body);
        if (!physics_.asleep(props_[i].body)) {
            n.velocity = physics_.velocity(props_[i].body);
            n.spin = physics_.spin(props_[i].body);
        }
        // Physics runs in steps, so its answer is up to one step old. For a car being
        // driven, work out exactly where it is at the time written on this message.
        if (props_[i].car && n.owner != kNobody && now - props_[i].heardAt < 0.25)
            n.pose = after(props_[i].heard.pose, props_[i].heard.velocity, props_[i].heard.spin, float(now - props_[i].heardAt));
        s.props.push_back(n);
    }
    return s;
}

}  // namespace vern
