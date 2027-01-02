#include "online.h"

#include <algorithm>
#include <cmath>

#include "blast.h"
#include "seats.h"
#include "props.h"

namespace vern {
namespace {

constexpr double kDelay = 0.10;          // how far in the past others are shown
constexpr float kMaxGuess = 0.12f;       // how long to continue a motion when messages are late
constexpr size_t kHistory = 40;

}  // namespace

void Online::start(Link* link, PhysicsWorld* physics, std::vector<BodyId> props) {
    link_ = link;
    physics_ = physics;
    for (BodyId body : props) {
        Prop p;
        p.body = body;
        p.shown = physics->pose(body);
        p.car = isCar(ravenCityProps()[props_.size()].kind);
        if (p.car) { physics->setCrumple(body, true); p.sentShape = physics->metal(body).version(); }
        if (const PropKind k = ravenCityProps()[props_.size()].kind; isGun(k)) p.state = GunState::full(gunOf(k)).packed();
        else if (isGrenade(k)) p.state = kReady;
        p.grenade = isGrenade(ravenCityProps()[props_.size()].kind);
        props_.push_back(p);
    }
}

const PropNet* Online::newest(size_t index) const {
    if (history_.empty() || index >= history_.back().props.size()) return nullptr;
    return &history_.back().props[index];
}

// --------------------------------------------------------------- who runs it

void Online::take(Prop& p, Claim claim) {
    if (!p.ours || p.letGo) {
        if (!history_.empty()) p.state = history_.back().props[size_t(&p - props_.data())].state;
        p.claimedAt = sequence_ + 1;
        const bool held = claim == Claim::Hold && !p.car;  // driving is not carrying
        if (!history_.empty() && &p == &props_[kJeep]) ourJeep_ = history_.back().jeep;  // carry on with it as it is
        if (!history_.empty() && &p == &props_[kHeli]) ourHeli_ = history_.back().heli;
        if (!history_.empty() && &p == &props_[kTank]) for (int k = 0; k < 2; ++k) { ourTank_.speed[k] = history_.back().tank.speed[k]; ourTank_.lever[k] = history_.back().tank.lever[k]; }
        physics_->setMotion(p.body, held, !held);
        if (p.car) { physics_->setCrumple(p.body, true); p.sentShape = physics_->metal(p.body).version(); }
    }
    p.ours = true;
    p.letGo = false;
    p.claim = claim;
    p.offset = {};
}

void Online::giveUp(Prop& p) {
    if (p.car) {
        if (p.letGo && joined_) sendShapes(0, &p);  // the last of it
        physics_->setCrumple(p.body, false);       // whoever runs it bends it
    }
    p.ours = false;
    p.letGo = false;
    p.claim = Claim::None;
}

uint16_t Online::state(size_t i) const {
    const PropNet* n = newest(i);
    return props_[i].ours || !n ? props_[i].state : n->state;
}

// If we run it, we put the new one on the pad. If nobody does, the server will.
void Online::newHelicopter() {
    ask_ |= kRespawnHeli;
    if (joined_ && !isOurs(kHeli)) return;
    Prop& p = props_[kHeli];
    physics_->teleport(p.body, ravenCityProps()[kHeli].home);
    physics_->setVelocity(p.body, {}, {});
    physics_->setMetal(p.body, {});
    p.offset = {};
    ourHeli_ = {};
    wear_[1] = 0;
}

void Online::newTank() {
    ask_ |= kRespawnTank;
    if (joined_ && !isOurs(kTank)) return;
    Prop& p = props_[kTank];
    physics_->teleport(p.body, tankPlace(match().phase != MatchPhase::Off));
    physics_->setVelocity(p.body, {}, {});
    p.offset = {};
    ourTank_ = {};
    wear_[2] = 0;
}

void Online::setTracks(const float speed[2], const float lever[2], float rpm) {
    for (int k = 0; k < 2; ++k) { ourTank_.speed[k] = speed[k]; ourTank_.lever[k] = lever[k]; }
    ourTank_.rpm = rpm;
}

void Online::setLoaded(bool loaded) {
    ourTank_.loaded = loaded;
    loadedFor_ = 0.6f;
    if (loaded) ask_ |= kShellIn;
}

TankNet Online::tank() const {
    if (history_.empty()) return ourTank_;
    TankNet t = blend(history_[before_].tank, history_[after_].tank, between_);
    if (props_[kTank].ours) { for (int k = 0; k < 2; ++k) { t.speed[k] = ourTank_.speed[k]; t.lever[k] = ourTank_.lever[k]; } t.rpm = ourTank_.rpm; }
    if (aiming_) { t.yaw = ourTank_.yaw; t.pitch = ourTank_.pitch; }
    if (loadedFor_ > 0) t.loaded = ourTank_.loaded;
    return t;
}

bool Online::hasOther(size_t i) const {
    const PropNet* n = newest(i);
    return !props_[i].ours && n && n->owner != kNobody && n->owner != myId_;
}

bool Online::nudge(size_t i) {
    if (!joined_ || isOurs(i)) return true;
    const PropNet* n = newest(i);
    if (!n || (n->owner != kNobody && n->owner != myId_)) return false;
    take(props_[i], Claim::Touch);
    return true;
}

bool Online::mayGrab(BodyId body) const {
    if (!joined_) return true;
    for (size_t i = 0; i < props_.size(); ++i) {
        if (props_[i].body != body) continue;
        const PropNet* n = newest(i);
        return props_[i].ours || !n || n->claim != Claim::Hold || n->owner == myId_;
    }
    return true;
}

// -------------------------------------------------------------- connection

void Online::joinedServer(const Welcome& welcome, const Player& player) {
    joined_ = true;
    myId_ = welcome.yourId;
    history_.clear();
    times_.clear();
    early_.clear();
    earlyShots_.clear();
    earlyBlasts_.clear();
    ourBlasts_.clear();
    shots_.clear();
    hits_.clear();
    shapes_.clear();
    outbox_.clear();
    sequence_ = 0;
    sentSeat_ = 0;
    ask_ = 0;
    seatSince_ = 0;
    if (player.seat()) seatLost_ = true;  // the jeep may be elsewhere in this room
    others_.clear();
    for (Prop& p : props_) {
        giveUp(p);
        if (p.car && physics_->metal(p.body).isDented()) physics_->setMetal(p.body, {});  // the server will say which are bent
        for (int h = 0; h < 2; ++h) if (player.hand(h).held == p.body) take(p, Claim::Hold);
        for (BodyId b : worn_) if (b == p.body) take(p, Claim::Hold);
    }
}

void Online::leftServer() {
    joined_ = false;
    if (!history_.empty()) for (size_t i = 0; i < props_.size(); ++i) if (!props_[i].ours) props_[i].state = history_.back().props[i].state;
    if (!history_.empty() && !props_[kJeep].ours) ourJeep_ = history_.back().jeep;
    if (!history_.empty() && !props_[kHeli].ours) ourHeli_ = history_.back().heli;
    if (!history_.empty()) ourTank_ = tank();
    history_.clear();
    times_.clear();
    for (auto& o : others_) if (o->outline != kNoBody) physics_->removeBody(o->outline);
    others_.clear();
    for (Prop& p : props_) {  // carry on alone with everything where it was
        const bool stowed = p.grenade && isStowed(p.state);
        if (stowed) physics_->place(p.body, ravenCityProps()[size_t(&p - props_.data())].home);
        if (!p.ours || p.letGo) physics_->setMotion(p.body, stowed, !stowed);
        if (p.car) physics_->setCrumple(p.body, true);
        p.ours = true;
        p.letGo = false;
        p.offset = {};
    }
}

void Online::accept(Player& player) {
    const Snapshot& s = history_.back();
    if (player.seat() && sentSeat_ == player.seat() && int32_t(s.ack - seatSince_) >= 0 && s.yourSeat != player.seat()) seatLost_ = true;
    for (size_t i = 0; i < props_.size() && i < s.props.size(); ++i) {
        Prop& p = props_[i];
        if (!p.ours || int32_t(s.ack - p.claimedAt) < 0) continue;  // the server has not seen our claim yet
        if (s.props[i].owner == myId_) continue;
        if (!p.letGo) player.takeAway(p.body);  // someone else was first
        giveUp(p);
        p.offset = p.shown.position - s.props[i].pose.position;
    }
}

// Snapshots mention only what changed. Copy the rest from the previous one.
bool Online::fillIn(Snapshot* s) const {
    std::vector<PropNet> all;
    if (!history_.empty()) {
        all = history_.back().props;
        for (PropNet& p : all) p.velocity = p.spin = {};
    } else if (s->props.size() != props_.size()) {
        return false;
    } else {
        all.resize(props_.size());
    }
    for (const PropNet& p : s->props) {
        if (p.id >= all.size()) return false;
        all[p.id] = p;
    }
    s->props = std::move(all);
    return true;
}

void Online::begin(float dt, Player& player) {
    clock_ += dt;
    loadedFor_ -= dt;
    if (const bool now = Seat(player.seat()) == Seat::Gunner; now != aiming_) {  // take over the aim as it is
        const TankNet t = tank();
        ourTank_.yaw = t.yaw;
        ourTank_.pitch = t.pitch;
        aiming_ = now;
    }
    if (!link_) return;
    if (joined_ && link_->status() != LinkStatus::Online) leftServer();

    Bytes message;
    while (link_->receive(&message)) {
        Welcome welcome;
        if (decode(message, &welcome)) {
            if (joined_) leftServer();
            joinedServer(welcome, player);
            continue;
        }
        VoicePacket voice;
        if (joined_ && decode(message, &voice)) {
            speech_.push_back(std::move(voice));
            continue;
        }
        CarShape shape;
        if (joined_ && decode(message, &shape)) {
            shapes_.push_back({clock_ + kDelay, std::move(shape)});
            continue;
        }
        Snapshot s;
        if (!joined_ || !decode(message, &s) || !fillIn(&s)) continue;
        const double time = s.timeMs * 0.001;
        if (!times_.empty() && time <= times_.back()) continue;
        // Learn the clock difference from the fastest messages; late ones are just late.
        const double difference = clock_ - time;
        if (times_.empty() || difference < offset_) offset_ = difference;
        else offset_ += std::min((difference - offset_) * 0.01, 0.002);
        for (const WorldSound& sound : s.sounds) early_.push_back({time, sound});
        for (const ShotNet& shot : s.shots) earlyShots_.push_back({time, shot});
        for (const BlastNet& b : s.blasts) earlyBlasts_.push_back({time, b});
        history_.push_back(std::move(s));
        times_.push_back(time);
        if (history_.size() > kHistory) { history_.pop_front(); times_.pop_front(); }
        accept(player);
    }
    if (!joined_ || history_.empty()) return;

    const double shown = clock_ - offset_ - kDelay;
    while (!early_.empty() && early_.front().first <= shown) {
        due_.push_back(early_.front().second);
        early_.pop_front();
    }
    while (!earlyShots_.empty() && earlyShots_.front().first <= shown) {
        seen_.push_back(earlyShots_.front().second);
        earlyShots_.pop_front();
    }
    while (!earlyBlasts_.empty() && earlyBlasts_.front().first <= shown) {
        felt_.push_back(earlyBlasts_.front().second);
        earlyBlasts_.pop_front();
    }
    while (!shapes_.empty() && shapes_.front().first <= clock_) {
        const CarShape s = std::move(shapes_.front().second);
        shapes_.pop_front();
        if (s.prop >= props_.size() || !props_[s.prop].car) continue;
        Prop& p = props_[s.prop];
        if (p.ours && !p.letGo) continue;  // ours is newer
        if (!s.moved.empty() && s.moved.size() != physics_->metal(p.body).cage().nodes.size()) continue;
        physics_->setMetal(p.body, s.moved);
    }
    sample(shown, &before_, &after_, &between_, &beyond_);
    for (size_t i = 0; i < props_.size(); ++i) {
        Prop& p = props_[i];
        if (p.ours) continue;
        const PropNet* n = newest(i);
        if (!n) continue;
        Pose target = propAt(i);
        // Glide into place after a hand-over, unless it went somewhere else entirely.
        if (length(p.offset) > 3.0f) p.offset = {};
        p.offset = p.offset * (1.0f - easing(9.0f, dt));
        target.position = target.position + p.offset;
        p.shown = target;
        if (p.car) {
            physics_->setMotion(p.body, false, false);
            physics_->placeMoving(p.body, target, n->velocity, n->spin);
            continue;
        }
        physics_->setMotion(p.body, n->claim == Claim::Hold, false);
        physics_->place(p.body, target);
    }
    updateOthers(dt);
}

// ----------------------------------------------------------------- drawing

void Online::sample(double time, size_t* before, size_t* after, float* t, float* beyond) const {
    size_t i = times_.size() - 1;
    while (i > 0 && times_[i] > time) --i;
    *before = i;
    *after = std::min(i + 1, times_.size() - 1);
    *beyond = 0;
    if (*after == i) {
        *t = 0;
        *beyond = float(std::clamp(time - times_[i], 0.0, double(kMaxGuess)));
    } else {
        *t = float(std::clamp((time - times_[i]) / (times_[*after] - times_[i]), 0.0, 1.0));
    }
}

Pose Online::propAt(size_t i) const {
    const PropNet &a = history_[before_].props[i], &b = history_[after_].props[i];
    if (length(a.pose.position - b.pose.position) > 30) return (between_ < 0.5f ? a : b).pose;  // put somewhere else
    Pose p = blend(a.pose, b.pose, between_);
    if (a.claim != Claim::None) p.position = p.position + b.velocity * beyond_;
    return p;
}

Vec3 Online::propVelocity(size_t i) const {
    if (props_[i].ours || history_.empty()) return physics_->velocity(props_[i].body);
    return mix(history_[before_].props[i].velocity, history_[after_].props[i].velocity, between_);
}

VehicleNet Online::jeep() const {
    if (props_[kJeep].ours || history_.empty()) return ourJeep_;
    return blend(history_[before_].jeep, history_[after_].jeep, between_);
}

HeliNet Online::heli() const {
    if (props_[kHeli].ours || history_.empty()) return ourHeli_;
    return blend(history_[before_].heli, history_[after_].heli, between_);
}

// How a remote player's body is posed, in its own space.
AvatarInput Online::bodyOf(const Remote& o) {
    AvatarInput in;
    in.head = o.state.head;
    if (!o.state.health && !o.state.seat) in.head.position.y = o.state.feet.y + 0.28f;  // knocked out: lying down
    for (int h = 0; h < 2; ++h) {
        in.hands[h] = o.state.hands[h].pose;
        in.handTracked[h] = o.state.hands[h].tracked;
        in.grip[h] = o.state.hands[h].grip;
        in.trigger[h] = o.state.hands[h].trigger;
    }
    in.groundY = o.state.seat ? seatFloor(Seat(o.state.seat)) : o.state.feet.y;
    in.velocity = o.state.velocity;
    in.onGround = o.state.onGround;
    in.seated = o.state.seat != 0;
    if (in.seated) in.cushion = seatCushion(Seat(o.state.seat));
    in.driving = atControls(Seat(o.state.seat));
    in.showHead = true;
    in.side = o.state.team;
    return in;
}

Pose Online::propPose(size_t i) const { return props_[i].ours ? physics_->pose(props_[i].body) : props_[i].shown; }

void Online::updateOthers(float dt) {
    const auto find = [](const Snapshot& s, int id) -> const PlayerNet* {
        for (const auto& p : s.players) if (p.id == id) return &p.state;
        return nullptr;
    };
    const Snapshot &a = history_[before_], &b = history_[after_];
    for (const auto& p : b.players) {  // newcomers
        const bool known = std::any_of(others_.begin(), others_.end(), [&](const auto& o) { return o->id == p.id; });
        if (known) continue;
        auto o = std::make_unique<Remote>();
        o->id = p.id;
        o->state = p.state;
        others_.push_back(std::move(o));
    }
    for (size_t i = 0; i < others_.size();) {
        Remote& o = *others_[i];
        const PlayerNet *from = find(a, o.id), *to = find(b, o.id);
        if (!from && !to) {  // gone
            if (o.outline != kNoBody) physics_->removeBody(o.outline);
            others_.erase(others_.begin() + long(i));
            continue;
        }
        o.state = from && to ? blend(*from, *to, between_) : to ? *to : *from;
        const Vec3 drift = o.state.velocity * beyond_;
        o.state.feet = o.state.feet + drift;
        o.state.head.position = o.state.head.position + drift;
        for (HandNet& h : o.state.hands) h.pose.position = h.pose.position + drift;
        o.space = seatSpace(Seat(o.state.seat));
        if (o.state.seat) {  // the car does the bumping into things
            if (o.outline != kNoBody) physics_->removeBody(o.outline);
            o.outline = kNoBody;
        } else {
            if (o.outline == kNoBody) o.outline = physics_->addOutline(o.state.feet, 1.7f);
            physics_->moveOutline(o.outline, o.state.feet, o.state.head.position.y - o.state.feet.y + 0.12f, dt);
        }
        o.avatar.update(bodyOf(o), dt);
        ++i;
    }
}

// ----------------------------------------------------------------- sending

// A car we are wrecking: tell the others its shape, a few times a second while it
// bends and once more when it has settled.
void Online::sendShapes(float dt, Prop* only) {
    for (size_t i = 0; i < props_.size(); ++i) {
        Prop& p = props_[i];
        if (!p.car || !p.ours || (only && only != &p)) continue;
        p.sinceShape += only ? 1 : dt;
        const SoftBody& metal = physics_->metal(p.body);
        const bool still = metal.version() == std::exchange(p.seenShape, metal.version()) && !metal.awake();
        if (metal.version() == p.sentShape || (!still && p.sinceShape < 0.12f)) continue;
        p.sentShape = metal.version();
        p.sinceShape = 0;
        CarShape s;
        s.prop = uint8_t(i);
        if (metal.isDented()) for (size_t n = 0; n < metal.cage().nodes.size(); ++n) s.moved.push_back(metal.moved(n));
        link_->send(encode(s));
    }
}


void Online::finish(float dt, const Player& player) {
    if (!joined_ || history_.empty()) return;
    for (auto& o : others_) if (o->state.seat) o->space = seatSpace(Seat(o->state.seat));  // it may just have moved

    // What did we take hold of, let go of, or bump into this frame?
    for (Prop& p : props_) {
        const Seat runs = driverOf(size_t(&p - props_.data()));
        const bool held = runs != Seat::None ? Seat(player.seat()) == runs : player.hand(0).held == p.body || player.hand(1).held == p.body || std::find(worn_.begin(), worn_.end(), p.body) != worn_.end();
        if (held) { if (!p.ours || p.letGo || p.claim != Claim::Hold) take(p, Claim::Hold); }
        else if (p.ours && p.claim == Claim::Hold) p.claim = Claim::Touch;  // thrown or dropped
    }
    const auto free = [&](size_t i) {
        const PropNet* n = newest(i);
        return (!props_[i].ours || props_[i].letGo) && n && (n->owner == kNobody || n->owner == myId_);
    };
    if (length(player.velocity()) > 0.2f)
    for (BodyId body : physics_->walkerTouches())
        for (size_t i = 0; i < props_.size(); ++i)
            if (props_[i].body == body && !props_[i].car && free(i)) take(props_[i], Claim::Touch);
    // A car about to be hit has to be ours before it happens, or it could not crumple.
    const auto inTheWay = [&](size_t i) {
        for (size_t k = 0; k < props_.size(); ++k) {
            if (k == i || !props_[k].car || !props_[k].ours || props_[k].letGo) continue;
            const Vec3 v = physics_->velocity(props_[k].body), d = physics_->pose(props_[i].body).position - physics_->pose(props_[k].body).position;
            const float speed = length(v);
            if (k == kTank && speed + length(physics_->spin(props_[k].body)) > 0.2f && length(flat(d)) < 5.5f) return true;  // it will go over it
            if (speed > 1.5f && length(d) < 4.5f + speed * 0.35f && dot(d, v) > 0) return true;
        }
        return false;
    };
    for (size_t i = 0; i < props_.size(); ++i)
        if (props_[i].car && free(i) && inTheWay(i)) take(props_[i], Claim::Touch);
    for (size_t k = 0; k < props_.size(); ++k) {
        if (!props_[k].ours || props_[k].letGo || physics_->asleep(props_[k].body)) continue;
        for (size_t i = 0; i < props_.size(); ++i)
            if (i != k && free(i) && physics_->touching(props_[k].body, props_[i].body) &&
                length(physics_->velocity(props_[i].body)) > 0.05f) take(props_[i], Claim::Touch);
    }

    sendShapes(dt);

    sinceSent_ += dt;
    if (sinceSent_ < kSendInterval) return;
    sinceSent_ = std::fmod(sinceSent_, kSendInterval);

    ClientState s;
    s.sequence = ++sequence_;
    s.timeMs = uint32_t(uint64_t(clock_ * 1000.0));
    const Pose local = inverse(seatSpace(Seat(player.seat())));  // in the car, everything is relative to it
    s.me.seat = player.seat();
    if (s.me.seat != sentSeat_) seatSince_ = s.sequence;
    sentSeat_ = s.me.seat;
    s.jeep = ourJeep_;
    s.heli = ourHeli_;
    s.tank = ourTank_;
    s.repair = std::min(repair_, 1.0f);
    s.repairing = repairing_;
    repair_ = 0;
    s.ask = std::exchange(ask_, uint16_t(0));
    s.spawnAt = spawnAt_;
    s.me.head = local * player.head();
    s.me.feet = player.seat() ? Vec3{} : player.feet();
    s.me.velocity = player.velocity();
    s.me.onGround = player.onGround() && !player.climbing();
    for (int i = 0; i < 2; ++i) {
        const HandState& h = player.hand(i);
        s.me.hands[i] = {h.tracked, local * h.shown, h.grip, h.trigger};
    }
    for (size_t i = 0; i < props_.size(); ++i) {
        Prop& p = props_[i];
        if (!p.ours) continue;
        PropNet n;
        n.id = uint8_t(i);
        n.pose = physics_->pose(p.body);
        n.state = p.state;
        if (p.claim == Claim::Touch && !p.letGo && ((physics_->asleep(p.body) && !(p.car && inTheWay(i))) || propIsLost(n.pose.position))) {
            p.letGo = true;  // at rest: hand it back
            p.claimedAt = s.sequence;
        }
        n.claim = p.letGo ? Claim::None : p.claim;
        if (!p.letGo) {
            n.velocity = physics_->velocity(p.body);
            n.spin = physics_->spin(p.body);
        }
        s.props.push_back(n);
        p.shown = n.pose;
    }
    s.sounds = std::exchange(outbox_, {});
    s.shots = std::exchange(shots_, {});
    s.hits = std::exchange(hits_, {});
    s.blasts = std::exchange(ourBlasts_, {});
    link_->send(encode(s));
}

}  // namespace vern
