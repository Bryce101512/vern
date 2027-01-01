// Ties the systems together for one local player. Knows nothing about OpenXR or
// Vulkan: input comes in, a list of things to draw comes out.
#pragma once

#include "../physics/physics_world.h"
#include "../player/avatar.h"
#include "../player/player.h"
#include "../render/draw_list.h"
#include "../audio/voice_chat.h"
#include "online.h"
#include "props.h"
#include "soundscape.h"

namespace vern {

class Game {
public:
    // `link` connects to other players; without one the game runs alone.
    // `spawn` picks one of a few starting spots so friends do not appear inside each other.
    void start(const SceneMesh& scene, Link* link = nullptr, unsigned spawn = 0);
    // Optional. Call before start(); without it the game is silent.
    void addSound(Mixer* mixer, Microphone* microphone);
    void update(const PlayerInput& input, float dt);

    const Player& player() const { return player_; }
    const DrawList& drawList() const { return draw_; }
    const PhysicsWorld& physics() const { return physics_; }
    Online& online() { return online_; }
    bool hears(int player) const { return voice_ && voice_->isTalking(player); }
    Pose propPose(size_t i) const { return online_.propPose(i); }
    BodyId propBody(size_t i) const { return props_[i].body; }
    bool showOwnHead = false;  // used by tests to picture the body from outside

private:
    struct Prop {
        PropKind kind;
        BodyId body;
        Pose home;
        float sun = 1.0f;
        float quiet = 0;   // seconds until it may make another sound
    };

    void drawProp(size_t index);
    void playSounds(const PlayerInput& input, float dt);
    void drawBoard();
    void drawOthers(float dt);
    float sunAt(Vec3 point) const;

    PhysicsWorld physics_;
    Player player_;
    Avatar avatar_;
    Online online_;
    Soundscape sound_;
    Mixer* mixer_ = nullptr;
    std::unique_ptr<VoiceChat> voice_;
    bool muteWasDown_ = false;
    float talk_ = 0;
    size_t playersBefore_ = 0;
    DrawList draw_;
    std::vector<Prop> props_;
    float bodySun_ = 1.0f;
    float handSun_[2] = {1.0f, 1.0f};
    size_t nextProp_ = 0;
};

}  // namespace vern
