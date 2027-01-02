// The part of Game that flies the helicopter.
#include <algorithm>
#include <cmath>

#include "../physics/heli_spec.h"
#include "../render/text.h"
#include "game.h"

namespace vern {

FlightState Game::flight() const {
    FlightState f;
    f.pose = online_.propPose(kHeli);
    f.velocity = online_.propVelocity(kHeli);
    f.height = skidHeight(physics_, f.pose);
    return f;
}

void Game::useHeli(const PlayerInput& input, float dt) {
    const bool pilot = Seat(player_.seat()) == Seat::Pilot;
    if (!online_.isOurs(kHeli) && !pilot) { ranHeli_ = false; return; }
    HeliNet look = online_.heli();
    if (!ranHeli_) {  // carry on with it as it is
        flight_.rotor = look.rotor;
        helicopter_.setLever(look.lift);
        ranHeli_ = true;
    }
    const BodyId body = props_[kHeli].body;
    const FlightState state = flight();
    if (!pilot && physics_.asleep(body) && flight_.rotor < 0.02f) {
        look.rotor = 0;
        online_.setHeli(look);
        return;
    }

    HeliControls c;
    if (pilot) {
        const Pose toCar = inverse(soon(kHeli, dt));
        DriverHand hands[2];
        for (int i = 0; i < 2; ++i) {
            const HandState& h = player_.hand(i);
            hands[i].tracked = h.tracked && h.held == kNoBody;
            hands[i].gripping = h.grip > (helicopter_.holding(i) ? 0.25f : 0.5f);
            hands[i].pose = toCar * h.pose;
        }
        if (input.stance && !helpWasDown_) {
            helicopter_.setTraining(!helicopter_.training());
            keyBuzz_[1] = 0.5f;
        }
        helpWasDown_ = input.stance;
        c = helicopter_.flyWith(hands, input.moveX, input.moveY, input.turn, input.tilt, state, dt);
        for (int i = 0; i < 2; ++i) {
            player_.setBusy(i, helicopter_.holding(i));
            keyBuzz_[i] = std::max(keyBuzz_[i], helicopter_.buzz(i));
        }
        // On its side, going nowhere: put it back on its skids.
        tipped_ = rotate(state.pose.rotation, {0, 1, 0}).y < 0.5f && length(physics_.velocity(body)) < 0.8f ? tipped_ + dt : 0;
        if (tipped_ > 2.5f) {
            const Vec3 middle = (state.pose * Pose{{0, 1.15f, 0.1f}, {}}).position;
            const float drop = std::min(physics_.raycast(middle, {0, -1, 0}, 6, true), 2.0f);
            physics_.teleport(body, {middle - Vec3{0, drop - 0.12f, 0}, yawRotation(yawOf(state.pose.rotation))});
            physics_.setVelocity(body, {}, {});
            tipped_ = 0;
        }
    } else {
        helicopter_.setLever(0);
    }

    HeliHealth health;
    health.engine = engineHealth(true);
    if (health.engine < 0.5f && std::fmod(sincePlacard_ * 1.3f, 1.0f) < 0.5f - health.engine) health.engine = 0.07f;  // it coughs
    health.rotor = !look.rotorGone;
    health.tail = !look.tailGone;
    const Vec3 velocity = physics_.velocity(body), spin = physics_.spin(body);
    const HeliFlight::Push push = flight_.work(c, health, state.pose, velocity, spin, state.height, dt);
    Vec3 turned = spin + push.angular * dt;
    if (pilot && flight_.shake > 0.1f) for (float& b : keyBuzz_) b = std::max(b, 0.4f * flight_.shake);  // a warning in your hands

    look.right = c.right;
    look.forward = c.forward;
    look.turn = c.turn;
    look.lift = c.lift;
    look.rotor = flight_.rotor;
    const bool had = !look.rotorGone;
    bladeStrikes(&look, state);
    if (had && look.rotorGone) turned = turned + rotate(state.pose.rotation, {1.6f, 3.5f, -1.3f}) * flight_.rotor;  // it tears itself about
    physics_.setVelocity(body, velocity + push.linear * dt, turned);
    online_.setHeli(look);
}

// Spinning blades that meet a wall break. So does a tail rotor.
void Game::bladeStrikes(HeliNet* look, const FlightState& state) {
    if (flight_.rotor < 0.22f) return;
    const CarDamage& damage = cars_[heliCar_].skin.damage();
    const auto inWorld = [&](Vec3 v) { return (state.pose * Pose{v, {}}).position; };
    if (!look->rotorGone) {
        bool hit = damage.roof > 0.42f;
        const Vec3 hub = inWorld(heli::kHub);
        for (int i = 0; i < 4 && !hit; ++i) {
            const float a = helicopter_.bladeAngle() + 1.5707963f * float(i);
            const Vec3 way = rotate(state.pose.rotation, {std::cos(a), 0.02f, -std::sin(a)});
            hit = physics_.raycast(hub, way, heli::kRotorRadius, true) < heli::kRotorRadius - 0.05f;
        }
        look->rotorGone = hit;
    }
    if (!look->tailGone) {
        bool hit = damage.tail > 0.30f;
        const Vec3 hub = inWorld(heli::kTailHub);
        for (int i = 0; i < 3 && !hit; ++i) {
            const float a = helicopter_.bladeAngle() * 4.7f + 2.094f * float(i);
            hit = physics_.raycast(hub, rotate(state.pose.rotation, {0, std::sin(a), std::cos(a)}), heli::kTailRadius, true) < heli::kTailRadius - 0.03f;
        }
        look->tailGone = hit;
    }
}

void Game::drawHeli(float dt) {
    const HeliNet state = online_.heli();
    const FlightState f = flight();
    const Vec3 hub = (f.pose * Pose{heli::kHub, {}}).position;
    Car& car = cars_[heliCar_];
    const SoftBody& metal = physics_.metal(props_[kHeli].body);
    bool taken[kSeats + 1];
    seatsTaken(taken);

    // Blades breaking: everyone sees and hears it from the change.
    if (state.rotorGone && !heliBefore_.rotorGone) {
        effects_.blades(hub, f.pose.rotation, {0.02f, 0.02f, 0.022f}, physics_);
        effects_.crash(hub, 0.7f, physics_);
        sound_.worldSound({WorldSoundKind::Crash, hub, 1});
        if (inHelicopter(Seat(player_.seat()))) keyBuzz_[0] = keyBuzz_[1] = 1;
    }
    if (state.tailGone && !heliBefore_.tailGone) {
        const Vec3 tail = (f.pose * Pose{heli::kTailHub, {}}).position;
        effects_.crash(tail, 0.4f, physics_);
        sound_.worldSound({WorldSoundKind::Crash, tail, 0.6f});
    }
    heliBefore_ = state;

    RotorSound r;
    r.position = hub;
    r.speed = state.rotorGone ? state.rotor * 0.4f : state.rotor;
    const float lean = std::max(0.5f, rotate(f.pose.rotation, {0, 1, 0}).y);
    r.load = state.rotor * state.rotor * (0.10f + 1.65f * state.lift) / lean;
    r.engine = taken[int(Seat::Pilot)] && state.rotor > 0.001f ? engineHealth(true) : 0;
    sound_.rotor(r);

    if (length(f.pose.position - player_.head().position) > 700) return;
    heliLamp_ = mixf(heliLamp_, lampAt(f.pose.position + Vec3{0, 2.2f, 0}), easing(8.0f, dt));
    draw_.lamp = heliLamp_;
    draw_.ambient = ambientAt(hub + Vec3{0, 0.3f, 0});
    helicopter_.draw(draw_, f.pose, state, metal, car.skin, f, taken, uint8_t(heliCar_), dt);
    for (float side : {-1.0f, 1.0f}) {
        drawGun(draw_, GunKind::Nose, f.pose * Pose{{side * 0.66f, 0.56f, -1.28f}, {}}, {}, noseTurn_ * side);
        draw_.space = f.pose;
        draw_.limb({side * 0.66f, 0.58f, -1.18f}, {side * 0.42f, 0.66f, -1.18f}, 0.030f, 0.030f, {0.04f, 0.045f, 0.04f}, false, false);
        draw_.space = {};
    }
    if (Seat(player_.seat()) == Seat::Pilot && state.rotor > 0.3f) {  // where they will hit, as far away as it matters
        const Vec3 ahead = rotate(f.pose.rotation, {0, 0, -1}), right = rotate(f.pose.rotation, {1, 0, 0}), up = rotate(f.pose.rotation, {0, 1, 0});
        const Vec3 from = (f.pose * Pose{{0, 0.56f, -1.75f}, {}}).position;
        const float far = std::max(8.0f, physics_.raycast(from, ahead, 250, true) * 0.98f - 0.5f), size = far / 150;
        const Vec3 at = from + ahead * far;
        const Paint p = noseHot_ ? Paint{1.0f, 0.12f, 0.05f, Material::Glow} : Paint{0.25f, 1.0f, 0.35f, Material::Glow};
        for (const Vec3& d : {right, right * -1.0f, up, up * -1.0f}) draw_.limb(at + d * (2.2f * size), at + d * (5.5f * size), 0.32f * size, 0.32f * size, p, false, false);
        draw_.ball(at, 0.5f * size, p);
    }

    if (inHelicopter(Seat(player_.seat())) && sincePlacard_ < 40.0f) {  // how it works, above the instruments, for a little while
        const bool pilot = Seat(player_.seat()) == Seat::Pilot;
        const Paint p{0.75f, 0.78f, 0.76f, Material::Glow};
        const char* const howTo[] = {"LEFT HAND - GRIP THE YELLOW LEVER ON YOUR LEFT. LIFT TO GO UP", "RIGHT HAND - GRIP THE STICK AND TILT IT TO FLY", "TWIST THE STICK OR LEFT THUMBSTICK - TURN",
                                     "RIGHT TRIGGER - MINIGUNS     B - TRAINING MODE", "A - GET OUT ON THE GROUND     LEFT MENU BUTTON - RESPAWN"};
        draw_.space = f.pose;
        for (int i = pilot ? 0 : 4; i < 5; ++i) drawText(draw_, howTo[i], Vec3{pilot ? 0.30f : -0.42f, 1.42f - 0.026f * float(i), -1.30f}, {1, 0, 0}, {0, 1, 0}, 0.0145f, p);
        draw_.space = {};
    }

    const Vec3 above = f.pose.position + Vec3{0, 0.8f, 0};
    const Vec3 ground = above - Vec3{0, physics_.raycast(above, {0, -1, 0}, 400, true), 0};
    if (!state.rotorGone) effects_.downwash(ground, f.height, r.load, surfaceAt(ground), dt);
    const float health = engineHealth(true);
    if (health < 0.78f) effects_.engineSmoke((f.pose * Pose{{0, 2.25f, 0.8f}, {}}).position, f.velocity, health, dt);

    // Its shadow: two soft patches that spread and fade with height.
    const float high = clampf(f.height / 70.0f, 0, 1);
    const Vec3 across = rotate(yawRotation(yawOf(f.pose.rotation)), {1, 0, 0}), behind = rotate(yawRotation(yawOf(f.pose.rotation)), {0, 0, 1});
    draw_.shadow(ground + Vec3{0, 0.016f, 0}, 1.2f + 2 * high, 2.3f + 2 * high, across, 0.70f * (1 - high));
    draw_.shadow(ground + behind * 3.6f + Vec3{0, 0.015f, 0}, 0.5f + 2 * high, 2.4f + high, across, 0.40f * (1 - high));
    if (state.rotor > 0.3f && !state.rotorGone) draw_.shadow(ground + Vec3{0, 0.014f, 0}, heli::kRotorRadius, heli::kRotorRadius, across, 0.30f * (1 - high));
}

}  // namespace vern
