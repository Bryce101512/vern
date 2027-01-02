// Keeps this headset's copy of the world in step with the server.
//
// Each loose object is run by one side at a time:
//   ours    - held, thrown or knocked by us. Our physics moves it with no delay
//             and we report where it goes.
//   theirs  - run by another player or the server. We show it a tenth of a
//             second in the past, gliding between the positions we receive.
// Taking something makes it ours immediately; if the server answers that someone
// else was first, we give it back.
#pragma once

#include <deque>
#include <memory>
#include <utility>
#include <vector>

#include "../net/net_client.h"
#include "../player/avatar.h"
#include "../player/player.h"
#include "jeep.h"
#include "props.h"
#include "seats.h"

namespace vern {

class Online {
public:
    struct Remote {
        int id = 0;
        PlayerNet state;      // where to draw them this frame
        Pose space;           // state's positions are relative to this: the car, or nothing
        Vec3 headInWorld() const { return (space * state.head).position; }
        Avatar avatar;
        BodyId outline = kNoBody;
        float lamp = 0;
    };

    void start(Link* link, PhysicsWorld* physics, std::vector<BodyId> props);

    // Call in this order every frame: begin, player update, physics step, finish.
    void begin(float dt, Player& player);
    bool mayGrab(BodyId body) const;
    void finish(float dt, const Player& player);

    // Sounds: ours go out with the next message, theirs come back when it is time to hear them.
    void send(const WorldSound& s) { if (joined_ && outbox_.size() < 8) outbox_.push_back(s); }
    std::vector<WorldSound> takeSounds() { return std::exchange(due_, {}); }
    void sendSpeech(const Bytes& speech) { if (joined_) link_->send(encode(VoicePacket{kNobody, speech})); }
    std::vector<VoicePacket> takeSpeech() { return std::exchange(speech_, {}); }

    LinkStatus status() const { return link_ ? link_->status() : LinkStatus::Off; }
    bool joined() const { return joined_; }
    int myId() const { return joined_ ? myId_ : 0; }
    std::vector<std::unique_ptr<Remote>>& others() { return others_; }
    Pose propPose(size_t index) const;   // where to draw an object
    bool isOurs(size_t index) const { return props_[index].ours && !props_[index].letGo; }
    Vec3 propVelocity(size_t index) const;

    // The jeep: what we report while we run it, and what to show whoever runs it.
    void setJeep(const VehicleNet& v) { ourJeep_ = v; }
    VehicleNet jeep() const;
    void setHeli(const HeliNet& v) { ourHeli_ = v; }
    HeliNet heli() const;
    // The tank is shared between two people: what the driver reports, and what the gunner does.
    void setTracks(const float speed[2], const float lever[2], float rpm);
    void setAim(float yaw, float pitch) { ourTank_.yaw = yaw; ourTank_.pitch = pitch; }
    void setLoaded(bool loaded);              // seen at once, and confirmed by the server a moment later
    TankNet tank() const;
    Pose seatSpace(Seat seat) const { return seat == Seat::None ? Pose{} : propPose(vehicleOf(seat)) * seatFrame(seat, tank().yaw); }
    // Combat. Alone, nobody can be hurt.
    void fire(const ShotNet& s) { if (joined_ && shots_.size() < 24) shots_.push_back(s); }
    void hit(const HitNet& h) { if (joined_ && hits_.size() < kMaxHits) hits_.push_back(h); }
    std::vector<ShotNet> takeShots() { return std::exchange(seen_, {}); }
    void blast(const BlastNet& b) { if (joined_ && ourBlasts_.size() < 4) ourBlasts_.push_back(b); }  // our rocket got there
    std::vector<BlastNet> takeBlasts() { return std::exchange(felt_, {}); }
    int health() const { return joined_ && !history_.empty() ? history_.back().yourHealth : 100; }
    int score() const { return joined_ && !history_.empty() ? history_.back().yourScore : 0; }
    int hurtBy() const { return joined_ && !history_.empty() ? history_.back().hurtBy : kNobody; }
    float wear(int motor) const { return joined_ && !history_.empty() ? history_.back().wear[motor] / 255.0f : wear_[motor]; }  // see motorOf
    void wearAlone(int motor, float by) { if (!joined_) wear_[motor] = clampf(wear_[motor] + by, 0, 1); }
    uint16_t state(size_t index) const;               // guns: what is loaded
    void setState(size_t index, uint16_t state) { props_[index].state = state; }
    void wear(std::vector<BodyId> bodies) { worn_ = std::move(bodies); }  // put away on our body: still ours
    int serverState(size_t index) const { const PropNet* n = newest(index); return n ? n->state : -1; }
    bool hasOther(size_t index) const;  // somebody else has taken it
    bool nudge(size_t index);  // we are about to push this. False if somebody else has it.

    // From the menu. The next message tells the server, and carries where we are by then.
    void cameHome() { ask_ |= kRespawnMe; }
    void ask(uint16_t what) { ask_ |= what; }
    void spawnAt(int choice) { spawnAt_ = uint8_t(choice); }
    // The match, as the server tells it. Alone there is none.
    MatchNet match() const { return joined_ && !history_.empty() ? history_.back().match : MatchNet{}; }
    BotState bots() const { return joined_ && !history_.empty() ? history_.back().bots : BotState::Unavailable; }
    int hour() const { return joined_ && !history_.empty() ? history_.back().hour : hourAlone_; }  // 0 morning, 1 day, 2 evening, 3 night
    void nextHour() { if (joined_) ask_ |= kNextHour; else hourAlone_ = (hourAlone_ + 1) % 4; }
    int team() const { return joined_ && !history_.empty() ? history_.back().yourTeam : 0; }
    int life() const { return joined_ && !history_.empty() ? history_.back().yourLife : -1; }
    int gift(int slot) const { return joined_ && !history_.empty() ? history_.back().gifts[slot] : kNoGift; }
    void newHelicopter();
    void newTank();
    void mendCar(size_t index, float amount) { repair_ += amount; repairing_ = uint8_t(index); }
    bool takeSeatLost() { return std::exchange(seatLost_, false); }  // someone else sat there first
    const std::vector<std::unique_ptr<Remote>>& others() const { return others_; }

private:
    int hourAlone_ = 1;
    struct Prop {
        BodyId body = kNoBody;
        bool ours = true;            // offline, everything is ours
        Claim claim = Claim::None;
        uint32_t claimedAt = 0;      // message number that first claimed it
        bool letGo = false;          // told the server it is at rest, awaiting its answer
        Vec3 offset;                 // hides the jump when control changes hands
        Pose shown;
        bool car = false;
        uint32_t seenShape = 0;      // as it was a frame ago
        uint32_t sentShape = 0;      // version of the bodywork the server has
        float sinceShape = 0;
        bool grenade = false;
        uint16_t state = 0;
    };
    void sendShapes(float dt, Prop* only = nullptr);

    void joinedServer(const Welcome& welcome, const Player& player);
    void leftServer();
    void accept(Player& player);
    bool fillIn(Snapshot* s) const;
    void take(Prop& prop, Claim claim);
    void giveUp(Prop& prop);
    const PropNet* newest(size_t index) const;
    void sample(double time, size_t* before, size_t* after, float* t, float* beyond) const;
    Pose propAt(size_t index) const;
    void updateOthers(float dt);
    static AvatarInput bodyOf(const Remote& o);
    friend class Game;

    Link* link_ = nullptr;
    PhysicsWorld* physics_ = nullptr;
    std::vector<Prop> props_;
    std::vector<std::unique_ptr<Remote>> others_;
    std::deque<Snapshot> history_;   // oldest first
    std::deque<double> times_;       // server time of each, in seconds
    bool joined_ = false;
    int myId_ = 0;
    uint32_t sequence_ = 0;
    double clock_ = 0, offset_ = 0;  // our time minus server time
    float sinceSent_ = 0;
    VehicleNet ourJeep_;
    HeliNet ourHeli_;
    TankNet ourTank_;
    bool aiming_ = false;      // we are the gunner
    float loadedFor_ = 0;      // seconds our own word on the gun counts
    uint8_t sentSeat_ = 0;
    uint32_t seatSince_ = 0;  // message number that first mentioned the seat we are in
    bool seatLost_ = false;
    float repair_ = 0;
    uint8_t repairing_ = 0;
    uint16_t ask_ = 0;
    uint8_t spawnAt_ = 0;
    std::deque<std::pair<double, CarShape>> shapes_;  // bent cars, waiting for the picture to catch up
    std::vector<WorldSound> outbox_, due_;
    std::deque<std::pair<double, WorldSound>> early_;  // waiting for the picture to catch up
    std::vector<VoicePacket> speech_;
    std::vector<ShotNet> shots_, seen_;
    std::vector<HitNet> hits_;
    std::deque<std::pair<double, ShotNet>> earlyShots_;
    std::vector<BlastNet> ourBlasts_, felt_;
    std::deque<std::pair<double, BlastNet>> earlyBlasts_;
    std::vector<BodyId> worn_;
    float wear_[kMotors] = {};
    // Which two snapshots to draw between, worked out once per frame.
    size_t before_ = 0, after_ = 0;
    float between_ = 0, beyond_ = 0;
};

}  // namespace vern
