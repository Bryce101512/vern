#include "jeep.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "../physics/jeep_spec.h"
#include "displays.h"

namespace vern {
namespace {

constexpr Display kTablet{{0.035f, 1.0759f, -0.5549f}, {1, 0, 0}, {0, 0.98384f, -0.17903f}, 0.244f, 0.150f};  // TABLET in tools/gear/squad.py

constexpr Vec3 kHub{-0.38f, 1.10f, -0.43f};  // middle of the steering wheel
constexpr float kRake = -0.56f;              // the column leans back 32 degrees from level

constexpr Vec3 kCoat{0.215f, 0.175f, 0.115f};  // flat tan
constexpr Paint kBlack{0.022f, 0.022f, 0.024f};
constexpr Paint kSteelPaint{0.20f, 0.21f, 0.22f};

Quat about(Vec3 axis, float angle) {
    const float s = std::sin(angle * 0.5f);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(angle * 0.5f)};
}

// Turns a wheel, whose axle runs along X with its outer side toward +X, to face this way.
Quat facing(Vec3 axle, Vec3 up = {0, 1, 0}) {
    const Vec3 z = normalize(cross(axle, up)), y = cross(z, axle);
    return fromAxes(axle, y, z);
}

// A hand's place on the steering wheel: direction around it, distance from the rim.
struct OnRim { float angle, fromRim; };
OnRim locate(Vec3 hand) {
    const Vec3 local = rotate(conjugate(about({1, 0, 0}, kRake)), hand - kHub);  // wheel lies in its own XY plane
    const float r = std::hypot(local.x, local.y);
    return {std::atan2(local.y, local.x), std::hypot(r - Jeep::kWheelRadius, local.z)};
}

}  // namespace

Pose Jeep::wheelPose(float angle) {
    // Lean the wheel back, then turn it. Seen from the seat, clockwise is a turn about -Z.
    return {kHub, normalize(about({1, 0, 0}, kRake) * about({0, 0, 1}, -angle))};
}

Pose Jeep::handOnWheel(int hand) const { return wheelPose(wheel_) * grabs_[hand].onWheel; }

void Jeep::leaveDriver() {
    for (Grab& g : grabs_) g = Grab{};
    gas_ = brake_ = 0;
}

void Jeep::toggleGear(float speed) {
    if (std::fabs(speed) < 1.2f) reverse_ = !reverse_;  // as in a real car: stop first
}

DriveCommand Jeep::driveWith(const DriverHand hands[2], float gas, float brake, float stick, bool handbrake, float speed, float slip, float dt) {
    using namespace jeep;
    int holding = 0;
    float turned = 0;
    for (int i = 0; i < 2; ++i) {
        Grab& g = grabs_[i];
        g.buzz = 0;
        const bool gripping = hands[i].tracked && hands[i].gripping;
        const OnRim at = locate(hands[i].pose.position);
        if (!gripping || (g.on && at.fromRim > 0.30f)) g.on = false;  // opened, or pulled right away
        if (gripping && !g.wasGripping && at.fromRim < 0.095f) {
            g.on = true;
            g.angle = at.angle;
            g.buzz = 0.45f;
            // Settle the hand onto the rim, keeping the way it is held.
            Pose held = hands[i].pose;
            held.position = wheelPose(0).position + rotate(wheelPose(0).rotation, Vec3{std::cos(at.angle), std::sin(at.angle), 0} * kWheelRadius);
            g.onWheel = inverse(wheelPose(wheel_)) * held;
        }
        g.wasGripping = gripping;
        if (!g.on) continue;
        turned += -angleDelta(g.angle, at.angle);  // the hand going clockwise turns the wheel clockwise
        g.angle = at.angle;
        ++holding;
    }

    const float before = wheel_;
    if (holding > 0) {
        wheel_ += turned / float(holding);
        spin_ = dt > 0 ? (wheel_ - before) / dt : 0;
    } else {
        // Nobody holds it: the front tyres pull themselves straight, harder the
        // faster you go, which is why a real wheel unwinds after a corner.
        const float pull = clampf(std::fabs(speed) / 5.0f, 0, 1.3f) * (speed < 0 ? 0.5f : 1.0f);
        const float push = std::fabs(stick) > 0.15f ? stick * 7.0f : 0.0f;  // without hands on the wheel the stick turns it
        const float goal = push != 0 ? push : -wheel_ * 2.6f * pull;
        spin_ = mixf(spin_, goal, easing(7.0f, dt));
        wheel_ += spin_ * dt;
    }
    const bool locked = std::fabs(wheel_) >= kMaxWheelTurn;
    wheel_ = clampf(wheel_, -kMaxWheelTurn, kMaxWheelTurn);
    for (Grab& g : grabs_) {
        if (!g.on) continue;
        if (locked && !atLock_) g.buzz = 0.9f;                                   // hit the stop
        else if (slip > 0.35f && speed > 3) g.buzz = std::max(g.buzz, 0.25f * slip);  // tyres letting go
        // Past the stop the hand slides round the rim instead of winding up.
    }
    atLock_ = locked;

    gas_ = gas;
    brake_ = brake;
    DriveCommand c;
    c.steer = wheel_ / kMaxWheelTurn;
    c.brake = brake;
    c.handbrake = handbrake ? 1.0f : 0.0f;
    c.throttle = reverse_ ? -gas * clampf((speed + 9.0f) / 2.0f, 0, 1) : gas;
    return c;
}

// ------------------------------------------------------------------- looks

void drawHatch(DrawList& out, uint8_t slot, Pose pose, const SoftBody& metal, const CarSkin& skin, Vec3 paint, bool lights) {
    const CarModel& model = sedanModel();
    CarDraw car;
    car.model = Vehicle::Hatch;
    car.slot = slot;
    car.metal = &metal;
    car.pose = pose;
    car.lamp = out.lamp;
    car.ambient = out.ambient;
    car.paint = paint;
    const CarDamage& d = skin.damage();
    bool open = false;
    for (size_t p = 0; p < kCarParts; ++p) open |= car.hidden[p] = d.gone[p];
    car.hidden[size_t(CarPart::Dark)] = !open;  // the inside: only seen once something has gone
    if (lights) car.shine[size_t(CarPart::TailLights)] = 0.10f;
    out.cars.push_back(car);

    const Pose outer = out.space;
    out.space = pose;
    for (int i = 0; i < 4; ++i) {
        const float side = i & 1 ? 1.0f : -1.0f;
        const Vec3 rest = model.wheels[i];
        Vec3 c = rest + movedAt(metal, model.bind(rest)) * 0.6f;
        Vec3 axle{side, 0, 0};
        if (d.flat[i]) axle = normalize(Vec3{side, 0.22f, i < 2 ? 0.25f : -0.1f});
        if (const float r = model.wheelRadius(metal, rest); r < rest.y - 0.02f) {  // something heavy has been over it
            c.y = r;
            axle = normalize(Vec3{side, 1.7f * (1 - r / rest.y), 0.1f});
        }
        out.model(Gear::CarWheel, {c, facing(axle)});
    }
    out.space = outer;
}

void Jeep::draw(DrawList& out, Pose pose, const VehicleNet& state, const SoftBody& metal, const CarSkin& skin, float speed, bool occupied[kSeats + 1], bool lights, float dt) {
    using namespace jeep;
    const CarModel& model = jeepModel();
    const CarDamage& damage = skin.damage();
    CarDraw car;
    car.model = Vehicle::Jeep;
    car.metal = &metal;
    car.pose = pose;
    car.lamp = out.lamp;
    car.ambient = out.ambient;
    car.paint = kCoat;
    for (size_t p = 0; p < kCarParts; ++p) car.hidden[p] = damage.gone[p];
    car.shine[size_t(CarPart::TailLights)] = state.brake > 0.05f ? 1.0f : lights ? 0.10f : 0.0f;
    car.shine[size_t(CarPart::HeadlightLeft)] = car.shine[size_t(CarPart::HeadlightRight)] = lights ? 1.0f : 0.0f;
    car.shine[size_t(CarPart::GlassRear)] = kScreenShine;  // here: the tablet
    out.cars.push_back(car);

    const Pose outer = out.space;
    out.space = pose;
    const bool dented = metal.isDented();
    const auto moved = [&](Vec3 p) { return dented ? movedAt(metal, model.bind(p)) : Vec3{}; };
    const auto box = [&](Vec3 c, Vec3 half, Paint p) { out.add(Shape::Cube, {c, {}}, half, p); };
    if (!damage.gone[size_t(CarPart::RearBumper)]) out.model(Gear::OffroadWheel, {Vec3{0.30f, 0.98f, 2.06f} + moved({0.30f, 0.90f, 1.90f}), facing({0, 0, 1}, {0, 1, 0})});  // the spare

    // Dashboard with working instruments.
    const Vec3 right{1, 0, 0}, up{0, 1, 0};
    const Paint lit = kScreenText, dim = kScreenDim;
    if (!car.hidden[size_t(CarPart::GlassRear)]) drawYouAreHere(out, kTablet, pose.position, yawOf(pose.rotation));
    const int mph = int(std::fabs(speed) * 2.23694f + 0.5f);
    drawText(out, std::to_string(mph), {-0.46f, 1.125f, -0.596f}, right, up, 0.046f, lit);
    drawText(out, "MPH", {-0.46f, 1.082f, -0.596f}, right, up, 0.015f, dim);
    drawText(out, state.gear < 0 ? "R" : "D", {-0.27f, 1.125f, -0.596f}, right, up, 0.046f, state.gear < 0 ? Paint{1.0f, 0.45f, 0.08f, Material::Glow} : lit);
    const int bars = int(clampf(state.rpm / 4800.0f, 0, 1) * 12.0f);
    for (int i = 0; i < 12; ++i)
        box({-0.350f + 0.0115f * float(i), 1.084f, -0.596f}, {0.0045f, i < bars ? 0.010f : 0.004f, 0.001f}, i < bars ? (i > 9 ? Paint{1, 0.08f, 0.04f, Material::Glow} : lit) : dim);

    out.model(Gear::SteeringWheel, wheelPose(state.wheel));

    // Pedals move with your triggers. Gear lever follows the gear.
    box({-0.30f, 0.66f, -0.60f + 0.045f * state.throttle}, {0.030f, 0.055f, 0.008f}, kSteelPaint);
    box({-0.42f, 0.68f, -0.60f + 0.035f * state.brake}, {0.040f, 0.040f, 0.008f}, kSteelPaint);
    if (damage.engine < 0.60f) {
        const bool bad = damage.engine < 0.25f;
        drawText(out, "ENGINE DAMAGED", {0.38f, 1.02f, -0.592f}, right, up, 0.022f, {1.0f, 0.20f, 0.04f, Material::Glow});
        drawText(out, bad ? "GET OUT AND USE A WRENCH" : "A WRENCH WILL FIX IT", {0.38f, 0.98f, -0.592f}, right, up, 0.014f, dim);
    }
    const float lean = state.gear < 0 ? 0.07f : -0.05f;
    out.model(Gear::Shifter, {{0, 0.695f, -0.10f}, about({1, 0, 0}, lean * 4)});

    for (int i = 1; i <= int(Seat::RearRight); ++i) {
        const Seat s = Seat(i);
        // Grab handle on the side of the tub. Lights up while the seat is free.
        const Vec3 h = seatHandle(s) + moved(seatHandle(s));
        const Paint grip = occupied[i] ? kSteelPaint : Paint{0.85f, 0.55f, 0.06f, Material::Glow};
        out.limb(h - Vec3{0, 0, 0.075f}, h + Vec3{0, 0, 0.075f}, 0.014f, 0.014f, grip);
        out.limb(h - Vec3{0, 0, 0.075f}, h + Vec3{-std::copysign(0.07f, h.x), -0.07f, -0.075f}, 0.010f, 0.010f, kBlack, false, false);
        out.limb(h + Vec3{0, 0, 0.075f}, h + Vec3{-std::copysign(0.07f, h.x), -0.07f, 0.075f}, 0.010f, 0.010f, kBlack, false, false);
    }

    // Road wheels: springs, steering and rolling.
    roll_ = std::fmod(roll_ - speed / jeep::kWheelRadius * dt, 6.2831853f);
    for (int i = 0; i < 4; ++i) {
        const Vec3 rest = wheelTop(i) - Vec3{0, state.spring[i], 0}, c = rest + moved(rest) * 0.55f;
        const Quat turn = yawRotation(roadAngle(i, state.wheel / kMaxWheelTurn));
        const float side = i & 1 ? 1.0f : -1.0f;
        Vec3 axle = rotate(turn, {side, 0, 0});
        const bool flat = damage.flat[i];
        if (flat) axle = normalize(axle + Vec3{0, std::sin(roll_) * 0.10f + side * 0.10f, std::cos(roll_) * 0.10f});  // buckled: it wobbles
        // The side with the bolts looks outward on both sides, so the left wheels roll the other way round.
        out.model(Gear::OffroadWheel, {c, normalize(facing(axle, {0, 1, 0}) * about({1, 0, 0}, roll_ * side))});
    }
    out.space = outer;
}

}  // namespace vern
