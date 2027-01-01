// The server's side of the tank: a new one when it has been wrecked, who gets run
// over, and which cars give way under it.
#include <algorithm>
#include <cmath>

#include "server_world.h"

namespace vern {

void ServerWorld::newTank(double now) {
    Prop& tank = props_[kTank];
    tankAlone_ = 0;
    tank.home = tankPlace(match_.on());
    physics_.teleport(tank.body, tank.home);
    physics_.setVelocity(tank.body, {}, {});
    tank_ = {};
    wear_[2] = 0;
    tank.changedAt = now;
}

void ServerWorld::stepTank(float dt, double now) {
    Prop& tank = props_[kTank];
    const Pose at = physics_.pose(tank.body);
    const Vec3 velocity = physics_.velocity(tank.body);

    // Empty cars do not stop it. With somebody in it, a car is a car.
    bool occupied[kHeli + 1] = {};
    for (const Player& p : players_) if (there(p) && p.state.seat && !inTank(Seat(p.state.seat))) occupied[vehicleOf(Seat(p.state.seat))] = true;
    for (size_t i = 0; i <= kHeli; ++i) if (props_[i].car) physics_.setCrushable(props_[i].body, !occupied[i]);

    // Standing in its way.
    if (length(velocity) > 2.5f && tank.owner != kNobody)
        for (int i = 0; i < kMaxPlayers; ++i) {
            Player& who = players_[i];
            if (!there(who) || !who.placed || who.health <= 0 || who.state.seat || sameSide(i, tank.owner)) continue;
            const Vec3 p = (inverse(at) * Pose{who.state.feet, {}}).position;
            const float way = dot(rotate(at.rotation, {0, 0, -1}), velocity) >= 0 ? -1.0f : 1.0f;  // which end comes first
            if (std::fabs(p.x) < tank::kHalfWide + 0.15f && p.z * way > 0.5f && p.z * way < tank::kHalfLong + 0.45f && p.y < 0.7f && p.y > -0.7f) hurt(i, 200, tank.owner, now);
        }

    // A wreck that everybody has left is replaced, as the helicopter is.
    bool alone = tank.owner == kNobody && wear_[2] >= 1;
    for (const Player& p : players_)
        if (p.connected && p.placed && (inTank(Seat(p.state.seat)) || (!p.state.seat && length(p.state.feet - at.position) < 15))) alone = false;
    tankAlone_ = alone ? tankAlone_ + dt : 0;
    if (tankAlone_ > 40) newTank(now);
}

}  // namespace vern
