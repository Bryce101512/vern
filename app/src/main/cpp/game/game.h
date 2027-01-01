// Ties the systems together for one local player. Knows nothing about OpenXR or
// Vulkan: input comes in, a list of things to draw comes out.
#pragma once

#include "../physics/physics_world.h"
#include "../player/avatar.h"
#include "../player/player.h"
#include "../render/draw_list.h"
#include "../audio/voice_chat.h"
#include "room_code.h"
#include "effects.h"
#include "helicopter.h"
#include "jeep.h"
#include "keypad.h"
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
    float keyBuzz(int hand) const { return keyBuzz_[hand]; }  // vibration from the keypad this frame
    bool hears(int player) const { return voice_ && voice_->isTalking(player); }
    Pose propPose(size_t i) const { return online_.propPose(i); }
    BodyId propBody(size_t i) const { return props_[i].body; }
    std::function<void(uint32_t)> onRoomChanged;  // so the app can remember it
    void setDetail(float d) { detail_ = d; }  // share of full resolution, for the board
    const Effects& effects() const { return effects_; }
    const CarDamage& carDamage(size_t car = 0) const { return cars_[car].skin.damage(); }
    size_t carCount() const { return cars_.size(); }
    VehicleNet jeepLook() const { return online_.jeep(); }
    HeliNet heliLook() const { return online_.heli(); }
    FlightState flight() const;
    bool showOwnHead = false;  // used by tests to picture the body from outside

private:
    struct Prop {
        PropKind kind;
        BodyId body;
        Pose home;
        float sun = 1.0f, ambient = 1.0f;
        float quiet = 0;   // seconds until it may make another sound
    };

    void drawProp(size_t index);
    void playSounds(const PlayerInput& input, float dt);
    void drawBoard();
    void useKeypad(float dt);
    void drawOthers(float dt);
    // game_jeep.cpp
    Pose carSoon(float dt) const;  // the vehicle we sit in
    Pose soon(size_t prop, float dt) const;
    void getIn(const PlayerInput& input, float dt);
    void seatsTaken(bool taken[kSeats + 1]) const;
    void useJeep(const PlayerInput& input, float dt);
    void rideVehicle(const PlayerInput& input);
    // game_heli.cpp
    void useHeli(const PlayerInput& input, float dt);
    void bladeStrikes(HeliNet* look, const FlightState& state);
    void drawHeli(float dt);
    void getOut(const PlayerInput& input);
    void drawJeep(float dt);
    void followCars();
    void drawSedans(float dt);
    void useWrench(float dt);
    float ambientAt(Vec3 point) const;
    float sunAt(Vec3 point) const;

    PhysicsWorld physics_;
    Player player_;
    Avatar avatar_;
    Online online_;
    Soundscape sound_;
    Mixer* mixer_ = nullptr;
    std::unique_ptr<VoiceChat> voice_;
    bool muteWasDown_ = false;
    Link* link_ = nullptr;
    Jeep jeep_;
    Helicopter helicopter_;
    HeliFlight flight_;
    HeliNet heliBefore_;
    bool ranHeli_ = false, helpWasDown_ = false;
    float heliSun_ = 1, tipped_ = 0;
    size_t heliCar_ = 0;       // its place in cars_
    bool exitWasDown_ = false, shiftWasDown_ = false, wasSqueezing_[2] = {};
    float flipped_ = 0;        // seconds the jeep has been lying on its side
    float jeepSun_ = 1, sincePlacard_ = 99;
    Effects effects_;
    struct Car {
        size_t prop = 0;
        CarSkin skin;
        CarDamage before;      // to notice what has just broken
        float smoke = 1;
    };
    std::vector<Car> cars_;    // the jeep first
    float worstCrumple_ = 0;   // milliseconds, for the board
    bool ranJeep_ = false;
    float clank_ = 0;
    Vec3 wrenchWas_;
    float frameTime_ = 1.0f / 90, detail_ = 1;
    Keypad keypad_;
    std::string typed_;        // room code so far
    float sinceTyped_ = 0;
    float keyBuzz_[2] = {};
    float talk_ = 0;
    size_t playersBefore_ = 0;
    DrawList draw_;
    std::vector<Prop> props_;
    float bodySun_ = 1.0f, bodyAmbient_ = 1.0f;
    float handSun_[2] = {1.0f, 1.0f};
    size_t nextProp_ = 0;
};

}  // namespace vern
