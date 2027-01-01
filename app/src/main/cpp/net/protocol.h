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
inline constexpr uint16_t kProtocolVersion = 2;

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
};

struct PropNet {
    uint8_t id = 0;
    Claim claim = Claim::None;
    uint8_t owner = kNobody;  // filled in by the server
    Pose pose;
    Vec3 velocity, spin;
};

// Short sounds caused by a player, heard by everyone.
enum class WorldSoundKind : uint8_t { Grab, LadderGrab, LedgeGrab, Throw, Land, HitCrate, HitAmmoBox, HitCan, HitBottle, HitBall };
inline constexpr uint8_t kWorldSoundKinds = 10;
struct WorldSound {
    WorldSoundKind kind = WorldSoundKind::Grab;
    Vec3 position;
    float strength = 1;  // 0 to 1
};

struct Hello { uint16_t version = kProtocolVersion; uint64_t token = 0; };  // the token lets you reclaim your place after a dropout
struct Welcome { uint8_t yourId = 0; uint8_t propCount = 0; };
enum class RejectReason : uint8_t { Version = 1, Full = 2 };
struct Reject { RejectReason reason = RejectReason::Full; };

struct ClientState {
    uint32_t sequence = 0;
    PlayerNet me;
    std::vector<PropNet> props;  // everything this player controls or has just let go of
    std::vector<WorldSound> sounds;
};

struct Snapshot {
    uint32_t timeMs = 0;       // server clock
    uint32_t ack = 0;          // newest ClientState of yours the server had seen
    struct Player { uint8_t id; PlayerNet state; };
    std::vector<Player> players;
    std::vector<PropNet> props;  // only those that changed; the rest are where they were
    std::vector<WorldSound> sounds;
};

// 20 ms of somebody's speech. The server passes it on unopened.
struct VoicePacket {
    uint8_t player = kNobody;    // who is talking, filled in by the server
    Bytes speech;
};
inline constexpr size_t kMaxSpeech = 400;

enum class MessageType : uint8_t { Hello = 1, Welcome = 2, Reject = 3, ClientState = 4, Snapshot = 5, Voice = 6 };

Bytes encode(const Hello&);
Bytes encode(const Welcome&);
Bytes encode(const Reject&);
Bytes encode(const ClientState&);
Bytes encode(const Snapshot&);
Bytes encode(const VoicePacket&);

// Each returns false if the bytes are not a well-formed message of that type.
bool decode(const Bytes&, Hello*);
bool decode(const Bytes&, Welcome*);
bool decode(const Bytes&, Reject*);
bool decode(const Bytes&, ClientState*);
bool decode(const Bytes&, Snapshot*);
bool decode(const Bytes&, VoicePacket*);

PlayerNet blend(const PlayerNet& a, const PlayerNet& b, float t);
Pose blend(const Pose& a, const Pose& b, float t);

}  // namespace vern
