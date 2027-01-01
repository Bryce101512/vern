// The part of Game that deals with getting in, driving and getting out.
#include <algorithm>
#include <cmath>

#include "../physics/jeep_spec.h"
#include "../render/text.h"
#include "game.h"

namespace vern {
// Where the car will be drawn this frame. If we run it, physics is about to
// move it, so look one step ahead: what you hold then stays in your hand.
Pose Game::carSoon(float dt) const {
    Pose car = online_.propPose(kJeep);
    if (!online_.isOurs(kJeep)) return car;
    const BodyId body = props_[kJeep].body;
    const Vec3 spin = physics_.spin(body);
    const float turn = length(spin) * dt;
    if (turn > 1e-5f) {
        const Vec3 axis = spin * (1.0f / length(spin));
        const float s = std::sin(turn * 0.5f);
        car.rotation = normalize(Quat{axis.x * s, axis.y * s, axis.z * s, std::cos(turn * 0.5f)} * car.rotation);
    }
    car.position = car.position + physics_.velocity(body) * dt;
    return car;
}

void Game::seatsTaken(bool taken[kSeats + 1]) const {
    std::fill(taken, taken + kSeats + 1, false);
    taken[player_.seat()] = true;
    for (const auto& o : online_.others()) taken[o->state.seat] = true;
}

void Game::getOut(const PlayerInput& input) {
    const Pose car = online_.propPose(kJeep);
    const Seat seat = Seat(player_.seat());
    const Vec3 own = seatExit(seat);
    const Vec3 tries[] = {own, {-own.x, own.y, own.z}, {own.x, own.y, 1.6f}, {-own.x, own.y, 1.6f}, {0, 0.05f, 2.7f}, {0, 0.05f, -2.7f}, {0, 1.9f, 0}};
    const Quat level = yawRotation(yawOf(car.rotation));  // beside it, even if it lies on its side
    Vec3 feet;
    for (const Vec3& t : tries) {
        feet = car.position + rotate(level, {t.x, 0, t.z}) + Vec3{0, 1.2f + t.y, 0};
        feet.y -= physics_.raycast(feet, {0, -1, 0}, 6.0f, true) - 0.02f;
        if (physics_.walkerFits(feet, 1.75f)) break;
    }
    jeep_.leaveDriver();
    for (int i = 0; i < 2; ++i) player_.setBusy(i, false);
    player_.stand(feet, yawOf(car.rotation), input, physics_);
    const WorldSound door{WorldSoundKind::Door, car.position + Vec3{0, 0.8f, 0}, 0.8f};
    sound_.worldSound(door);
    online_.send(door);
}

void Game::useJeep(const PlayerInput& input, float dt) {
    const BodyId body = props_[kJeep].body;
    const Pose car = online_.propPose(kJeep), toCar = inverse(carSoon(dt));
    const bool ours = online_.isOurs(kJeep);
    const float speed = dot(online_.propVelocity(kJeep), rotate(car.rotation, {0, 0, -1}));
    const bool exit = input.jump && !exitWasDown_, shift = input.stance && !shiftWasDown_;
    exitWasDown_ = input.jump;
    shiftWasDown_ = input.stance;

    // Getting in: take hold of the handle beside a free seat.
    if (!player_.seat() && std::fabs(speed) < 2.5f && !player_.climbing()) {
        bool taken[kSeats + 1];
        seatsTaken(taken);
        for (int i = 0; i < 2 && !player_.seat(); ++i) {
            const HandState& h = player_.hand(i);
            const bool squeezing = h.tracked && h.grip > 0.5f && h.held == kNoBody;
            const bool fresh = squeezing && !wasSqueezing_[i];
            if (!fresh) continue;
            const Vec3 at = (toCar * h.pose).position;
            for (int s = 1; s <= kSeats; ++s) {
                if (taken[s] || length(at - seatHandle(Seat(s))) > 0.17f) continue;
                player_.sit(uint8_t(s), seatEyes(Seat(s)), input);
                player_.ride(car, input);
                jeep_.leaveDriver();
                jeep_.setWheelAngle(online_.jeep().wheel);
                flipped_ = 0;
                sincePlacard_ = 0;
                keyBuzz_[i] = 0.5f;
                const WorldSound door{WorldSoundKind::Door, car.position + Vec3{0, 0.8f, 0}, 0.8f};
                sound_.worldSound(door);
                online_.send(door);
                break;
            }
        }
    } else if (player_.seat() && exit) {
        if (std::fabs(speed) < 2.5f) { getOut(input); return; }
        keyBuzz_[0] = keyBuzz_[1] = 0.3f;  // not while it is moving
    }
    for (int i = 0; i < 2; ++i) wasSqueezing_[i] = player_.hand(i).tracked && player_.hand(i).grip > 0.5f;

    if (!ours && Seat(player_.seat()) != Seat::Driver) return;  // someone else, or the server, runs it
    VehicleNet look;
    DriveCommand c{0, jeep_.wheelAngle() / jeep::kMaxWheelTurn, 0.35f, 1};
    const PhysicsWorld::VehicleState now = physics_.vehicle(body);
    const bool driving = Seat(player_.seat()) == Seat::Driver;
    if (driving) {
        DriverHand hands[2];
        for (int i = 0; i < 2; ++i) {
            const HandState& h = player_.hand(i);
            hands[i].tracked = h.tracked && h.held == kNoBody;
            hands[i].gripping = h.grip > (jeep_.holdingWheel(i) ? 0.25f : 0.5f);
            hands[i].pose = toCar * h.pose;
        }
        if (shift) jeep_.toggleGear(speed);
        c = jeep_.driveWith(hands, player_.hand(1).trigger, player_.hand(0).trigger, input.moveX, input.handbrake, speed, now.slip, dt);
        for (int i = 0; i < 2; ++i) {
            player_.setBusy(i, jeep_.holdingWheel(i));
            keyBuzz_[i] = std::max(keyBuzz_[i], jeep_.wheelBuzz(i));
        }
        // On its side or roof, going nowhere: put it back on its wheels.
        flipped_ = rotate(car.rotation, {0, 1, 0}).y < 0.45f && length(physics_.velocity(body)) < 1.0f ? flipped_ + dt : 0;
        if (flipped_ > 1.5f) {
            physics_.teleport(body, {car.position + Vec3{0, 0.9f, 0}, yawRotation(yawOf(car.rotation))});
            physics_.setVelocity(body, {}, {});
            flipped_ = 0;
        }
        look.rpm = std::max(now.rpm, 1.0f);
    }
    physics_.drive(body, c.throttle, c.steer, c.brake, c.handbrake);
    look.wheel = jeep_.wheelAngle();
    look.throttle = driving ? std::fabs(c.throttle) : 0;
    look.brake = driving ? std::max(c.brake, c.handbrake) : 0;
    look.slip = now.slip;
    look.gear = jeep_.reverse() ? -1 : 1;
    std::copy(std::begin(now.spring), std::end(now.spring), std::begin(look.spring));
    online_.setJeep(look);
}

// After physics: fix the player to where the car really went, and keep hands on the rim.
void Game::rideJeep(const PlayerInput& input) {
    if (!player_.seat()) return;
    const Pose car = online_.propPose(kJeep);
    player_.ride(car, input);
    for (int i = 0; i < 2; ++i)
        if (jeep_.holdingWheel(i)) player_.showHand(i, car * jeep_.handOnWheel(i));
}

void Game::drawJeep(float dt) {
    const Pose car = online_.propPose(kJeep);
    const VehicleNet state = online_.jeep();
    const Vec3 velocity = online_.propVelocity(kJeep);
    const float speed = dot(velocity, rotate(car.rotation, {0, 0, -1}));
    jeepSun_ = mixf(jeepSun_, sunAt(car.position + Vec3{0, 1.9f, 0}), easing(8.0f, dt));
    draw_.sun = jeepSun_;
    draw_.ambient = 1.0f;
    bool taken[kSeats + 1];
    seatsTaken(taken);
    jeep_.draw(draw_, car, state, speed, taken, dt);

    sincePlacard_ += dt;
    if (player_.seat() && sincePlacard_ < 25.0f) {  // how it works, on the dash, for a little while
        const bool driver = Seat(player_.seat()) == Seat::Driver;
        const Vec3 at = driver ? Vec3{0.02f, 1.20f, -0.66f} : Vec3{0.38f, 1.14f, -0.66f};
        const Paint p{0.75f, 0.78f, 0.76f, Material::Glow};
        const char* const howTo[] = {"GRIP THE WHEEL", "RIGHT TRIGGER GO", "LEFT TRIGGER BRAKE", "B REVERSE", "A GET OUT"};
        draw_.space = car;
        for (int i = driver ? 0 : 4; i < 5; ++i) drawText(draw_, howTo[i], at - Vec3{0, 0.026f * float(i), -0.065f}, {1, 0, 0}, {0, 1, 0}, 0.016f, p);
        draw_.space = {};
    }

    EngineSound e;
    e.position = (car * Pose{{0, 0.85f, -1.2f}, {}}).position;
    e.rpm = state.rpm;
    e.load = state.throttle;
    e.skid = state.slip;
    e.speed = length(velocity);
    sound_.engine(e);

    const float below = physics_.raycast(car.position + Vec3{0, 0.5f, 0}, {0, -1, 0}, 4.0f, true) - 0.5f;
    draw_.shadow(car.position + Vec3{0, 0.014f - below, 0}, 1.15f, 2.35f, rotate(yawRotation(yawOf(car.rotation)), {1, 0, 0}),
                 0.75f * clampf(1.0f - below / 2.0f, 0, 1));
}

}  // namespace vern
