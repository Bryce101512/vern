#include "game.h"

#include <algorithm>
#include <cmath>

namespace vern {

void Game::start(const SceneMesh& scene) {
    physics_.addSolids(scene.solids);
    player_.spawn({0, 0, 0}, 0, physics_, scene.solids);

    const float top = kTableHi.y;
    addProp(Kind::AmmoBox, {-2.08f, top + 0.10f, -2.25f}, 0.15f);
    addProp(Kind::Can, {-1.72f, top + 0.062f, -2.12f}, 0);
    addProp(Kind::Can, {-1.60f, top + 0.062f, -2.30f}, 1);
    addProp(Kind::Can, {-1.48f, top + 0.062f, -2.10f}, 2);
    addProp(Kind::Bottle, {-1.30f, top + 0.125f, -2.32f}, 0);
    addProp(Kind::Ball, {-1.14f, top + 0.05f, -2.15f}, 0);
    addProp(Kind::Crate, {-3.0f, 0.25f, -4.2f}, 0.10f);
    addProp(Kind::Crate, {-2.35f, 0.25f, -4.35f}, -0.15f);
    addProp(Kind::Crate, {-2.72f, 0.755f, -4.25f}, 0.30f);
    addProp(Kind::AmmoBox, {-1.85f, 0.10f, -3.75f}, 0.7f);
}

void Game::addProp(Kind kind, Vec3 position, float yaw) {
    Prop p{};
    p.kind = kind;
    p.home = {position, yawRotation(yaw)};
    switch (kind) {
        case Kind::Crate:
            p.half = {0.25f, 0.25f, 0.25f};
            p.paint = {0.21f, 0.145f, 0.075f};
            p.body = physics_.addBox(p.half, p.home, 11.0f);
            break;
        case Kind::AmmoBox:
            p.half = {0.15f, 0.095f, 0.085f};
            p.paint = {0.070f, 0.085f, 0.045f};
            p.body = physics_.addBox(p.half, p.home, 4.0f);
            break;
        case Kind::Can:
            p.half = {0.034f, 0.060f, 0.034f};
            p.paint = {0.36f, 0.055f, 0.045f};
            p.body = physics_.addCylinder(0.034f, 0.060f, p.home, 0.35f);
            break;
        case Kind::Bottle:
            p.half = {0.036f, 0.120f, 0.036f};
            p.paint = {0.035f, 0.105f, 0.060f};
            p.body = physics_.addCylinder(0.036f, 0.120f, p.home, 0.5f);
            break;
        case Kind::Ball:
            p.half = {0.048f, 0.048f, 0.048f};
            p.paint = {0.55f, 0.42f, 0.06f};
            p.body = physics_.addSphere(0.048f, p.home, 0.25f);
            break;
    }
    props_.push_back(p);
}

float Game::sunAt(Vec3 point) const {
    // Starts a little toward the sun so an object does not shade itself.
    const Vec3 sun = sunDirection();
    return physics_.raycast(point + sun * 0.05f, sun, 60.0f, true) >= 60.0f ? 1.0f : 0.0f;
}

void Game::update(const PlayerInput& input, float dt) {
    player_.update(input, dt, physics_);
    physics_.step(dt);

    // Anything that escapes the map goes back where it started.
    for (Prop& p : props_) {
        const Vec3 at = physics_.pose(p.body).position;
        if (at.y < -5.0f || std::fabs(at.x) > 200.0f || std::fabs(at.z) > 200.0f) physics_.teleport(p.body, p.home);
    }

    AvatarInput body;
    body.head = player_.head();
    for (int i = 0; i < 2; ++i) {
        const HandState& h = player_.hand(i);
        body.hands[i] = h.pose;
        body.handTracked[i] = h.tracked;
        body.grip[i] = h.grip;
        body.trigger[i] = h.trigger;
        handSun_[i] = mixf(handSun_[i], sunAt(h.pose.position), easing(12.0f, dt));
    }
    body.groundY = player_.feet().y;
    body.velocity = player_.velocity();
    body.onGround = player_.onGround() && !player_.climbing();
    body.showHead = showOwnHead;
    avatar_.update(body, dt);

    draw_.clear();
    const Vec3 chest = player_.head().position + Vec3{0, -0.35f, 0};
    bodySun_ = mixf(bodySun_, sunAt(chest), easing(12.0f, dt));
    draw_.sun = bodySun_;
    draw_.ambient = 1.0f;
    avatar_.draw(body, draw_);

    // Each prop's sunlight is refreshed in turn: cheap, and never noticeable.
    if (!props_.empty()) {
        nextProp_ = (nextProp_ + 1) % props_.size();
        props_[nextProp_].sun = sunAt(physics_.pose(props_[nextProp_].body).position);
    }
    for (const Prop& p : props_) drawProp(p);

    // Soft shadow under the body.
    const Vec3 feet = player_.feet();
    const float drop = physics_.raycast(feet + Vec3{0, 0.1f, 0}, {0, -1, 0}, 3.0f, true) - 0.1f;
    const Vec3 facing = rotate(yawRotation(yawOf(player_.head().rotation)), {1, 0, 0});
    draw_.shadow(feet + Vec3{0, 0.012f - drop, 0}, 0.46f, 0.38f, facing, 0.55f * clampf(1.0f - drop / 1.6f, 0, 1));
}

void Game::drawProp(const Prop& p) {
    const Pose pose = physics_.pose(p.body);
    const auto at = [&](Vec3 v) { return Pose{pose.position + rotate(pose.rotation, v), pose.rotation}; };
    draw_.sun = p.sun;
    draw_.ambient = 1.0f;
    const Paint dark{p.paint.r * 0.55f, p.paint.g * 0.55f, p.paint.b * 0.55f};
    switch (p.kind) {
        case Kind::Crate:
            draw_.add(Shape::Cube, pose, p.half * 0.94f, p.paint);
            for (int y = -1; y <= 1; y += 2) {  // frame along the top and bottom edges
                for (int s = -1; s <= 1; s += 2) {
                    draw_.add(Shape::Cube, at({0, y * 0.22f, s * 0.235f}), {0.25f, 0.03f, 0.015f}, dark);
                    draw_.add(Shape::Cube, at({s * 0.235f, y * 0.22f, 0}), {0.015f, 0.03f, 0.25f}, dark);
                }
            }
            break;
        case Kind::AmmoBox:
            draw_.add(Shape::RoundedBox, pose, p.half, p.paint);
            draw_.add(Shape::Cube, at({0, 0.055f, 0}), {0.153f, 0.006f, 0.088f}, dark);
            draw_.add(Shape::Cube, at({0.152f, 0.045f, 0}), {0.006f, 0.028f, 0.020f}, dark);
            break;
        case Kind::Can:
            draw_.add(Shape::Cylinder, pose, p.half, p.paint);
            draw_.add(Shape::Cylinder, pose, {0.0345f, 0.018f, 0.0345f}, {0.55f, 0.53f, 0.48f});
            draw_.add(Shape::Cylinder, pose, {0.030f, 0.0612f, 0.030f}, {0.40f, 0.41f, 0.42f});
            break;
        case Kind::Bottle:
            draw_.add(Shape::Cylinder, at({0, -0.040f, 0}), {0.036f, 0.080f, 0.036f}, p.paint);
            draw_.add(Shape::Cylinder, at({0, 0.060f, 0}), {0.036f, 0.022f, 0.036f}, p.paint, 0.38f);
            draw_.add(Shape::Cylinder, at({0, 0.100f, 0}), {0.0137f, 0.020f, 0.0137f}, p.paint);
            break;
        case Kind::Ball:
            draw_.add(Shape::Sphere, pose, p.half, p.paint);
            break;
    }
    const float radius = std::max({p.half.x, p.half.z, p.half.y * 0.7f});
    const float below = physics_.raycast(pose.position, {0, -1, 0}, 2.5f, true);
    const float lift = below - std::min(p.half.y, radius);
    const Vec3 x = flat(rotate(pose.rotation, {1, 0, 0}));
    draw_.shadow(pose.position + Vec3{0, 0.008f - below, 0}, radius * 1.45f, radius * 1.45f, length(x) > 0.1f ? normalize(x) : Vec3{1, 0, 0},
                 0.6f * clampf(1.0f - lift / 0.9f, 0, 1));
}

}  // namespace vern
