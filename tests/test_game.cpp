// Plays Phase 2 with scripted head and hand movement, no headset needed.
#include <cstdio>
#include <cstdlib>

#include "../app/src/main/cpp/game/game.h"

using namespace vern;

static int failures = 0;
#define EXPECT(cond) \
    do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

static constexpr float kDt = 1.0f / 90.0f;
static const SceneMesh& scene() { static const SceneMesh s = buildRavenCityBlock(); return s; }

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
    s.in.moveY = 1; s.run(4.9f); s.in.moveY = 0; s.run(0.2f);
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

int main() {
    struct { const char* name; void (*run)(); } tests[] = {
        {"standing", standing}, {"walking", walking}, {"room-scale movement", roomScale}, {"turning", turning},
        {"jump, crouch, prone", jumpAndStance}, {"grab and throw", grabAndThrow}, {"two-handed carry", twoHands},
        {"ladder and roof", ladder}, {"vault a barrier", barrierVault}, {"draw list", tooMuch}};
    for (const auto& t : tests) {
        const int before = failures;
        t.run();
        std::printf("%s %s\n", failures == before ? "pass" : "FAIL", t.name);
    }
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
