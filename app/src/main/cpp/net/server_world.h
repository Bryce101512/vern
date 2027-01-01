// The shared world as the server sees it: who is here, where every object is,
// and who controls it. Knows nothing about sockets, so tests can drive it directly.
#pragma once

#include <vector>

#include "../game/props.h"
#include "../physics/helicopter.h"
#include "../physics/physics_world.h"
#include "protocol.h"

namespace vern {

class ServerWorld {
public:
    ServerWorld();

    // Returns the player's number, or -1 if the room is full. The same token
    // gets the same place back for a while after a dropout.
    int join(uint64_t token, double now);
    void leave(int id, double now);
    // Bent cars: one report in, and the ones this player has yet to hear about.
    bool receiveShape(int id, const CarShape& shape, double now);
    std::vector<CarShape> shapesFor(int id);
    void receive(int id, const ClientState& state, double now);
    void step(float dt, double now);
    // `everything` includes objects that have not moved, for someone who just arrived.
    Snapshot snapshotFor(int id, double now, bool everything = true);

    int playerCount() const;
    int propCount() const { return int(props_.size()); }

private:
    struct Player {
        bool connected = false, placed = false;
        uint64_t token = 0;
        double keepUntil = 0, movedAt = 0;
        uint32_t sequence = 0;
        double clock = 1e18;      // server time minus this player's clock
        PlayerNet state;
        BodyId outline = kNoBody;
        std::vector<WorldSound> toHear;
        float health = 100;
        double hurtAt = -100, downAt = -1, homeUntil = -1;
        int score = 0;
        double renewedAt = -10;   // last asked for a new helicopter
        uint8_t hurtBy = kNobody;
        std::vector<ShotNet> toWatch;
        float shotsLeft[4] = {2, 2, 2, 2}, pelletsLeft[4] = {};  // nobody fires faster than the gun can
        std::vector<uint8_t> toSee;  // cars whose new shape it has not been sent
    };
    struct Prop {
        BodyId body = kNoBody;
        Pose home;
        uint8_t owner = kNobody;
        Claim claim = Claim::None;
        double heardAt = 0, changedAt = 0;
        PropNet heard;  // what its owner last said
        bool car = false;
        PropKind kind = PropKind::Crate;
        uint8_t state = 0;    // guns: what is loaded
        float lonely = 0;     // seconds lying about with nobody near
        uint8_t lastOwner = kNobody;
        double releasedAt = -10;
        bool moved = false;   // its owner has just respawned: may turn up anywhere once
        bool mended = false;  // being worked on with a wrench
        double shownAt = 0;
    };

    void showShape(size_t index, int except);
    bool mayClaim(int id, const Prop& prop, const PropNet& wanted) const;
    void applyOwner(Prop& prop, PropNet s, double now, float late);
    void release(Prop& prop);
    void newHelicopter(double now);
    void respawn(int id, uint8_t what, double now);
    void receiveSeated(int id, const PlayerNet& state, double now);

    PhysicsWorld physics_;
    Player players_[kMaxPlayers];
    std::vector<Prop> props_;
    double emptySince_ = 0;
    bool tidy_ = true;
    VehicleNet jeep_;  // as last reported by its driver
    HeliNet heli_;
    HeliFlight autopilot_;  // lands it if the pilot is cut off in the air
    float wear_[2] = {};    // bullet damage to the jeep and the helicopter, 1 is ruined
    void shoot(int id, const ClientState& in, double now);
    bool canSee(Vec3 from, const PlayerNet& who) const;
    Pose seatSpace(const PlayerNet& p) const;
    float wreckAlone_ = 0;  // seconds the helicopter has lain broken with nobody near
};

}  // namespace vern
