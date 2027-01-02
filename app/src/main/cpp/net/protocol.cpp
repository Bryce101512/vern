#include "protocol.h"

#include <cstring>

#include "../game/blast.h"
#include "../game/seats.h"

namespace vern {
namespace {

class Writer {
public:
    Bytes out;
    explicit Writer(MessageType type) { u8(uint8_t(type)); }
    void u8(uint8_t v) { out.push_back(v); }
    void u16(uint16_t v) { raw(v, 2); }
    void u32(uint32_t v) { raw(v, 4); }
    void u64(uint64_t v) { raw(v, 8); }
    void f32(float v) { uint32_t b; std::memcpy(&b, &v, 4); u32(b); }
    void unit(float v) { u8(uint8_t(clampf(v, 0, 1) * 255.0f + 0.5f)); }
    void vec(Vec3 v) { f32(v.x); f32(v.y); f32(v.z); }
    void quat(Quat q) { for (float v : {q.x, q.y, q.z, q.w}) u16(uint16_t(int16_t(clampf(v, -1, 1) * 32767.0f))); }
    void pose(const Pose& p) { vec(p.position); quat(p.rotation); }
    void player(const PlayerNet& p) {
        u8(uint8_t((p.onGround ? 1 : 0) | (p.hands[0].tracked ? 2 : 0) | (p.hands[1].tracked ? 4 : 0) | (p.team ? 8 : 0) | (p.bot ? 16 : 0)));
        u8(p.seat);
        u8(p.health);
        vec(p.feet); vec(p.velocity); pose(p.head);
        for (const HandNet& h : p.hands) if (h.tracked) { pose(h.pose); unit(h.grip); unit(h.trigger); }
    }
    void prop(const PropNet& p) {
        u8(p.id); u8(uint8_t(p.claim)); u8(p.owner); pose(p.pose);
        const bool moving = length(p.velocity) + length(p.spin) > 1e-4f;
        u8(moving);
        if (moving) { vec(p.velocity); vec(p.spin); }
        u16(p.state);
    }
    void shots(const std::vector<ShotNet>& list) {
        u8(uint8_t(list.size()));
        for (const ShotNet& s : list) {
            u8(s.shooter); u8(uint8_t(s.gun | (s.quiet ? 0x80 : 0))); u8(s.seed);
            vec(s.from);
            for (float v : {s.direction.x, s.direction.y, s.direction.z}) u16(uint16_t(int16_t(clampf(v, -1, 1) * 32767.0f)));
        }
    }
    void blasts(const std::vector<BlastNet>& list) {
        u8(uint8_t(list.size()));
        for (const BlastNet& b : list) { u8(uint8_t(b.kind)); u8(b.by); u8(b.struck); vec(b.position); }
    }
    void car(const VehicleNet& v) {
        u16(uint16_t(int16_t(clampf(v.wheel, -8, 8) * 4000.0f)));
        unit(v.throttle); unit(v.brake); unit(v.slip);
        u16(uint16_t(clampf(v.rpm, 0, 9000)));
        u8(uint8_t(v.gear + 1));
        for (float s : v.spring) unit(s * 2.0f);
    }
    void heli(const HeliNet& v) {
        for (float x : {v.right, v.forward, v.turn}) u8(uint8_t(int8_t(clampf(x, -1, 1) * 127)));
        unit(v.lift); unit(v.rotor * 0.8f);
        u8(uint8_t((v.rotorGone ? 1 : 0) | (v.tailGone ? 2 : 0)));
    }
    void tank(const TankNet& v) {
        for (float x : v.speed) u8(uint8_t(int8_t(clampf(x * 9, -127, 127))));
        for (float x : v.lever) u8(uint8_t(int8_t(clampf(x, -1, 1) * 127)));
        unit(v.rpm);
        for (float x : {v.yaw, v.pitch}) u16(uint16_t(int16_t(clampf(x, -3.1416f, 3.1416f) * 10000.0f)));
        u8(v.loaded);
    }
    void sounds(const std::vector<WorldSound>& list) {
        u8(uint8_t(list.size()));
        for (const WorldSound& s : list) { u8(uint8_t(s.kind)); vec(s.position); unit(s.strength); }
    }
private:
    void raw(uint64_t v, int bytes) { for (int i = 0; i < bytes; ++i) out.push_back(uint8_t(v >> (8 * i))); }
};

class Reader {
public:
    Reader(const Bytes& b, MessageType type) : data_(b) { ok_ = u8() == uint8_t(type) && ok_; }
    bool done() const { return ok_ && at_ == data_.size(); }
    bool ok() const { return ok_; }
    void fail() { ok_ = false; }
    uint8_t u8() { return uint8_t(raw(1)); }
    uint16_t u16() { return uint16_t(raw(2)); }
    uint32_t u32() { return uint32_t(raw(4)); }
    uint64_t u64() { return raw(8); }
    float f32() {
        const uint32_t b = u32();
        float v;
        std::memcpy(&v, &b, 4);
        if (!std::isfinite(v) || std::fabs(v) > 1e5f) { ok_ = false; return 0; }
        return v;
    }
    float unit() { return float(u8()) / 255.0f; }
    Vec3 vec() { Vec3 v; v.x = f32(); v.y = f32(); v.z = f32(); return v; }
    Quat quat() {
        float v[4];
        for (float& x : v) x = float(int16_t(u16())) / 32767.0f;
        return normalize(Quat{v[0], v[1], v[2], v[3]});
    }
    Pose pose() { Pose p; p.position = vec(); p.rotation = quat(); return p; }
    PlayerNet player() {
        PlayerNet p;
        const uint8_t flags = u8();
        p.onGround = flags & 1;
        p.team = flags & 8 ? 1 : 0;
        p.bot = flags & 16;
        p.seat = u8();
        p.health = u8();
        if (p.seat > kSeats) ok_ = false;
        p.feet = vec(); p.velocity = vec(); p.head = pose();
        for (int i = 0; i < 2; ++i) {
            p.hands[i].tracked = flags & (2 << i);
            if (p.hands[i].tracked) { p.hands[i].pose = pose(); p.hands[i].grip = unit(); p.hands[i].trigger = unit(); }
        }
        return p;
    }
    PropNet prop() {
        PropNet p;
        p.id = u8();
        const uint8_t claim = u8();
        if (claim > 2) ok_ = false;
        p.claim = Claim(claim);
        p.owner = u8();
        p.pose = pose();
        if (u8()) { p.velocity = vec(); p.spin = vec(); }
        p.state = u16();
        return p;
    }
    void shots(std::vector<ShotNet>* list) {
        list->clear();
        const size_t n = u8();
        if (n > kMaxShots) ok_ = false;
        for (size_t i = 0; i < n && ok_; ++i) {
            ShotNet s;
            s.shooter = u8(); s.gun = u8(); s.seed = u8();
            s.quiet = (s.gun & 0x80) != 0;
            s.gun &= 0x7f;
            if (s.gun >= uint8_t(GunKind::Count)) ok_ = false;
            s.from = vec();
            for (float* v : {&s.direction.x, &s.direction.y, &s.direction.z}) *v = float(int16_t(u16())) / 32767.0f;
            s.direction = normalize(s.direction);
            list->push_back(s);
        }
    }
    void blasts(std::vector<BlastNet>* list) {
        list->clear();
        const size_t n = u8();
        if (n > kMaxBlasts) ok_ = false;
        for (size_t i = 0; i < n && ok_; ++i) {
            BlastNet b;
            const uint8_t kind = u8();
            if (kind >= uint8_t(BlastKind::Count)) ok_ = false;
            b.kind = BlastKind(kind);
            b.by = u8(); b.struck = u8();
            b.position = vec();
            list->push_back(b);
        }
    }
    VehicleNet car() {
        VehicleNet v;
        v.wheel = float(int16_t(u16())) / 4000.0f;
        v.throttle = unit(); v.brake = unit(); v.slip = unit();
        v.rpm = float(u16());
        v.gear = int(u8()) - 1;
        if (v.gear > 8) ok_ = false;
        for (float& s : v.spring) s = unit() * 0.5f;
        return v;
    }
    HeliNet heli() {
        HeliNet v;
        for (float* x : {&v.right, &v.forward, &v.turn}) *x = clampf(float(int8_t(u8())) / 127.0f, -1, 1);
        v.lift = unit();
        v.rotor = unit() * 1.25f;
        const uint8_t flags = u8();
        v.rotorGone = flags & 1;
        v.tailGone = flags & 2;
        return v;
    }
    TankNet tank() {
        TankNet v;
        for (float& x : v.speed) x = float(int8_t(u8())) / 9.0f;
        for (float& x : v.lever) x = clampf(float(int8_t(u8())) / 127.0f, -1, 1);
        v.rpm = unit();
        for (float* x : {&v.yaw, &v.pitch}) *x = clampf(float(int16_t(u16())) / 10000.0f, -3.1416f, 3.1416f);
        v.loaded = u8() & 1;
        return v;
    }
    void sounds(std::vector<WorldSound>* list) {
        list->clear();
        const int n = u8();
        for (int i = 0; i < n && ok_; ++i) {
            const uint8_t kind = u8();
            if (kind >= kWorldSoundKinds) ok_ = false;
            WorldSound s;
            s.kind = WorldSoundKind(kind);
            s.position = vec();
            s.strength = unit();
            list->push_back(s);
        }
    }
    Bytes rest() {
        if (!ok_) return {};
        Bytes b(data_.begin() + long(at_), data_.end());
        at_ = data_.size();
        return b;
    }
private:
    uint64_t raw(size_t bytes) {
        if (!ok_ || data_.size() - at_ < bytes) { ok_ = false; return 0; }
        uint64_t v = 0;
        for (size_t i = 0; i < bytes; ++i) v |= uint64_t(data_[at_ + i]) << (8 * i);
        at_ += bytes;
        return v;
    }
    const Bytes& data_;
    size_t at_ = 0;
    bool ok_ = true;
};

}  // namespace

Bytes encode(const Hello& m) { Writer w(MessageType::Hello); w.u16(m.version); w.u64(m.token); w.u32(m.room); return w.out; }
Bytes encode(const Welcome& m) { Writer w(MessageType::Welcome); w.u8(m.yourId); w.u8(m.propCount); return w.out; }
Bytes encode(const Reject& m) { Writer w(MessageType::Reject); w.u8(uint8_t(m.reason)); return w.out; }
Bytes encode(const ClientState& m) {
    Writer w(MessageType::ClientState);
    w.u32(m.sequence);
    w.u32(m.timeMs);
    w.player(m.me);
    w.u8(uint8_t(m.props.size()));
    for (const PropNet& p : m.props) w.prop(p);
    w.sounds(m.sounds);
    w.car(m.jeep);
    w.heli(m.heli);
    w.tank(m.tank);
    w.unit(m.repair);
    w.u8(m.repairing);
    w.u16(m.ask); w.u8(m.spawnAt);
    w.shots(m.shots);
    w.u8(uint8_t(m.hits.size()));
    for (const HitNet& h : m.hits) { w.u8(h.target); w.u8(h.gun); w.u8(h.part); }
    w.blasts(m.blasts);
    return w.out;
}
Bytes encode(const Snapshot& m) {
    Writer w(MessageType::Snapshot);
    w.u32(m.timeMs);
    w.u32(m.ack);
    w.u8(uint8_t(m.players.size()));
    for (const auto& p : m.players) { w.u8(p.id); w.player(p.state); }
    w.u8(uint8_t(m.props.size()));
    for (const PropNet& p : m.props) w.prop(p);
    w.sounds(m.sounds);
    w.u8(m.yourSeat);
    w.u8(m.yourHealth); w.u8(m.yourScore); w.u8(m.hurtBy); for (uint8_t v : m.wear) w.u8(v);
    w.shots(m.shots);
    w.blasts(m.blasts);
    w.car(m.jeep);
    w.heli(m.heli);
    w.tank(m.tank);
    w.u8(m.yourTeam); w.u8(m.yourLife); w.u8(m.gifts[0]); w.u8(m.gifts[1]); w.u8(uint8_t(m.bots)); w.u8(m.hour);
    w.u8(uint8_t(m.match.phase));
    if (m.match.phase != MatchPhase::Off) {
        w.u16(m.match.secondsLeft); w.u16(m.match.score[0]); w.u16(m.match.score[1]); w.u8(m.match.winner);
        for (const PointNet& p : m.match.points) { w.u8(uint8_t(p.owner | (p.contested ? 4 : 0))); w.u8(uint8_t(p.progress)); }
    }
    return w.out;
}

Bytes encode(const VoicePacket& m) {
    Writer w(MessageType::Voice);
    w.u8(m.player);
    w.out.insert(w.out.end(), m.speech.begin(), m.speech.end());
    return w.out;
}

// One bit per node says whether it has moved; three bytes follow for each that has.
constexpr float kFurthestNode = 1.15f;
Bytes encode(const CarShape& m) {
    Writer w(MessageType::CarShape);
    w.u8(m.prop);
    const size_t n = std::min(m.moved.size(), kMaxCageNodes);
    w.u16(uint16_t(n));
    const auto small = [](float v) { return int8_t(std::lround(clampf(v / kFurthestNode, -1, 1) * 127.0f)); };
    const auto still = [&](Vec3 v) { return !small(v.x) && !small(v.y) && !small(v.z); };
    for (size_t i = 0; i < n; i += 8) {
        uint8_t bits = 0;
        for (size_t k = 0; k < 8 && i + k < n; ++k) bits |= uint8_t(!still(m.moved[i + k]) << k);
        w.u8(bits);
    }
    for (size_t i = 0; i < n; ++i)
        if (const Vec3 v = m.moved[i]; !still(v)) for (float x : {v.x, v.y, v.z}) w.u8(uint8_t(small(x)));
    return w.out;
}

bool decode(const Bytes& b, CarShape* m) {
    Reader r(b, MessageType::CarShape);
    m->prop = r.u8();
    const size_t n = r.u16();
    m->moved.clear();
    if (!r.ok() || n > kMaxCageNodes) return false;
    std::vector<uint8_t> bits((n + 7) / 8);
    for (uint8_t& x : bits) x = r.u8();
    m->moved.resize(n);
    for (size_t i = 0; i < n && r.ok(); ++i)
        if (bits[i / 8] >> (i % 8) & 1)
            for (float* x : {&m->moved[i].x, &m->moved[i].y, &m->moved[i].z}) *x = float(int8_t(r.u8())) / 127.0f * kFurthestNode;
    return r.done();
}

bool decode(const Bytes& b, Hello* m) { Reader r(b, MessageType::Hello); m->version = r.u16(); m->token = r.u64(); m->room = r.u32(); return r.done() && m->room < 1000000; }
bool decode(const Bytes& b, Welcome* m) { Reader r(b, MessageType::Welcome); m->yourId = r.u8(); m->propCount = r.u8(); return r.done() && m->yourId < kMaxPlayers; }
bool decode(const Bytes& b, Reject* m) { Reader r(b, MessageType::Reject); m->reason = RejectReason(r.u8()); return r.done(); }
bool decode(const Bytes& b, ClientState* m) {
    Reader r(b, MessageType::ClientState);
    m->sequence = r.u32();
    m->timeMs = r.u32();
    m->me = r.player();
    const int n = r.u8();
    m->props.clear();
    for (int i = 0; i < n && r.ok(); ++i) m->props.push_back(r.prop());
    r.sounds(&m->sounds);
    m->jeep = r.car();
    m->heli = r.heli();
    m->tank = r.tank();
    m->repair = r.unit();
    m->repairing = r.u8();
    m->ask = r.u16();
    m->spawnAt = r.u8();
    if (m->ask > 511 || m->spawnAt > 3) r.fail();
    r.shots(&m->shots);
    m->hits.clear();
    const size_t hits = r.u8();
    if (hits > kMaxHits) r.fail();
    for (size_t i = 0; i < hits && r.ok(); ++i) {
        HitNet h;
        h.target = r.u8(); h.gun = r.u8(); h.part = r.u8();
        if (h.gun >= uint8_t(GunKind::Count) || h.part > 2) r.fail();
        m->hits.push_back(h);
    }
    r.blasts(&m->blasts);
    return r.done();
}
bool decode(const Bytes& b, Snapshot* m) {
    Reader r(b, MessageType::Snapshot);
    m->timeMs = r.u32();
    m->ack = r.u32();
    m->players.clear();
    m->props.clear();
    const int players = r.u8();
    for (int i = 0; i < players && r.ok(); ++i) {
        const uint8_t id = r.u8();
        if (id >= kMaxPlayers) r.fail();
        m->players.push_back({id, r.player()});
    }
    const int props = r.u8();
    for (int i = 0; i < props && r.ok(); ++i) m->props.push_back(r.prop());
    r.sounds(&m->sounds);
    m->yourSeat = r.u8();
    m->yourHealth = r.u8(); m->yourScore = r.u8(); m->hurtBy = r.u8(); for (uint8_t& v : m->wear) v = r.u8();
    r.shots(&m->shots);
    r.blasts(&m->blasts);
    m->jeep = r.car();
    m->heli = r.heli();
    m->tank = r.tank();
    m->yourTeam = r.u8(); m->yourLife = r.u8(); m->gifts[0] = r.u8(); m->gifts[1] = r.u8();
    const uint8_t bots = r.u8();
    m->hour = r.u8();
    const uint8_t phase = r.u8();
    if (m->yourTeam > 1 || bots > 2 || phase > 2 || m->hour > 3) r.fail();
    m->bots = BotState(bots);
    m->match = {};
    m->match.phase = MatchPhase(phase);
    if (phase) {
        m->match.secondsLeft = r.u16(); m->match.score[0] = r.u16(); m->match.score[1] = r.u16(); m->match.winner = r.u8();
        if (m->match.winner > 2) r.fail();
        for (PointNet& p : m->match.points) {
            const uint8_t v = r.u8();
            if ((v & 3) > 2 || v > 7) r.fail();
            p.owner = v & 3; p.contested = v & 4;
            p.progress = int8_t(r.u8());
        }
    }
    return r.done();
}

bool decode(const Bytes& b, VoicePacket* m) {
    Reader r(b, MessageType::Voice);
    m->player = r.u8();
    m->speech = r.rest();
    return r.done() && !m->speech.empty() && m->speech.size() <= kMaxSpeech;
}

Pose blend(const Pose& a, const Pose& b, float t) {
    const Quat p = a.rotation;
    Quat q = b.rotation;
    if (p.x * q.x + p.y * q.y + p.z * q.z + p.w * q.w < 0) q = {-q.x, -q.y, -q.z, -q.w};
    return {mix(a.position, b.position, t),
            normalize(Quat{mixf(p.x, q.x, t), mixf(p.y, q.y, t), mixf(p.z, q.z, t), mixf(p.w, q.w, t)})};
}

VehicleNet blend(const VehicleNet& a, const VehicleNet& b, float t) {
    VehicleNet r = t < 0.5f ? a : b;
    r.wheel = mixf(a.wheel, b.wheel, t);
    r.throttle = mixf(a.throttle, b.throttle, t);
    r.slip = mixf(a.slip, b.slip, t);
    if (a.rpm > 0 && b.rpm > 0) r.rpm = mixf(a.rpm, b.rpm, t);
    for (int i = 0; i < 4; ++i) r.spring[i] = mixf(a.spring[i], b.spring[i], t);
    return r;
}

HeliNet blend(const HeliNet& a, const HeliNet& b, float t) {
    HeliNet r = t < 0.5f ? a : b;
    r.right = mixf(a.right, b.right, t);
    r.forward = mixf(a.forward, b.forward, t);
    r.turn = mixf(a.turn, b.turn, t);
    r.lift = mixf(a.lift, b.lift, t);
    r.rotor = mixf(a.rotor, b.rotor, t);
    return r;
}

TankNet blend(const TankNet& a, const TankNet& b, float t) {
    TankNet r = t < 0.5f ? a : b;
    for (int i = 0; i < 2; ++i) { r.speed[i] = mixf(a.speed[i], b.speed[i], t); r.lever[i] = mixf(a.lever[i], b.lever[i], t); }
    r.rpm = mixf(a.rpm, b.rpm, t);
    r.yaw = a.yaw + angleDelta(a.yaw, b.yaw) * t;
    r.pitch = mixf(a.pitch, b.pitch, t);
    return r;
}

PlayerNet blend(const PlayerNet& a, const PlayerNet& b, float t) {
    if (a.seat != b.seat) return b;  // got in or out: these are not the same space
    PlayerNet r = t < 0.5f ? a : b;
    r.feet = mix(a.feet, b.feet, t);
    r.velocity = mix(a.velocity, b.velocity, t);
    r.head = blend(a.head, b.head, t);
    for (int i = 0; i < 2; ++i) {
        if (!a.hands[i].tracked || !b.hands[i].tracked) continue;
        r.hands[i].pose = blend(a.hands[i].pose, b.hands[i].pose, t);
        r.hands[i].grip = mixf(a.hands[i].grip, b.hands[i].grip, t);
        r.hands[i].trigger = mixf(a.hands[i].trigger, b.hands[i].trigger, t);
    }
    return r;
}

}  // namespace vern
