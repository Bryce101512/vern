// The part of Game that runs the tank: driving it, aiming, loading and firing its gun,
// and what it does to cars in its way.
#include <algorithm>
#include <cmath>
#include <string>

#include "../render/text.h"
#include "../world/surface.h"
#include "blast.h"
#include "game.h"

namespace vern {

void Game::useTank(const PlayerInput& input, float dt) {
    const Seat seat = Seat(player_.seat());
    const BodyId body = props_[kTank].body;

    // Empty cars give way under it; ones with somebody in them do not.
    bool taken[kSeats + 1];
    seatsTaken(taken);
    for (const Car& car : cars_) {
        if (car.prop == kTank) continue;
        bool occupied = false;
        for (int s = 1; s <= kSeats; ++s) occupied |= taken[s] && vehicleOf(Seat(s)) == car.prop;
        physics_.setCrushable(props_[car.prop].body, !occupied);
    }

    // B goes to the next free place in it, so that one person can do everything.
    if (inTank(seat)) {
        const bool next = input.stance;
        if (next && !switchWasDown_)
            for (int k = 1; k < 3; ++k) {
                const Seat to = Seat(int(Seat::TankDriver) + (int(seat) - int(Seat::TankDriver) + k) % 3);
                if (taken[int(to)]) continue;
                tank_.letGo();
                for (int i = 0; i < 2; ++i) player_.setBusy(i, false);
                player_.sit(uint8_t(to), seatEyes(to), input);
                player_.ride(online_.seatSpace(to), input);
                dark_ = std::max(dark_, 0.85f);  // a blink
                sincePlacard_ = 0;
                break;
            }
        switchWasDown_ = next;
    } else {
        switchWasDown_ = true;
    }

    const Seat now = Seat(player_.seat());
    if (online_.isOurs(kTank)) {
        const Quat turned = physics_.pose(body).rotation;
        tank_.feel(dot(physics_.velocity(body), rotate(turned, {0, 0, -1})), dot(physics_.spin(body), rotate(turned, {0, 1, 0})));
    }
    const bool works = online_.wear(2) < 1;
    const auto handsIn = [&](DriverHand hands[2]) {
        const Pose toSeat = inverse(carSoon(dt));
        for (int i = 0; i < 2; ++i) {
            const HandState& h = player_.hand(i);
            hands[i].tracked = h.tracked && h.held == kNoBody && carrying_[i] < 0;
            hands[i].gripping = h.grip > (tank_.holding(i) ? 0.25f : 0.5f);
            hands[i].pose = toSeat * h.pose;
        }
    };
    if (now == Seat::TankDriver) {
        DriverHand hands[2];
        handsIn(hands);
        const float power = works ? mixf(0.55f, 1.0f, 1 - online_.wear(2)) : 0;
        const TrackCommand c = tank_.driveWith(hands, input.moveX, input.moveY, power, dt);
        physics_.driveTracks(body, c.left, c.right);
        for (int i = 0; i < 2; ++i) { player_.setBusy(i, tank_.holding(i)); keyBuzz_[i] = std::max(keyBuzz_[i], tank_.buzz(i)); }
        const PhysicsWorld::TrackState t = physics_.tracks(body);
        const float lever[2] = {tank_.lever(0), tank_.lever(1)};
        online_.setTracks(t.speed, lever, works ? 0.16f + 0.74f * tank_.effort() : 0);
        // On its side, going nowhere: put it back on its tracks.
        const Pose at = physics_.pose(body);
        flipped_ = rotate(at.rotation, {0, 1, 0}).y < 0.45f && length(physics_.velocity(body)) < 0.8f ? flipped_ + dt : 0;
        if (flipped_ > 2) {
            physics_.teleport(body, {at.position + Vec3{0, 1.2f, 0}, yawRotation(yawOf(at.rotation))});
            flipped_ = 0;
        }
    } else if (online_.isOurs(kTank)) {
        const TrackCommand c = tank_.rollOut(dt);
        physics_.driveTracks(body, c.left, c.right);
        const PhysicsWorld::TrackState t = physics_.tracks(body);
        const float lever[2] = {};
        online_.setTracks(t.speed, lever, 0);
    }
    if (now == Seat::Gunner) {
        DriverHand hands[2];
        handsIn(hands);
        TankNet t = online_.tank();
        tank_.aimWith(hands, input.turn, input.tilt, works, dt, &t.yaw, &t.pitch);
        online_.setAim(t.yaw, t.pitch);
        for (int i = 0; i < 2; ++i) {
            player_.setBusy(i, tank_.holding(i));
            keyBuzz_[i] = std::max({keyBuzz_[i], tank_.buzz(i), tank_.turning() * 0.10f});
        }
    }
    if (!inTank(now)) tank_.letGo();
}

// Taking a shell from the rack, pushing it in, and pulling the trigger.
void Game::useCannon(float dt) {
    const Seat seat = Seat(player_.seat());
    cannonCool_ -= dt;
    const auto sound = [&](WorldSoundKind kind, Vec3 at, float strength) {
        const WorldSound s{kind, at, strength};
        sound_.worldSound(s);
        online_.send(s);
    };
    if (!inTurret(seat) || down_) return;
    const Pose turret = online_.seatSpace(seat), toTurret = inverse(turret);
    const TankNet state = online_.tank();
    const Vec3 breech = (toTurret * turret * Pose{tank::kTrunnion, {std::sin(state.pitch * 0.5f), 0, 0, std::cos(state.pitch * 0.5f)}} * Pose{{0, 0.02f, tank::kBreech + 0.12f}, {}}).position;
    for (int i = 0; i < 2; ++i) {
        const HandState& h = player_.hand(i);
        const Vec3 at = (toTurret * h.pose).position;
        if (carrying_[i] == int(GunKind::Cannon)) {
            if (!state.loaded && cannonCool_ < 0.9f && length(at - breech) < 0.26f) {
                carrying_[i] = -1;
                online_.setLoaded(true);
                sound(WorldSoundKind::Breech, h.pose.position, 1);
                keyBuzz_[0] = keyBuzz_[1] = 0.8f;
            }
        } else if (freshGrip_[i] && h.tracked && h.held == kNoBody && !h.busy && carrying_[i] < 0 && !tank_.holding(i) && Tank::atRack(at)) {
            carrying_[i] = int(GunKind::Cannon);
            player_.setBusy(i, true);
            gunBusy_[i] = true;
            keyBuzz_[i] = 0.5f;
            sound(WorldSoundKind::Grab, h.pose.position, 0.8f);
        }
    }
    if (seat != Seat::Gunner) return;
    // The trigger on the handle, or the right one when that hand is empty.
    bool pull = false;
    for (int i = 0; i < 2; ++i) pull |= player_.hand(i).trigger > 0.6f && (tank_.holding(i) || (i == 1 && !fingerTaken(1) && carrying_[1] < 0 && !tank_.holding(0)));
    const bool pressed = pull && !cannonPulled_;
    cannonPulled_ = pull;
    if (!pressed) return;
    if (!state.loaded || cannonCool_ > 0 || online_.wear(2) >= 1) {
        sound(WorldSoundKind::DryFire, player_.hand(1).pose.position, 0.8f);
        return;
    }
    const Pose gun = online_.propPose(kTank) * tank::gunPose(state.yaw, state.pitch);
    const Vec3 along = rotate(gun.rotation, {0, 0, -1});
    Vec3 from = (gun * Pose{{0, 0, -tank::kBarrel - 0.05f}, {}}).position;
    // A wall closer than the muzzle: it goes off right there.
    const float clear = physics_.raycast(gun.position, along, tank::kBarrel + 0.05f, true);
    if (clear < tank::kBarrel) from = gun.position + along * std::max(0.0f, clear - 0.1f);
    dice_ = dice_ * 1664525u + 1013904223u;
    const ShotNet shot{kNobody, uint8_t(GunKind::Cannon), uint8_t(dice_ >> 24), false, from, along};
    online_.fire(shot);
    online_.setLoaded(false);
    launchRocket(shot, -1);
    cannonBlast(shot);
    sound_.play(Sound::Cannon, from, 13.0f, 0.04f, 1400);
    cannonCool_ = 1.2f;
}

// Everybody sees, hears and feels the gun go off.
void Game::cannonBlast(const ShotNet& s) {
    tank_.fired();
    effects_.muzzle(s.from, s.direction, 6.0f, 7.0f);
    effects_.cannon(s.from, s.direction, surfaceAt(s.from), physics_);
    const Pose turret = online_.propPose(kTank) * tank::turretPose(online_.tank().yaw);
    effects_.emptyShell((turret * Pose{{0.05f, tank::kTrunnion.y - 0.05f, 0.15f}, {}}).position, rotate(turret.rotation, {0.5f, 0.3f, 1.3f}), turret.position.y + 0.10f);
    if (online_.isOurs(kTank)) physics_.push(props_[kTank].body, (turret * Pose{tank::kTrunnion, {}}).position, s.direction * (-tank::kMass * 0.42f));
    const float far = length(player_.head().position - s.from);
    if (far < 9) {
        keyBuzz_[0] = keyBuzz_[1] = 1;
        rumble_ = std::max(rumble_, 0.35f);
        sound_.deafen(inTank(Seat(player_.seat())) ? 0.22f : 0.55f * (1 - far / 9));
    }
}

// Cars that we look after and the tank is on top of.
void Game::crushCars(float dt) {
    crunchQuiet_ -= dt;
    float gave = 0;
    Vec3 where;
    for (const Car& car : cars_) {
        if (car.prop == kTank || !online_.isOurs(car.prop)) continue;
        const float more = physics_.flatten(props_[car.prop].body, props_[kTank].body, dt);
        if (more > gave) { gave = more; where = physics_.pose(props_[car.prop].body).position; }
    }
    if (gave < 0.05f || crunchQuiet_ > 0) return;
    crunchQuiet_ = 0.28f;
    const WorldSound s{WorldSoundKind::Crunch, where + Vec3{0, 0.5f, 0}, clampf(0.3f + gave * 0.3f, 0, 1)};
    sound_.worldSound(s);
    effects_.crash(s.position, s.strength * 0.5f, physics_);
    online_.send(s);
    if (inTank(Seat(player_.seat()))) for (float& b : keyBuzz_) b = std::max(b, 0.5f);
}

// Where a shell fired now would land.
Vec3 Game::shellLands(Pose gun) const {
    Vec3 at = (gun * Pose{{0, 0, -tank::kBarrel}, {}}).position, v = rotate(gun.rotation, {0, 0, -kShellSpeed});
    for (int i = 0; i < 60; ++i) {
        const Vec3 to = at + v * 0.03f;
        const PhysicsWorld::Strike s = physics_.bullet(at, to, props_[kTank].body);
        if (s.body != kNoBody) return s.position + s.normal * 0.05f;
        at = to;
        v.y -= 9.81f * 0.03f;
    }
    return at;
}

void Game::drawTank(float dt) {
    const Pose pose = online_.propPose(kTank);
    const Vec3 eye = player_.head().position, velocity = online_.propVelocity(kTank);
    const TankNet state = online_.tank();
    const float health = 1 - online_.wear(2), far = length(pose.position - eye);
    const Seat seat = Seat(player_.seat());
    bool taken[kSeats + 1];
    seatsTaken(taken);

    if (tankHealth_ > 0 && health <= 0) {  // that was the end of it
        effects_.explosion((pose * Pose{{0, 1.4f, 1.9f}, {}}).position, 1.2f, true, Surface::Asphalt, physics_);
        sound_.play(Sound::Blast, pose.position + Vec3{0, 1.5f, 0}, 9, 0.05f, 900);
    }
    tankHealth_ = health;

    TankSound s;
    s.position = (pose * Pose{{0, 1.0f, 1.9f}, {}}).position;
    s.rpm = state.rpm;
    s.load = std::max(std::fabs(state.lever[0]), std::fabs(state.lever[1]));
    s.tracks = (std::fabs(state.speed[0]) + std::fabs(state.speed[1])) * 0.5f;
    s.turret = std::max(seat == Seat::Gunner ? tank_.turning() : 0.0f, clampf(std::fabs(angleDelta(turretWas_, state.yaw)) / std::max(dt, 1e-4f) / tank::kTurnRate, 0, 1));
    turretWas_ = state.yaw;
    sound_.tank(s);
    if (far > 420) return;

    tankLamp_ = mixf(tankLamp_, lampAt(pose.position + Vec3{0, 2.3f, 0}), easing(8.0f, dt));
    draw_.lamp = tankLamp_;
    draw_.ambient = ambientAt(pose.position + Vec3{0, 2.3f, 0});
    Tank::Look look;
    std::copy(std::begin(taken), std::end(taken), std::begin(look.occupied));
    look.inside = far < 9;
    look.health = health;
    const Vec3 up = rotate(pose.rotation, {0, 1, 0});
    for (int side = 0; side < 2; ++side)
        for (int i = 0; i < tank::kWheels; ++i) {  // feel for the ground under each wheel
            const bool end = i == 0 || i == tank::kWheels - 1;
            float& out = wheelsOut_[side][i];
            float goal = end ? tank::kSpringMin : 0.56f;
            if (!end && far < 60) goal = clampf(physics_.raycast((pose * Pose{tank::wheelTop(side, i), {}}).position, up * -1.0f, 1.2f, true) - tank::kWheelRadius - 0.075f, tank::kSpringMin, tank::kSpringMax);
            out += (goal - out) * easing(25, dt);
            look.ground[side][i] = out;
        }
    tank_.draw(draw_, pose, state, look, dt);

    const float speed = length(velocity);
    for (int side = 0; side < 2; ++side) {
        const Vec3 ground = (pose * Pose{{side ? tank::kHalfTrack : -tank::kHalfTrack, 0, speed > 0 ? 1.9f : 0}, {}}).position;
        effects_.wheel(ground, velocity * 1.2f, surfaceAt(ground), clampf(std::fabs(state.speed[0] - state.speed[1]) * 0.06f, 0, 0.5f), dt * 1.6f);
        if (state.rpm > 0) effects_.exhaust((pose * Pose{{side ? 0.55f : -0.55f, 1.03f, 2.85f}, {}}).position, velocity + rotate(pose.rotation, {0, 0.6f, 1.5f}), 0.3f + 0.7f * s.load, dt * 1.5f);
    }
    if (health < 0.78f) effects_.engineSmoke((pose * Pose{{0, 1.45f, 1.9f}, {}}).position, velocity, health, dt * 1.3f);

    const float below = physics_.raycast(pose.position + Vec3{0, 0.5f, 0}, {0, -1, 0}, 4.0f, true) - 0.5f;
    draw_.shadow(pose.position + Vec3{0, 0.014f - below, 0}, 1.9f, 3.2f, rotate(yawRotation(yawOf(pose.rotation)), {1, 0, 0}), 0.94f * clampf(1.0f - below / 2.0f, 0, 1), true);

    if (seat == Seat::Gunner && health > 0) {
        const Pose gun = pose * tank::gunPose(state.yaw, state.pitch);
        const Vec3 at = shellLands(gun), way = at - eye, right = normalize(cross(way, {0, 1, 0})), over = normalize(cross(right, way));
        const float range = length(way), size = range / 110;
        const Paint p = !state.loaded ? Paint{1.0f, 0.55f, 0.06f, Material::Glow} : Paint{0.25f, 1.0f, 0.35f, Material::Glow};
        const Vec3 near = eye + way * std::max(0.5f, 1 - 1.5f / std::max(range, 3.0f));  // a little in front, so a wall does not hide it
        for (const Vec3& d : {right, right * -1.0f, over * -1.0f}) draw_.limb(near + d * (1.4f * size), near + d * (4.8f * size), 0.20f * size, 0.20f * size, p, false, false);
        draw_.ball(near, 0.30f * size, p);
        drawText(draw_, state.loaded ? std::to_string(int(range)) + " M" : "LOAD A SHELL", near + over * (3.4f * size), right, over, 2.2f * size, p);
    }
    if (inTank(seat) && sincePlacard_ < 40.0f) {
        static const char* const kDriver[] = {"ONE LEVER FOR EACH TRACK. PUSH BOTH TO GO", "PUSH ONE TO TURN. OR USE THE LEFT THUMBSTICK", "B: TO THE GUN     A: GET OUT"};
        static const char* const kGunner[] = {"GRIP THE HANDLE AND MOVE IT TO AIM. TRIGGER FIRES", "TAKE A SHELL FROM THE RACK AND PUSH IT INTO THE GUN", "B: NEXT PLACE     A: GET OUT"};
        static const char* const kLoader[] = {"TAKE A SHELL FROM THE RACK BEHIND YOU", "PUSH IT INTO THE BACK OF THE GUN", "B: TO THE DRIVER'S SEAT     A: GET OUT"};
        const char* const* lines = seat == Seat::TankDriver ? kDriver : seat == Seat::Gunner ? kGunner : kLoader;
        draw_.space = online_.seatSpace(seat);
        const Vec3 at = seatEyes(seat) + (seat == Seat::TankDriver ? Vec3{0, 0.190f, -0.31f} : seat == Seat::Gunner ? Vec3{0.02f, -0.150f, -0.44f} : Vec3{0, -0.10f, -0.26f});
        for (int i = 0; i < 3; ++i) drawText(draw_, lines[i], at - Vec3{0, 0.0175f * float(i), 0}, {1, 0, 0}, {0, 1, 0}, seat == Seat::Gunner ? 0.0074f : 0.0088f, {0.75f, 0.78f, 0.76f, Material::Glow});
        if (health < 0.5f) drawText(draw_, health <= 0 ? "KNOCKED OUT. GET OUT" : "BADLY HIT", at + Vec3{0, 0.024f, 0}, {1, 0, 0}, {0, 1, 0}, 0.012f, {1.0f, 0.20f, 0.04f, Material::Glow});
        draw_.space = {};
    }
}

}  // namespace vern
