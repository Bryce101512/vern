// The part of Game that deals with getting in, driving and getting out.
#include <algorithm>
#include <cmath>

#include "../physics/jeep_spec.h"
#include "../render/text.h"
#include "../render/visible.h"
#include "game.h"

namespace vern {
// Where a vehicle will be drawn this frame. If we run it, physics is about to
// move it, so look one step ahead: what you hold then stays in your hand.
Pose Game::soon(size_t prop, float dt) const {
    Pose car = online_.propPose(prop);
    if (!online_.isOurs(prop)) return car;
    const BodyId body = props_[prop].body;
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
Pose Game::carSoon(float dt) const { const Seat s = Seat(player_.seat()); return soon(vehicleOf(s), dt) * seatFrame(s, online_.tank().yaw); }

void Game::seatsTaken(bool taken[kSeats + 1]) const {
    std::fill(taken, taken + kSeats + 1, false);
    taken[player_.seat()] = true;
    for (const auto& o : online_.others()) taken[o->state.seat] = true;
}

void Game::getOut(const PlayerInput& input) {
    const Seat seat = Seat(player_.seat());
    const Pose car = online_.propPose(vehicleOf(seat));
    const Vec3 own = seatExit(seat);
    const Vec3 tries[] = {own, {-own.x, own.y, own.z}, {own.x, own.y, 1.6f}, {-own.x, own.y, 1.6f}, {0, 0.05f, -2.7f}, {inHelicopter(seat) ? 2.6f : 0, 0.05f, 2.7f}, {0, inHelicopter(seat) ? 2.6f : 1.9f, 0}};
    const Vec3 big[] = {own, {-own.x, own.y, own.z}, {own.x, own.y, 1.8f}, {-own.x, own.y, 1.8f}, {0, 0.05f, -3.4f}, {0, 0.05f, 3.4f}, {0, 2.2f, 1.9f}};  // round the tank, or up on its deck
    const Quat level = yawRotation(yawOf(car.rotation));  // beside it, even if it lies on its side
    Vec3 feet;
    for (const Vec3& t : inTank(seat) ? big : tries) {
        feet = car.position + rotate(level, {t.x, 0, t.z}) + Vec3{0, 1.2f + t.y, 0};
        feet.y -= physics_.raycast(feet, {0, -1, 0}, 6.0f, true) - 0.02f;
        if (physics_.walkerFits(feet, 1.75f)) break;
    }
    jeep_.leaveDriver();
    helicopter_.leavePilot();
    tank_.letGo();
    for (int i = 0; i < 2; ++i) player_.setBusy(i, false);
    player_.stand(feet, yawOf(car.rotation), input, physics_);
    const WorldSound door{WorldSoundKind::Door, car.position + Vec3{0, 0.8f, 0}, 0.8f};
    sound_.worldSound(door);
    online_.send(door);
}

// Getting in and out, for every vehicle.
void Game::getIn(const PlayerInput& input, float dt) {
    const bool exit = input.jump && !exitWasDown_;
    exitWasDown_ = input.jump;
    if (!player_.seat() && !player_.climbing()) {  // take hold of the handle beside a free seat
        bool taken[kSeats + 1];
        seatsTaken(taken);
        for (int i = 0; i < 2 && !player_.seat(); ++i) {
            const HandState& h = player_.hand(i);
            const bool squeezing = h.tracked && h.grip > 0.5f && h.held == kNoBody;
            if (!squeezing || wasSqueezing_[i]) continue;
            for (int k = 1; k <= kSeats; ++k) {
                const Seat s = Seat(k);
                const size_t vehicle = vehicleOf(s);
                if (taken[k] || length(online_.propVelocity(vehicle)) > 2.5f) continue;
                if (length((inverse(soon(vehicle, dt)) * h.pose).position - seatHandle(s)) > (inTank(s) ? 0.21f : 0.17f)) continue;
                const Pose car = online_.propPose(vehicle);
                player_.sit(uint8_t(k), seatEyes(s), input);
                player_.ride(online_.seatSpace(s), input);
                tank_.letGo();
                jeep_.leaveDriver();
                jeep_.setWheelAngle(online_.jeep().wheel);
                helicopter_.leavePilot();
                flipped_ = tipped_ = 0;
                sincePlacard_ = 0;
                keyBuzz_[i] = 0.5f;
                const WorldSound door{WorldSoundKind::Door, car.position + Vec3{0, 0.8f, 0}, 0.8f};
                sound_.worldSound(door);
                online_.send(door);
                break;
            }
        }
    } else if (player_.seat() && exit) {
        const Seat seat = Seat(player_.seat());
        const bool still = length(online_.propVelocity(vehicleOf(seat))) < 2.5f;
        if (still && (!inHelicopter(seat) || flight().height < 1.4f)) getOut(input);
        else keyBuzz_[0] = keyBuzz_[1] = 0.3f;  // not while it is moving
    }
    for (int i = 0; i < 2; ++i) wasSqueezing_[i] = player_.hand(i).tracked && player_.hand(i).grip > 0.5f;
}

void Game::useJeep(const PlayerInput& input, float dt) {
    const BodyId body = props_[kJeep].body;
    const Pose car = online_.propPose(kJeep), toCar = inverse(soon(kJeep, dt));
    const bool ours = online_.isOurs(kJeep);
    const float speed = dot(online_.propVelocity(kJeep), rotate(car.rotation, {0, 0, -1}));
    const bool shift = input.stance && !shiftWasDown_;
    shiftWasDown_ = input.stance;

    if (!ours && Seat(player_.seat()) != Seat::Driver) {  // someone else, or the server, runs it
        ranJeep_ = false;
        return;
    }
    ranJeep_ = true;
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
        const auto pedal = [&](int i) { return fingerTaken(i) ? 0.0f : player_.hand(i).trigger; };  // that finger is on another trigger
        if (shift) jeep_.toggleGear(speed);
        c = jeep_.driveWith(hands, pedal(1), pedal(0), input.moveX, input.handbrake, speed, now.slip, dt);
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
        // Damage: less power and a stumbling engine, a pull to one side, dragging flat tyres.
        const CarDamage& damage = cars_[0].skin.damage();
        const float health = engineHealth(false);
        float power = 0.30f + 0.70f * health;
        if (health < 0.5f && std::fmod(sincePlacard_ * 1.7f, 1.0f) < 0.5f - health) power *= 0.25f;
        c.throttle *= power;
        c.steer = clampf(c.steer + damage.pull * clampf(std::fabs(speed) / 4, 0, 1), -1, 1);
        int flats = 0;
        for (int i = 0; i < 4; ++i) {
            const bool flat = damage.flat[i];
            flats += flat;
            physics_.setTyreGrip(body, i, flat ? 0.55f : 1.0f);
        }
        if (flats && std::fabs(speed) > 1) {
            c.brake = std::max(c.brake, 0.035f * float(flats));
            for (float& b : keyBuzz_) b = std::max(b, 0.12f);
        }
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

// Fits the sheet metal to the cages, and shows what has just broken off.
void Game::followCars() {
    worstCrumple_ = std::max(worstCrumple_, physics_.crumpleMicroseconds() * 0.001f);
    for (Car& car : cars_) {
        const BodyId body = props_[car.prop].body;
        const SoftBody& metal = physics_.metal(body);
        if (car.skin.version() == metal.version()) continue;
        const bool first = car.skin.version() == 0;
        car.skin.follow(physics_.carModel(body), metal);
        const CarDamage now = car.skin.damage();
        const Pose at = online_.propPose(car.prop);
        if (!first && length(at.position - player_.head().position) < 120)
            for (size_t p = 0; p < kCarParts; ++p) {
                if (!now.gone[p] || car.before.gone[p]) continue;
                const CarPart part = CarPart(p);
                const float end = physics_.carModel(body).length * 0.5f;
                const bool glass = part >= CarPart::GlassFront;
                const Vec3 place = part == CarPart::GlassFront ? Vec3{0, 1.1f, -0.6f} : part == CarPart::GlassRear ? Vec3{0, 1.1f, 1.0f}
                                 : part == CarPart::GlassLeft ? Vec3{-0.7f, 1.1f, 0.2f} : part == CarPart::GlassRight ? Vec3{0.7f, 1.1f, 0.2f}
                                 : part == CarPart::RearBumper || part == CarPart::TailLights ? Vec3{0, 0.55f, end} : Vec3{0, 0.65f, -end};
                const Vec3 where = (at * Pose{place, {}}).position;
                if (part == CarPart::FrontBumper || part == CarPart::RearBumper) effects_.loosePart(where, at.rotation, {0.74f, 0.05f, 0.04f}, {0.16f, 0.16f, 0.17f}, physics_);
                else effects_.shatter(where, glass ? 26 : 8, physics_);
                if (part != CarPart::FrontBumper && part != CarPart::RearBumper) sound_.worldSound({WorldSoundKind::Glass, where, glass ? 0.9f : 0.5f});
            }
        car.before = now;
    }
}

void Game::drawSedans(float dt) {
    constexpr Paint kPaints[] = {{0.28f, 0.030f, 0.025f}, {0.38f, 0.39f, 0.40f}, {0.035f, 0.075f, 0.19f}, {0.45f, 0.44f, 0.41f}, {0.10f, 0.15f, 0.11f},
                                 {0.34f, 0.24f, 0.045f}, {0.05f, 0.05f, 0.055f}, {0.30f, 0.33f, 0.36f}, {0.25f, 0.10f, 0.03f}};
    for (size_t k = 1; k < cars_.size(); ++k) {
        if (k == heliCar_ || k == tankCar_) continue;
        Car& car = cars_[k];
        const Pose pose = online_.propPose(car.prop);
        if (length(pose.position - player_.head().position) > 260) continue;
        draw_.lamp = props_[car.prop].lamp;
        draw_.ambient = props_[car.prop].ambient;
        drawSedan(draw_, uint8_t(k), pose, physics_.metal(props_[car.prop].body), car.skin, kPaints[(k - 1) % 9]);
        const float engine = car.skin.damage().engine;
        if (engine < 0.6f) effects_.engineSmoke((pose * Pose{{0, 0.85f, -1.5f}, {}}).position, {}, engine, dt * 0.6f);
        const float below = physics_.raycast(pose.position + Vec3{0, 0.5f, 0}, {0, -1, 0}, 4.0f, true) - 0.5f;
        draw_.shadow(pose.position + Vec3{0, 0.014f - below, 0}, 1.15f, 2.55f, rotate(yawRotation(yawOf(pose.rotation)), {1, 0, 0}), 0.75f * clampf(1.0f - below / 2.0f, 0, 1));
    }
}

// Work a wrench against the body to knock it back into shape.
void Game::useWrench(float dt) {
    clank_ -= dt;
    for (int i = 0; i < 2; ++i) {
        const HandState& h = player_.hand(i);
        bool wrench = false;
        for (const Prop& p : props_) wrench |= p.kind == PropKind::Wrench && p.body == h.held;
        if (!wrench || h.held == kNoBody || player_.seat()) continue;
        const float moved = length(h.pose.position - wrenchWas_);
        wrenchWas_ = h.pose.position;
        if (moved > 0.3f || moved < 0.20f * dt) continue;
        for (const Car& car : cars_) {
            const BodyId body = props_[car.prop].body;
            HeliNet heli = online_.heli();
            const int motor = motorOf(car.prop);
            const bool armour = car.prop == kTank;
            const bool flies = car.prop == kHeli, noBlades = flies && (heli.rotorGone || heli.tailGone);
            const bool shot = motor >= 0 && online_.wear(motor) > 0.004f;
            if ((!physics_.metal(body).isDented() && !noBlades && !shot) || physics_.metal(body).awake()) continue;
            if ((car.prop == kJeep && online_.jeep().rpm > 0) || (flies && heli.rotor > 0.05f)) continue;
            const Vec3 at = (inverse(online_.propPose(car.prop)) * h.pose).position;
            if (armour ? distanceToBox(at, {-1.45f, 0.05f, -2.65f}, {1.45f, 2.1f, 2.65f}) > 0.22f
                       : distanceToBox(at, {-0.95f, 0.05f, -2.15f}, {0.95f, flies ? 2.4f : 1.40f, flies ? 5.9f : 2.15f}) > 0.22f) continue;
            const float amount = std::min(moved * 0.10f, 0.05f);
            if (online_.joined()) online_.mendCar(car.prop, amount);
            else {
                physics_.mendMetal(body, amount);
                if (shot) online_.wearAlone(motor, -amount * 1.5f);
                if (noBlades && !physics_.metal(body).isDented()) { heli.rotorGone = heli.tailGone = false; online_.setHeli(heli); }
            }
            if (clank_ > 0) break;
            clank_ = 0.34f;
            keyBuzz_[i] = 0.5f;
            const WorldSound s{WorldSoundKind::Repair, h.pose.position, 0.7f};
            sound_.worldSound(s);
            online_.send(s);
            effects_.sparks(h.pose.position, {0, 1, 0}, 3);
            break;
        }
    }
}

// After physics: fix the player to where the vehicle really went, and keep hands on its controls.
void Game::rideVehicle(const PlayerInput& input) {
    if (!player_.seat()) return;
    const Seat seat = Seat(player_.seat());
    const bool flies = inHelicopter(seat);
    const Pose car = online_.seatSpace(seat);
    player_.ride(car, input);
    for (int i = 0; i < 2; ++i) {
        if (inTank(seat)) {
            if (tank_.holding(i)) player_.showHand(i, car * tank_.handOnControl(i));
            continue;
        }
        if (!flies && jeep_.holdingWheel(i)) player_.showHand(i, car * jeep_.handOnWheel(i));
        if (flies && helicopter_.holding(i)) player_.showHand(i, car * helicopter_.handOnControl(i));
    }
}

void Game::drawJeep(float dt) {
    const Pose car = online_.propPose(kJeep);
    const VehicleNet state = online_.jeep();
    const Vec3 velocity = online_.propVelocity(kJeep);
    const float speed = dot(velocity, rotate(car.rotation, {0, 0, -1}));
    jeepLamp_ = mixf(jeepLamp_, lampAt(car.position + Vec3{0, 1.9f, 0}), easing(8.0f, dt));
    draw_.lamp = jeepLamp_;
    draw_.ambient = ambientAt(car.position + Vec3{0, 1.9f, 0});
    bool taken[kSeats + 1];
    seatsTaken(taken);
    const SoftBody& metal = physics_.metal(props_[kJeep].body);
    jeep_.draw(draw_, car, state, metal, cars_[0].skin, speed, taken, dt);

    sincePlacard_ += dt;
    if (player_.seat() && Seat(player_.seat()) <= Seat::RearRight && sincePlacard_ < 25.0f) {  // how it works, on the dash, for a little while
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
    e.health = engineHealth(false);
    sound_.engine(e);

    for (int i = 0; i < 4; ++i) {
        const Vec3 ground = (car * Pose{jeep::wheelTop(i) - Vec3{0, state.spring[i] + jeep::kWheelRadius, 0}, {}}).position;
        if (state.spring[i] < jeep::kSpringMax - 0.01f) effects_.wheel(ground, velocity, surfaceAt(ground), state.slip, dt);
    }
    if (state.rpm > 0) effects_.exhaust((car * Pose{{-0.5f, 0.42f, 2.0f}, {}}).position, velocity, state.throttle, dt);
    if (state.rpm > 0 || e.health < 0.35f) effects_.engineSmoke((car * Pose{Vec3{0, 1.0f, -1.3f} + movedAt(metal, jeepModel().bind({0, 0.98f, -1.3f})), {}}).position, velocity, e.health, dt);

    const float below = physics_.raycast(car.position + Vec3{0, 0.5f, 0}, {0, -1, 0}, 4.0f, true) - 0.5f;
    draw_.shadow(car.position + Vec3{0, 0.014f - below, 0}, 1.15f, 2.35f, rotate(yawRotation(yawOf(car.rotation)), {1, 0, 0}),
                 0.75f * clampf(1.0f - below / 2.0f, 0, 1));
}

}  // namespace vern
