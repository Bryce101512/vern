// Plays Phase 2 with scripted head and hand movement, no headset needed.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../app/src/main/cpp/game/game.h"
#include "../app/src/main/cpp/physics/jeep_spec.h"

using namespace vern;

static int failures = 0;
#define EXPECT(cond) \
    do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

static constexpr float kDt = 1.0f / 90.0f;
static const SceneMesh& scene() { static const SceneMesh s = buildRavenCity(); return s; }

struct Sim {
    Game game;
    PlayerInput in;
    Sim() {
        in.head.position = {0, 1.65f, 0};
        for (int i = 0; i < 2; ++i) in.hands[i] = {true, {{i ? 0.2f : -0.2f, 1.1f, -0.35f}, {}}, 0, 0};
        game.start(scene());
        run(0.5f);
    }
    void run(float seconds) { for (int i = 0, n = int(seconds / kDt + 0.5f); i < n; ++i) game.update(in, kDt); }
    Vec3 head() const { return game.player().head().position; }
    Vec3 feet() const { return game.player().feet(); }
    // Moves a hand, given in world space, smoothly to a new place.
    void moveHand(int h, Vec3 world, float seconds) {
        const int n = std::max(1, int(seconds / kDt));
        const Vec3 from = in.hands[h].pose.position;
        const Vec3 to = (inverse(game.player().rig()) * Pose{world, {}}).position;
        for (int i = 1; i <= n; ++i) { in.hands[h].pose.position = mix(from, to, float(i) / n); game.update(in, kDt); }
    }
    void slideHand(int h, Vec3 tracking, float seconds) {
        const int n = std::max(1, int(seconds / kDt));
        for (int i = 0; i < n; ++i) { in.hands[h].pose.position = in.hands[h].pose.position + tracking * (1.0f / n); game.update(in, kDt); }
    }
    void face(float yaw) { in.head.rotation = yawRotation(yaw); }
};

static void standing() {
    Sim s;
    EXPECT(std::fabs(s.feet().y) < 0.03f && std::fabs(s.head().y - 1.65f) < 0.04f);
    EXPECT(s.game.player().onGround());
    const Vec3 start = s.head();
    s.run(3);
    EXPECT(length(s.head() - start) < 0.005f);  // no drift when standing still
}
static void walking() {
    Sim s;
    s.in.moveY = 1;
    s.run(1);
    EXPECT(s.head().z < -2.0f && s.head().z > -2.6f && std::fabs(s.head().x) < 0.02f);
    s.in.sprint = true; s.run(0.05f); s.in.sprint = false;
    const float z = s.head().z;
    s.run(0.5f);
    EXPECT(z - s.head().z > 2.0f);  // sprinting
    // Sideways: up the kerb onto the pavement, then down the far side into the park.
    Sim t;
    t.in.moveX = 1;
    t.run(2.6f);
    EXPECT(t.feet().x > 5.5f && t.feet().x < 7.0f && t.feet().y > 0.12f && t.feet().y < 0.17f);
    t.run(1.5f);
    EXPECT(t.feet().x > 8.5f && t.feet().y < 0.03f);
    Sim u;
    u.face(1.5708f);  // look left: forward is now -X
    u.in.moveY = 1;
    u.run(6);
    EXPECT(u.feet().x < -6.5f && u.feet().x > -8.0f && u.head().x > -8.0f);  // wall of the grey building
}
static void roomScale() {
    Sim s;
    for (int i = 0; i < 90; ++i) { s.in.head.position.x += 0.01f; s.game.update(s.in, kDt); }
    EXPECT(std::fabs(s.head().x - 0.9f) < 0.02f && std::fabs(s.feet().x - 0.9f) < 0.05f);
    // Really walking into a wall must not put the head inside it.
    Sim t;
    t.face(1.5708f); t.in.moveY = 1; t.run(6); t.in.moveY = 0;
    for (int i = 0; i < 90; ++i) { t.in.head.position.x -= 0.01f; t.game.update(t.in, kDt); }
    EXPECT(t.head().x > -7.95f);
}
static void turning() {
    Sim s;
    s.in.head.position = {0.8f, 1.65f, 0.5f};
    s.run(0.3f);
    const Vec3 before = s.head();
    const float yaw = yawOf(s.game.player().head().rotation);
    s.in.turn = 1; s.run(0.5f); s.in.turn = 0; s.run(0.1f);
    EXPECT(length(s.head() - before) < 0.02f);
    EXPECT(std::fabs(angleDelta(yaw, yawOf(s.game.player().head().rotation)) + 0.5236f) < 0.01f);  // one 30 degree step right
}
static void jumpAndStance() {
    Sim s;
    s.in.jump = true;
    float top = 0;
    for (int i = 0; i < 90; ++i) { s.game.update(s.in, kDt); top = std::max(top, s.feet().y); }
    EXPECT(top > 0.35f && top < 0.65f);
    EXPECT(s.game.player().onGround());  // holding the button does not jump again
    s.in.jump = false;
    s.in.stance = true; s.run(0.1f); s.in.stance = false; s.run(1);
    EXPECT(s.game.player().stance() == Stance::Crouch && std::fabs(s.head().y - 1.05f) < 0.05f);
    s.in.stance = true; s.run(0.6f); s.in.stance = false; s.run(1);
    EXPECT(s.game.player().stance() == Stance::Prone && s.head().y < 0.45f && s.head().y > 0.3f);
    s.in.stance = true; s.run(0.1f); s.in.stance = false; s.run(1);
    EXPECT(s.game.player().stance() == Stance::Stand && std::fabs(s.head().y - 1.65f) < 0.05f);
}
static void grabAndThrow() {
    Sim s;
    s.in.head.position = {-1.5f, 1.6f, -1.55f};
    s.run(0.5f);
    const Vec3 can{-1.60f, 0.86f, -2.30f};
    s.moveHand(kRight, can + Vec3{0, 0.35f, 0}, 0.4f);
    s.moveHand(kRight, can, 0.3f);
    s.in.hands[1].grip = 1; s.run(0.1f);
    const BodyId held = s.game.player().hand(kRight).held;
    EXPECT(held != kNoBody);
    if (held == kNoBody) return;
    s.moveHand(kRight, {-1.4f, 1.3f, -1.95f}, 0.6f); s.run(0.3f);
    EXPECT(length(s.game.physics().pose(held).position - s.game.player().hand(kRight).pose.position) < 0.12f);
    s.slideHand(kRight, {0, 0.25f, -0.6f}, 0.12f);
    s.in.hands[1].grip = 0; s.game.update(s.in, kDt);
    const Vec3 v = s.game.physics().velocity(held);
    EXPECT(v.z < -3.0f && v.z > -8.0f && v.y > 0.8f);
    s.run(2);
    EXPECT(s.game.player().hand(kRight).held == kNoBody);
    EXPECT(s.game.physics().pose(held).position.z < -4.0f && s.game.physics().pose(held).position.y > -0.01f);
}
static void twoHands() {
    Sim s;
    s.in.head.position = {-2.72f, 1.5f, -3.55f};
    s.run(0.5f);
    const Vec3 crate{-2.72f, 0.755f, -4.25f};
    for (int i = 0; i < 2; ++i) s.moveHand(i, crate + Vec3{i ? 0.45f : -0.45f, 0.1f, 0.05f}, 0.3f);
    for (int i = 0; i < 2; ++i) s.moveHand(i, crate + Vec3{i ? 0.31f : -0.31f, 0.1f, 0.05f}, 0.3f);
    s.in.hands[0].grip = s.in.hands[1].grip = 1; s.run(0.1f);
    const BodyId a = s.game.player().hand(0).held, b = s.game.player().hand(1).held;
    EXPECT(a != kNoBody && a == b);
    if (a == kNoBody || a != b) return;
    const float y = s.game.physics().pose(a).position.y;
    for (int k = 0; k < 45; ++k) { for (auto& h : s.in.hands) h.pose.position.y += 0.4f / 45; s.game.update(s.in, kDt); }
    s.run(0.2f);
    EXPECT(s.game.physics().pose(a).position.y - y > 0.3f);
    s.in.hands[0].grip = 0; s.run(0.1f);
    EXPECT(s.game.player().hand(1).held == a);  // the other hand keeps it
}
static void ladder() {
    Sim s;
    // Walk to the foot of the ladder on the red building, then climb hand over hand.
    const float wall = -31.0f + 6 * kBayWidth;
    s.in.moveY = 1; s.run(2.5f); s.in.moveY = 0;
    s.in.moveX = -1; s.run(0.7f); s.in.moveX = 0;  // around the jeep
    s.in.moveY = 1; s.run(2.4f); s.in.moveY = 0; s.run(0.2f);
    s.face(1.5708f); s.in.moveY = 1; s.run(3.4f); s.in.moveY = 0; s.run(0.3f);
    std::printf("  at the wall: %.2f %.2f %.2f\n", s.feet().x, s.feet().y, s.feet().z);
    const Vec3 offset = Vec3{-9.6f, 1.65f, wall + 0.55f} - s.head();
    s.in.head.position = s.in.head.position + Vec3{offset.x, 0, offset.z};  // step over to it
    s.face(0);
    s.run(1.5f);
    EXPECT(std::fabs(s.head().x + 9.6f) < 0.3f);
    for (int pull = 0; pull < 34 && s.feet().y < 12.0f; ++pull) {
        const int h = pull & 1;
        const Vec3 eye = s.head();
        s.moveHand(h, {-9.6f + (h ? 0.1f : -0.1f), eye.y + 0.25f, wall + 0.17f}, 0.15f);
        s.in.hands[h].grip = 1; s.run(0.03f);
        EXPECT(s.game.player().hand(h).climbing);
        s.in.hands[1 - h].grip = 0;
        s.slideHand(h, {0, -0.55f, 0}, 0.3f);
    }
    std::printf("  climbed to %.2f m\n", s.feet().y);
    EXPECT(s.feet().y > 11.5f);
    // Over the parapet and onto the roof.
    for (int pull = 0; pull < 8 && s.feet().z > wall - 0.2f; ++pull) {
        const int h = pull & 1;
        s.moveHand(h, {-9.6f, std::min(s.head().y + 0.3f, 13.72f), wall - 0.08f}, 0.15f);
        s.in.hands[h].grip = 1; s.run(0.03f);
        s.in.hands[1 - h].grip = 0;
        s.slideHand(h, {0, -0.6f, 0}, 0.3f);
        s.run(0.6f);
    }
    s.in.hands[0].grip = s.in.hands[1].grip = 0;
    s.in.moveY = 1; s.run(1.0f); s.in.moveY = 0; s.run(1);
    std::printf("  ended at %.2f %.2f %.2f\n", s.feet().x, s.feet().y, s.feet().z);
    EXPECT(std::fabs(s.feet().y - 12.8f) < 0.1f && s.feet().z < wall - 0.5f);
}
static void barrierVault() {
    Sim s;
    s.in.moveX = -1; s.run(1.55f); s.in.moveX = 0;  // pass the table and crates on the left
    s.in.moveY = 1; s.run(8.0f); s.in.moveY = 0; s.run(0.3f);
    std::printf("  at the barrier: %.2f %.2f %.2f\n", s.feet().x, s.feet().y, s.feet().z);
    EXPECT(s.feet().z > -16.9f && s.feet().z < -16.2f);
    s.moveHand(1, {s.feet().x, 0.97f, -16.93f}, 0.3f);
    s.in.hands[1].grip = 1; s.run(0.05f);
    EXPECT(s.game.player().hand(1).climbing);
    s.slideHand(1, {0, -0.35f, 0.1f}, 0.3f);
    s.run(0.6f);
    s.in.hands[1].grip = 0;
    s.in.moveY = 1; s.run(0.8f);
    std::printf("  after the vault: %.2f %.2f %.2f\n", s.feet().x, s.feet().y, s.feet().z);
    EXPECT(s.feet().z < -17.4f);
}
// Remembers which room the game asked for.
struct RoomLink final : Link {
    uint32_t code = 111222;
    int moves = 0;
    LinkStatus status() const override { return LinkStatus::Connecting; }
    bool receive(Bytes*) override { return false; }
    void send(Bytes) override {}
    uint32_t room() const override { return code; }
    void setRoom(uint32_t c) override { code = c; ++moves; }
};
static void keypad() {
    RoomLink link;
    Game game;
    PlayerInput in;
    in.head.position = {0, 1.6f, 0};
    for (int i = 0; i < 2; ++i) in.hands[i] = {true, {{i ? 0.2f : -0.2f, 1.1f, -0.3f}, {}}, 0, 0};
    game.start(scene(), &link);
    uint32_t saved = 0;
    game.onRoomChanged = [&](uint32_t c) { saved = c; };
    const auto run = [&](float s) { for (int i = 0; i < int(s / kDt); ++i) game.update(in, kDt); };
    run(0.3f);
    in.head.position = {1.95f, 1.6f, -2.35f};  // step up to the keypad
    in.hands[1].grip = 1;                       // point: three fingers closed, index out
    // Hand roughly level, fingers forward and down onto the sloping keys.
    const Quat aim = normalize(Quat{std::sin(0.45f), 0, 0, std::cos(0.45f)});
    in.hands[1].pose.rotation = aim;
    const Vec3 reach = indexFingertip({{}, aim}, kRight, 1, 0);
    const auto press = [&](Key key) {
        for (int i = 0; i < Keypad::kCount; ++i) {
            if (Keypad::keyAt(i) != key) continue;
            const auto hover = [&](float above) {
                const Vec3 tip = Keypad::centerOf(i) + Keypad::facing() * above;
                return (inverse(game.player().rig()) * Pose{tip - reach, {}}).position;
            };
            const Vec3 from = in.hands[1].pose.position;
            for (int k = 1; k <= 12; ++k) { in.hands[1].pose.position = mix(from, hover(0.05f), k / 12.0f); game.update(in, kDt); }
            for (int k = 1; k <= 8; ++k) { in.hands[1].pose.position = hover(0.05f - 0.06f * k / 8.0f); game.update(in, kDt); }
            for (int k = 1; k <= 8; ++k) { in.hands[1].pose.position = hover(-0.01f + 0.06f * k / 8.0f); game.update(in, kDt); }
        }
    };
    in.hands[1].pose.position = {1.95f, 1.5f, -2.5f};
    run(0.5f);
    for (Key k : {Key::D4, Key::D8, Key::D2}) press(k);
    press(Key::Join);                          // too short: nothing happens
    EXPECT(link.moves == 0);
    press(Key::Clear);
    for (Key k : {Key::D4, Key::D8, Key::D2, Key::D1, Key::D9, Key::D3, Key::D7}) press(k);  // the seventh digit is ignored
    press(Key::Join);
    std::printf("  joined room %s\n", roomText(link.code).c_str());
    EXPECT(link.code == 482193 && link.moves == 1 && saved == 482193);
    press(Key::NewRoom);
    EXPECT(link.moves == 2 && link.code < kRoomCodes && saved == link.code);

    // Remembered between launches, and never nonsense.
    const std::string folder = std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "/tmp";
    std::remove((folder + "/room.txt").c_str());
    const uint32_t first = loadRoom(folder);
    EXPECT(first < kRoomCodes && loadRoom(folder) == first);
    saveRoom(folder, 7);
    EXPECT(loadRoom(folder) == 7 && roomText(7) == "000 007");
}
static void tooMuch() {
    Sim s;  // never more to draw than the renderer has room for
    size_t n = 0;
    for (const auto& l : s.game.drawList().shapes) n += l.size();
    std::printf("  %zu moving shapes\n", n);
    EXPECT(n > 100 && n < DrawList::kMaxInstances / 2);
    for (auto& h : s.in.hands) h.tracked = false;
    s.in.hands[0].grip = 1;
    s.run(0.5f);
    for (const auto& l : s.game.drawList().shapes)
        for (const Instance& i : l) for (const auto& r : i.rows) for (float v : r) EXPECT(std::isfinite(v));
}

// ---------------------------------------------------------------- the jeep

struct Driver : Sim {
    BodyId jeep() const { return game.propBody(kJeep); }
    Pose car() const { return game.physics().pose(jeep()); }
    Vec3 inCar(Vec3 v) const { return (car() * Pose{v, {}}).position; }
    PhysicsWorld::VehicleState state() const { return game.physics().vehicle(jeep()); }
    void walkToJeep() {
        in.moveY = 1; run(2.5f); in.moveY = 0;
        in.moveX = -1; run(0.62f); in.moveX = 0;
        in.moveY = 1; run(1.7f); in.moveY = 0; run(0.3f);
    }
    void getIn(Seat seat) {
        moveHand(1, inCar(seatHandle(seat)), 0.3f);
        in.hands[1].grip = 1; run(0.1f);
        in.hands[1].grip = 0; run(0.2f);
    }
    // A point on the steering wheel, as an angle: 0 is the right-hand side, a quarter turn is the top.
    Vec3 rim(float angle) const {
        const Pose w = Jeep::wheelPose(0);
        return inCar((w * Pose{{std::cos(angle) * Jeep::kWheelRadius, std::sin(angle) * Jeep::kWheelRadius, 0}, {}}).position);
    }
    void holdWheel(float left, float right) {
        moveHand(0, rim(left), 0.2f);
        moveHand(1, rim(right), 0.2f);
        in.hands[0].grip = in.hands[1].grip = 1;
        run(0.05f);
    }
    // Both hands go round together, like a real driver's. Clockwise is positive.
    void turnHands(float from0, float from1, float by, float seconds) {
        const int n = std::max(1, int(seconds / kDt));
        for (int i = 1; i <= n; ++i) {
            const float a = by * float(i) / float(n);
            in.hands[0].pose.position = (inverse(game.player().rig()) * Pose{rim(from0 - a), {}}).position;
            in.hands[1].pose.position = (inverse(game.player().rig()) * Pose{rim(from1 - a), {}}).position;
            game.update(in, kDt);
        }
    }
    void openRoad(float speed = 0) {  // the long straight south of town
        auto& physics = const_cast<PhysicsWorld&>(game.physics());
        physics.teleport(jeep(), {{80, 0.03f, 130}, yawRotation(1.5708f)});
        physics.setVelocity(jeep(), {-speed, 0, 0}, {});
        run(0.05f);
    }
};

static void getInAndOut() {
    Driver s;
    EXPECT(s.state().wheelsDown == 4 && s.game.physics().asleep(s.jeep()));
    s.walkToJeep();
    EXPECT(s.game.player().seat() == 0);
    s.getIn(Seat::Driver);
    EXPECT(s.game.player().seat() == uint8_t(Seat::Driver));
    EXPECT(length(s.head() - s.inCar(seatEyes(Seat::Driver))) < 0.03f);
    EXPECT(s.game.jeepLook().rpm > 500);  // engine running
    s.in.jump = true; s.run(0.05f); s.in.jump = false; s.run(0.5f);
    EXPECT(s.game.player().seat() == 0 && s.game.player().onGround());
    const Vec3 beside = (inverse(s.car()) * Pose{s.feet(), {}}).position;
    std::printf("  stepped out at %.2f %.2f %.2f beside the car\n", beside.x, beside.y, beside.z);
    EXPECT(std::fabs(beside.x) > 1.0f && std::fabs(beside.x) < 1.8f);
    EXPECT(s.game.jeepLook().rpm == 0);
    // From the far side too, as a passenger: nothing moves.
    s.run(0.5f);
    s.getIn(Seat::RearLeft);
    EXPECT(s.game.player().seat() == 0 || s.game.player().seat() == uint8_t(Seat::RearLeft));
}
static void steeringWheel() {
    Driver s;
    s.walkToJeep();
    s.getIn(Seat::Driver);
    s.openRoad();
    s.holdWheel(2.6f, 0.54f);  // ten to two
    EXPECT(std::fabs(s.game.jeepLook().wheel) < 0.01f);  // taking hold does not turn it
    s.turnHands(2.6f, 0.54f, 1.0f, 0.5f);
    std::printf("  hands went round 1.00 rad clockwise, the wheel %.2f\n", s.game.jeepLook().wheel);
    EXPECT(std::fabs(s.game.jeepLook().wheel - 1.0f) < 0.03f);
    // The drawn hand sits on the rim.
    const Vec3 shown = s.game.player().hand(0).shown.position;
    EXPECT(length(shown - s.rim(2.6f - 1.0f)) < 0.02f);
    // Let go with one hand, reach across, carry on: a full turn is easy.
    for (int k = 0; k < 9; ++k) {
        const int h = k & 1;
        s.in.hands[h].grip = 0; s.run(0.03f);
        s.moveHand(h, s.rim(2.6f), 0.15f);
        s.in.hands[h].grip = 1; s.run(0.03f);
        s.in.hands[1 - h].grip = 0; s.run(0.02f);
        for (int i = 1; i <= 30; ++i) {
            s.in.hands[h].pose.position = (inverse(s.game.player().rig()) * Pose{s.rim(2.6f - 1.2f * float(i) / 30), {}}).position;
            s.game.update(s.in, kDt);
        }
    }
    std::printf("  hand over hand: wheel at %.0f degrees\n", s.game.jeepLook().wheel * 57.3f);
    EXPECT(std::fabs(s.game.jeepLook().wheel - jeep::kMaxWheelTurn) < 0.01f);  // reached the stop
    // Standing still the wheel stays where it is put. Rolling, it straightens itself.
    s.in.hands[0].grip = s.in.hands[1].grip = 0;
    s.moveHand(0, s.inCar({-0.6f, 1.1f, 0}), 0.1f); s.moveHand(1, s.inCar({-0.1f, 1.1f, 0}), 0.1f);
    s.run(1);
    EXPECT(s.game.jeepLook().wheel > jeep::kMaxWheelTurn - 0.2f);
    s.in.hands[1].trigger = 0.5f; s.run(1.6f); s.in.hands[1].trigger = 0.1f;
    s.run(3.5f);
    std::printf("  after letting go while moving at %.1f m/s: %.0f degrees\n", s.state().speed, s.game.jeepLook().wheel * 57.3f);
    EXPECT(std::fabs(s.game.jeepLook().wheel) < 0.35f);
}
static void driving() {
    Driver s;
    s.walkToJeep();
    s.getIn(Seat::Driver);
    s.openRoad();
    s.holdWheel(2.6f, 0.54f);
    s.in.hands[1].trigger = 1;
    float to50 = 0;
    while (s.state().speed < 13.9f && to50 < 10) { s.run(kDt); to50 += kDt; }
    std::printf("  0 to 50 km/h in %.1f s\n", to50);
    EXPECT(to50 > 2.0f && to50 < 5.5f);
    EXPECT(std::fabs(s.car().position.z - 130) < 0.6f);  // hands still: it goes straight
    // You ride along exactly, and hands stay on the wheel.
    EXPECT(length(s.head() - s.inCar(seatEyes(Seat::Driver))) < 0.03f);
    EXPECT(length(s.game.player().hand(0).shown.position - s.rim(2.6f)) < 0.02f);
    // A little to the right: it turns right, and leans.
    s.in.hands[1].trigger = 0.2f;
    const float before = yawOf(s.car().rotation);
    s.turnHands(2.6f, 0.54f, 0.6f, 0.3f);
    s.run(1);
    EXPECT(angleDelta(before, yawOf(s.car().rotation)) < -0.15f);
    EXPECT(rotate(s.car().rotation, {0, 1, 0}).y > 0.97f);
    s.in.hands[1].trigger = 0; s.in.hands[0].trigger = 1;
    float stop = 0; const Vec3 at = s.car().position;
    while (std::fabs(s.state().speed) > 0.2f && stop < 8) { s.run(kDt); stop += kDt; }
    std::printf("  then stopped in %.1f m\n", length(s.car().position - at));
    EXPECT(length(s.car().position - at) < 18);
    // Reverse only from a standstill.
    s.run(0.3f); s.in.hands[0].trigger = 0;
    s.in.stance = true; s.run(0.05f); s.in.stance = false;
    s.in.hands[1].trigger = 0.6f; s.run(1.5f);
    EXPECT(s.state().speed < -1.0f && s.game.jeepLook().gear == -1);
    // Cannot jump out while moving.
    s.in.hands[1].trigger = 1; s.run(1);
    s.in.jump = true; s.run(0.05f); s.in.jump = false;
    EXPECT(s.game.player().seat() == uint8_t(Seat::Driver));
}
static void roughDriving() {
    Driver s;
    s.walkToJeep();
    s.getIn(Seat::Driver);
    // Full lock at 60 km/h: it slides, it does not roll over.
    s.openRoad(17);
    s.in.moveX = 1; s.run(2.0f); s.in.moveX = 0;
    const float upright = rotate(s.car().rotation, {0, 1, 0}).y;
    std::printf("  full lock at 60 km/h: upright %.2f, slip %.2f\n", upright, s.state().slip);
    EXPECT(upright > 0.9f);
    // Up a kerb at low speed.
    auto& physics = const_cast<PhysicsWorld&>(s.game.physics());
    physics.teleport(s.jeep(), {{0, 0.03f, 20}, yawRotation(-1.0f)});
    physics.setVelocity(s.jeep(), {}, {});
    s.in.hands[1].trigger = 0.5f;
    for (int i = 0; i < 400 && s.car().position.x > -5.6f; ++i) s.run(kDt);
    EXPECT(s.car().position.x > 5.5f);
    // Into a wall at speed: it stops outside the building and stays on the map.
    physics.teleport(s.jeep(), {{0, 0.03f, 40}, yawRotation(1.5708f)});
    physics.setVelocity(s.jeep(), {-15, 0, 0}, {});
    s.in.hands[1].trigger = 0;
    s.run(2);
    std::printf("  after hitting the wall at 15 m/s: x %.2f, upright %.2f\n", s.car().position.x, rotate(s.car().rotation, {0, 1, 0}).y);
    EXPECT(s.car().position.x > -7.5f && s.car().position.y > -0.3f && s.car().position.y < 1.5f);
    // Put on its roof, it rights itself once the driver has waited a moment.
    physics.teleport(s.jeep(), {{0, 1.9f, 110}, normalize(Quat{0, 0, 1, 0.02f})});
    physics.setVelocity(s.jeep(), {}, {});
    s.run(0.5f);
    s.run(6);
    EXPECT(rotate(s.car().rotation, {0, 1, 0}).y > 0.97f && s.state().wheelsDown == 4);
    // Up into the hills: the ground there is real.
    physics.teleport(s.jeep(), {{-420, 40, -420}, yawRotation(0.785f)});
    physics.setVelocity(s.jeep(), {}, {});
    s.run(6);
    std::printf("  in the hills: height %.1f m, wheels down %d\n", s.car().position.y, s.state().wheelsDown);
    EXPECT(s.car().position.y > 1.0f && s.state().wheelsDown >= 3);
}

static void crashing() {
    Driver s;
    s.walkToJeep();
    s.getIn(Seat::Driver);
    auto& physics = const_cast<PhysicsWorld&>(s.game.physics());
    const auto ram = [&](float speed) {  // head-on into the wall of the grey building on the left
        physics.teleport(s.jeep(), {{2, 0.03f, 0}, yawRotation(1.5708f)});
        physics.setVelocity(s.jeep(), {-speed, 0, 0}, {});
        s.run(1.5f);
        s.in.hands[0].trigger = 1; s.run(1.0f); s.in.hands[0].trigger = 0;
    };
    const SoftBody& metal = physics.metal(s.jeep());
    ram(3.0f);
    const float tap = s.game.carDamage().worst;
    EXPECT(tap < 0.14f && s.game.carDamage().engine > 0.9f);  // a nudge at walking pace
    EXPECT(!metal.awake());  // and it costs nothing once it is over
    ram(12);
    const CarDamage once = s.game.carDamage();
    float front = 0, back = 0;
    for (size_t n = 0; n < metal.cage().nodes.size(); ++n) {
        const float z = metal.cage().nodes[n].rest.z;
        if (z < -1.5f) front = std::max(front, metal.moved(n).z);
        if (z > 0.8f) back = std::max(back, length(metal.moved(n)));
    }
    std::printf("  a 3 m/s nudge: %.2f m, then 12 m/s: nose pushed back %.2f m, tail moved %.2f m, engine %.0f%%\n", tap, front, back, once.engine * 100);
    EXPECT(front > 0.20f && back < 0.05f && once.engine < 1);  // it crumples where it was hit
    EXPECT(s.game.effects().count() > 5);
    for (int i = 0; i < 4; ++i) ram(15);
    std::printf("  after four more at 15 m/s: engine %.0f%%, worst %.2f m\n", s.game.carDamage().engine * 100, s.game.carDamage().worst);
    EXPECT(s.game.carDamage().engine < 0.35f);
    for (size_t n = 0; n < metal.cage().nodes.size(); ++n) EXPECT(length(metal.moved(n)) < 1.4f);
    // It still limps along, slowly.
    s.openRoad();
    s.in.hands[1].trigger = 1; s.run(4);
    std::printf("  a wreck reaches %.1f m/s in 4 s\n", s.state().speed);
    EXPECT(s.state().speed > 1.0f && s.state().speed < 11);
    s.in.hands[1].trigger = 0; s.in.hands[0].trigger = 1; s.run(5); s.in.hands[0].trigger = 0;
    size_t shapes = 0;
    for (const auto& l : s.game.drawList().shapes) shapes += l.size();
    std::printf("  wreck and effects: %zu shapes, %zu puffs\n", shapes, s.game.drawList().puffs.size());
    EXPECT(shapes < DrawList::kMaxInstances && s.game.drawList().puffs.size() <= DrawList::kMaxPuffs);
    // Get out, put a wrench in a hand, and work on the bonnet.
    s.in.jump = true; s.run(0.05f); s.in.jump = false; s.run(0.5f);
    EXPECT(s.game.player().seat() == 0);
    const BodyId wrench = s.game.propBody(11);
    s.moveHand(1, s.inCar({-1.1f, 1.1f, -0.3f}), 0.3f);
    physics.teleport(wrench, {s.game.player().hand(1).pose.position, {}});
    s.in.hands[1].grip = 1; s.run(0.1f);
    EXPECT(s.game.player().hand(1).held == wrench);
    float worked = 0;
    for (; worked < 60 && metal.isDented(); worked += 0.5f) {
        s.moveHand(1, s.inCar({-0.95f, 1.0f, -0.55f}), 0.25f);
        s.moveHand(1, s.inCar({-0.95f, 1.15f, -0.25f}), 0.25f);
    }
    std::printf("  mended in %.0f s of work\n", worked);
    EXPECT(!metal.isDented() && worked > 4 && worked < 40);
}
static void kerbsDoNotDent() {
    Driver s;
    s.walkToJeep();
    s.getIn(Seat::Driver);
    auto& physics = const_cast<PhysicsWorld&>(s.game.physics());
    physics.teleport(s.jeep(), {{0, 0.03f, 26}, yawRotation(1.0f)});
    s.in.hands[1].trigger = 0.45f;
    for (int i = 0; i < 400 && s.car().position.x > -5.6f; ++i) s.run(kDt);
    const SoftBody& metal = physics.metal(s.jeep());
    if (metal.isDented()) {
        size_t worst = 0;
        for (size_t n = 0; n < metal.cage().nodes.size(); ++n) if (length(metal.moved(n)) > length(metal.moved(worst))) worst = n;
        const Vec3 at = metal.cage().nodes[worst].rest, c = s.car().position;
        std::printf("  dented %.3f m at %.2f %.2f %.2f, car at %.1f %.1f\n", length(metal.moved(worst)), at.x, at.y, at.z, c.x, c.z);
    }
    EXPECT(!physics.metal(s.jeep()).isDented());
}
// Coming to rest against something must end the crash, even with the engine pushing.
static void leaning() {
    Driver s;
    s.walkToJeep();
    s.getIn(Seat::Driver);
    auto& physics = const_cast<PhysicsWorld&>(s.game.physics());
    for (const bool backwards : {false, true}) {
        physics.setMetal(s.jeep(), {});
        physics.teleport(s.jeep(), {{2, 0.03f, 0}, yawRotation(backwards ? -1.5708f : 1.5708f)});
        physics.setVelocity(s.jeep(), {-7, 0, 0}, {});
        s.in.hands[1].trigger = backwards ? 0 : 0.6f;
        s.run(6);
        const uint32_t version = physics.metal(s.jeep()).version();
        s.run(2);
        std::printf("  leaning %s: awake %d, dented %d, changed %u times more\n", backwards ? "backwards" : "forwards", physics.metal(s.jeep()).awake(), physics.metal(s.jeep()).isDented(), physics.metal(s.jeep()).version() - version);
        EXPECT(!physics.metal(s.jeep()).awake() && physics.metal(s.jeep()).isDented() && physics.metal(s.jeep()).version() == version);
    }
    // And against furniture: the table by the start.
    physics.setMetal(s.jeep(), {});
    s.in.hands[1].trigger = 0;
    physics.teleport(s.jeep(), {{0.1f, 0.03f, -8}, {}});
    physics.setVelocity(s.jeep(), {0, 0, 7}, {});
    s.run(1); s.in.hands[0].trigger = 1; s.run(4);
    const uint32_t version = physics.metal(s.jeep()).version();
    s.run(3);
    std::printf("  backed into the table at 7 m/s: %.2f m\n", s.game.carDamage().worst);
    EXPECT(physics.metal(s.jeep()).version() == version);
}
// Both cars give way, the parked one is shoved along, and afterwards neither costs anything.
static void carIntoCar() {
    Driver s;
    s.walkToJeep();
    s.getIn(Seat::Driver);
    auto& physics = const_cast<PhysicsWorld&>(s.game.physics());
    constexpr size_t kParked = 19;
    EXPECT(ravenCityProps()[kParked].kind == PropKind::Sedan);
    const BodyId parked = s.game.propBody(kParked);
    const Pose stood = physics.pose(parked);
    EXPECT(physics.asleep(parked) && physics.crumpleMicroseconds() == 0);
    physics.teleport(s.jeep(), {stood.position + Vec3{0, 0.02f, 9}, {}});
    physics.setVelocity(s.jeep(), {0, 0, -14}, {});
    s.run(3);
    const float moved = length(physics.pose(parked).position - stood.position);
    std::printf("  jeep into a parked car at 50 km/h: jeep %.2f m, parked car %.2f m crushed and shoved %.1f m\n", s.game.carDamage(0).worst, s.game.carDamage(1).worst, moved);
    EXPECT(s.game.carDamage(0).worst > 0.1f && s.game.carDamage(1).worst > 0.1f && moved > 0.5f);
    s.run(4);
    EXPECT(!physics.metal(parked).awake() && !physics.metal(s.jeep()).awake() && physics.crumpleMicroseconds() == 0);
}
// Every parked car stands free of the scenery, on its wheels.
static void parkedCars() {
    Sim s;
    s.run(2);
    for (size_t i = 0; i < ravenCityProps().size(); ++i) {
        if (!isCar(ravenCityProps()[i].kind)) continue;
        const Pose home = ravenCityProps()[i].home, now = s.game.physics().pose(s.game.propBody(i));
        const float off = length(now.position - home.position), up = rotate(now.rotation, {0, 1, 0}).y;
        if (off > 0.12f || up < 0.99f || s.game.physics().metal(s.game.propBody(i)).isDented()) std::printf("  car %zu moved %.2f m, up %.2f\n", i, off, up);
        EXPECT(off < 0.12f && up > 0.99f && !s.game.physics().metal(s.game.propBody(i)).isDented());
    }
}
struct Shooter : Sim {
    PhysicsWorld& physics() { return const_cast<PhysicsWorld&>(game.physics()); }
    size_t prop = 0;
    int hand = 1;
    const Gun& gun() const { for (const Gun& g : game.guns()) if (g.prop == prop) return g; return game.guns()[0]; }
    const GunSpec& spec() const { return gunSpec(gun().kind); }
    GunState state() { return GunState::of(game.online().state(prop)); }
    Vec3 onGun(Vec3 v) const { return (game.propPose(prop) * Pose{v, {}}).position; }
    Vec3 tracking(Vec3 world) const { return (inverse(game.player().rig()) * Pose{world, {}}).position; }
    void take(size_t which) {
        prop = which;
        const Vec3 lies = onGun(spec().grip);
        physics().setWalkerFeet({lies.x + 0.75f, 0, lies.z});
        run(0.2f);
        moveHand(1, lies, 0.3f);
        in.hands[1].grip = 1; run(0.1f);
    }
    void stand(Vec3 feet) { physics().setWalkerFeet(feet); run(0.3f); }
    // Points the gun from eye height at something, and lets it settle.
    void aim(Vec3 at, float seconds = 0.3f) {
        const Vec3 hold = head() + Vec3{0.05f, -0.10f, -0.35f};
        for (int i = 0, n = int(seconds / kDt); i < n; ++i) {
            const Vec3 to = normalize(at - onGun(spec().muzzle) + Vec3{0, 0, 0});
            const Quat turn = yawRotation(std::atan2(-to.x, -to.z)) * Quat{std::sin(std::asin(to.y) * 0.5f), 0, 0, std::cos(std::asin(to.y) * 0.5f)};
            in.hands[hand].pose = inverse(game.player().rig()) * Pose{hold, turn * conjugate(handToGun())};
            game.update(in, kDt);
        }
    }
    void pull(float seconds) { in.hands[hand].trigger = 1; run(seconds); in.hands[hand].trigger = 0; run(0.05f); }
    void other(Vec3 world, float seconds = 0.25f) { moveHand(1 - hand, world, seconds); }
    Vec3 pouch() const { const Vec3 h = head(); return {h.x - 0.13f, h.y - 0.66f, h.z - 0.05f}; }
};
static size_t gunNumber(GunKind kind) { for (size_t i = 0; i < ravenCityProps().size(); ++i) if (isGun(ravenCityProps()[i].kind) && gunOf(ravenCityProps()[i].kind) == kind) return i; return 0; }
// Pick up a rifle, hit a steel plate, empty it, change the magazine and work the bolt.
static void rifle() {
    Shooter s;
    s.take(gunNumber(GunKind::Rifle));
    EXPECT(s.gun().hand == 1 && s.game.player().hand(1).held == s.game.propBody(s.prop) && s.state().rounds == 30 && s.state().chambered);
    EXPECT(length(s.onGun(s.spec().grip) - s.game.player().hand(1).pose.position) < 0.01f);
    s.stand({3.2f, 0, 3});  // the board is in the way from the middle of the road
    const Vec3 plate = kTargets[2] + Vec3{0, kPlateHeight, 0};
    s.aim(plate);
    s.pull(0.02f); s.run(0.25f);
    EXPECT(s.state().rounds == 29 && s.game.targets()[2].lean > 0.5f);  // one round, straight into it 23 m away
    s.run(4);
    EXPECT(s.game.targets()[2].lean < 0.05f);
    // Held down, it climbs; a second hand on the fore-end holds it better.
    float climb[2];
    for (const bool both : {false, true}) {
        s.aim({0, 1.5f, -60});
        if (both) { s.other(s.onGun(s.spec().fore)); s.in.hands[0].grip = 1; s.run(0.1f); EXPECT(s.gun().support == 0); }
        s.in.hands[1].trigger = 1;
        climb[both] = 0;
        for (int i = 0; i < 36; ++i) { s.run(kDt); climb[both] = std::max(climb[both], s.gun().climb); }
        s.in.hands[1].trigger = 0; s.run(0.3f);
    }
    std::printf("  muzzle climb: %.1f degrees with one hand, %.1f with two; %zu bullet holes\n", climb[0] * 57.3f, climb[1] * 57.3f, s.game.holes());
    EXPECT(climb[0] > 0.05f && climb[1] < 0.55f * climb[0] && s.game.holes() > 3);
    s.pull(4);
    EXPECT(s.state().rounds == 0 && !s.state().chambered && s.gun().bolt > 0.95f);
    const size_t flying = s.game.bullets().size();
    s.pull(0.2f);
    EXPECT(s.game.bullets().size() <= flying);  // only a click
    s.in.hands[0].grip = 0;
    s.in.reload = true; s.run(0.1f); s.in.reload = false; s.run(0.1f);
    EXPECT(s.state().magazine);  // Y belongs to the left hand
    const float tall = s.head().y;
    s.in.stance = true; s.run(0.1f); s.in.stance = false; s.run(0.3f);
    EXPECT(!s.state().magazine && std::fabs(s.head().y - tall) < 0.02f);  // B, and we do not crouch
    s.in.handbrake = true; s.run(0.1f); s.in.handbrake = false; s.run(0.6f);
    EXPECT(s.head().y < tall - 0.2f);  // the stick click does that
    s.in.handbrake = true; s.run(0.1f); s.in.handbrake = false; s.run(0.6f);
    s.other(s.pouch()); s.in.hands[0].grip = 1; s.run(0.1f);
    s.in.hands[0].pose.rotation = {0.70710678f, 0, 0, 0.70710678f};  // thumb up
    for (int i = 0; i < 30; ++i) { s.other(s.onGun(s.spec().well) - Vec3{0, 0.05f, 0}, 0.02f); if (s.state().magazine) break; }
    EXPECT(s.state().magazine && s.state().rounds == 30 && !s.state().chambered);
    s.in.hands[0].grip = 0; s.run(0.1f);
    s.other(s.onGun(s.spec().bolt)); s.in.hands[0].grip = 1; s.run(0.1f);
    EXPECT(s.gun().boltHand == 0);
    s.slideHand(0, {0, 0, 0.09f}, 0.2f); s.in.hands[0].grip = 0; s.run(0.2f);
    EXPECT(s.state().chambered && s.state().rounds == 29 && s.gun().bolt < 0.1f);
    s.pull(0.02f);
    EXPECT(s.state().rounds == 28);
    // Let go against your chest: it goes on your back, and comes along.
    s.moveHand(1, s.head() + Vec3{0.1f, -0.35f, -0.2f}, 0.3f);
    s.in.hands[1].grip = 0; s.run(0.5f);
    EXPECT(s.gun().hand < 0 && length(s.game.propPose(s.prop).position - s.head()) < 0.75f);
    s.in.moveY = 1; s.run(1.5f); s.in.moveY = 0; s.run(0.2f);
    EXPECT(length(s.game.propPose(s.prop).position - s.head()) < 0.75f);
    // And over the shoulder back into the hand. At arm's length it drops.
    s.moveHand(1, s.onGun(s.spec().grip), 0.3f); s.in.hands[1].grip = 1; s.run(0.1f);
    EXPECT(s.gun().hand == 1 && s.state().rounds == 28);
    s.moveHand(1, s.head() + Vec3{0.3f, -0.3f, -0.75f}, 0.3f); s.in.hands[1].grip = 0; s.run(1.5f);
    EXPECT(s.game.propPose(s.prop).position.y < 0.3f);
}
static void shotgun() {
    Shooter s;
    s.take(gunNumber(GunKind::Shotgun));
    s.stand({0, 0, 3});
    s.aim({0, 0.9f, -20});
    s.other(s.onGun(s.spec().fore)); s.in.hands[0].grip = 1; s.run(0.1f);
    s.pull(0.02f);
    EXPECT(s.state().rounds == 6 && !s.state().chambered && s.game.holes() > 3);
    s.pull(0.1f);
    EXPECT(s.state().rounds == 6);  // not until it is pumped
    s.slideHand(0, {0, 0, 0.09f}, 0.12f); s.slideHand(0, {0, 0, -0.09f}, 0.12f); s.run(0.05f);
    EXPECT(s.state().chambered && s.state().rounds == 5);
    s.in.hands[0].grip = 0; s.run(0.05f);
    s.other(s.pouch()); s.in.hands[0].grip = 1; s.run(0.1f);
    s.in.hands[0].pose.rotation = {0.70710678f, 0, 0, 0.70710678f};
    for (int i = 0; i < 30 && s.state().rounds == 5; ++i) s.other(s.onGun(s.spec().well) - Vec3{0, 0.05f, 0}, 0.02f);
    EXPECT(s.state().rounds == 6);
}
// A pistol knocks the cans off the table and goes in its holster.
static void pistol() {
    Shooter s;
    s.take(gunNumber(GunKind::Pistol));
    s.stand({-1.6f, 0, 1.5f});
    constexpr size_t kCan = 2;
    const Vec3 stood = s.game.propPose(kCan).position;
    s.aim(stood); s.pull(0.02f); s.run(1.5f);
    std::printf("  can flew %.1f m\n", length(s.game.propPose(kCan).position - stood));
    EXPECT(length(s.game.propPose(kCan).position - stood) > 0.5f && s.state().rounds == 14);
    s.moveHand(1, s.head() + Vec3{0.25f, -0.70f, 0}, 0.3f); s.in.hands[1].grip = 0; s.run(0.4f);
    const Vec3 hip = s.game.propPose(s.prop).position - s.head();
    EXPECT(hip.y < -0.5f && hip.x > 0.05f && s.game.physics().velocity(s.game.propBody(s.prop)).y > -0.1f);
}
struct Grenadier : Shooter {
    size_t mine(int which) const { return grenadeOf(0, which); }
    uint8_t stateOf(int which) { return game.online().state(mine(which)); }
    void grab(int which, int h = 1) {
        moveHand(h, game.chestPose(which).position, 0.3f);
        in.hands[h].grip = 1; run(0.1f);
    }
    void finger(int h = 1) { in.hands[h].trigger = 1; run(0.05f); in.hands[h].trigger = 0; run(0.05f); }
    // An overarm throw: back, and forward fast.
    void toss(int h, float speed) {
        moveHand(h, head() + Vec3{0.15f, 0, -0.10f}, 0.3f);
        const Vec3 way = Vec3{0, 0.5f, -0.87f} * (speed * kDt);
        for (int i = 0; i < int(0.45f / (speed * kDt)); ++i) { in.hands[h].pose.position = in.hands[h].pose.position + way; game.update(in, kDt); }
        in.hands[h].grip = 0; game.update(in, kDt);
    }
};
// Off the chest, pin out, thrown: it bounces, rolls, and goes off when the fuse is up.
static void grenades() {
    Grenadier s;
    s.stand({0, 0, -16});
    EXPECT(s.stateOf(0) == kReady && s.stateOf(1) == kReady && s.stateOf(2) == kReady);
    s.grab(0);
    EXPECT(s.game.player().hand(1).held == s.game.propBody(s.mine(0)) && s.stateOf(0) == kPinIn);
    EXPECT(length(s.game.propPose(s.mine(0)).position - s.game.player().hand(1).pose.position) < 0.08f);
    s.run(5);
    EXPECT(s.stateOf(0) == kPinIn);  // harmless until the pin is out
    s.finger();
    EXPECT(s.stateOf(0) == kPinOut);
    s.run(5);
    EXPECT(s.stateOf(0) == kPinOut);  // and for as long as you hold the lever
    const Vec3 from = s.head();
    s.toss(1, 6.5f);
    EXPECT(s.stateOf(0) == kLit);
    float took = 0, highest = 0;
    Vec3 last;
    while (s.stateOf(0) == kLit && took < 6) { last = s.game.propPose(s.mine(0)).position; highest = std::max(highest, last.y); s.run(kDt); took += kDt; }
    std::printf("  thrown %.1f m, %.1f m high, went off after %.2f s; %zu pieces and puffs\n", length(flat(last - from)), highest, took, s.game.effects().count());
    EXPECT(std::fabs(took - kFuse) < 0.1f && length(flat(last - from)) > 9 && length(flat(last - from)) < 40 && last.y < 0.4f);
    EXPECT(s.game.effects().count() > 60 && s.game.scorches() == 1 && s.stateOf(0) == kRefilling);
    size_t n = s.game.drawList().puffs.size();
    EXPECT(n > 20 && n <= DrawList::kMaxPuffs);
    s.run(kRefillSeconds + 0.5f);
    EXPECT(s.stateOf(0) == kReady);
    // With the left hand, and the pin pulled by the right.
    s.grab(1, 0);
    EXPECT(s.stateOf(1) == kPinIn);
    s.moveHand(0, s.head() + Vec3{-0.05f, -0.25f, -0.35f}, 0.3f);
    s.moveHand(1, (s.game.propPose(s.mine(1)) * Pose{{0, 0.05f, 0}, {}}).position, 0.2f);
    s.in.hands[1].grip = 1; s.run(0.1f);
    EXPECT(s.stateOf(1) == kPinOut && s.game.player().hand(1).held == kNoBody);
    s.in.hands[1].grip = 0;
    s.in.hands[0].grip = 0; s.run(0.1f);  // simply dropped, and that is enough to light it
    EXPECT(s.stateOf(1) == kLit);
}
// A grenade beside a parked car bends it in on that side and shifts it; a tin can goes flying; a wall shields.
static void blastForces() {
    Grenadier s;
    PhysicsWorld& p = s.physics();
    const size_t sedan = 19;
    const Vec3 was = p.pose(s.game.propBody(sedan)).position;
    const auto worst = [&](size_t car) { float w = 0; const SoftBody& m = p.metal(s.game.propBody(car)); for (size_t i = 0; i < m.cage().nodes.size(); ++i) w = std::max(w, length(m.moved(i))); return w; };
    BlastNet b;
    b.position = was + Vec3{-1.5f, 0.1f, 0};
    const Vec3 can = b.position + Vec3{0, 0.1f, 2.0f};
    p.teleport(s.game.propBody(1), {can, {}});
    EXPECT(blastProp(p, s.game.propBody(sedan), PropKind::Sedan, b) && blastProp(p, s.game.propBody(1), PropKind::Can, b));
    EXPECT(length(p.velocity(s.game.propBody(1))) > 5);
    s.run(1.5f);
    const float grenade = worst(sedan);
    b.kind = BlastKind::Rocket;
    blastProp(p, s.game.propBody(sedan), PropKind::Sedan, b);
    float highest = 0;
    for (int i = 0; i < 180; ++i) { s.run(kDt); highest = std::max(highest, p.pose(s.game.propBody(sedan)).position.y); }
    std::printf("  a grenade bends a car %.2f m, a rocket %.2f m, throws it %.2f m along and %.2f m up\n", grenade, worst(sedan), length(flat(p.pose(s.game.propBody(sedan)).position - was)), highest);
    EXPECT(grenade > 0.08f && grenade < 0.3f && worst(sedan) > 0.35f && worst(sedan) < 0.9f && highest > 0.05f && highest < 3);
    EXPECT(length(flat(p.pose(s.game.propBody(sedan)).position - was)) > 0.05f);  // the kerb is in the way
    EXPECT(p.pose(s.game.propBody(sedan)).position.y > -0.5f);
    // Behind a house: nothing.
    const Vec3 far = {41.0f, 0.28f, -8.0f};
    b.position = {41.0f, 0.3f, 0.5f};
    const Vec3 v0 = p.velocity(s.game.propBody(14));
    const bool reached = blastProp(p, s.game.propBody(14), PropKind::Crate, b);
    std::printf("  through the warehouse wall: %s\n", reached ? "felt" : "nothing");
    EXPECT(length(p.pose(s.game.propBody(14)).position - far) < 0.5f && length(p.velocity(s.game.propBody(14)) - v0) < 12);
    EXPECT(blastShare(blastSpec(BlastKind::Grenade), 1) == 1 && blastShare(blastSpec(BlastKind::Grenade), 9.1f) == 0 && blastShare(blastSpec(BlastKind::Grenade), 5) < 0.6f);
}
// How much light gets from one place to another through the smoke that is drawn, leaving out its lumps.
static float clearBetween(const DrawList& d, Vec3 a, Vec3 b) {
    constexpr int kSteps = 400;
    const float step = length(b - a) / kSteps;
    float sum = 0;
    for (int i = 0; i < kSteps; ++i) {
        const Vec3 p = mix(a, b, (float(i) + 0.5f) / kSteps);
        const auto body = [&](Vec3 at, float radius) { const Vec3 q = (p - at) * (1 / radius); return std::max(0.0f, 1 - dot(q, q)); };
        for (const SmokeVolume& v : d.volumes)
            for (int k = v.first; k < v.first + v.count; ++k) sum += d.parcels[size_t(k)].thick * v.fade * body(d.parcels[size_t(k)].at, d.parcels[size_t(k)].radius) * 0.6f * step;
        for (const Puff& f : d.puffs)
            if (!f.shape[1]) sum -= std::log(1 - std::min(float(f.color[3]) / 255, 0.985f)) * 1.5f / f.size * body({f.center[0], f.center[1], f.center[2]}, f.size) * 0.6f * step;
    }
    return std::exp(-sum);
}
static void smokeScreen() {
    Grenadier s;
    s.stand({0, 0, -16});
    s.grab(2);
    EXPECT(s.stateOf(2) == kPinIn);
    s.finger();
    s.toss(1, 3.0f);
    s.run(kSmokeFuse + 0.3f);
    EXPECT(s.stateOf(2) == kSmoking);
    s.run(5);
    const Vec3 at = s.game.propPose(s.mine(2)).position;
    s.stand({at.x, 0, at.z + 9});
    EXPECT(s.game.drawList().volumes.size() >= 1 && s.game.drawList().parcels.size() >= 12);
    EXPECT(cloudHides(at + Vec3{-12, 1.6f, 0}, at + Vec3{12, 1.6f, 0}, at, 1) && !cloudHides(at + Vec3{-12, 1.6f, 7}, at + Vec3{12, 1.6f, 7}, at, 1));
    // What is drawn agrees with what the bots can see through.
    const auto across = [&](float beside, float high) { return clearBetween(s.game.drawList(), at + Vec3{-12, high, beside}, at + Vec3{12, high, beside}); };
    const float through = across(0, 1.6f), past = across(7, 1.6f), low = across(1.5f, 0.4f);
    s.stand({at.x, 0, at.z}); s.run(0.3f);
    const float inside = clearBetween(s.game.drawList(), s.head(), s.head() + Vec3{0, 0, -4});
    std::printf("  smoke: %.4f of the light gets through the middle, %.4f near the ground, %.2f past it; 4 m from inside %.3f\n", through, low, past, inside);
    EXPECT(through < 0.01f && low < 0.03f && past > 0.9f && inside < 0.05f);
    s.run(kSmokeSeconds);
    EXPECT(s.stateOf(2) != kSmoking && across(0, 1.6f) > 0.99f);
}
static void rocketLauncher() {
    Grenadier s;
    for (size_t i = 0; i < ravenCityProps().size(); ++i)  // they lie where they were put, not on the floor
        if (ravenCityProps()[i].kind == PropKind::Launcher) EXPECT(length(s.game.propPose(i).position - ravenCityProps()[i].home.position) < 0.05f);
    s.take(gunNumber(GunKind::Launcher));
    EXPECT(s.gun().hand == 1 && s.state().chambered);
    s.stand({3.2f, 0, -60});
    const size_t car = 26;  // the sedan at z -84
    const Vec3 parked = s.game.propPose(car).position;
    s.aim(parked + Vec3{0, 0.7f, 0}, 0.5f);
    s.pull(0.02f);
    EXPECT(!s.state().chambered && s.game.rockets().size() == 1);
    float took = 0;
    while (!s.game.rockets().empty() && took < 3) { s.run(kDt); took += kDt; }
    float worst = 0;
    const SoftBody& metal = s.physics().metal(s.game.propBody(car));
    for (size_t i = 0; i < metal.cage().nodes.size(); ++i) worst = std::max(worst, length(metal.moved(i)));
    std::printf("  24 m in %.2f s; the car is bent %.2f m; %zu puffs, %zu parcels of smoke\n", took, worst, s.game.drawList().puffs.size(), s.game.drawList().parcels.size());
    EXPECT(took > 0.15f && took < 0.8f && worst > 0.3f && s.game.drawList().puffs.size() > 20 && s.game.drawList().parcels.size() > 30);
    s.pull(0.05f);
    EXPECT(s.game.rockets().empty());  // empty: a click
    // Another rocket from the belt, pushed in at the front.
    s.aim({3.2f, 1.5f, -100}, 0.3f);
    s.other(s.pouch()); s.in.hands[0].grip = 1; s.run(0.1f);
    for (int i = 0; i < 40 && !s.state().chambered; ++i) s.other(s.onGun(s.spec().well), 0.03f);
    EXPECT(s.state().chambered);
    s.in.hands[0].grip = 0; s.run(0.3f);
    // Two into the helicopter, and it will not fly again.
    s.physics().teleport(s.game.propBody(kHeli), {{3.2f, 0.03f, -95}, yawRotation(1.57f)});
    for (int shot = 0; shot < 2; ++shot) {
        if (shot) {
            s.aim({3.2f, 1.5f, -100}, 0.3f);
            s.other(s.pouch()); s.in.hands[0].grip = 1; s.run(0.1f);
            for (int i = 0; i < 40 && !s.state().chambered; ++i) s.other(s.onGun(s.spec().well), 0.03f);
            s.in.hands[0].grip = 0; s.run(1.0f);
        }
        s.aim(s.game.propPose(kHeli).position + Vec3{0, 1.2f, 0}, 0.5f);
        s.pull(0.02f); s.run(1);
        std::printf("  helicopter after %d: %.0f%% worn\n", shot + 1, s.game.online().wear(true) * 100);
    }
    EXPECT(s.game.online().wear(true) > 0.99f);
}

struct Tanker : Sim {
    BodyId body() const { return game.propBody(kTank); }
    PhysicsWorld& physics() { return const_cast<PhysicsWorld&>(game.physics()); }
    Pose pose() const { return game.propPose(kTank); }
    Seat seat() const { return Seat(game.player().seat()); }
    void getIn(Seat s) {
        physics().setWalkerFeet((pose() * Pose{seatExit(s), {}}).position);
        run(0.3f);
        moveHand(1, (pose() * Pose{seatHandle(s), {}}).position, 0.3f);
        in.hands[1].grip = 1; run(0.1f);
        in.hands[1].grip = 0; run(0.2f);
    }
    Pose space() { return game.online().seatSpace(seat()); }
    Vec3 inSeat(Vec3 v) { return (space() * Pose{v, {}}).position; }
    void reach(int h, Vec3 v, float seconds = 0.3f) {  // a place in the seat's own space, which tracking space is fixed to
        const int n = std::max(1, int(seconds / kDt));
        const Vec3 from = in.hands[h].pose.position;
        for (int i = 1; i <= n; ++i) { in.hands[h].pose.position = mix(from, (inverse(game.player().rig()) * Pose{inSeat(v), {}}).position, float(i) / n); game.update(in, kDt); }
    }
    void press() { in.stance = true; run(0.05f); in.stance = false; run(0.2f); }
};
// Two levers, a car in the way, and everything the gunner does.
static void drivingTheTank() {
    Tanker s;
    s.getIn(Seat::TankDriver);
    EXPECT(s.seat() == Seat::TankDriver && length(s.head() - s.inSeat(seatEyes(Seat::TankDriver))) < 0.05f);
    for (int h = 0; h < 2; ++h) { s.reach(h, Tank::leverPose(h, 0).position); s.in.hands[h].grip = 1; }
    s.run(0.1f);
    EXPECT(s.game.tank().holding(0) && s.game.tank().holding(1));
    const Vec3 start = s.pose().position;
    const size_t car = 20;  // the sedan parked ahead of it
    const auto tallest = [&] { float t = 0; const SoftBody& m = s.physics().metal(s.game.propBody(car)); const Pose at = s.game.propPose(car), tank = inverse(s.pose()); for (size_t i = 0; i < m.cage().nodes.size(); ++i) { const Vec3 p = (at * Pose{m.node(i), {}}).position; (void)tank; if (std::fabs(p.x - s.pose().position.x) < 1.2f) t = std::max(t, p.y); } return t; };
    const float before = tallest();
    for (int h = 0; h < 2; ++h) s.slideHand(h, {0, 0, -0.24f}, 0.15f);
    float highest = 0, fastest = 0, slowest = 99, worst = 0;
    while (s.pose().position.z < 37 && worst < 8) { s.run(kDt); worst += kDt; highest = std::max(highest, s.pose().position.y); const float v = length(s.physics().velocity(s.body())); fastest = std::max(fastest, v); if (s.pose().position.z > 26) slowest = std::min(slowest, v); }
    std::printf("  drove %.0f m in %.1f s, up to %.1f m/s; over a car: %.2f m high before, %.2f after, slowed to %.1f m/s, rose %.2f m\n", s.pose().position.z - start.z, worst, fastest, before, tallest(), slowest, highest);
    EXPECT(fastest > 7 && slowest > 2.5f && before > 1.2f && tallest() < 0.75f && highest < 0.9f);
    EXPECT(length(s.head() - s.inSeat(seatEyes(Seat::TankDriver))) < 0.05f);
    // One lever back, one forward: round on the spot.
    for (int h = 0; h < 2; ++h) s.slideHand(h, {0, 0, 0.24f}, 0.15f);
    s.run(4.0f);
    EXPECT(length(s.physics().velocity(s.body())) < 0.1f);
    const float yaw = yawOf(s.pose().rotation);
    const Vec3 here = s.pose().position;
    s.slideHand(0, {0, 0, -0.24f}, 0.15f); s.slideHand(1, {0, 0, 0.24f}, 0.15f);
    s.run(1.7f);
    std::printf("  turned %.0f degrees on the spot, moving %.2f m\n", angleDelta(yaw, yawOf(s.pose().rotation)) * 57.3f, length(s.pose().position - here));
    EXPECT(angleDelta(yaw, yawOf(s.pose().rotation)) < -0.5f && length(s.pose().position - here) < 0.8f);
    for (HandInput& h : s.in.hands) h.grip = 0;
    s.run(2);
    EXPECT(length(s.physics().velocity(s.body())) < 0.1f);
    s.in.moveY = 1; s.run(1.5f); EXPECT(length(s.physics().velocity(s.body())) > 3); s.in.moveY = 0; s.run(2.5f);  // or with the thumbstick

    // Over to the gunner's place.
    s.press();
    EXPECT(s.seat() == Seat::Gunner && length(s.head() - s.inSeat(seatEyes(Seat::Gunner))) < 0.05f);
    s.reach(1, Tank::handlePose(0, 0).position); s.in.hands[1].grip = 1; s.run(0.1f);
    EXPECT(s.game.tank().holding(1));
    s.slideHand(1, {0.12f, 0, 0}, 0.1f); s.run(1.5f);
    const float aimed = s.game.tankLook().yaw;
    EXPECT(aimed < -0.55f && length(s.head() - s.inSeat(seatEyes(Seat::Gunner))) < 0.05f);  // you turn with it
    s.slideHand(1, {-0.12f, 0.12f, 0}, 0.1f); s.run(0.5f);
    EXPECT(s.game.tankLook().pitch > 0.06f);
    s.slideHand(1, {0, -0.24f, 0}, 0.1f); s.run(3); s.slideHand(1, {0, 0.12f, 0}, 0.1f);
    EXPECT(std::fabs(s.game.tankLook().pitch - tank::kLowest) < 0.01f);
    // Fire, and it rocks back.
    EXPECT(s.game.tankLook().loaded);
    s.in.hands[1].trigger = 1; s.run(0.05f); s.in.hands[1].trigger = 0;
    EXPECT(!s.game.tankLook().loaded && length(s.physics().velocity(s.body())) > 0.15f);
    for (int i = 0; i < 600 && !s.game.rockets().empty(); ++i) s.run(kDt);
    EXPECT(s.game.rockets().empty() && s.game.drawList().puffs.size() > 40);
    s.run(1);
    s.in.hands[1].trigger = 1; s.run(0.05f); s.in.hands[1].trigger = 0; s.run(0.3f);
    EXPECT(s.game.rockets().empty());  // empty: a click
    s.in.hands[1].grip = 0; s.run(0.8f);
    // A shell from the rack into the breech.
    s.reach(0, {-0.77f, 0.10f, 0.13f}, 0.4f); s.in.hands[0].grip = 1; s.run(0.1f);
    EXPECT(s.game.carrying(0) == int(GunKind::Cannon));
    s.reach(0, {-0.1f, 0.55f, 0.15f}, 0.4f); s.reach(0, {0, 0.44f, 0.0f}, 0.2f); s.run(0.1f);
    EXPECT(s.game.carrying(0) < 0 && s.game.tankLook().loaded);
    s.in.hands[0].grip = 0; s.run(0.2f);
    s.press();
    EXPECT(s.seat() == Seat::Loader);
    s.in.jump = true; s.run(0.1f); s.in.jump = false; s.run(0.5f);
    EXPECT(s.seat() == Seat::None && s.feet().y < 0.5f && std::fabs((inverse(s.pose()) * Pose{s.feet(), {}}).position.x) > 1.5f);
}
// Nothing may jump: not when the levers are slammed about, not with shaky hands, not in the turret.
static void smoothTank() {
    Tanker s;
    s.getIn(Seat::TankDriver);
    for (int h = 0; h < 2; ++h) { s.reach(h, Tank::leverPose(h, 0).position); s.in.hands[h].grip = 1; }
    s.run(0.2f);
    float jolt = 0, twist = 0, nod = 0, wander = 0;
    Vec3 v = s.physics().velocity(s.body()), w = s.physics().spin(s.body());
    const auto watch = [&](float seconds, float shake) {
        for (int i = 0, n = int(seconds / kDt); i < n; ++i) {
            const Vec3 rest[2] = {s.in.hands[0].pose.position, s.in.hands[1].pose.position};
            for (int h = 0; h < 2; ++h) s.in.hands[h].pose.position.z += shake * std::sin(float(i) * (h ? 0.9f : 1.3f));
            // Over nine frames, a tenth of a second: what a head feels.
            s.run(kDt);
            for (int h = 0; h < 2; ++h) s.in.hands[h].pose.position = rest[h];
            if (i % 9) continue;
            const Vec3 v2 = s.physics().velocity(s.body()), w2 = s.physics().spin(s.body());
            jolt = std::max(jolt, length(flat(v2 - v)) * 10); twist = std::max(twist, std::fabs(w2.y - w.y) * 10); nod = std::max(nod, std::fabs(rotate(s.pose().rotation, {0, 0, -1}).y));
            v = v2; w = w2;
        }
    };
    // Both levers forward, but one a good deal more than the other: straight on all the same.
    const float yaw = yawOf(s.pose().rotation);
    s.slideHand(0, {0, 0, -0.12f}, 0.1f); s.slideHand(1, {0, 0, -0.095f}, 0.1f);
    watch(2.5f, 0.008f);
    wander = std::fabs(angleDelta(yaw, yawOf(s.pose().rotation)));
    std::printf("  uneven shaky levers for 2.5 s: off course by %.1f degrees at %.1f m/s\n", wander * 57.3f, length(v));
    EXPECT(wander < 0.02f && length(v) > 1.5f);
    for (int k = 0; k < 3; ++k) {  // slammed about
        for (int h = 0; h < 2; ++h) s.slideHand(h, {0, 0, k % 2 ? -0.30f : 0.30f}, 0.05f);
        watch(0.8f, 0);
    }
    s.slideHand(0, {0, 0, -0.3f}, 0.05f); watch(1, 0); s.slideHand(0, {0, 0, 0.3f}, 0.05f); watch(1, 0);
    std::printf("  slamming the levers: %.1f m/s2 at most, turning picks up at %.1f rad/s2, nods %.1f degrees\n", jolt, twist, nod * 57.3f);
    EXPECT(jolt < 8 && twist < 3.4f && nod < 0.06f);
}
// Hard in front, soft behind.
static void tankArmour() {
    const Pose at{{5, 0, 7}, yawRotation(0.7f)};
    const auto hit = [&](Vec3 where, BlastKind kind) { BlastNet b; b.kind = kind; b.position = (at * Pose{where, {}}).position; return tankWear(at, b, true); };
    const float front = hit({0.3f, 0.9f, -2.6f}, BlastKind::Rocket), side = hit({1.5f, 0.8f, 0.4f}, BlastKind::Rocket), back = hit({0, 0.8f, 2.75f}, BlastKind::Rocket), turret = hit({0.2f, 1.9f, -0.9f}, BlastKind::Rocket), roof = hit({0.2f, 2.34f, 0.4f}, BlastKind::Grenade);
    std::printf("  rockets to knock it out: front %.0f, side %.0f, back %.0f, turret front %.0f; a grenade on the roof costs %.0f%%\n", std::ceil(1 / front), std::ceil(1 / side), std::ceil(1 / back), std::ceil(1 / turret), roof * 100);
    EXPECT(front * 8 < 1 && std::ceil(1 / side) == 3 && std::ceil(1 / back) == 2 && turret < side && roof < 0.2f);
    BlastNet near; near.kind = BlastKind::Grenade; near.position = (at * Pose{{2.5f, 0, 0}, {}}).position;
    EXPECT(tankWear(at, near, false) == 0);
}

struct Flyer : Sim {
    BodyId heli() const { return game.propBody(kHeli); }
    Pose craft() const { return game.physics().pose(heli()); }
    Vec3 inCraft(Vec3 v) const { return (craft() * Pose{v, {}}).position; }
    PhysicsWorld& physics() { return const_cast<PhysicsWorld&>(game.physics()); }
    void getIn(Seat seat) {  // brings the helicopter to us rather than walking all the way
        physics().teleport(heli(), {{18, 0.03f, 72}, {}});
        physics().setWalkerFeet(inCraft(seatExit(seat)));
        run(0.3f);
        moveHand(1, inCraft(seatHandle(seat)), 0.3f);
        in.hands[1].grip = 1; run(0.1f);
        in.hands[1].grip = 0; run(0.2f);
    }
    Vec3 toTracking(Vec3 craftPoint) const { return (inverse(game.player().rig()) * Pose{inCraft(craftPoint), {}}).position; }
    void hold(int hand, Vec3 grip) {
        for (int i = 0; i < 20; ++i) { in.hands[hand].pose.position = mix(in.hands[hand].pose.position, toTracking(grip), 0.3f); game.update(in, kDt); }
        in.hands[hand].grip = 1; run(0.05f);
    }
    // Moves a hand that holds something by this much, in the helicopter's own space, which tracking space is fixed to.
    void pull(int hand, Vec3 by, float seconds) { slideHand(hand, by, seconds); }
    float up() const { return rotate(craft().rotation, {0, 1, 0}).y; }
};
// Thumbsticks only, with training mode doing the rest.
static void flyEasily() {
    Flyer s;
    EXPECT(s.game.physics().asleep(s.heli()) && length(s.craft().position - kHelipad) < 0.1f);
    s.getIn(Seat::Pilot);
    EXPECT(s.game.player().seat() == uint8_t(Seat::Pilot));
    EXPECT(length(s.head() - s.inCraft(seatEyes(Seat::Pilot))) < 0.03f);
    s.in.stance = true; s.run(0.1f); s.in.stance = false;
    s.run(9);
    EXPECT(s.game.heliLook().rotor > 0.98f && s.game.flight().height < 0.1f && length(flat(s.craft().position - kHelipad)) < 0.3f);  // stays put until asked
    s.in.moveY = 1; s.run(4); s.in.moveY = 0; s.run(3);
    const Vec3 hover = s.craft().position;
    float low = 1e9f, high = -1e9f;
    for (int i = 0; i < 10; ++i) { s.run(1); low = std::min(low, s.craft().position.y); high = std::max(high, s.craft().position.y); }
    std::printf("  hovers at %.1f m, between %.2f and %.2f over ten seconds, drifting %.2f m\n", hover.y, low, high, length(flat(s.craft().position - hover)));
    EXPECT(hover.y > 8 && high - low < 0.5f && length(flat(s.craft().position - hover)) < 1.5f && s.up() > 0.998f);
    s.physics().teleport(s.heli(), {{18, 30, 90}, yawRotation(3.1416f)});  // over the fields, away from the towers
    s.physics().setVelocity(s.heli(), {}, {});
    s.run(0.5f);
    s.in.tilt = 1; s.run(9);
    const float fast = length(flat(s.game.physics().velocity(s.heli())));
    std::printf("  forward: %.0f km/h at %.0f m\n", fast * 3.6f, s.craft().position.y);
    EXPECT(fast > 28 && fast < 55 && s.craft().position.z > 200 && s.game.flight().height > 15);
    s.in.tilt = 0; s.run(10);
    EXPECT(length(s.game.physics().velocity(s.heli())) < 1.5f);
    const float before = yawOf(s.craft().rotation);
    s.in.moveX = 1; s.run(1.5f); s.in.moveX = 0; s.run(1);
    EXPECT(angleDelta(before, yawOf(s.craft().rotation)) < -1.2f);  // right is clockwise
    EXPECT(s.game.player().seat() != 0);
    s.in.jump = true; s.run(0.1f); s.in.jump = false; s.run(0.1f);
    EXPECT(s.game.player().seat() != 0);  // no stepping out in mid-air
    // Down again, on open ground.
    s.physics().teleport(s.heli(), {{18, 14, 72}, {}});
    s.physics().setVelocity(s.heli(), {}, {});
    s.in.moveY = -1;
    float last = 0;
    for (int i = 0; i < 900 && s.game.flight().height > 0.05f; ++i) { last = -s.game.physics().velocity(s.heli()).y; s.run(kDt); }
    s.run(2); s.in.moveY = 0;
    std::printf("  touches down at %.2f m/s, tilt %.3f\n", last, 1 - s.up());
    EXPECT(s.game.flight().height < 0.1f && last < 1.6f && s.up() > 0.999f && !s.game.physics().metal(s.heli()).isDented());
    s.in.jump = true; s.run(0.05f); s.in.jump = false; s.run(0.5f);
    EXPECT(s.game.player().seat() == 0 && s.game.player().onGround());
    s.run(25);
    EXPECT(s.game.heliLook().rotor == 0 && s.game.physics().asleep(s.heli()));
}
// The stick and the lever, in your hands.
static void flyByHand() {
    Flyer s;
    s.getIn(Seat::Pilot);
    s.run(8);
    s.hold(1, Helicopter::stickPose(0, 0).position);
    s.hold(0, Helicopter::leverPose(0).position);
    const float most = Helicopter::leverPose(1).position.y - Helicopter::leverPose(0).position.y;
    s.pull(0, {0, most * 0.45f, 0.02f}, 1); s.run(2);
    EXPECT(s.game.flight().height < 0.3f);  // not enough yet
    s.pull(0, {0, most * 0.19f, 0.02f}, 0.5f); s.run(4);
    const float height = s.game.flight().height;
    std::printf("  lever at %.2f: %.1f m up after four seconds\n", s.game.heliLook().lift, height);
    EXPECT(height > 2 && std::fabs(s.game.heliLook().lift - 0.62f) < 0.08f);
    s.pull(1, {0, 0, -0.10f}, 0.15f); s.run(0.25f); s.pull(1, {0, 0, 0.10f}, 0.15f); s.run(2.5f);  // stick forward for a moment: it stays leaning
    const Vec3 v = s.game.physics().velocity(s.heli());
    std::printf("  stick forward: %.1f m/s ahead, nose down %.0f degrees\n", -v.z, std::asin(rotate(s.craft().rotation, {0, 0, -1}).y) * -57.3f);
    EXPECT(v.z < -5 && rotate(s.craft().rotation, {0, 0, -1}).y < -0.10f);
    s.pull(1, {0.10f, 0, 0}, 0.15f); s.run(0.4f);  // and to the right
    EXPECT(rotate(s.craft().rotation, {1, 0, 0}).y < -0.10f);
    // The wrist alone will do as well: tilt to lean, twist to turn.
    s.pull(1, {-0.10f, 0, 0}, 0.15f);
    const Quat straight = s.in.hands[1].pose.rotation;
    const auto wrist = [&](Vec3 axis, float angle) { const float k = std::sin(angle * 0.5f); return Quat{axis.x * k, axis.y * k, axis.z * k, std::cos(angle * 0.5f)} * straight; };
    s.in.hands[1].pose.rotation = wrist({0, 0, 1}, 0.35f); s.run(0.1f);
    EXPECT(s.game.heliLook().right < -0.3f && std::fabs(s.game.heliLook().turn) < 0.1f);
    s.in.hands[1].pose.rotation = wrist({0, 1, 0}, -0.40f); s.run(0.1f);
    EXPECT(s.game.heliLook().turn > 0.5f && std::fabs(s.game.heliLook().right) < 0.15f);
    s.in.hands[1].pose.rotation = straight; s.run(0.1f);
    // Hands that drift off the grips must not matter: they stay drawn on them.
    EXPECT(length(s.game.player().hand(1).shown.position - s.inCraft(Helicopter::stickPose(s.game.heliLook().right, s.game.heliLook().forward).position)) < 0.12f);
}
static void noseGuns() {
    Flyer s;
    s.getIn(Seat::Pilot);
    s.run(8);
    s.physics().teleport(s.heli(), {{0, 6, 40}, {}});
    s.physics().setVelocity(s.heli(), {}, {});
    s.in.hands[1].trigger = 1; s.run(0.2f);
    EXPECT(s.game.bullets().empty());  // the barrels are still spinning up
    s.run(0.4f);
    const size_t flying = s.game.bullets().size();
    s.run(0.3f);
    EXPECT(flying >= 2 && s.game.holes() > 0 && s.game.online().wear(true) == 0);  // and never into itself
    size_t most = 0;
    int shapes = 0;
    float ran = 0.7f;
    for (; ran < 12 && s.game.noseSpin() > 0.9f; ran += 0.1f) { s.run(0.1f); most = std::max(most, s.game.bullets().size()); int n = 0; for (const auto& l : s.game.drawList().shapes) n += int(l.size()); shapes = std::max(shapes, n); }
    std::printf("  miniguns: fire for %.1f s before they overheat, %zu bullets in the air, %d shapes\n", ran, most, shapes);
    EXPECT(ran > 9 && ran < 12 && shapes < 4000);
    s.in.hands[1].trigger = 0;
    // A hundred rounds a second, seen from a place where none of them has hit anything yet.
    s.run(12);
    s.physics().teleport(s.heli(), {{18, 120, 90}, yawRotation(3.1416f)});
    s.physics().setVelocity(s.heli(), {}, {});
    s.in.hands[1].trigger = 1; s.run(0.45f);
    const size_t start = s.game.bullets().size(); s.run(0.5f);
    std::printf("  %zu rounds in half a second\n", s.game.bullets().size() - start);
    EXPECT(s.game.bullets().size() - start >= 46 && s.game.effects().count() < 250);
    s.in.hands[1].trigger = 0;
}
// The menu button: a panel within reach, two buttons, on foot and in the air.
static void quickMenu() {
    Flyer s;
    const auto openMenu = [&] { s.in.menu = true; s.run(0.05f); s.in.menu = false; s.run(0.05f); };
    const auto press = [&](int hand, int button) {
        const QuickMenu& m = s.game.menu();
        // Work out where the grip has to be for the fingertip to touch.
        const auto tip = [&] { const HandInput& h = s.in.hands[hand]; return indexFingertip(h.pose, hand, h.grip, h.trigger); };
        const Vec3 face = m.centerOf(button), out = m.facing();
        for (const Vec3 goal : {face + out * 0.10f, face - out * 0.01f, face + out * 0.10f})
            for (int i = 0; i < 25; ++i) { s.in.hands[hand].pose.position = s.in.hands[hand].pose.position + (goal - tip()) * 0.2f; s.game.update(s.in, kDt); }
    };
    openMenu();
    EXPECT(s.game.menu().open() && s.game.menu().count() == 4);
    EXPECT(length(s.game.menu().centerOf(0) - s.in.head.position) < 0.6f);  // within reach
    openMenu();
    EXPECT(!s.game.menu().open());

    // On foot, far from the start, with a gun in the left hand.
    s.physics().setWalkerFeet({40, 0, -40}); s.run(0.3f);
    openMenu(); press(1, 0);
    EXPECT(length(flat(s.game.player().feet())) < 7 && std::fabs(s.game.player().feet().y) < 0.1f);
    s.run(2.5f);
    EXPECT(!s.game.menu().open());

    // Flying, a wreck of a machine: a new one on the pad, still in the seat.
    s.getIn(Seat::Pilot); s.run(8);
    s.physics().teleport(s.heli(), {{18, 60, 130}, {}});
    std::vector<Vec3> bent(s.physics().metal(s.heli()).cage().nodes.size(), Vec3{0.1f, 0, 0});
    s.physics().setMetal(s.heli(), bent); s.run(0.2f);
    EXPECT(s.craft().position.y > 50 && s.physics().metal(s.heli()).isDented());
    openMenu(); press(0, 1);
    EXPECT(length(s.craft().position - kHelipad) < 0.3f && !s.physics().metal(s.heli()).isDented() && s.game.player().seat() == uint8_t(Seat::Pilot));
    EXPECT(length(s.head() - s.inCraft(seatEyes(Seat::Pilot))) < 0.1f);
    s.run(9);
    s.in.stance = true; s.run(0.1f); s.in.stance = false;
    s.in.moveY = 1; s.run(3); s.in.moveY = 0;
    EXPECT(s.craft().position.y > 3);  // and it flies
    // Out of the air, back to the start.
    openMenu(); press(0, 0);
    EXPECT(s.game.player().seat() == 0 && length(flat(s.game.player().feet())) < 7 && s.game.player().feet().y < 0.1f);
    s.run(3);
    EXPECT(length(flat(s.game.player().feet())) < 7);

    // Standing on the pad when the new one arrives: beside it, not inside.
    s.physics().setWalkerFeet(kHelipad + Vec3{0.3f, 0.1f, 0}); s.physics().teleport(s.heli(), {{18, 0.03f, 100}, {}}); s.run(0.3f);
    openMenu(); press(1, 1); s.run(1);
    std::printf("  a new helicopter lands %.1f m from someone standing on the pad\n", length(flat(s.game.player().feet() - s.craft().position)));
    EXPECT(length(s.craft().position - kHelipad) < 0.3f && length(flat(s.game.player().feet() - kHelipad)) > 1.8f && s.game.player().feet().y < 0.5f);
}
// Smoke rises while it is warm, drifts with the wind, stays above the ground and in front of walls, and goes away.
static void smokeMoves() {
    PhysicsWorld physics;
    physics.addMap(PhysicsWorld::makeMap(scene().solids, countryHills()));
    physics.step(kDt);
    std::vector<SmokeCloud> clouds;
    std::vector<SmokeParcel> parcels;
    const auto look = [&](Smoke& s) { clouds.clear(); parcels.clear(); s.show(&clouds, &parcels); };

    Smoke s;
    Smoke::Cloud& fire = s.begin(SmokeKind::Fire, {18, 1, 100}, 0);
    for (int i = 0; i < 20; ++i) s.add(fire, {18 + 0.05f * float(i % 5), 1, 100 + 0.05f * float(i / 5)}, {0, 1, 0}, 0.4f, 6, 1);
    float high[3] = {}, along[3] = {}, thick[3] = {}, lowest = 1e9f;
    float t = 0;
    for (int k = 0; k < 3; ++k) {
        for (const float until[3] = {0.2f, 2.0f, 5.0f}; t < until[k]; t += kDt) { s.update(kDt, &physics); for (const SmokeParcel& p : parcels) lowest = std::min(lowest, p.at.y); look(s); }
        for (const SmokeParcel& p : parcels) { const float share = 1 / float(parcels.size()); high[k] += p.at.y * share; along[k] += p.at.x * share; thick[k] += p.thick * p.radius * share; }
    }
    std::printf("  a hot cloud is %.1f, %.1f and %.1f m up after 0.2, 2 and 5 s, %.1f m down the wind, and %.0f times thinner\n", high[0], high[1], high[2], along[2] - 18, thick[0] / thick[2]);
    EXPECT(high[1] > high[0] + 1 && high[2] > high[1] + 1 && high[2] < 30 && along[2] > along[1] && along[2] - 18 > 1 && thick[2] < thick[0] * 0.5f && lowest > 0);
    for (; s.parcels() && t < 30; t += kDt) s.update(kDt, &physics);
    EXPECT(s.parcels() == 0 && t > 6 && t < 20);

    // Blown against a wall it does not come out on the other side.
    const Vec3 street{0, 1.5f, -30};
    const float wall = physics.raycast(street, {1, 0, 0}, 40, true);
    Effects e;
    DrawList d;
    size_t beyond = 0, all = 0;
    for (int i = 0; i < 90 * 9; ++i) {
        e.engineSmoke(street + Vec3{wall - 1.6f, 0, 0}, {}, 0.3f, kDt);
        e.update(kDt, &physics);
        if (i < 90 * 4 || i % 30) continue;
        d.clear();
        e.draw(d, street);
        for (const SmokeParcel& p : d.parcels) { ++all; beyond += p.at.x > street.x + wall + p.radius * 0.5f && p.at.y < 8; }
    }
    std::printf("  %zu of %zu parcels are inside a wall %.1f m away\n", beyond, all, wall);
    EXPECT(wall > 4 && wall < 30 && all > 60 && beyond * 12 < all);

    // A smoke grenade's cloud is the same for somebody who has just arrived.
    Smoke late;
    for (int i = 0; i < 500; ++i) s.update(kDt, &physics);
    s.clearThick(); s.thick({5, 0, 5}, 1, 9.3f);
    late.thick({5, 0, 5}, 1, 9.3f);
    look(s);
    const std::vector<SmokeParcel> mine = parcels;
    look(late);
    EXPECT(mine.size() == parcels.size() && mine.size() > 20 && std::memcmp(mine.data(), parcels.data(), mine.size() * sizeof(SmokeParcel)) == 0);
}
// Whatever is asked for, the grids fit into the big one, cover all of their cloud, and do not overlap.
static void smokeGrids() {
    uint32_t dice = 5;
    const auto random = [&](float lo, float hi) { dice = dice * 1664525u + 1013904223u; return lo + (hi - lo) * float(dice >> 8) / 16777216.0f; };
    size_t most = 0, mostParcels = 0, balls = 0, drawn = 0, cells = 0;
    double worst = 0;
    for (int round = 0; round < 300; ++round) {
        std::vector<SmokeCloud> clouds;
        std::vector<SmokeParcel> all;
        std::vector<float> solid(14, 1.0f);
        const int count = 1 + round % 13, budget = round % 3 == 0 ? 180000 : 420000;
        for (int c = 0; c < count; ++c) {
            SmokeCloud k;
            k.first = uint32_t(all.size());
            k.count = uint32_t(random(1, 56));
            k.crisp = random(0, 1);
            k.tall = round % 4 ? 1.0f : 2.0f;
            k.solid = &solid[size_t(c)];
            const Vec3 at{random(-30, 30), random(0, 10), random(-30, 30)}, spread{random(0.1f, 9), random(0.1f, 4), random(0.1f, 20)};
            for (uint32_t i = 0; i < k.count; ++i) {
                SmokeParcel p;
                p.at = at + Vec3{spread.x * random(-1, 1), spread.y * random(-1, 1), spread.z * random(-1, 1)};
                p.radius = random(0.05f, 2.2f);
                p.thick = random(0.1f, 5);
                all.push_back(p);
            }
            clouds.push_back(k);
        }
        std::vector<SmokeVolume> volumes;
        std::vector<SmokeParcel> parcels;
        std::vector<SmokeBall> rest;
        const Vec3 eye = round % 2 ? Vec3{random(-30, 30), 1.7f, random(-30, 30)} : all[0].at;
        const auto start = std::chrono::steady_clock::now();
        planSmoke(clouds, all, eye, budget, kDt, &volumes, &parcels, &rest);
        worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        size_t sum = 0;
        bool fits = volumes.size() <= kMostVolumes && parcels.size() <= kMostSmokeParcels, apart = true, whole = true;
        for (size_t i = 0; i < volumes.size(); ++i) {
            const SmokeVolume& v = volumes[i];
            const int big[3] = {kGridWide, kGridHigh, kGridDeep};
            sum += size_t(v.size[0]) * size_t(v.size[1]) * size_t(v.size[2]);
            fits = fits && v.first >= 0 && size_t(v.first + v.count) <= parcels.size();
            for (int k = 0; k < 3; ++k) {
                fits = fits && v.size[k] > 0 && v.size[k] % 4 == 0 && v.place[k] >= 0 && v.place[k] % 2 == 0 && v.place[k] + v.size[k] <= big[k];
                whole = whole && v.corner[k] <= v.lo[k] - 1.9f * v.cell && v.corner[k] + v.cell * float(v.size[k]) >= v.hi[k] + 1.9f * v.cell;
            }
            for (size_t j = 0; j < i; ++j) {
                const SmokeVolume& w = volumes[j];
                bool touch = true;
                for (int k = 0; k < 3; ++k) touch = touch && v.place[k] < w.place[k] + w.size[k] && w.place[k] < v.place[k] + v.size[k];
                apart = apart && !touch;
            }
        }
        fits = fits && sum <= size_t(budget);
        // Every ball of a cloud with a grid lies inside its parts.
        for (const SmokeCloud& c : clouds) {
            bool grid = false;
            for (uint32_t i = c.first; i < c.first + c.count; ++i) for (const SmokeParcel& p : parcels) grid = grid || std::memcmp(&p, &all[i], sizeof(p)) == 0;
            drawn += grid;
            if (!grid) continue;
            for (uint32_t i = c.first; i < c.first + c.count; ++i)
                for (int k = 0; k < 6; ++k) {
                    const SmokeParcel& p = all[i];
                    const Vec3 at = p.at + normalize(Vec3{random(-1, 1), random(-1, 1), random(-1, 1) + 0.001f}) * (p.radius * random(0, 1));
                    bool in = false;
                    for (const SmokeVolume& v : volumes) {
                        bool here = true;
                        for (int a = 0; a < 3; ++a) { const float x = a == 0 ? at.x : a == 1 ? at.y : at.z; here = here && x >= v.lo[a] - 1e-3f && x <= v.hi[a] + 1e-3f; }
                        in = in || here;
                    }
                    whole = whole && in;
                }
        }
        EXPECT(fits && apart && whole);
        if (!fits || !apart || !whole) break;
        most = std::max(most, volumes.size());
        mostParcels = std::max(mostParcels, parcels.size());
        cells = std::max(cells, sum);
        balls += rest.size();
    }
    std::printf("  up to %zu grids with %zu parcels and %zu cells; %zu clouds drawn, %zu balls left over; %.2f ms at worst\n", most, mostParcels, cells, drawn, balls, worst);
    EXPECT(most > 6 && drawn > 900);
}
// Fire for an instant, smoke that drifts off, and threads of it from a hot barrel.
static void muzzleFire() {
    Effects e;
    DrawList d;
    const auto look = [&](int& fire, int& smoke) {
        d.clear(); e.draw(d, {0, 0, 0.6f});
        fire = 0;
        smoke = int(d.parcels.size());
        for (const Puff& p : d.puffs) { fire += p.shape[1] == 85 || p.shape[1] == 170; smoke += p.shape[1] == 0; }
    };
    int fire = 0, smoke = 0, most = 0;
    e.muzzle({}, {0, 0, -1}, 1, 1);
    e.update(0.011f); look(fire, smoke);
    EXPECT(fire >= 6);
    for (int i = 0; i < 5; ++i) e.update(0.011f);
    look(fire, smoke);
    EXPECT(fire == 0 && smoke >= 2);  // the flash is over, the smoke is not
    for (int i = 0; i < 270; ++i) { if (i % 8 == 0) e.muzzle({}, {0, 0, -1}, 1, 1); e.update(1.0f / 90); most = std::max(most, int(e.count())); }
    for (int i = 0; i < 90 * 3; ++i) e.update(1.0f / 90);
    EXPECT(e.count() == 0);
    float heat = 1;
    for (int i = 0; i < 90; ++i) { e.barrel({}, {}, heat, 1.0f / 90); e.update(1.0f / 90); }
    look(fire, smoke);
    std::printf("  a rifle held down for three seconds keeps %d puffs in the air; a hot barrel %d\n", most, smoke);
    EXPECT(most < 110 && smoke > 6 && smoke < 40);
    heat = 0.03f;
    for (int i = 0; i < 180; ++i) { e.barrel({}, {}, heat, 1.0f / 90); e.update(1.0f / 90); }
    EXPECT(e.count() == 0);
}
// Right round both ways, and it is up to you to stop.
static void stunts() {
    Flyer s;
    s.getIn(Seat::Pilot);
    s.run(8);
    const auto put = [&](Vec3 at, Vec3 v) {
        s.physics().teleport(s.heli(), {at, yawRotation(3.1416f)});
        s.physics().setVelocity(s.heli(), v, {});
        s.in.moveY = 1; for (int i = 0; i < 200 && s.game.heliLook().lift < 0.75f; ++i) s.run(kDt);
        s.in.moveY = 0;
        s.physics().teleport(s.heli(), {at, yawRotation(3.1416f)});
        s.physics().setVelocity(s.heli(), v, {});
    };
    for (const bool loop : {false, true}) {
        put({18, 90, 130}, loop ? Vec3{0, 0, 32} : Vec3{0, 4, 15});
        float& stick = loop ? s.in.tilt : s.in.turn;
        stick = loop ? -1.0f : 1.0f;
        float lowest = 1, time = 0, bottom = 90;
        bool over = false;
        while (time < 6 && !(over && s.up() > 0.93f)) { s.run(kDt); time += kDt; lowest = std::min(lowest, s.up()); over |= s.up() < -0.9f; bottom = std::min(bottom, s.craft().position.y); }
        stick = 0; s.run(0.4f);
        std::printf("  %s: %.1f s, %.0f m lower at worst, upright %.2f after letting go\n", loop ? "backward loop" : "barrel roll", time, 90 - bottom, s.up());
        EXPECT(over && time < 3.6f && 90 - bottom < 35 && s.up() > 0.8f && !s.game.heliLook().rotorGone);
    }
    // No help: a lean stays, and it slides away.
    put({18, 90, 130}, {});
    s.in.turn = 0.6f; s.run(0.35f); s.in.turn = 0; s.run(0.3f);
    const float leaning = s.up(); s.run(2);
    EXPECT(leaning < 0.995f && std::fabs(s.up() - leaning) < 0.06f && length(flat(s.game.physics().velocity(s.heli()))) > 2);
    // Training mode rights it, even from upside down.
    s.physics().teleport(s.heli(), {{18, 110, 130}, normalize(Quat{0, 0, 1, 0.02f})});
    s.physics().setVelocity(s.heli(), {}, {});
    s.in.stance = true; s.run(0.1f); s.in.stance = false; s.run(5);
    std::printf("  righted: %.2f at %.0f m\n", s.up(), s.craft().position.y);
    EXPECT(s.up() > 0.98f && s.craft().position.y > 20);
}
// Straight down with the power on: the blades lose their bite until you fly out of it.
static void downwash() {
    HeliFlight f;
    f.rotor = 1;
    Pose p{{0, 120, 0}, {}};
    Vec3 v{0, -9, 0}, spin;
    HeliControls c; c.engine = true; c.lift = 0.30f;
    const auto go = [&](float seconds) { for (int i = 0; i < int(seconds / kDt); ++i) { const auto push = f.work(c, {}, p, v, {}, p.position.y, kDt); v = v + (push.linear + Vec3{0, -9.81f, 0}) * kDt; p.position = p.position + v * kDt; } };
    go(1.5f); c.lift = 0.62f; go(3);
    const float stuck = v.y;
    v.x = 14; go(2);
    std::printf("  sinking in its own downwash at %.1f m/s, %.1f after flying out of it\n", stuck, v.y);
    EXPECT(stuck < -7 && v.y > -2);
}
// A wall breaks the rotor, the fall crumples it, and a wrench puts it right.
static void heliCrash() {
    Flyer s;
    s.getIn(Seat::Pilot);
    s.run(8);
    s.physics().teleport(s.heli(), {{0, 7, 4}, yawRotation(1.5708f)});  // beside the building on the left, nose toward it
    s.physics().setVelocity(s.heli(), {-10, 0, 0}, {});
    s.run(0.2f);
    for (int i = 0; i < 200 && !s.game.heliLook().rotorGone; ++i) s.run(kDt);
    EXPECT(s.game.heliLook().rotorGone);
    s.run(11);
    const CarDamage d = s.game.carDamage(s.game.carCount() - 2);
    std::printf("  rotor against a wall at 10 m/s, then a 7 m fall: engine %.0f%%, worst %.2f m, tail %.2f m, ends at %.1f m\n", d.engine * 100, d.worst, d.tail, s.game.flight().height);
    EXPECT(d.worst > 0.1f && s.game.flight().height < 2.5f && true);
    if (s.game.physics().metal(s.heli()).awake()) { const Vec3 v = s.game.physics().velocity(s.heli()), w = s.game.physics().spin(s.heli()); std::printf("  still bending: v %.2f %.2f %.2f spin %.2f %.2f %.2f up %.2f\n", v.x, v.y, v.z, w.x, w.y, w.z, s.up()); }
    EXPECT(!s.game.physics().metal(s.heli()).awake());
    s.in.moveY = 1; s.run(3); s.in.moveY = 0;
    EXPECT(s.game.flight().height < 2.5f && s.game.heliLook().rotor < 0.05f);  // going nowhere
    for (size_t n = 0; n < s.game.physics().metal(s.heli()).cage().nodes.size(); ++n) EXPECT(length(s.game.physics().metal(s.heli()).moved(n)) < 1.4f);
}
// Engine off at height: keep the lever down, then raise it just before the ground.
static void deadEngine() {
    HeliFlight f;
    f.rotor = 1;
    HeliHealth dead; dead.engine = 0;
    Pose p{{0, 80, 0}, {}};
    Vec3 v, spin;
    HeliControls c;
    for (int i = 0; i < 90 * 40 && p.position.y > 0; ++i) {
        const float slow = std::max(1.5f, p.position.y * 0.8f);  // the descent we can afford here
        c.lift = clampf(0.15f + 0.12f * (-v.y - slow), 0.15f, 1);
        const auto push = f.work(c, dead, p, v, spin, p.position.y, kDt);
        v = v + (push.linear + Vec3{0, -9.81f, 0}) * kDt;
        p.position = p.position + v * kDt;
        if (p.position.y < 11.2f && p.position.y > 11.0f) std::printf("  gliding down at %.1f m/s with the rotor at %.0f%%\n", -v.y, f.rotor * 100);
    }
    std::printf("  engine out from 80 m: meets the ground at %.1f m/s\n", -v.y);
    EXPECT(-v.y < 5.5f);
}
// Through a doorway, up the stairs of the building on the left and out onto its roof.
static void insideBuilding() {
    Sim s;
    const auto walkTo = [&](float x, float z) {
        for (int i = 0; i < 1200; ++i) {
            const Vec3 d = flat(Vec3{x, 0, z} - s.head());
            if (length(d) < 0.10f) break;
            s.face(std::atan2(-d.x, -d.z) - yawOf(s.game.player().rig().rotation));
            s.in.moveY = std::min(1.0f, 0.3f + length(d));
            s.run(kDt);
        }
        s.in.moveY = 0;
        s.run(0.1f);
    };
    // 7 x 5 bays from (-22, 13); the street door is in bay 3.
    const float door = 13 + 3.5f * kBayWidth, west = -22.0f;
    walkTo(-1.5f, 4); walkTo(-6.5f, door); walkTo(-10.5f, door);
    float gap = 0;  // find the doorway in the middle wall
    for (float z = 14; z < 32; z += 0.1f)
        if (s.game.physics().raycast({-12.5f, 1.2f, z}, {-1, 0, 0}, 2.5f, true) >= 2.5f && s.game.physics().raycast({-12.5f, 1.2f, z + 0.9f}, {-1, 0, 0}, 2.5f, true) >= 2.5f) { gap = z + 0.45f; break; }
    EXPECT(gap > 0);
    std::printf("  inside at %.1f %.2f %.1f\n", s.feet().x, s.feet().y, s.feet().z);
    EXPECT(s.feet().x < -9 && std::fabs(s.feet().y - 0.14f) < 0.03f);
    EXPECT(s.game.drawList().ambient <= 1.0f);
    walkTo(-12.5f, gap); walkTo(-15, gap);
    for (int floor = 0; floor < 3; ++floor) {
        walkTo(west + 3.0f, 14.0f); walkTo(west + 0.9f, 13.9f);  // around the railing to the foot of the stairs
        walkTo(west + 0.9f, 13.22f + 1.2f + 16 * 0.29f + 0.5f);
        std::printf("  floor %d: height %.2f\n", floor + 1, s.feet().y);
        EXPECT(std::fabs(s.feet().y - 3.2f * float(floor + 1)) < 0.06f);
        walkTo(west + 3.0f, 20.5f);
    }
}

int main() {
    struct { const char* name; void (*run)(); } tests[] = {
        {"standing", standing}, {"walking", walking}, {"room-scale movement", roomScale}, {"turning", turning},
        {"jump, crouch, prone", jumpAndStance}, {"grab and throw", grabAndThrow}, {"two-handed carry", twoHands},
        {"ladder and roof", ladder}, {"vault a barrier", barrierVault}, {"room keypad", keypad}, {"getting in and out of the jeep", getInAndOut},
        {"steering wheel", steeringWheel}, {"driving", driving}, {"rough driving", roughDriving}, {"crashing and mending", crashing}, {"kerbs do not dent", kerbsDoNotDent},
        {"leaning on things", leaning}, {"car into car", carIntoCar}, {"parked cars", parkedCars},
        {"rifle", rifle}, {"shotgun", shotgun}, {"pistol", pistol}, {"grenades", grenades}, {"what a blast moves", blastForces}, {"smoke", smokeScreen}, {"rocket launcher", rocketLauncher}, {"driving and firing the tank", drivingTheTank}, {"a smooth tank", smoothTank}, {"tank armour", tankArmour}, {"helicopter guns", noseGuns}, {"fire and smoke", muzzleFire}, {"how smoke moves", smokeMoves}, {"grids for smoke", smokeGrids}, {"menu and respawning", quickMenu},
        {"fly the easy way", flyEasily}, {"fly by hand", flyByHand}, {"loops and rolls", stunts}, {"caught in the downwash", downwash}, {"helicopter crash", heliCrash}, {"landing without an engine", deadEngine},
        {"into a building and up to its roof", insideBuilding}, {"draw list", tooMuch}};
    for (const auto& t : tests) {
        const int before = failures;
        t.run();
        std::printf("%s %s\n", failures == before ? "pass" : "FAIL", t.name);
    }
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
