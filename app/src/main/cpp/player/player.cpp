#include "player.h"

#include "../world/surface.h"

#include <algorithm>
#include <cmath>

namespace vern {
namespace {

constexpr float kPi = 3.14159265f;
constexpr float kSnapTurn = kPi / 6.0f;      // 30 degrees
constexpr float kWalkSpeed = 2.4f, kSprintSpeed = 4.8f, kCrouchSpeed = 1.3f, kProneSpeed = 0.55f;
constexpr float kCrouchEyes = 1.05f, kProneEyes = 0.38f;  // eye height, metres
constexpr float kMaxLean = 0.45f;            // how far the head may lean past the body
constexpr float kHeadRadius = 0.13f;         // keeps the view out of walls
constexpr float kGrabRadius = 0.085f;
constexpr float kMaxThrow = 14.0f;
constexpr float kVaultSeconds = 0.45f;

float deadzone(float v) {
    const float a = std::fabs(v);
    return a < 0.15f ? 0.0f : std::copysign((a - 0.15f) / 0.85f, v);
}

}  // namespace

void Player::spawn(Vec3 feet, float yaw, PhysicsWorld& physics, const std::vector<Solid>& solids) {
    auto guns = std::move(isGun);
    *this = Player{};
    isGun = std::move(guns);
    solids_ = solids;
    feet_ = feet;
    shownFeetY_ = feet.y;
    yaw_ = yaw;
    physics.createWalker(feet);
}

// Where the head is relative to the rig, turned into world directions.
Vec3 Player::headOffset(const PlayerInput& input) const { return rotate(yawRotation(yaw_), input.head.position); }

void Player::takeAway(BodyId body) {
    for (int i = 0; i < 2; ++i) {
        if (hands_[i].held != body) continue;
        hands_[i].held = kNoBody;
        grips_[i].reaching = true;
    }
    heavyActive_ = false;
}

void Player::sit(uint8_t seat, Vec3 eyes, const PlayerInput& input) {
    seat_ = seat;
    // Whatever way you physically face becomes straight ahead, and your eyes go
    // to the seat's height whether you are really sitting or standing.
    const Quat turn = yawRotation(-yawOf(input.head.rotation));
    seatRig_ = {eyes - rotate(turn, input.head.position), turn};
    velocity_ = {};
    stance_ = Stance::Stand;
    stanceDrop_ = 0;
    vaultTime_ = -1;
    onGround_ = true;
    for (HandState& h : hands_) h.climbing = false;
}

void Player::stand(Vec3 feet, float yaw, const PlayerInput& input, PhysicsWorld& physics) {
    seat_ = 0;
    yaw_ = yaw - yawOf(input.head.rotation);
    feet_ = feet;
    shownFeetY_ = feet.y;
    physics.setWalkerFeet(feet);
    const Vec3 offset = headOffset(input);
    origin_ = {feet.x - offset.x, feet.y, feet.z - offset.z};
    velocity_ = {};
    falling_ = 0;
    vaultTime_ = -1;
    for (HandState& h : hands_) h.climbing = false;
    jumpWasDown_ = true;
    placeHands(input);
}

void Player::ride(Pose car, const PlayerInput& input) {
    if (!seat_) return;
    car_ = car;
    feet_ = (car * Pose{{0, 0.56f, 0}, {}}).position;
    placeHands(input);
}

void Player::update(const PlayerInput& input, float dt, PhysicsWorld& physics, const MayGrab& mayGrab) {
    for (HandState& h : hands_) h.buzz = 0;
    sounds_.clear();
    if (firstFrame_) {  // start with the head exactly over the spawn point
        firstFrame_ = false;
        placeRig(input, dt, physics, false);
        for (int i = 0; i < 2; ++i) grips_[i].squeezed = input.hands[i].grip > 0.5f;
    }
    if (seat_) {
        placeHands(input);
        updateGrips(dt, physics, mayGrab);
        carry(dt, physics);
        jumpWasDown_ = input.jump;
        return;
    }
    updateStance(input, dt);
    updateTurn(input);
    placeHands(input);
    updateGrips(dt, physics, mayGrab);

    if (!updateVault(input, dt, physics)) {
        WalkInput walk;
        const float eyes = input.head.position.y - stanceDrop_;
        walk.height = eyes + 0.12f;

        // First let the body follow your real steps. If something is in the way
        // the body stays behind and the head leans past it instead.
        physics.followHead(flat(origin_ + headOffset(input) - feet_), dt);
        feet_ = physics.walkerFeet();

        const bool hanging = hands_[0].climbing || hands_[1].climbing;
        if (hanging) {
            // Pull the body so that the gripping hand stays where it holds on.
            const int h = lastClimbHand_;
            Vec3 pull = (grips_[h].anchor - hands_[h].pose.position) * (1.0f / dt);
            const float speed = length(pull);
            if (speed > 7.0f) pull = pull * (7.0f / speed);
            walk.velocity = pull;
            walk.climbing = true;
            velocity_ = flat(pull) * std::min(1.0f, 1.5f / std::max(speed, 1.5f));
        } else {
            const float x = deadzone(input.moveX), y = deadzone(input.moveY);
            if (input.sprint && !sprintWasDown_) sprinting_ = !sprinting_;
            if (std::hypot(x, y) < 0.1f || y < 0.0f) sprinting_ = false;
            float speed = kWalkSpeed;
            if (eyes < 0.65f) speed = kProneSpeed;
            else if (eyes < 1.25f) speed = kCrouchSpeed;
            else if (sprinting_) speed = kSprintSpeed;
            if (surfaceAt(feet_) == Surface::Water) speed = std::min(speed, 1.3f);  // wading
            const Quat facing = yawRotation(yawOf(head_.rotation));
            Vec3 wanted = rotate(facing, {x, 0, -y});
            const float len = length(wanted);
            if (len > 1.0f) wanted = wanted * (1.0f / len);
            // Near-instant on the ground (gradual changes cause motion sickness), little control in the air.
            velocity_ = mix(velocity_, wanted * speed, easing(onGround_ ? 22.0f : 1.2f, dt));
            walk.velocity = velocity_;
            walk.jump = input.jump && !jumpWasDown_ && onGround_ && eyes > 0.65f;
            if (walk.jump) stanceDrop_ = 0, stance_ = Stance::Stand;
        }
        // Then the stick or the climbing arms, which carry the whole rig along.
        physics.walk(walk, dt);
        origin_ = origin_ + flat(physics.walkerFeet() - feet_);
        const float drop = (feet_.y - physics.walkerFeet().y) / dt;
        feet_ = physics.walkerFeet();
        const bool wasInAir = !onGround_;
        onGround_ = physics.onGround();
        if (wasInAir && onGround_ && falling_ > 1.2f) sounds_.push_back({WorldSoundKind::Land, feet_, clampf(falling_ / 7.0f, 0.15f, 1)});
        falling_ = onGround_ ? 0 : std::max(0.0f, drop);
        placeRig(input, dt, physics, onGround_ && !hanging);
        if (hanging) tryStartVault(input, physics);
    }
    jumpWasDown_ = input.jump;
    sprintWasDown_ = input.sprint;

    placeHands(input);
    carry(dt, physics);
}

// ------------------------------------------------------------------ stance

// Tap: crouch or stand. Hold: lie down. Crouching for real always works too.
void Player::updateStance(const PlayerInput& input, float dt) {
    if (input.stance) {
        if (stanceHeld_ < 0) stanceHeld_ = 0;
        const bool wasShort = stanceHeld_ < 0.4f;
        stanceHeld_ += dt;
        if (wasShort && stanceHeld_ >= 0.4f) stance_ = stance_ == Stance::Prone ? Stance::Stand : Stance::Prone;
    } else {
        if (stanceHeld_ >= 0 && stanceHeld_ < 0.4f) stance_ = stance_ == Stance::Stand ? Stance::Crouch : Stance::Stand;
        stanceHeld_ = -1;
    }
    const float eyes = input.head.position.y;
    float target = 0;
    if (stance_ == Stance::Crouch) target = std::max(0.0f, eyes - kCrouchEyes);
    if (stance_ == Stance::Prone) target = std::max(0.0f, eyes - kProneEyes);
    stanceDrop_ = mixf(stanceDrop_, target, easing(9.0f, dt));
}

void Player::updateTurn(const PlayerInput& input) {
    if (std::fabs(input.turn) < 0.3f) turnReady_ = true;
    if (!turnReady_ || std::fabs(input.turn) < 0.7f) return;
    turnReady_ = false;
    const Vec3 before = headOffset(input);
    yaw_ += input.turn > 0 ? -kSnapTurn : kSnapTurn;
    origin_ = origin_ + before - headOffset(input);  // pivot around the head
    for (Grip& g : grips_) g.trail[0] = {};          // a turn must not count as a throw
    for (Grip& g : grips_) for (float& t : g.trailDt) t = 0;
}

// ---------------------------------------------------------------- the rig

void Player::placeRig(const PlayerInput& input, float dt, PhysicsWorld& physics, bool smoothFeet) {
    const Vec3 offset = headOffset(input);
    // The head may lean past the body (over a wall, round a corner), but never
    // into something solid and never too far.
    Vec3 lean = flat(origin_ + offset - feet_);
    const float distance = length(lean);
    if (distance > 1e-4f) {
        const Vec3 eyes{feet_.x, feet_.y + input.head.position.y - stanceDrop_, feet_.z};
        const Vec3 dir = lean * (1.0f / distance);
        const float room = physics.raycast(eyes, dir, kMaxLean + kHeadRadius, true) - kHeadRadius;
        lean = dir * std::clamp(std::min(distance, room), 0.0f, kMaxLean);
    }
    const float gap = feet_.y - shownFeetY_;
    shownFeetY_ = smoothFeet && std::fabs(gap) < 0.45f ? shownFeetY_ + gap * easing(16.0f, dt) : feet_.y;
    origin_.x = feet_.x + lean.x - offset.x;
    origin_.z = feet_.z + lean.z - offset.z;
    origin_.y = shownFeetY_ - stanceDrop_;
    head_ = rig() * input.head;
}

void Player::placeHands(const PlayerInput& input) {
    for (int i = 0; i < 2; ++i) {
        const HandInput& in = input.hands[i];
        hands_[i].tracked = in.tracked;
        hands_[i].grip = in.tracked ? in.grip : 0;
        hands_[i].trigger = in.tracked ? in.trigger : 0;
        if (in.tracked) hands_[i].pose = hands_[i].shown = rig() * in.pose;
    }
    head_ = rig() * input.head;
}

// ---------------------------------------------------------------- gripping

// Something to climb near `point`: any part of a ladder, or the top edge of a solid.
const Solid* Player::findHold(Vec3 p, bool* ladder) const {
    constexpr float kReach = 0.10f;
    const Solid* best = nullptr;
    *ladder = false;
    for (const Solid& s : solids_) {
        if (p.x < s.lo.x - kReach || p.x > s.hi.x + kReach || p.z < s.lo.z - kReach || p.z > s.hi.z + kReach) continue;
        if (s.ladder && p.y > s.lo.y && p.y < s.hi.y + kReach) {
            *ladder = true;
            return &s;
        }
        if (p.y < s.hi.y - 0.18f || p.y > s.hi.y + kReach || s.hi.y < feet_.y + 0.55f) continue;
        const float inside = std::min({p.x - s.lo.x, s.hi.x - p.x, p.z - s.lo.z, s.hi.z - p.z});
        if (inside < 0.25f && (!best || s.hi.y > best->hi.y)) best = &s;
    }
    return best;
}

void Player::updateGrips(float dt, PhysicsWorld& physics, const MayGrab& mayGrab) {
    for (int i = 0; i < 2; ++i) {
        HandState& h = hands_[i];
        Grip& g = grips_[i];
        for (int k = 5; k > 0; --k) { g.trail[k] = g.trail[k - 1]; g.trailDt[k] = g.trailDt[k - 1]; }
        g.trail[0] = h.pose.position;
        g.trailDt[0] = dt;

        // Two thresholds, so a half-squeezed grip does not flicker.
        const bool squeezed = h.tracked && h.grip > (g.squeezed ? 0.35f : 0.6f);
        const bool pressed = squeezed && !g.squeezed;
        g.squeezed = squeezed;

        if (!squeezed) {
            if (h.held != kNoBody) letGo(i, physics, h.tracked);
            h.climbing = false;
            g.reaching = false;
            continue;
        }
        if (h.held != kNoBody || h.climbing || h.busy || (!pressed && !g.reaching)) continue;

        const BodyId body = physics.nearestBody(h.pose.position, kGrabRadius);
        if (body != kNoBody && isGun && isGun(body) && hands_[1 - i].held == body) continue;  // steadying it, see Game::useGuns
        if (body != kNoBody && oneHanded && hands_[1 - i].held == body && oneHanded(body)) continue;
        if (body != kNoBody && mayGrab && !mayGrab(body)) {
            g.reaching = true;
            continue;
        }
        if (body != kNoBody) {
            g.reaching = false;
            h.held = body;
            physics.setMotion(body, true, false);
            g.objectInHand = inverse(h.pose) * physics.pose(body);
            heavyActive_ = false;
            h.buzz = 0.5f;
            sounds_.push_back({WorldSoundKind::Grab, h.pose.position, 0.7f});
            continue;
        }
        if (!pressed || seat_) continue;  // still reaching, but only for objects
        bool ladder = false;
        if (const Solid* s = findHold(h.pose.position, &ladder)) {
            h.climbing = true;
            g.anchor = h.pose.position;
            g.ledge = ladder ? nullptr : s;
            g.pulledFrom = h.pose.position.y - origin_.y;
            lastClimbHand_ = i;
            h.buzz = 0.4f;
            sounds_.push_back({ladder ? WorldSoundKind::LadderGrab : WorldSoundKind::LedgeGrab, h.pose.position, 0.7f});
        }
    }
    if (!hands_[lastClimbHand_].climbing && hands_[1 - lastClimbHand_].climbing) {
        lastClimbHand_ = 1 - lastClimbHand_;  // carry on from the other hand, without a jerk
        grips_[lastClimbHand_].anchor = hands_[lastClimbHand_].pose.position;
    }
}

void Player::letGo(int i, PhysicsWorld& physics, bool thrown) {
    const BodyId body = hands_[i].held;
    hands_[i].held = kNoBody;
    heavyActive_ = false;
    if (hands_[1 - i].held == body) {  // the other hand still has it
        grips_[1 - i].objectInHand = inverse(hands_[1 - i].pose) * physics.pose(body);
        return;
    }
    physics.setMotion(body, false, true);
    if (!thrown) return;
    // Throw with the hand's average speed over the last few frames.
    Grip& g = grips_[i];
    float time = 0;
    int last = 0;
    while (last < 4 && g.trailDt[last] > 0) time += g.trailDt[last++];
    Vec3 v;
    if (time > 0) v = (g.trail[0] - g.trail[last]) * (1.0f / time);
    const float speed = length(v);
    if (speed > kMaxThrow) v = v * (kMaxThrow / speed);
    if (speed > 2.5f) sounds_.push_back({WorldSoundKind::Throw, hands_[i].pose.position, clampf(speed / 10.0f, 0.2f, 1)});
    physics.setVelocity(body, v, rotate(hands_[i].pose.rotation, Vec3{1, 0, 0}) * (-speed * 0.8f));
}

bool Player::give(int i, BodyId body, Pose at, PhysicsWorld& physics) {
    HandState& h = hands_[i];
    if (!h.tracked || h.held != kNoBody || h.climbing || h.busy) return false;
    physics.setMotion(body, true, false);
    physics.teleport(body, at);
    h.held = body;
    grips_[i].reaching = false;
    grips_[i].objectInHand = inverse(h.pose) * at;
    h.buzz = 0.5f;
    sounds_.push_back({WorldSoundKind::Grab, h.pose.position, 0.7f});
    return true;
}

// Keeps held objects in the hands. They are pushed by velocity, not teleported,
// so they bump into walls and knock other things over.
void Player::carry(float dt, PhysicsWorld& physics) {
    for (int i = 0; i < 2; ++i) {
        const BodyId body = hands_[i].held;
        if (body == kNoBody || (isGun && isGun(body))) continue;
        if (length(hands_[i].pose.position - (physics.pose(body) * inverse(grips_[i].objectInHand)).position) > 0.6f) {
            letGo(i, physics, false);  // it is stuck behind something
            continue;
        }
        if (hands_[1 - i].held == body) {
            if (i == 1) continue;  // both hands: handled once, by the left
            const Vec3 across = hands_[1].pose.position - hands_[0].pose.position;
            const float angle = std::atan2(-across.z, across.x);
            if (!heavyActive_) {
                heavyActive_ = true;
                heavyYaw_ = angle;
                heavyRotation_ = physics.pose(body).rotation;
                for (int k = 0; k < 2; ++k) grips_[k].objectInHand = inverse(hands_[k].pose) * physics.pose(body);
            }
            Pose target;
            target.position = ((hands_[0].pose * grips_[0].objectInHand).position +
                               (hands_[1].pose * grips_[1].objectInHand).position) * 0.5f;
            target.rotation = normalize(yawRotation(angleDelta(heavyYaw_, angle)) * heavyRotation_);
            physics.driveTo(body, target, 10.0f, dt);
        } else {
            physics.driveTo(body, hands_[i].pose * grips_[i].objectInHand, 18.0f, dt);
        }
    }
}

// --------------------------------------------------------------- vaulting
// Arms cannot pull a body above its own hands, so once you have hauled yourself
// up to a ledge the last half metre is done for you.

void Player::tryStartVault(const PlayerInput& input, PhysicsWorld& physics) {
    for (int i = 0; i < 2; ++i) {
        const Grip& g = grips_[i];
        if (!hands_[i].climbing || !g.ledge) continue;
        const float pulled = g.pulledFrom - input.hands[i].pose.position.y;
        if (pulled < 0.22f || head_.position.y < g.ledge->hi.y + 0.45f) continue;
        // Land just past the edge, in the direction from the body to the hand.
        const Solid& s = *g.ledge;
        Vec3 in = flat(g.anchor - feet_);
        if (length(in) < 0.05f) in = rotate(yawRotation(yawOf(head_.rotation)), {0, 0, -1});
        const Vec3 over = g.anchor + normalize(in) * 0.25f;
        const Vec3 landing{std::clamp(over.x, s.lo.x, s.hi.x), s.hi.y + 0.02f, std::clamp(over.z, s.lo.z, s.hi.z)};
        if (!physics.walkerFits(landing, 0.9f)) continue;
        vaultTime_ = 0;
        vaultFrom_ = feet_;
        vaultTo_ = landing;
        for (HandState& h : hands_) { h.climbing = false; h.buzz = 0.6f; }
        return;
    }
}

bool Player::updateVault(const PlayerInput& input, float dt, PhysicsWorld& physics) {
    if (vaultTime_ < 0) return false;
    vaultTime_ += dt;
    const float t = std::min(1.0f, vaultTime_ / kVaultSeconds);
    // Up first, then across.
    const float up = smooth01(t / 0.7f), across = smooth01((t - 0.35f) / 0.65f);
    const Vec3 previous = feet_;
    feet_ = {mixf(vaultFrom_.x, vaultTo_.x, across), mixf(vaultFrom_.y, vaultTo_.y, up), mixf(vaultFrom_.z, vaultTo_.z, across)};
    physics.setWalkerFeet(feet_);
    origin_ = origin_ + flat(feet_ - previous);
    velocity_ = {};
    onGround_ = true;
    placeRig(input, dt, physics, false);
    if (t >= 1.0f) vaultTime_ = -1;
    return true;
}

}  // namespace vern
