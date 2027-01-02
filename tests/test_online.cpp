// Two headsets and the real server logic, joined by a pretend network with
// delay and jitter, played with scripted hands.
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <deque>
#include <map>
#include <string>
#include <utility>

#include "../app/src/main/cpp/game/game.h"
#include "../app/src/main/cpp/net/server_world.h"
#include "../app/src/main/cpp/net/websocket.h"

using namespace vern;

static int failures = 0;
#define EXPECT(cond) \
    do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)
static constexpr float kDt = 1.0f / 90.0f;
static const SceneMesh& scene() { static const SceneMesh s = buildRavenCity(false); return s; }

// One direction of a TCP connection: late, uneven, but always in order.
struct Pipe {
    std::deque<std::pair<double, Bytes>> queue;
    double last = 0;
    void put(Bytes b, double now, double delay) { last = std::max(last, now + delay); queue.push_back({last, std::move(b)}); }
    bool take(Bytes* b, double now) {
        if (queue.empty() || queue.front().first > now) return false;
        *b = std::move(queue.front().second);
        queue.pop_front();
        return true;
    }
};

struct World;
struct FakeLink final : Link {
    World* world = nullptr;
    Pipe up, down;
    LinkStatus state = LinkStatus::Connecting;
    int heard[kWorldSoundKinds] = {};  // what the server has passed on
    LinkStatus status() const override { return state; }
    bool receive(Bytes* m) override;
    void send(Bytes m) override;
};

struct Person {
    FakeLink link;
    Game game;
    PlayerInput in;
    int id = -1;
    uint64_t token = 0;
    bool fresh = true;
    Vec3 head() const { return game.player().head().position; }
};

struct World {
    ServerWorld server;
    Person people[2];
    double now = 1, serverStep = 1, snapshotAt = 1;
    float delay = 0.04f, jitter = 0.03f;
    uint32_t dice = 7;
    bool lateShapes = false;  // news of a wreck that has just been replaced is turned away
    int refused = 0;

    World() {
        for (int i = 0; i < 2; ++i) {
            Person& p = people[i];
            p.link.world = this;
            p.token = 100 + uint64_t(i);
            p.in.head.position = {0, 1.65f, 0};
            for (int h = 0; h < 2; ++h) p.in.hands[h] = {true, {{h ? 0.2f : -0.2f, 1.1f, -0.3f}, {}}, 0, 0};
            p.game.start(scene(), &p.link, unsigned(i));
            connect(i);
        }
        run(1);
    }
    double lag() { dice = dice * 1664525u + 1013904223u; return delay + jitter * double(dice >> 16) / 65536.0; }
    void connect(int i) {
        Person& p = people[i];
        p.id = server.join(p.token, now);
        p.link.state = LinkStatus::Online;
        p.link.up = {}; p.link.down = {};
        p.fresh = true;
        p.link.down.put(encode(Welcome{uint8_t(p.id), uint8_t(server.propCount())}), now, lag());
    }
    void disconnect(int i) {
        server.leave(people[i].id, now);
        people[i].link.state = LinkStatus::Connecting;
        people[i].id = -1;
    }
    void tick() {
        now += kDt;
        for (Person& p : people) {
            Bytes m;
            ClientState s;
            while (p.id >= 0 && p.link.up.take(&m, now)) {
                CarShape bent;
                if (decode(m, &bent)) { const bool taken = server.receiveShape(p.id, bent, now); EXPECT(taken || lateShapes); refused += !taken; continue; }
                EXPECT(decode(m, &s));
                server.receive(p.id, s, now);
            }
        }
        while (serverStep + 1.0 / 60 <= now) { serverStep += 1.0 / 60; server.step(1.0f / 60, now); }
        if (now >= snapshotAt) {
            snapshotAt += 1.0 / 30;
            for (Person& p : people) if (p.id >= 0) for (const CarShape& c : server.shapesFor(p.id)) p.link.down.put(encode(c), now, lag());
            for (Person& p : people) if (p.id >= 0) p.link.down.put(encode(server.snapshotFor(p.id, now, std::exchange(p.fresh, false))), now, lag());
        }
        for (Person& p : people) p.game.update(p.in, kDt);
    }
    void run(float seconds) { for (int i = 0, n = int(seconds / kDt + 0.5f); i < n; ++i) tick(); }
    // Smoothly moves one person's hand to a place in the world.
    void reach(int who, int hand, Vec3 world, float seconds) {
        Person& p = people[who];
        const Vec3 from = p.in.hands[hand].pose.position, to = (inverse(p.game.player().rig()) * Pose{world, {}}).position;
        const int n = std::max(1, int(seconds / kDt));
        for (int i = 1; i <= n; ++i) { p.in.hands[hand].pose.position = mix(from, to, float(i) / n); tick(); }
    }
    Vec3 prop(int who, size_t i) const { return people[who].game.propPose(i).position; }
    float disagreement(size_t i) const { return length(prop(0, i) - prop(1, i)); }
    void walkTo(int who, float x, float z) {
        Person& p = people[who];
        for (int i = 0; i < 900; ++i) {
            const Vec3 d = flat(Vec3{x, 0, z} - p.head());
            if (length(d) < 0.08f) break;
            p.in.head.rotation = yawRotation(std::atan2(-d.x, -d.z) - yawOf(p.game.player().rig().rotation));
            p.in.moveY = std::min(1.0f, 0.3f + length(d));
            tick();
        }
        p.in.moveY = 0;
        run(0.2f);
    }
    void face(int who, float yaw) { people[who].in.head.rotation = yawRotation(yaw); run(0.2f); }
    Pose jeep(int who) const { return people[who].game.propPose(kJeep); }
    void getIn(int who, Seat seat) {
        reach(who, 1, (jeep(who) * Pose{seatHandle(seat), {}}).position, 0.3f);
        people[who].in.hands[1].grip = 1; run(0.1f);
        people[who].in.hands[1].grip = 0; run(0.1f);
    }
    void getHeli(int who, Seat seat) {
        reach(who, 1, (people[who].game.propPose(kHeli) * Pose{seatHandle(seat), {}}).position, 0.3f);
        people[who].in.hands[1].grip = 1; run(0.1f);
        people[who].in.hands[1].grip = 0; run(0.1f);
    }
    int seat(int who) const { return people[who].game.player().seat(); }
    void stand(int who, Vec3 tracking) { people[who].in.head.position = tracking; run(0.4f); }
};

bool FakeLink::receive(Bytes* m) {
    if (state != LinkStatus::Online || !down.take(m, world->now)) return false;
    Snapshot s;
    if (decode(*m, &s)) for (const WorldSound& x : s.sounds) ++heard[int(x.kind)];
    return true;
}
void FakeLink::send(Bytes m) { if (state == LinkStatus::Online) up.put(std::move(m), world->now, world->lag()); }

constexpr size_t kCan = 2, kBall = 5, kCrateTop = 8;

static void seeEachOther() {
    World w;
    for (int i = 0; i < 2; ++i) {
        EXPECT(w.people[i].game.online().joined());
        EXPECT(w.people[i].game.online().others().size() == 1);
    }
    EXPECT(w.people[0].id != w.people[1].id);
    w.people[1].in.moveY = 1;
    w.run(1.5f);
    const auto& seen = w.people[0].game.online().others()[0]->state;
    const float behind = length(seen.head.position - w.people[1].head());
    std::printf("  walking player is shown %.2f m behind\n", behind);
    EXPECT(behind < 0.75f);
    w.people[1].in.moveY = 0;
    w.people[1].in.hands[1].pose.position = {0.5f, 1.9f, -0.3f};  // wave
    w.people[1].in.hands[1].grip = 1;
    w.run(1);
    const auto& still = w.people[0].game.online().others()[0]->state;
    EXPECT(length(still.head.position - w.people[1].head()) < 0.02f);
    EXPECT(length(still.hands[1].pose.position - w.people[1].game.player().hand(1).pose.position) < 0.02f);
    EXPECT(still.hands[1].grip > 0.95f);
}

static void smoothMotion() {
    World w;
    w.jitter = 0.05f;
    w.people[1].in.moveY = 1;
    w.run(0.8f);
    float worst = 0;
    Vec3 last = w.people[0].game.online().others()[0]->state.head.position;
    for (int i = 0; i < 60; ++i) {
        w.tick();
        const Vec3 at = w.people[0].game.online().others()[0]->state.head.position;
        worst = std::max(worst, length(at - last));
        last = at;
    }
    std::printf("  biggest single-frame jump of a walking player: %.3f m (even pace is 0.027)\n", worst);
    EXPECT(worst < 0.10f);
}

static void throwToFriend() {
    World w;
    w.stand(0, {-1.15f, 1.6f, -1.55f});
    w.reach(0, 1, {-1.14f, 1.2f, -2.0f}, 0.3f);
    w.reach(0, 1, {-1.14f, 0.85f, -2.15f}, 0.3f);
    w.people[0].in.hands[1].grip = 1;
    w.run(0.2f);
    const BodyId ball = w.people[0].game.propBody(kBall);
    EXPECT(w.people[0].game.player().hand(1).held == ball);
    w.reach(0, 1, {-0.9f, 1.35f, -1.9f}, 0.5f);
    w.run(0.5f);
    std::printf("  held ball: the two headsets differ by %.3f m\n", w.disagreement(kBall));
    EXPECT(w.disagreement(kBall) < 0.03f);
    // Underarm throw down the street.
    Person& p = w.people[0];
    for (int i = 0; i < 10; ++i) { p.in.hands[1].pose.position = p.in.hands[1].pose.position + Vec3{0.005f, 0.02f, -0.05f}; w.tick(); }
    p.in.hands[1].grip = 0;
    w.run(0.15f);
    EXPECT(w.people[0].game.physics().velocity(ball).z < -3.0f);
    float worst = 0;
    for (int i = 0; i < 60; ++i) { w.tick(); worst = std::max(worst, w.disagreement(kBall)); }
    std::printf("  in flight: at most %.2f m apart (it is moving at about 5 m/s)\n", worst);
    EXPECT(worst < 1.6f);
    w.run(12);
    std::printf("  at rest: %.3f m apart, %.1f m away\n", w.disagreement(kBall), -w.prop(0, kBall).z);
    EXPECT(w.disagreement(kBall) < 0.01f && w.prop(0, kBall).z < -4.0f);
    EXPECT(!w.people[0].game.online().isOurs(kBall));  // handed back to the server
}

static void catchBall() {
    World w;
    w.stand(0, {-1.15f, 1.6f, -1.55f});
    w.reach(0, 1, {-1.14f, 0.85f, -2.15f}, 0.5f);
    w.people[0].in.hands[1].grip = 1;
    w.run(0.3f);
    w.reach(0, 1, {-0.7f, 1.4f, -1.7f}, 0.4f);
    w.run(0.3f);
    // Dropped by one, caught by the other on the way down.
    const Vec3 start = w.prop(1, kBall);
    Person& b = w.people[1];
    b.in.head.position = {-1.9f, 1.6f, -1.2f};
    w.run(0.3f);
    w.reach(1, 0, start + Vec3{0, -0.45f, 0}, 0.3f);
    w.people[0].in.hands[1].grip = 0;
    bool caught = false;
    for (int i = 0; i < 80 && !caught; ++i) {
        w.tick();
        if (length(w.prop(1, kBall) - b.game.player().hand(0).pose.position) < 0.12f) { b.in.hands[0].grip = 1; caught = true; }
    }
    EXPECT(caught);
    w.run(0.6f);
    EXPECT(b.game.player().hand(0).held == b.game.propBody(kBall));
    EXPECT(length(w.prop(0, kBall) - b.game.player().hand(0).pose.position) < 0.12f);  // the thrower sees it in their hand
}

static void fightOverCan() {
    World w;
    w.stand(0, {-1.9f, 1.6f, -1.6f});
    w.stand(1, {-2.5f, 1.6f, -1.55f});
    w.reach(0, 1, {-1.60f, 0.86f, -2.28f}, 0.4f);
    w.reach(1, 1, {-1.60f, 0.86f, -2.28f}, 0.4f);
    w.people[0].in.hands[1].grip = w.people[1].in.hands[1].grip = 1;  // the very same moment
    w.run(0.6f);
    const auto holds = [&](int i) { return w.people[i].game.player().hand(1).held == w.people[i].game.propBody(kCan); };
    std::printf("  both grabbed at once: first holds it %d, second %d\n", holds(0), holds(1));
    EXPECT(holds(0) != holds(1));
    const int winner = holds(0) ? 0 : 1;
    // Passing it over: the other keeps the grip closed, the winner lets go.
    w.people[winner].in.hands[1].grip = 0;
    w.run(0.6f);
    EXPECT(!holds(winner) && holds(1 - winner));
    EXPECT(w.disagreement(kCan) < 0.05f);
}

static void knockOver() {
    World w;
    const Vec3 before = w.prop(1, kCrateTop);
    w.stand(0, {-2.72f, 1.6f, -2.9f});
    w.people[0].in.moveY = 1;
    w.run(2.5f);
    w.people[0].in.moveY = 0;
    w.run(8);
    std::printf("  crate walked into: moved %.2f m, headsets differ by %.3f m\n", length(w.prop(1, kCrateTop) - before), w.disagreement(kCrateTop));
    for (size_t i = 0; i < 10; ++i) EXPECT(w.disagreement(i) < 0.02f);
    float moved = 0;
    for (size_t i = 6; i < 9; ++i) moved = std::max(moved, length(w.prop(1, i) - ravenCityProps()[i].home.position));
    EXPECT(moved > 0.15f);
}

static void dropout() {
    World w;
    w.stand(0, {-1.15f, 1.6f, -1.55f});
    w.reach(0, 1, {-1.14f, 0.85f, -2.15f}, 0.5f);
    w.people[0].in.hands[1].grip = 1;
    w.run(0.3f);
    w.reach(0, 1, {-0.3f, 1.5f, -1.6f}, 0.4f);
    w.run(0.4f);
    const int id = w.people[0].id;
    w.disconnect(0);
    w.run(4);
    EXPECT(w.people[1].game.online().others().empty());
    EXPECT(w.prop(1, kBall).y < 0.1f);  // the server let it fall
    EXPECT(!w.people[0].game.online().joined());
    EXPECT(w.people[0].game.player().hand(1).held != kNoBody);  // alone, play goes on
    w.connect(0);
    w.run(1);
    EXPECT(w.people[0].id == id && w.people[0].game.online().joined());
    EXPECT(w.people[1].game.online().others().size() == 1);
    EXPECT(w.disagreement(kBall) < 0.05f);
}

static void soundsTravel() {
    World w;
    w.stand(0, {-1.15f, 1.6f, -1.55f});
    w.reach(0, 1, {-1.14f, 0.85f, -2.15f}, 0.5f);
    w.people[0].in.hands[1].grip = 1;
    const int(&heard)[kWorldSoundKinds] = w.people[1].link.heard;
    w.run(0.3f);
    w.reach(0, 1, {-0.9f, 1.35f, -1.9f}, 0.4f);
    for (int i = 0; i < 10; ++i) { w.people[0].in.hands[1].pose.position = w.people[0].in.hands[1].pose.position + Vec3{0.005f, 0.02f, -0.05f}; w.tick(); }
    w.people[0].in.hands[1].grip = 0;
    w.run(3);
    std::printf("  the other player hears: grab %d, throw %d, bounces %d\n", heard[int(WorldSoundKind::Grab)], heard[int(WorldSoundKind::Throw)], heard[int(WorldSoundKind::HitBall)]);
    EXPECT(heard[int(WorldSoundKind::Grab)] == 1 && heard[int(WorldSoundKind::Throw)] == 1);
    EXPECT(heard[int(WorldSoundKind::HitBall)] >= 1 && heard[int(WorldSoundKind::HitBall)] < 15);
    w.run(8);
    size_t quiet = 0;
    for (int i = 0; i < 90; ++i) { w.tick(); quiet = std::max(quiet, encode(w.server.snapshotFor(w.people[1].id, w.now, false)).size()); }
    std::printf("  a quiet moment costs %zu bytes per snapshot\n", quiet);
    EXPECT(quiet < 155);
}

static void badNetwork() {
    World w;
    w.delay = 0.12f;
    w.jitter = 0.12f;
    w.stand(0, {-1.15f, 1.6f, -1.55f});
    w.reach(0, 1, {-1.14f, 0.85f, -2.15f}, 0.5f);
    w.people[0].in.hands[1].grip = 1;
    w.run(0.3f);
    EXPECT(w.people[0].game.player().hand(1).held != kNoBody);
    w.reach(0, 1, {-0.7f, 1.4f, -1.7f}, 0.4f);
    w.run(1.5f);
    EXPECT(w.people[0].game.player().hand(1).held != kNoBody);
    EXPECT(w.disagreement(kBall) < 0.04f);
}

static void cheating() {
    ServerWorld s;
    const int a = s.join(1, 1), b = s.join(2, 1);
    ClientState m;
    m.sequence = 1;
    m.me.head.position = {0, 1.6f, 0};
    s.receive(a, m, 1);
    m.me.feet = {50, 0, 0}; m.me.head.position = {50, 1.6f, 0};
    s.receive(a, m, 1.05);
    EXPECT(s.snapshotFor(b, 1.1).players.at(0).state.feet.x < 1);  // teleporting is ignored
    PropNet far; far.id = 0; far.claim = Claim::Hold; far.pose.position = {30, 1, 0};
    m.me.feet = {}; m.me.head.position = {0, 1.6f, 0}; m.props = {far};
    s.receive(a, m, 1.2);
    EXPECT(s.snapshotFor(b, 1.2).props[0].owner == kNobody);  // no grabbing from across the map
    far.id = 200; m.props = {far};
    s.receive(a, m, 1.3);
    // Garbage never decodes, and never crashes.
    uint32_t r = 1;
    const Bytes good = encode(m);
    for (int i = 0; i < 20000; ++i) {
        Bytes junk = good;
        for (int k = 0; k < 4; ++k) { r = r * 1664525u + 1013904223u; junk[(r >> 8) % junk.size()] = uint8_t(r >> 24); }
        if (i % 3 == 0) junk.resize((r >> 4) % junk.size());
        ClientState out; Snapshot snap; Hello h;
        if (decode(junk, &out)) s.receive(a, out, 2 + i * 0.01);
        decode(junk, &snap); decode(junk, &h);
    }
    s.step(1.0f / 60, 300);
    for (const PropNet& p : s.snapshotFor(b, 300).props) EXPECT(std::isfinite(p.pose.position.x));
    for (int i = 0; i < kMaxPlayers - 2; ++i) EXPECT(s.join(50 + uint64_t(i), 300) >= 0);
    EXPECT(s.join(999, 300) == -1);  // full
}

static void webSocket() {
    EXPECT(ws::acceptKey("dGhlIHNhbXBsZSBub25jZQ==") == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=");  // example from the standard
    for (size_t size : {size_t(0), size_t(5), size_t(125), size_t(126), size_t(70000)}) {
        Bytes data(size);
        for (size_t i = 0; i < size; ++i) data[i] = uint8_t(i * 7);
        const Bytes f = ws::frame(ws::Op::Binary, data.data(), size, 0x12345678);
        ws::Parser parser(100000);
        ws::Op op;
        Bytes out;
        for (size_t at = 0; at < f.size(); at += 1000) {
            EXPECT(!parser.next(&op, &out));
            parser.feed(f.data() + at, std::min<size_t>(1000, f.size() - at));
        }
        EXPECT(parser.next(&op, &out) && op == ws::Op::Binary && out == data);
    }
}

static void rideTogether() {
    World w;
    w.walkTo(0, -0.4f, -5.0f); w.walkTo(0, -1.35f, -7.0f); w.walkTo(0, -1.35f, -9.7f);
    w.walkTo(1, 0.0f, -1.5f); w.walkTo(1, 0.0f, -5.0f); w.walkTo(1, 1.5f, -7.0f); w.walkTo(1, 1.5f, -9.7f);
    w.getIn(0, Seat::Driver);
    w.getIn(1, Seat::Passenger);
    w.run(0.5f);
    EXPECT(w.seat(0) == int(Seat::Driver) && w.seat(1) == int(Seat::Passenger));
    EXPECT(w.people[0].game.online().isOurs(kJeep) && !w.people[1].game.online().isOurs(kJeep));
    // Drive off. The passenger is carried along smoothly.
    w.people[0].in.hands[1].trigger = 0.6f;
    w.run(0.5f);
    float worst = 0, fastest = 0;
    Vec3 last = w.people[1].head(); float lastStep = 0;
    for (int i = 0; i < 200; ++i) {
        w.tick();
        const float step = length(w.people[1].head() - last);
        last = w.people[1].head();
        if (i > 0) worst = std::max(worst, std::fabs(step - lastStep));
        lastStep = step;
        fastest = std::max(fastest, step / kDt);
        EXPECT(length(w.people[1].head() - (w.jeep(1) * Pose{seatEyes(Seat::Passenger), {}}).position) < 0.05f);
    }
    std::printf("  passenger reached %.1f m/s; roughest change between frames %.1f cm\n", fastest, worst * 100);
    EXPECT(fastest > 6 && worst < 0.06f);
    // Each sees the other sitting still in the right seat, with the engine running.
    for (int i = 0; i < 2; ++i) {
        const auto& o = *w.people[i].game.online().others()[0];
        const Vec3 eyes = (w.jeep(i) * Pose{seatEyes(Seat(w.seat(1 - i))), {}}).position;
        EXPECT(o.state.seat == w.seat(1 - i) && length(o.headInWorld() - eyes) < 0.06f);
    }
    EXPECT(w.people[1].game.jeepLook().rpm > 800 && w.people[1].game.jeepLook().throttle > 0.3f);
    // Steering shows too.
    w.people[0].in.moveX = 0.4f; w.run(0.5f);
    EXPECT(w.people[1].game.jeepLook().wheel > 0.3f);
    w.people[0].in.moveX = 0;
    // Stop; the driver gets out; the car stays and the other can take the wheel.
    w.people[0].in.hands[1].trigger = 0; w.people[0].in.hands[0].trigger = 1;
    w.run(4);
    w.people[0].in.hands[0].trigger = 0;
    w.people[0].in.jump = true; w.run(0.05f); w.people[0].in.jump = false;
    w.run(3);
    EXPECT(w.seat(0) == 0 && !w.people[0].game.online().isOurs(kJeep));
    EXPECT(length(w.jeep(0).position - w.jeep(1).position) < 0.03f);
    EXPECT(w.people[1].game.jeepLook().rpm == 0);
    EXPECT(w.people[1].game.online().others()[0]->state.seat == 0);
    // A driver whose connection drops: the car rolls to a stop instead of vanishing.
    w.people[1].in.jump = true; w.run(0.05f); w.people[1].in.jump = false; w.run(0.5f);
    EXPECT(w.seat(1) == 0);
    w.getIn(0, Seat::Driver);
    w.run(0.3f);
    EXPECT(w.seat(0) == int(Seat::Driver));
    w.people[0].in.hands[1].trigger = 0.5f; w.run(1.0f);
    w.disconnect(0);
    w.run(6);
    EXPECT(length(w.people[1].game.online().propVelocity(kJeep)) < 0.1f);
    EXPECT(w.people[1].game.jeepLook().rpm == 0);
    w.people[0].in.hands[1].trigger = 0;
    w.connect(0);
    w.run(1);
    EXPECT(w.seat(0) == 0 && w.disagreement(kJeep) < 0.05f);
}

// Two people fly together. Then the pilot's connection drops in the air.
static void flyTogether() {
    World w;
    const auto approach = [&](int who, Seat seat) {
        for (Vec3 p : {Vec3{who * 1.0f, 0, 20}, {who * 1.0f, 0, 38}, {who * 1.0f, 0, 54}, {8, 0, 64}}) w.walkTo(who, p.x, p.z);
        const Vec3 exit = (w.people[who].game.propPose(kHeli) * Pose{seatExit(seat), {}}).position;
        w.walkTo(who, exit.x < 18 ? 14.0f : 22.0f, 64); w.walkTo(who, exit.x < 18 ? 15.0f : 21.0f, exit.z);
        w.walkTo(who, exit.x, exit.z);
        w.reach(who, 1, (w.people[who].game.propPose(kHeli) * Pose{seatHandle(seat), {}}).position, 0.3f);
        w.people[who].in.hands[1].grip = 1; w.run(0.1f);
        w.people[who].in.hands[1].grip = 0; w.run(0.1f);
    };
    approach(0, Seat::Pilot);
    approach(1, Seat::CoPilot);
    w.run(0.5f);
    EXPECT(w.seat(0) == int(Seat::Pilot) && w.seat(1) == int(Seat::CoPilot));
    EXPECT(w.people[0].game.online().isOurs(kHeli) && !w.people[1].game.online().isOurs(kHeli));
    w.people[0].in.stance = true; w.run(0.1f); w.people[0].in.stance = false;  // training mode
    w.run(7);
    EXPECT(w.people[1].game.heliLook().rotor > 0.95f);
    w.people[0].in.moveY = 1; w.run(4); w.people[0].in.moveY = 0;
    w.people[0].in.tilt = -0.8f; w.run(1);
    float worst = 0, fastest = 0, lastStep = 0;
    Vec3 last = w.people[1].head();
    for (int i = 0; i < 250; ++i) {
        w.tick();
        const float step = length(w.people[1].head() - last);
        last = w.people[1].head();
        if (i > 0) worst = std::max(worst, std::fabs(step - lastStep));
        lastStep = step;
        fastest = std::max(fastest, step / kDt);
        EXPECT(length(w.people[1].head() - (w.people[1].game.propPose(kHeli) * Pose{seatEyes(Seat::CoPilot), {}}).position) < 0.05f);
    }
    const auto& o = *w.people[1].game.online().others()[0];
    std::printf("  co-pilot reached %.1f m/s, %.0f m up; roughest change between frames %.1f cm\n", fastest, w.people[1].game.flight().height, worst * 100);
    EXPECT(fastest > 8 && worst < 0.08f && o.state.seat == uint8_t(Seat::Pilot) && w.people[1].game.heliLook().forward < -0.5f);
    w.people[0].in.tilt = 0;
    w.disconnect(0);
    float fall = 0;
    for (int i = 0; i < 90 * 40 && (i < 200 || w.people[1].game.flight().height > 0.3f); ++i) { w.tick(); fall = std::min(fall, w.people[1].game.online().propVelocity(kHeli).y); }
    w.run(3);
    std::printf("  pilot cut off: it lands by itself, never faster than %.1f m/s down; at %.1f %.1f, height %.2f, rotor %.2f%s\n", -fall, w.prop(1, kHeli).x, w.prop(1, kHeli).z, w.people[1].game.flight().height, w.people[1].game.heliLook().rotor, w.people[1].game.heliLook().rotorGone ? " broken" : "");
    EXPECT(w.people[1].game.flight().height < 0.3f && fall > -7 && !w.people[1].game.heliLook().rotorGone);
    EXPECT(length(w.people[1].game.online().propVelocity(kHeli)) < 0.1f);
    // The co-pilot climbs out and takes the controls.
    w.people[1].in.jump = true; w.run(0.05f); w.people[1].in.jump = false; w.run(1);
    EXPECT(w.seat(1) == 0);
}

// Two players shoot it out. The server keeps the score.
// Respawning from the menu: the server and the other player have to agree.
static void respawning() {
    World w;
    const auto choose = [&](int who, int button) {
        Person& p = w.people[who];
        p.in.menu = true; w.run(0.05f); p.in.menu = false; w.run(0.05f);
        const auto tip = [&] { const HandInput& h = p.in.hands[0]; return indexFingertip(h.pose, 0, h.grip, h.trigger); };
        const Vec3 face = p.game.menu().centerOf(button), out = p.game.menu().facing();
        for (const Vec3 goal : {face + out * 0.10f, face - out * 0.01f, face + out * 0.10f})
            for (int i = 0; i < 25; ++i) { p.in.hands[0].pose.position = p.in.hands[0].pose.position + (goal - tip()) * 0.2f; w.tick(); }
    };
    const auto seen = [&](int by) { return w.people[by].game.online().others().at(0)->state; };
    // Walk to the gun table, take a rifle, walk off, respawn: the gun comes too.
    size_t gun = 0;
    for (const Gun& g : w.people[0].game.guns()) if (g.kind == GunKind::Rifle) { gun = g.prop; break; }
    const Vec3 lies = w.prop(0, gun);
    w.walkTo(0, lies.x + 0.75f, lies.z);
    w.reach(0, 1, (w.people[0].game.propPose(gun) * Pose{gunSpec(GunKind::Rifle).grip, {}}).position, 0.4f);
    w.people[0].in.hands[1].grip = 1; w.run(0.2f);
    w.reach(0, 1, w.people[0].head() + Vec3{0.25f, -0.4f, -0.2f}, 0.3f);
    w.walkTo(0, -2, 1); w.walkTo(0, 0, 20); w.walkTo(0, 0, 40);
    std::printf("  gun %.2f m from the head, friend sees them at %.1f %.1f\n", length(w.prop(0, gun) - w.people[0].head()), seen(1).feet.x, seen(1).feet.z);
    EXPECT(length(w.prop(0, gun) - w.people[0].head()) < 1.2f && seen(1).feet.z > 38);
    choose(0, 0); w.run(0.5f);
    EXPECT(w.people[0].game.player().feet().z < 7 && length(seen(1).feet - w.people[0].game.player().feet()) < 0.1f);
    EXPECT(length(w.prop(0, gun) - w.people[0].head()) < 1.2f && w.disagreement(gun) < 0.15f);
    w.people[0].in.hands[1].grip = 0; w.run(0.5f);

    // Nobody flies the helicopter: anyone may have it back on its pad.
    choose(0, 0);
    w.people[0].in.hands[0].pose.position = {-0.2f, 1.1f, -0.3f};
    const Vec3 exit = (w.people[0].game.propPose(kHeli) * Pose{seatExit(Seat::Pilot), {}}).position;
    for (Vec3 p : {Vec3{0, 0, 20}, {0, 0, 38}, {0, 0, 54}, {8, 0, 64}, {exit.x < 18 ? 14.0f : 22.0f, 0, 64}, {exit.x < 18 ? 15.0f : 21.0f, 0, exit.z}, {exit.x, 0, exit.z}}) w.walkTo(0, p.x, p.z);
    w.getHeli(0, Seat::Pilot);
    EXPECT(w.seat(0) == int(Seat::Pilot));
    w.run(8);
    w.people[0].in.stance = true; w.run(0.1f); w.people[0].in.stance = false;
    w.people[0].in.moveY = 1; w.run(4); w.people[0].in.moveY = 0;
    EXPECT(w.prop(1, kHeli).y > 6);
    choose(1, 1); w.run(0.5f);  // not from under its pilot
    EXPECT(w.prop(0, kHeli).y > 6 && w.prop(1, kHeli).y > 6);
    w.people[1].in.hands[0].pose.position = {-0.2f, 1.1f, -0.3f}; w.run(3);
    choose(0, 1); w.run(0.6f);  // the pilot may
    std::printf("  new helicopter: pilot sees it %.2f m from the pad, friend %.2f m\n", length(w.prop(0, kHeli) - kHelipad), length(w.prop(1, kHeli) - kHelipad));
    EXPECT(length(w.prop(0, kHeli) - kHelipad) < 0.4f && length(w.prop(1, kHeli) - kHelipad) < 0.4f && w.seat(0) == int(Seat::Pilot));
    w.run(8);
    w.people[0].in.stance = true; w.run(0.1f); w.people[0].in.stance = false;
    w.people[0].in.moveY = 1; w.run(4); w.people[0].in.moveY = 0;
    choose(0, 0); w.run(6);  // leaves it in the air
    EXPECT(w.seat(0) == 0 && length(flat(seen(1).feet)) < 8 && seen(1).seat == 0);
    w.lateShapes = true;
    choose(1, 1); w.run(1.5f);
    EXPECT(length(w.prop(0, kHeli) - kHelipad) < 0.4f && w.refused < 3 && w.disagreement(kHeli) < 0.1f);
    EXPECT(!const_cast<PhysicsWorld&>(w.people[0].game.physics()).metal(w.people[0].game.propBody(kHeli)).isDented());
}
// A whole match played by bots around one person who has just arrived.
struct SoloLink final : Link {
    Pipe up, down;
    const double* now = nullptr;
    LinkStatus state = LinkStatus::Connecting;
    LinkStatus status() const override { return state; }
    bool receive(Bytes* m) override { return down.take(m, *now); }
    void send(Bytes m) override { up.put(std::move(m), *now, 0.03); }
};
struct Solo {
    ServerWorld server;
    SoloLink link;
    Game game;
    PlayerInput in;
    double now = 1, serverStep = 1, snapshotAt = 1;
    int id = -1;
    bool fresh = true;
    size_t largest = 0;
    Solo() {
        link.now = &now;
        in.head.position = {0, 1.65f, 0};
        for (int h = 0; h < 2; ++h) in.hands[h] = {true, {{h ? 0.2f : -0.2f, 1.1f, -0.3f}, {}}, 0, 0};
        game.start(scene(), &link, 0);
        id = server.join(77, now);
        link.state = LinkStatus::Online;
        link.down.put(encode(Welcome{uint8_t(id), uint8_t(server.propCount())}), now, 0.03);
        run(1);
    }
    void tick() {
        now += kDt;
        Bytes m;
        while (link.up.take(&m, now)) {
            CarShape bent; ClientState s;
            if (decode(m, &bent)) { server.receiveShape(id, bent, now); continue; }
            EXPECT(decode(m, &s));
            server.receive(id, s, now);
        }
        while (serverStep + 1.0 / 60 <= now) { serverStep += 1.0 / 60; server.step(1.0f / 60, now); }
        if (now >= snapshotAt) {
            snapshotAt += 1.0 / 30;
            for (const CarShape& c : server.shapesFor(id)) link.down.put(encode(c), now, 0.03);
            const Bytes b = encode(server.snapshotFor(id, now, std::exchange(fresh, false)));
            largest = std::max(largest, b.size());
            link.down.put(b, now, 0.03);
        }
        game.update(in, kDt);
    }
    void run(float seconds) { for (int i = 0, n = int(seconds / kDt + 0.5f); i < n; ++i) tick(); }
    void choose(MenuChoice what) {
        in.menu = true; run(0.05f); in.menu = false; run(0.05f);
        int row = -1;
        for (int i = 0; i < game.menu().count(); ++i) if (game.menu().item(i).choice == what) row = i;
        EXPECT(row >= 0);
        if (row < 0) return;
        const Vec3 rest = in.hands[0].pose.position;
        const auto tip = [&] { const HandInput& h = in.hands[0]; return indexFingertip(h.pose, 0, h.grip, h.trigger); };
        const Vec3 face = game.menu().centerOf(row), out = game.menu().facing();
        for (const Vec3 goal : {face + out * 0.10f, face - out * 0.01f, face + out * 0.10f})
            for (int i = 0; i < 25; ++i) { in.hands[0].pose.position = in.hands[0].pose.position + (goal - tip()) * 0.2f; tick(); }
        in.hands[0].pose.position = rest;
    }
};
static void matches() {
    Solo s;
    EXPECT(s.game.online().match().phase == MatchPhase::Off && s.game.online().bots() == BotState::Off);
    s.choose(MenuChoice::StartMatch);
    s.run(1);
    const int team = s.game.online().team();
    EXPECT(s.game.online().match().phase == MatchPhase::Playing && length(flat(s.game.player().feet() - kBases[team])) < 10);
    EXPECT(s.game.wornGun(0) >= 0 && s.game.wornGun(1) >= 0);  // armed
    for (int slot = 0; slot < 2; ++slot) {
        const Gun& g = s.game.guns()[size_t(s.game.wornGun(slot))];
        EXPECT(s.game.online().isOurs(g.prop) && length(s.game.propPose(g.prop).position - s.game.player().head().position) < 1.3f);
    }
    EXPECT(!s.game.news().empty());
    // Standing at the flag takes it, in about the time it should.
    const_cast<PhysicsWorld&>(s.game.physics()).setWalkerFeet({0.5f, 0, -12}); s.run(4);
    for (float z : {-20.0f, -28.0f, -36.0f}) { const_cast<PhysicsWorld&>(s.game.physics()).setWalkerFeet({0.5f, 0, z}); s.run(1.2f); }
    float took = 0;
    while (s.game.online().match().points[0].owner != team + 1 && took < 20) { s.run(0.1f); took += 0.1f; }
    std::printf("  took the first flag in %.1f s; news: %s\n", took, s.game.news().c_str());
    EXPECT(took > 4 && took < 10);
    s.run(6);
    EXPECT(s.game.online().match().score[team] >= 2 && s.game.online().match().score[1 - team] == 0);
    // Bots: four against four.
    s.choose(MenuChoice::BotsOn);
    s.run(1);
    EXPECT(s.game.online().others().size() == 7);
    int mates = 0;
    for (const auto& o : s.game.online().others()) { EXPECT(o->state.bot); mates += o->state.team == team; }
    EXPECT(mates == 3);
    // Out of the way, and let them fight for two minutes.
    size_t puffs = 0, shapes = 0, heard = 0;
    float walked = 0, fastest = 0, worstTick = 0, total = 0;
    int ticks = 0, downs = 0, owners = 0;
    bool wasDown[8] = {};
    std::map<int, Vec3> before;
    int thrown = 0, jumps = 0;
    const Vec3 rest = s.in.hands[0].pose.position;
    for (int i = 0; i < 90 * 120; ++i) {
        // Meanwhile we throw a grenade up the street every eight seconds, now and then a smoke one.
        const int step = i % 720;
        HandInput& h = s.in.hands[0];
        if (step == 0 || step == 30) h.pose.position = (inverse(s.game.player().rig()) * Pose{s.game.chestPose(i % 2160 == 0 ? 2 : i % 1440 == 0).position, {}}).position;
        h.grip = step >= 10 && step < 130 ? 1.0f : 0.0f;
        h.trigger = step >= 60 && step < 66 ? 1.0f : 0.0f;
        if (step == 100) h.pose.position = s.in.head.position + Vec3{-0.2f, 0, -0.1f};
        if (step > 120 && step < 130) h.pose.position = h.pose.position + Vec3{0, 4, -7} * kDt;
        if (step == 131) { h.pose.position = rest; for (size_t k = kFirstGrenade; k < ravenCityProps().size(); ++k) thrown += s.game.online().state(k) == kLit; }
        const auto t0 = std::chrono::steady_clock::now();
        if (i % 90 == 0) { s.server.step(0, s.now); }
        worstTick = std::max(worstTick, std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count());
        s.tick();
        ++ticks;
        heard += s.game.bullets().size() > 0;
        puffs = std::max(puffs, s.game.effects().count());
        size_t n = 0; for (const auto& l : s.game.drawList().shapes) n += l.size();
        shapes = std::max(shapes, n);
        for (const auto& o : s.game.online().others()) {
            if (before.count(o->id) && o->state.health) { const float step = length(o->state.feet - before[o->id]); if (step < 1) { walked += step; if (step / kDt < 9) fastest = std::max(fastest, step / kDt); else ++jumps; } }
            before[o->id] = o->state.feet;
            if (!o->state.health && !wasDown[o->id]) ++downs;
            wasDown[o->id] = !o->state.health;
            EXPECT(o->state.feet.y > -0.2f && o->state.feet.y < 3.5f);
        }
    }
    for (const PointNet& p : s.game.online().match().points) owners += p.owner != 0;
    const MatchNet m = s.game.online().match();
    std::printf("  two minutes of bots: %.0f m walked, %d knocked out, %d grenades thrown, flags held %d, score %d - %d, %zu shapes, %zu puffs, largest message %zu bytes, top speed %.1f, %d jumps\n", walked, downs, thrown, owners, m.score[0], m.score[1], shapes, puffs, s.largest, fastest, jumps);
    (void)total; (void)heard; (void)ticks;
    EXPECT(walked > 400 && downs > 2 && downs < 80 && owners > 0 && shapes < 6000 && jumps < 12 && thrown > 8);  // a jump: getting up again close to where they fell
    // A friend joins: the bots make way, the match goes on.
    const int friendId = s.server.join(88, s.now);
    s.run(1);
    EXPECT(friendId >= 0 && s.server.match().on() && s.server.playerCount() == 2);
    for (const auto& o : s.game.online().others()) EXPECT(!o->state.bot);
    EXPECT(s.game.online().bots() == BotState::Unavailable);
    s.server.leave(friendId, s.now);
    s.run(2);
    s.choose(MenuChoice::EndMatch);
    s.run(1);
    EXPECT(s.game.online().match().phase == MatchPhase::Off && s.game.online().others().empty() && length(flat(s.game.player().feet())) < 9);
    const int was = s.game.online().team();
    s.run(3);  // the panel has closed by then
    s.choose(MenuChoice::SwitchTeam);
    s.run(1);
    EXPECT(s.game.online().team() == 1 - was);
}
// The clock and the score, without anybody walking anywhere.
static void matchRules() {
    Match m;
    m.start();
    std::vector<Match::Soldier> up{{kStrongpoints[0].middle, 0}, {kStrongpoints[1].middle, 1}, {kStrongpoints[1].middle + Vec3{3, 0, 0}, 1}};
    for (int i = 0; i < 60 * 10; ++i) m.step(1.0f / 60, up);
    EXPECT(m.net().points[0].owner == 1 && m.net().points[1].owner == 2 && m.net().points[2].owner == 0);
    up.push_back({kStrongpoints[1].middle, 0}); up.push_back({kStrongpoints[1].middle, 0});
    for (int i = 0; i < 60 * 60; ++i) m.step(1.0f / 60, up);
    EXPECT(m.net().points[1].owner == 2 && m.net().points[1].contested);  // two against two: nothing moves
    bool again = false;
    float seconds = 0;
    while (m.playing() && seconds < 900) { m.step(0.1f, up); seconds += 0.1f; }
    EXPECT(m.net().phase == MatchPhase::Over && m.net().winner != 0);
    for (int i = 0; i < 200 && !again; ++i) again = m.step(0.1f, up);
    EXPECT(again && m.playing() && m.net().score[0] == 0 && m.net().points[0].owner == 0);
}
static void shootOut() {
    World w;
    size_t rifle = 0;
    while (ravenCityProps()[rifle].kind != PropKind::Rifle) ++rifle;
    Person &a = w.people[0], &b = w.people[1];
    const auto onGun = [&](Vec3 v) { return (a.game.propPose(rifle) * Pose{v, {}}).position; };
    const GunSpec& spec = gunSpec(GunKind::Rifle);
    w.walkTo(0, -2.6f, 0.6f); w.walkTo(0, -3.1f, 1.4f);
    w.reach(0, 1, onGun(spec.grip), 0.4f);
    a.in.hands[1].grip = 1; w.run(0.4f);
    EXPECT(a.game.player().hand(1).held == a.game.propBody(rifle) && a.game.online().isOurs(rifle));
    w.walkTo(1, 0.5f, 6); w.walkTo(0, -1.0f, 1.5f);
    w.run(0.5f);
    const auto aimAt = [&](Vec3 at, float seconds) {
        for (int i = 0; i < int(seconds / kDt); ++i) {
            const Vec3 to = normalize(at - onGun(spec.muzzle));
            const Quat turn = yawRotation(std::atan2(-to.x, -to.z)) * Quat{std::sin(std::asin(to.y) * 0.5f), 0, 0, std::cos(std::asin(to.y) * 0.5f)};
            a.in.hands[1].pose = inverse(a.game.player().rig()) * Pose{a.head() + Vec3{0, -0.12f, 0.35f}, turn * conjugate(handToGun())};
            w.tick();
        }
    };
    const auto chest = [&] { return a.game.online().others()[0]->headInWorld() - Vec3{0, 0.45f, 0}; };
    const auto shoot = [&] { a.in.hands[1].trigger = 1; w.run(0.03f); a.in.hands[1].trigger = 0; w.run(0.4f); };
    aimAt(chest(), 0.4f);
    shoot();
    std::printf("  one rifle round to the body: health %d, and they heard %zu shots\n", b.game.online().health(), b.game.holes());
    EXPECT(b.game.online().health() == 70 && a.game.online().others()[0]->state.health == 70);
    EXPECT(b.game.drawList().hurt > 0.1f);
    w.run(8);
    EXPECT(b.game.online().health() == 100);  // it heals
    for (int i = 0; i < 4; ++i) { aimAt(chest(), 0.2f); shoot(); }
    EXPECT(b.game.knockedOut() && b.game.online().health() == 0 && a.game.online().score() == 1);
    const Vec3 fell = b.head();
    b.in.moveY = 1; w.run(1); b.in.moveY = 0;
    EXPECT(length(flat(b.head() - fell)) < 0.3f && b.game.drawList().dark > 0.3f);  // going nowhere
    w.run(5);
    std::printf("  up again at %.1f %.1f with %d health; seen there by the other, %.2f m off\n", b.head().x, b.head().z, b.game.online().health(), length(b.head() - a.game.online().others()[0]->headInWorld()));
    EXPECT(!b.game.knockedOut() && b.game.online().health() == 100 && length(b.head() - a.game.online().others()[0]->headInWorld()) < 0.1f);
    // Not through walls, not without a gun, not faster than it fires.
    ClientState cheat;
    cheat.sequence = 1000000;
    cheat.me = {};
    cheat.me.feet = b.game.player().feet();
    cheat.me.head = b.game.player().head();
    for (int i = 0; i < 30; ++i) { cheat.shots.push_back({0, uint8_t(GunKind::Rifle), 1, false, b.head(), {0, 0, -1}}); cheat.hits.push_back({uint8_t(a.id), uint8_t(GunKind::Rifle), 1}); }
    w.server.receive(b.id, cheat, w.now);
    w.run(0.5f);
    EXPECT(a.game.online().health() == 100);
}

// Grenades and rockets between two people: the same bang for both, hurt by distance, blocked by walls.
static void explosives() {
    World w;
    Person &a = w.people[0], &b = w.people[1];
    for (int i : {1, 0})  // past the jeep, no faster than the server allows
        for (float z = 0; z > (i ? -21.0f : -14.0f); z -= 0.9f) { const_cast<PhysicsWorld&>(w.people[i].game.physics()).setWalkerFeet({2.6f, 0, z}); w.run(0.1f); }
    const size_t frag = grenadeOf(a.id, 0);
    const auto stateFor = [&](int who) { return w.people[who].game.online().state(frag); };
    EXPECT(stateFor(0) == kReady && stateFor(1) == kReady);
    w.reach(0, 1, a.game.chestPose(0).position, 0.4f);
    a.in.hands[1].grip = 1; w.run(0.5f);
    EXPECT(a.game.player().hand(1).held == a.game.propBody(frag) && stateFor(1) == kPinIn && w.disagreement(frag) < 0.05f);
    a.in.hands[1].trigger = 1; w.run(0.1f); a.in.hands[1].trigger = 0; w.run(0.3f);
    EXPECT(stateFor(0) == kPinOut && stateFor(1) == kPinOut);
    // Underarm, toward the other.
    w.reach(0, 1, a.head() + Vec3{0.2f, -0.5f, -0.05f}, 0.3f);
    for (int i = 0; i < 10; ++i) { a.in.hands[1].pose.position = a.in.hands[1].pose.position + Vec3{0, 2.2f, -4.6f} * kDt; w.tick(); }
    a.in.hands[1].grip = 0; w.run(0.25f);
    EXPECT(stateFor(0) == kLit);
    const size_t scorched = b.game.scorches();
    float took = 0, apart = 0;
    Vec3 last;
    while (stateFor(1) != kRefilling && took < 6) { if (!isStowed(stateFor(0))) { last = w.prop(1, frag); if (took > 0.5f) apart = std::max(apart, length(w.prop(0, frag) - last)); } w.tick(); took += kDt; }
    w.run(0.3f);
    EXPECT(length(b.game.player().feet() - a.game.player().feet()) > 5.5f);
    const float far = length(last - b.game.player().feet());
    std::printf("  rolled to %.1f m from the other player, went off after %.1f s, seen at most %.2f m apart; health %d and %d\n", far, took + 0.25f, apart, a.game.online().health(), b.game.online().health());
    EXPECT(took > kFuse - 0.6f && took < kFuse + 0.5f && b.game.scorches() == scorched + 1 && a.game.scorches() == 1);
    EXPECT(far < 9 ? b.game.online().health() < 100 : b.game.online().health() == 100);
    EXPECT(!a.game.player().hand(1).held || a.game.player().hand(1).held == kNoBody);
    w.run(kRefillSeconds + 0.5f);
    EXPECT(stateFor(0) == kReady);
    const int score = a.game.online().score();
    // Kept in the hand after the lever has gone: it takes you with it, and nobody gets the credit.
    w.reach(0, 1, a.game.chestPose(0).position, 0.4f);
    a.in.hands[1].grip = 1; w.run(0.3f);
    a.in.hands[1].trigger = 1; w.run(0.1f); a.in.hands[1].trigger = 0; w.run(0.2f);
    a.in.hands[1].grip = 0; w.run(4.2f);  // dropped at your own feet
    EXPECT(a.game.knockedOut() && a.game.online().score() == score && b.game.online().score() == 0);
    w.run(6);
    EXPECT(!a.game.knockedOut());
    // The server believes nobody who has not fired, or whose rocket could not be there.
    const auto claim = [&](bool fire, Vec3 where) {
        ClientState cheat;
        cheat.sequence = 1000000;
        cheat.me.feet = b.game.player().feet();
        cheat.me.head = b.game.player().head();
        if (fire) cheat.shots.push_back({0, uint8_t(GunKind::Launcher), 1, false, b.head(), {0, 0, -1}});
        cheat.blasts.push_back({BlastKind::Rocket, 0, kHeli, where});
        cheat.blasts.push_back({BlastKind::Grenade, 0, kHeli, where});
        w.server.receive(b.id, cheat, w.now);
    };
    const size_t before = a.game.scorches();
    claim(false, a.game.player().feet()); w.run(0.4f);
    claim(true, a.game.player().feet()); w.run(0.4f);  // without a launcher in hand
    EXPECT(a.game.online().health() == 100 && a.game.scorches() == before);
    EXPECT(a.game.online().wear(true) == 0);
}
// A rocket at the jeep: both see it fly, and the same wreck afterwards.
static void rocketAtJeep() {
    World w;
    Person &a = w.people[0], &b = w.people[1];
    size_t tube = 0;
    while (ravenCityProps()[tube].kind != PropKind::Launcher) ++tube;
    const GunSpec& spec = gunSpec(GunKind::Launcher);
    const auto onGun = [&](Vec3 v) { return (a.game.propPose(tube) * Pose{v, {}}).position; };
    w.walkTo(0, -2.6f, 2.0f); w.walkTo(0, -3.1f, 4.1f);
    w.reach(0, 1, onGun(spec.grip), 0.4f);
    a.in.hands[1].grip = 1; w.run(0.4f);
    EXPECT(a.game.player().hand(1).held == a.game.propBody(tube));
    w.walkTo(0, -1.0f, 2.5f);
    const Vec3 jeep = w.jeep(0).position + Vec3{0, 0.8f, 0};
    for (int i = 0; i < 60; ++i) {
        const Vec3 to = normalize(jeep - onGun(spec.muzzle));
        const Quat turn = yawRotation(std::atan2(-to.x, -to.z)) * Quat{std::sin(std::asin(to.y) * 0.5f), 0, 0, std::cos(std::asin(to.y) * 0.5f)};
        a.in.hands[1].pose = inverse(a.game.player().rig()) * Pose{a.head() + Vec3{0.3f, 0.02f, -0.25f}, turn * conjugate(handToGun())};
        w.tick();
    }
    a.in.hands[1].trigger = 1; w.run(0.05f); a.in.hands[1].trigger = 0;
    bool seen = false;
    for (int i = 0; i < 40; ++i) { w.tick(); seen |= !b.game.rockets().empty(); }
    EXPECT(seen);
    w.run(2.5f);
    const auto total = [&](int who) { float worst = 0; const SoftBody& m = w.people[who].game.physics().metal(w.people[who].game.propBody(kJeep)); for (size_t n = 0; n < m.cage().nodes.size(); ++n) worst = std::max(worst, length(m.moved(n))); return worst; };
    std::printf("  rocket into the jeep: bent %.2f and %.2f m, engine %.0f%% and %.0f%% worn, %.2f m apart; %zu and %zu scorch marks\n", total(0), total(1), a.game.online().wear(false) * 100, b.game.online().wear(false) * 100, w.disagreement(kJeep), a.game.scorches(), b.game.scorches());
    EXPECT(total(0) > 0.3f && std::fabs(total(0) - total(1)) < 0.02f && a.game.online().wear(false) > 0.5f && w.disagreement(kJeep) < 0.05f);
    EXPECT(a.game.scorches() == b.game.scorches() && b.game.rockets().empty());
}
// One drives, one aims: each does their half, and both see the same tank.
static void tankTogether() {
    World w;
    Person &a = w.people[0], &b = w.people[1];
    const auto walk = [&](int i, std::initializer_list<Vec3> way) { for (Vec3 p : way) { Vec3 at = w.people[i].game.player().feet(); for (float gone = 0, far = length(flat(p - at)); gone < far; ) { gone = std::min(far, gone + 0.9f); const_cast<PhysicsWorld&>(w.people[i].game.physics()).setWalkerFeet(at + flat(p - at) * (gone / far)); w.run(0.1f); } } };
    const auto tankOf = [&](int i) { return w.people[i].game.propPose(kTank); };
    const auto getIn = [&](int i, Seat s) {
        const Vec3 out = (tankOf(i) * Pose{seatExit(s), {}}).position;
        walk(i, {{out.x > -2.6f ? 0.3f : -4.7f, 0, 8}, {out.x, 0, out.z}});
        w.reach(i, 1, (tankOf(i) * Pose{seatHandle(s), {}}).position, 0.4f);
        w.people[i].in.hands[1].grip = 1; w.run(0.15f); w.people[i].in.hands[1].grip = 0; w.run(0.4f);
    };
    getIn(0, Seat::TankDriver); getIn(1, Seat::Gunner);
    EXPECT(w.seat(0) == int(Seat::TankDriver) && w.seat(1) == int(Seat::Gunner) && a.game.online().isOurs(kTank));
    a.in.moveY = 1; b.in.turn = 1;
    float roughest = 0, apart = 0;
    Vec3 last = (inverse(tankOf(1)) * Pose{b.head(), {}}).position;
    for (int i = 0; i < 130; ++i) { w.tick(); (void)last; if (i > 40) { const Vec3 seen = a.game.online().others()[0]->headInWorld(), is = (a.game.propPose(kTank) * tank::turretPose(a.game.tankLook().yaw) * Pose{seatEyes(Seat::Gunner), {}}).position; apart = std::max(apart, length(seen - is)); roughest = std::max(roughest, std::fabs(a.game.tankLook().yaw - b.game.tankLook().yaw)); } }
    a.in.moveY = 0; b.in.turn = 0; w.run(2.5f);
    std::printf("  drove %.1f m, turret at %.2f for the gunner and %.2f for the driver; the gunner is seen %.3f m from the seat, the tank %.3f m apart, moving %.2f\n", tankOf(1).position.z - 16, b.game.tankLook().yaw, a.game.tankLook().yaw, apart, w.disagreement(kTank), length(a.game.physics().velocity(a.game.propBody(kTank))));
    EXPECT(tankOf(1).position.z > 20 && b.game.tankLook().yaw < -0.5f && std::fabs(b.game.tankLook().yaw - a.game.tankLook().yaw) < 0.01f && apart < 0.15f && w.disagreement(kTank) < 0.03f);
    // It fires for both.
    const size_t marks = a.game.scorches();
    b.in.hands[1].trigger = 1; w.run(0.1f); b.in.hands[1].trigger = 0; w.run(0.4f);
    EXPECT(!a.game.tankLook().loaded && !b.game.tankLook().loaded);
    w.run(4);
    EXPECT(a.game.scorches() == marks + 1 || a.game.scorches() == b.game.scorches());
    // Nobody can fire an empty gun, or one they are not sitting at.
    ClientState cheat; cheat.sequence = 1000000; cheat.me.seat = uint8_t(Seat::TankDriver); cheat.me.head.position = seatEyes(Seat::TankDriver);
    cheat.shots.push_back({0, uint8_t(GunKind::Cannon), 1, false, a.head(), {0, 0, 1}});
    cheat.blasts.push_back({BlastKind::Shell, 0, 0xff, a.head() + Vec3{0, 0, 9}});
    w.run(5);
    const size_t was = b.game.scorches();
    w.server.receive(a.id, cheat, w.now); w.run(0.4f);
    EXPECT(b.game.scorches() == was && a.game.online().health() == 100);
    // The gunner gets out and is run over by a careless friend.
    b.in.jump = true; w.run(0.1f); b.in.jump = false; w.run(0.5f);
    EXPECT(w.seat(1) == 0);
    const Vec3 ahead = (tankOf(0) * Pose{{0, 0, -6.5f}, {}}).position;
    walk(1, {{ahead.x, 0, ahead.z}});
    w.run(1.0f);
    a.in.moveY = 1; w.run(2.2f); a.in.moveY = 0; w.run(0.3f);
    EXPECT(b.game.knockedOut());
}
// Two rockets in the back finish it; the menu brings a new one; in a match it waits in the middle.
static void tankWrecked() {
    Solo s;
    auto& game = s.game;
    auto& physics = const_cast<PhysicsWorld&>(s.game.physics());
    size_t tube = 0;
    while (ravenCityProps()[tube].kind != PropKind::Launcher) ++tube;
    const auto onGun = [&](Vec3 v) { return (game.propPose(tube) * Pose{v, {}}).position; };
    const auto go = [&](Vec3 to) { const Vec3 at = game.player().feet(); for (float gone = 0, far = length(flat(to - at)); gone < far; ) { gone = std::min(far, gone + 0.9f); physics.setWalkerFeet(at + flat(to - at) * (gone / far)); s.run(0.1f); } };
    const auto reach = [&](int h, Vec3 world) { for (int i = 0; i < 25; ++i) { s.in.hands[h].pose.position = mix(s.in.hands[h].pose.position, (inverse(game.player().rig()) * Pose{world, {}}).position, 0.35f); s.tick(); } };
    go({-2.6f, 0, 2}); go({-3.1f, 0, 4.1f});
    reach(1, onGun(gunSpec(GunKind::Launcher).grip));
    s.in.hands[1].grip = 1; s.run(0.3f);
    EXPECT(game.player().hand(1).held == game.propBody(tube));
    go({-2.6f, 0, 2.5f});
    for (int shot = 0; shot < 2; ++shot) {
        for (int i = 0; i < 60; ++i) {
            const Vec3 to = normalize(game.propPose(kTank).position + Vec3{0, 0.85f, 0} - onGun(gunSpec(GunKind::Launcher).muzzle));
            s.in.hands[1].pose = inverse(game.player().rig()) * Pose{game.player().head().position + Vec3{-0.2f, 0.0f, 0.25f}, yawRotation(std::atan2(-to.x, -to.z)) * Quat{std::sin(std::asin(to.y) * 0.5f), 0, 0, std::cos(std::asin(to.y) * 0.5f)} * conjugate(handToGun())};
            s.tick();
        }
        s.in.hands[1].trigger = 1; s.run(0.05f); s.in.hands[1].trigger = 0; s.run(1.0f);
        std::printf("  after rocket %d in the back: %.0f%% gone\n", shot + 1, game.online().wear(2) * 100);
        s.game.online().setState(tube, GunState::full(GunKind::Launcher).packed());  // another one
        s.run(0.8f);
    }
    EXPECT(game.online().wear(2) > 0.99f && length(game.propPose(kTank).position - tankPlace(false).position) < 3);
    s.in.hands[1].grip = 0; s.run(0.3f);
    s.choose(MenuChoice::RespawnTank); s.run(1);
    EXPECT(game.online().wear(2) == 0 && length(game.propPose(kTank).position - tankPlace(false).position) < 0.3f);
    s.run(3);
    s.choose(MenuChoice::StartMatch); s.run(2.5f);
    const Pose at = game.propPose(kTank);
    std::printf("  in a match it stands %.2f m from its place, upright %.3f\n", length(at.position - tankPlace(true).position), rotate(at.rotation, {0, 1, 0}).y);
    EXPECT(length(at.position - tankPlace(true).position) < 0.35f && rotate(at.rotation, {0, 1, 0}).y > 0.99f);
    s.run(2); s.choose(MenuChoice::EndMatch); s.run(1.5f);
    EXPECT(length(game.propPose(kTank).position - tankPlace(false).position) < 0.35f);
}
static void sameSeat() {
    World w;
    w.walkTo(0, -0.4f, -5.0f); w.walkTo(0, -1.3f, -7.0f); w.walkTo(0, -1.3f, -9.5f);
    w.walkTo(1, 0.0f, -1.5f); w.walkTo(1, -0.4f, -5.0f); w.walkTo(1, -2.0f, -7.0f); w.walkTo(1, -1.3f, -10.3f);
    const Vec3 handle = (w.jeep(0) * Pose{seatHandle(Seat::Driver), {}}).position;
    w.reach(0, 1, handle, 0.3f);
    w.reach(1, 1, handle, 0.3f);
    for (Person& p : w.people) p.in.hands[1].grip = 1;  // at the very same moment
    w.run(0.1f);
    for (Person& p : w.people) p.in.hands[1].grip = 0;
    w.run(1.5f);
    std::printf("  both reached for the driver's seat: seats %d and %d\n", w.seat(0), w.seat(1));
    EXPECT((w.seat(0) == 1) != (w.seat(1) == 1));
    EXPECT(w.people[0].game.online().isOurs(kJeep) == (w.seat(0) == 1));
    EXPECT(w.people[1].game.online().isOurs(kJeep) == (w.seat(1) == 1));
    EXPECT(w.disagreement(kJeep) < 0.05f);
}

static void sharedDamage() {
    World w;
    w.walkTo(0, -0.4f, -5.0f); w.walkTo(0, -1.35f, -7.0f); w.walkTo(0, -1.35f, -9.7f);
    w.getIn(0, Seat::Driver);
    w.run(0.3f);
    EXPECT(w.seat(0) == int(Seat::Driver));
    auto& physics = const_cast<PhysicsWorld&>(w.people[0].game.physics());
    const BodyId jeep = w.people[0].game.propBody(kJeep);
    physics.setVelocity(jeep, {-9, 0, 0}, {});  // thrown sideways into the kerb and the wall
    w.run(0.2f);
    physics.teleport(jeep, {{2, 0.03f, -6}, yawRotation(1.5708f)});
    physics.setVelocity(jeep, {-12, 0, 0}, {});
    w.run(2);
    const auto metal = [&](int who, size_t car) -> const SoftBody& { return w.people[who].game.physics().metal(w.people[who].game.propBody(car)); };
    const auto total = [&](int who) { float worst = 0; for (size_t n = 0; n < metal(who, kJeep).cage().nodes.size(); ++n) worst = std::max(worst, length(metal(who, kJeep).moved(n))); return worst; };
    std::printf("  after a crash: driver sees %.2f m crushed, the other player %.2f m; crash heard %d times\n", total(0), total(1), w.people[1].link.heard[int(WorldSoundKind::Crash)]);
    EXPECT(total(0) > 0.1f && std::fabs(total(0) - total(1)) < 0.03f);
    EXPECT(w.people[1].link.heard[int(WorldSoundKind::Crash)] >= 1);
    w.people[0].in.hands[0].trigger = 1; w.run(1); w.people[0].in.hands[0].trigger = 0;
    w.people[0].in.jump = true; w.run(0.05f); w.people[0].in.jump = false;
    w.run(3);
    EXPECT(w.seat(0) == 0 && !w.people[0].game.online().isOurs(kJeep) && total(0) > 0.1f);  // still dented when parked
    // The same player fetches the wrench from the table and mends it; both see it.
    w.walkTo(0, 0.0f, w.jeep(0).position.z + 2.5f > 0 ? 2.0f : 0.5f);
    w.walkTo(0, -0.4f, -1.6f);
    w.walkTo(0, -1.5f, -1.5f);
    w.reach(0, 1, w.prop(0, 11) + Vec3{0, 0.03f, 0}, 0.4f);  // wherever the crash has left it
    w.people[0].in.hands[1].grip = 1;
    w.run(0.4f);
    EXPECT(w.people[0].game.player().hand(1).held == w.people[0].game.propBody(11));
    const Vec3 car = w.jeep(0).position;
    std::printf("  the jeep rests at %.1f %.1f\n", car.x, car.z);
    w.reach(0, 1, w.people[0].head() + Vec3{0.1f, -0.35f, -0.25f}, 0.4f);
    // Carry it over (the crates are in the way, so step round them).
    w.walkTo(0, 0.0f, -1.6f); w.walkTo(0, 0.0f, -4.6f);
    const Pose jeepNow = w.jeep(0);
    const Vec3 spot = (jeepNow * Pose{{0, 0, 2.55f}, {}}).position;  // behind it
    w.walkTo(0, spot.x + 2, spot.z); w.walkTo(0, spot.x, spot.z);
    for (int i = 0; i < 60 && total(0) > 0; ++i) {
        w.reach(0, 1, (jeepNow * Pose{{-0.3f, 1.0f, 2.12f}, {}}).position, 0.25f);
        w.reach(0, 1, (jeepNow * Pose{{-0.3f, 1.25f, 2.12f}, {}}).position, 0.25f);
    }
    w.run(1);
    std::printf("  after mending: %.2f and %.2f m\n", total(0), total(1));
    EXPECT(total(0) == 0 && total(1) == 0);
}
// Driving into a parked car crushes both, and everyone sees the same two wrecks,
// including somebody who was away at the time.
static void sharedCrash() {
    World w;
    w.walkTo(0, -0.4f, -5.0f); w.walkTo(0, -1.35f, -7.0f); w.walkTo(0, -1.35f, -9.7f);
    w.getIn(0, Seat::Driver);
    w.run(0.3f);
    EXPECT(w.seat(0) == int(Seat::Driver));
    constexpr size_t kParked = 20;  // on the left, facing us
    auto& physics = const_cast<PhysicsWorld&>(w.people[0].game.physics());
    const Vec3 stood = w.prop(1, kParked);
    physics.teleport(w.people[0].game.propBody(kJeep), {stood + Vec3{0.3f, 0.02f, -8.6f}, yawRotation(3.1416f)});
    w.run(0.8f);  // until the server believes it
    physics.setVelocity(w.people[0].game.propBody(kJeep), {0, 0, 14}, {});
    w.run(0.4f);
    EXPECT(w.people[0].game.online().isOurs(kParked));  // taken before it is hit
    w.run(5);
    const auto metal = [&](int who, size_t car) -> const SoftBody& { return w.people[who].game.physics().metal(w.people[who].game.propBody(car)); };
    const auto apart = [&](size_t car, float* worst) {
        float most = 0;
        *worst = 0;
        for (size_t n = 0; n < metal(0, car).cage().nodes.size(); ++n) {
            most = std::max(most, length(metal(0, car).moved(n) - metal(1, car).moved(n)));
            *worst = std::max(*worst, length(metal(0, car).moved(n)));
        }
        return most;
    };
    float jeepWorst, parkedWorst;
    const float jeepApart = apart(kJeep, &jeepWorst), parkedApart = apart(kParked, &parkedWorst);
    std::printf("  jeep %.2f m, parked car %.2f m, shoved %.1f m; the two players differ by %.3f and %.3f m, in place by %.2f m\n", jeepWorst, parkedWorst,
                length(w.prop(1, kParked) - stood), jeepApart, parkedApart, w.disagreement(kParked));
    EXPECT(jeepWorst > 0.1f && parkedWorst > 0.1f && jeepApart < 0.02f && parkedApart < 0.02f && w.disagreement(kParked) < 0.15f);
    w.people[0].in.hands[0].trigger = 1; w.run(3);
    w.disconnect(1); w.run(1); w.connect(1); w.run(1.5f);
    EXPECT(apart(kJeep, &jeepWorst) < 0.02f && apart(kParked, &parkedWorst) < 0.02f && jeepWorst > 0.1f && parkedWorst > 0.1f);
    EXPECT(!w.people[0].game.online().isOurs(kParked) && w.disagreement(kParked) < 0.1f);  // and let go again
    // Nobody may bend a car from afar, or with rubbish.
    CarShape lie;
    lie.prop = uint8_t(kParked);
    EXPECT(!w.server.receiveShape(w.people[1].id, lie, w.now));
    lie.prop = 2;
    EXPECT(!w.server.receiveShape(w.people[0].id, lie, w.now));
    lie.prop = kJeep;
    lie.moved.resize(7);
    EXPECT(!w.server.receiveShape(w.people[0].id, lie, w.now));
}

int main() {
    struct { const char* name; void (*run)(); } tests[] = {
        {"websocket", webSocket}, {"see each other", seeEachOther}, {"smooth movement", smoothMotion}, {"throw", throwToFriend},
        {"catch", catchBall}, {"grab the same thing, hand it over", fightOverCan}, {"walk into crates", knockOver},
        {"dropout and return", dropout}, {"sounds travel", soundsTravel}, {"bad network", badNetwork}, {"cheating and garbage", cheating},
        {"match rules", matchRules}, {"a match with bots", matches}, {"ride together", rideTogether}, {"shoot-out", shootOut}, {"grenades and the server", explosives}, {"a rocket into a car", rocketAtJeep}, {"a tank crew", tankTogether}, {"a tank knocked out", tankWrecked}, {"fly together", flyTogether}, {"respawning from the menu", respawning}, {"two people, one seat", sameSeat}, {"damage and mending are shared", sharedDamage}, {"crash into a parked car", sharedCrash}};
    for (const auto& t : tests) {
        const int before = failures;
        t.run();
        std::printf("%s %s\n", failures == before ? "pass" : "FAIL", t.name);
    }
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
