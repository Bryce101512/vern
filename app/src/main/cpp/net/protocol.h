// What headsets and the server say to each other. Little-endian binary, one
// message per WebSocket frame, first byte is the type.
//
// Anything read from the network is treated as hostile: lengths are checked and
// numbers must be finite before game code sees them.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "../core/math.h"

namespace vern {

// Raise this whenever the format or the prop list changes. The server turns
// away headsets with a different number and they show "UPDATE NEEDED".
inline constexpr uint16_t kProtocolVersion = 15;

inline constexpr int kMaxPlayers = 8;
inline constexpr uint8_t kNobody = 0xff;
inline constexpr float kSendInterval = 1.0f / 30.0f;

using Bytes = std::vector<uint8_t>;

// Why a player controls an object. A stronger reason wins.
enum class Claim : uint8_t {
    None = 0,   // nobody does: the server simulates it
    Touch = 1,  // thrown, kicked or knocked by this player, until it comes to rest
    Hold = 2,   // in this player's hand
};

struct HandNet {
    bool tracked = false;
    Pose pose;
    float grip = 0, trigger = 0;
};

struct PlayerNet {
    Vec3 feet, velocity;
    Pose head;
    HandNet hands[2];
    bool onGround = true;
    uint8_t health = 100;  // as the server knows it; 0 while knocked out
    uint8_t team = 0;    // 0 Westland, 1 Eastmark. Decided by the server
    bool bot = false;    // a computer soldier
    uint8_t seat = 0;    // 0 on foot, or a Seat. Seated, all positions are in the vehicle's own space
};

// What others can see of a car besides where it is.
struct VehicleNet {
    float wheel = 0;     // steering wheel, radians, clockwise positive
    float throttle = 0, brake = 0, slip = 0;
    float rpm = 0;       // 0 when switched off
    int gear = 1;
    float spring[4] = {0.31f, 0.31f, 0.31f, 0.31f};
};

// The same for the helicopter.
struct HeliNet {
    float right = 0, forward = 0, turn = 0;  // stick and pedals, -1 to 1
    float lift = 0;      // lever, 0 to 1
    float rotor = 0;     // speed, 1 is normal
    bool rotorGone = false, tailGone = false;  // the blades have hit something
};

// And for the tank. The driver says how it moves, the gunner where it aims.
struct TankNet {
    float speed[2] = {};       // of the left and right track, metres per second
    float lever[2] = {};       // -1 to 1
    float rpm = 0;             // share of the most; 0 when switched off
    float yaw = 0, pitch = 0;  // of the turret and the gun
    bool loaded = true;
};

struct PropNet {
    uint8_t id = 0;
    Claim claim = Claim::None;
    uint8_t owner = kNobody;  // filled in by the server
    Pose pose;
    Vec3 velocity, spin;
    uint16_t state = 0;       // guns: what is loaded and fitted, see GunState
};

// Short sounds caused by a player, heard by everyone.
enum class WorldSoundKind : uint8_t { Grab, LadderGrab, LedgeGrab, Throw, Land, HitCrate, HitAmmoBox, HitCan, HitBottle, HitBall, Crash, Door, Repair, Glass, MagazineOut, MagazineIn, Rack, DryFire, RifleOut, RifleIn, RifleRack, ShellIn, Pump, Pin, Lever, RocketIn, Breech, Crunch };
inline constexpr uint8_t kWorldSoundKinds = 28;
struct WorldSound {
    WorldSoundKind kind = WorldSoundKind::Grab;
    Vec3 position;
    float strength = 1;  // 0 to 1
};

enum class BlastKind : uint8_t;

// Somebody fired. Everyone works out the flight of the bullets from this.
struct ShotNet {
    uint8_t shooter = kNobody;   // filled in by the server
    uint8_t gun = 0;             // GunKind
    uint8_t seed = 0;            // scatters the pellets the same way for all
    bool quiet = false;          // through a suppressor
    Vec3 from, direction;
};
// One of our bullets hit something that can be hurt. The server decides what it does.
struct HitNet {
    uint8_t target = 0;          // a player's number, or kHitJeep, kHitHeli
    uint8_t gun = 0;
    uint8_t part = 0;            // 0 body, 1 head, 2 legs
};
inline constexpr uint8_t kHitJeep = 0xf0, kHitHeli = 0xf1;
inline constexpr size_t kMaxShots = 48, kMaxHits = 32;

// Something blew up. The server says so, except that whoever fired a rocket says where it hit.
struct BlastNet {
    BlastKind kind = BlastKind(0);  // see game/blast.h
    uint8_t by = kNobody;
    uint8_t struck = 0xff;       // the object it hit squarely, if any
    Vec3 position;
};
inline constexpr size_t kMaxBlasts = 12;

// The token lets you reclaim your place after a dropout. The room is its six-digit code.
struct Hello { uint16_t version = kProtocolVersion; uint64_t token = 0; uint32_t room = 0; };
struct Welcome { uint8_t yourId = 0; uint8_t propCount = 0; };
enum class RejectReason : uint8_t {
    Version = 1,
    Full = 2,      // eight players are already in that room, or the server has no space for another room
    TooMany = 3,   // this address has tried too many different codes
};
struct Reject { RejectReason reason = RejectReason::Full; };

// Asked for with the menu, as bits of ClientState::ask.
inline constexpr uint16_t kRespawnMe = 1, kRespawnHeli = 2, kStartMatch = 4, kEndMatch = 8, kSwitchTeam = 16, kBotsOn = 32, kBotsOff = 64, kRespawnTank = 128, kNextHour = 512,
    kShellIn = 256;  // not from the menu: a shell has just gone into the tank's gun

struct ClientState {
    uint32_t sequence = 0;
    uint32_t timeMs = 0;  // on the sender's own clock, so the server can tell how late this is
    PlayerNet me;
    std::vector<PropNet> props;  // everything this player controls or has just let go of
    std::vector<WorldSound> sounds;
    VehicleNet jeep;     // read only from whoever drives it
    HeliNet heli;
    TankNet tank;        // the driver's half or the gunner's half counts
    float repair = 0;    // share of a car's damage this player has just mended
    uint8_t repairing = 0;  // which car
    uint16_t ask = 0;        // from the menu, see above
    uint8_t spawnAt = 0;     // where to get up in a match: 0 the base, 1 to 3 a point we hold
    std::vector<ShotNet> shots;
    std::vector<HitNet> hits;
    std::vector<BlastNet> blasts;  // our rockets that have arrived
};

enum class MatchPhase : uint8_t { Off, Playing, Over };
struct PointNet {
    uint8_t owner = 0;       // 0 nobody, 1 Westland, 2 Eastmark
    int8_t progress = 0;     // -100 all Westland, 100 all Eastmark
    bool contested = false;
};
struct MatchNet {
    MatchPhase phase = MatchPhase::Off;
    uint16_t secondsLeft = 0;
    uint16_t score[2] = {};
    PointNet points[3];
    uint8_t winner = 0;      // when it is over: 0 a draw, 1 Westland, 2 Eastmark
};
enum class BotState : uint8_t { Unavailable, Off, On };  // only for somebody alone in a room
inline constexpr uint8_t kNoGift = 0xff;

struct Snapshot {
    uint32_t timeMs = 0;       // server clock
    uint32_t ack = 0;          // newest ClientState of yours the server had seen
    struct Player { uint8_t id; PlayerNet state; };
    std::vector<Player> players;
    std::vector<PropNet> props;  // only those that changed; the rest are where they were
    std::vector<WorldSound> sounds;
    uint8_t yourSeat = 0;  // as the server sees it: 0 if someone else was there first
    uint8_t yourHealth = 100;
    uint8_t yourScore = 0;     // people you have knocked out
    uint8_t hurtBy = kNobody;  // who hit you last
    uint8_t wear[3] = {};      // damage to the jeep, the helicopter and the tank, 255 is ruined
    std::vector<ShotNet> shots;
    std::vector<BlastNet> blasts;
    VehicleNet jeep;
    HeliNet heli;
    TankNet tank;
    uint8_t yourTeam = 0;
    uint8_t yourLife = 0;      // goes up whenever the server wants you back at your spawn
    uint8_t gifts[2] = {kNoGift, kNoGift};  // guns to put on, when you get up in a match
    BotState bots = BotState::Unavailable;
    uint8_t hour = 1;          // 0 morning, 1 day, 2 evening, 3 night
    MatchNet match;
};

// 20 ms of somebody's speech. The server passes it on unopened.
struct VoicePacket {
    uint8_t player = kNobody;    // who is talking, filled in by the server
    Bytes speech;
};
inline constexpr size_t kMaxSpeech = 400;

// How a car's metal has been bent: how far each node of its cage has moved.
// Sent only while the shape is changing. Empty means as new.
struct CarShape {
    uint8_t prop = 0;
    std::vector<Vec3> moved;
};
inline constexpr size_t kMaxCageNodes = 512;

enum class MessageType : uint8_t { Hello = 1, Welcome = 2, Reject = 3, ClientState = 4, Snapshot = 5, Voice = 6, CarShape = 7 };

Bytes encode(const Hello&);
Bytes encode(const Welcome&);
Bytes encode(const Reject&);
Bytes encode(const ClientState&);
Bytes encode(const Snapshot&);
Bytes encode(const VoicePacket&);
Bytes encode(const CarShape&);

// Each returns false if the bytes are not a well-formed message of that type.
bool decode(const Bytes&, Hello*);
bool decode(const Bytes&, Welcome*);
bool decode(const Bytes&, Reject*);
bool decode(const Bytes&, ClientState*);
bool decode(const Bytes&, Snapshot*);
bool decode(const Bytes&, VoicePacket*);
bool decode(const Bytes&, CarShape*);

VehicleNet blend(const VehicleNet& a, const VehicleNet& b, float t);
TankNet blend(const TankNet& a, const TankNet& b, float t);
HeliNet blend(const HeliNet& a, const HeliNet& b, float t);
PlayerNet blend(const PlayerNet& a, const PlayerNet& b, float t);
Pose blend(const Pose& a, const Pose& b, float t);

}  // namespace vern
