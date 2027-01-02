// The shared world as the server sees it: who is here, where every object is,
// and who controls it. Knows nothing about sockets, so tests can drive it directly.
#pragma once

#include <vector>

#include "../game/props.h"
#include "../game/seats.h"
#include "../physics/helicopter.h"
#include "../physics/physics_world.h"
#include "bots.h"
#include "match.h"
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

    int playerCount() const;  // people, not bots
    const Match& match() const { return match_; }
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
        double switchedAt = -10;
        double renewedAt = -10;   // last asked for a new helicopter
        uint8_t hurtBy = kNobody;
        bool bot = false;
        int team = 0;
        uint8_t life = 0;         // counts up each time we send them back to their spawn
        int spawnAt = 0;          // 0 the base, or the point they would like
        uint8_t gifts[2] = {kNoGift, kNoGift};
        std::vector<ShotNet> toWatch;
        float shotsLeft[size_t(GunKind::Count)] = {2, 2, 2, 1, 2, 1}, pelletsLeft[size_t(GunKind::Count)] = {};  // nobody fires faster than the gun can
        std::vector<BlastNet> toFeel;
        struct Rocket { Vec3 from, along; double at; bool shell; };
        std::vector<Rocket> rockets;  // fired, and still in the air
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
        uint16_t state = 0;   // guns: what is loaded
        float lonely = 0;     // seconds lying about with nobody near
        uint8_t lastOwner = kNobody;
        double releasedAt = -10;
        double givenAt = -10;  // handed out by us, and not yet reported back
        bool moved = false;   // its owner has just respawned: may turn up anywhere once
        bool mended = false;  // being worked on with a wrench
        double shownAt = 0;
        // Grenades, see server_blasts.cpp.
        double readyAt = 0, goesOffAt = 0, smokesAt = 0;
        uint8_t thrower = kNobody;
    };

    void showShape(size_t index, int except);
    bool mayClaim(int id, const Prop& prop, const PropNet& wanted) const;
    void applyOwner(Prop& prop, PropNet s, double now, float late);
    void release(Prop& prop);
    void newHelicopter(double now);
    void newTank(double now);
    void stepTank(float dt, double now);   // server_tank.cpp
    void respawn(int id, uint16_t what, double now);
    void receiveSeated(int id, const PlayerNet& state, double now);

    PhysicsWorld physics_;
    Player players_[kMaxPlayers];
    std::vector<Prop> props_;
    double emptySince_ = 0;
    bool tidy_ = true;
    VehicleNet jeep_;  // as last reported by its driver
    HeliNet heli_;
    HeliFlight autopilot_;  // lands it if the pilot is cut off in the air
    TankNet tank_;
    double tankFiredAt_ = -10;
    float wear_[kMotors] = {};    // damage to the jeep, the helicopter and the tank, 1 is ruined
    void shoot(int id, const ClientState& in, double now);
    // Grenades, rockets and explosions, in server_blasts.cpp.
    void stow(Prop& prop, bool ready, double now);
    void light(Prop& prop, int by, double at);
    bool mayTakeGrenade(int id, const Prop& prop, const PropNet& wanted) const;
    void hearGrenade(Prop& prop, int id, const PropNet& s, double at);
    void hearRockets(int id, const ClientState& in, double now);
    void refill(int id, double now);
    void stepGrenades(float dt, double now);
    void blast(const BlastNet& b, int except, double now);
    bool smokeBetween(Vec3 a, Vec3 b) const;
    void hurt(int victim, float damage, int by, double now);
    bool there(const Player& p) const { return p.connected || p.bot; }
    bool sameSide(int a, int b) const { return match_.on() && players_[a].team == players_[b].team; }
    int smallerTeam(int except) const;
    void sendHome(int id, double now);      // to their spawn, armed
    void arm(int id, double now);
    void startMatch(double now);
    void endMatch(double now);
    Match match_;
    // Computer soldiers, in server_bots.cpp.
    Bot bots_[kMaxPlayers];
    bool wantBots_ = false;
    uint8_t hour_ = 1;        // 0 morning, 1 day, 2 evening, 3 night
    bool lampOn(int player) const;  // does a lamp or a shot give them away?
    double now_ = 0;
    int nextBot_ = 0;
    void stepBots(float dt, double now);
    void removeBots();
    void placeBot(int id, double now);
    void botSenses(int id);
    void botWalks(int id, float dt);
    void botShoots(int id, double now);
    void botPose(int id);
    bool canSee(Vec3 from, const PlayerNet& who) const;
    Pose seatSpace(const PlayerNet& p) const;
    float tankAlone_ = 0;   // the same for the tank
    float wreckAlone_ = 0;  // seconds the helicopter has lain broken with nobody near
};

}  // namespace vern
