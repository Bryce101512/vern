// Ties the systems together for one local player. Knows nothing about OpenXR or
// Vulkan: input comes in, a list of things to draw comes out.
#pragma once

#include "../physics/physics_world.h"
#include "../player/avatar.h"
#include "../player/player.h"
#include "../render/draw_list.h"
#include "../audio/voice_chat.h"
#include "room_code.h"
#include "blast.h"
#include "effects.h"
#include "gun_parts.h"
#include "guns.h"
#include "helicopter.h"
#include "jeep.h"
#include "keypad.h"
#include "quick_menu.h"
#include "match_spec.h"
#include "online.h"
#include "props.h"
#include "soundscape.h"
#include "tank.h"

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
    const std::vector<Gun>& guns() const { return guns_; }
    const std::vector<Bullet>& bullets() const { return bullets_; }
    const std::vector<Target>& targets() const { return targets_; }
    const std::vector<Rocket>& rockets() const { return rockets_; }
    size_t scorches() const { return scorches_.size(); }
    Pose chestPose(int which) const;  // where a grenade hangs
    size_t holes() const { return holes_.size(); }
    float noseSpin() const { return noseSpin_; }
    const Surroundings& around() const { return sound_.around(); }
    const QuickMenu& menu() const { return menu_; }
    const std::string& news() const { return news_; }
    int wornGun(int slot) const { return worn_[slot]; }
    bool knockedOut() const { return down_; }
    HeliNet heliLook() const { return online_.heli(); }
    FlightState flight() const;
    const Tank& tank() const { return tank_; }
    TankNet tankLook() const { return online_.tank(); }
    int carrying(int hand) const { return carrying_[hand]; }
    bool showOwnHead = false;  // used by tests to picture the body from outside

private:
    struct Prop {
        PropKind kind;
        BodyId body;
        Pose home;
        float lamp = 0, ambient = 1.0f;
        float quiet = 0;   // seconds until it may make another sound
    };

    void drawProp(size_t index);
    void playSounds(const PlayerInput& input, float dt);
    void drawBoard();
    void useKeypad(float dt);
    void useMenu(const PlayerInput& input, float dt);
    void respawnNow(const PlayerInput& input);  // what the menu asked for last frame
    void goHome(const PlayerInput& input);
    std::vector<MenuItem> menuItems() const;
    // game_match.cpp
    void followMatch(float dt);
    void wearGifts();
    void drawMatch();
    void announce(std::string words, Paint color, Sound sound);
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
    // game_tank.cpp
    void useTank(const PlayerInput& input, float dt);
    void useCannon(float dt);
    void cannonBlast(const ShotNet& shot);
    void crushCars(float dt);
    void drawTank(float dt);
    Vec3 shellLands(Pose gun) const;
    // game_guns.cpp
    PlayerInput feelHealth(const PlayerInput& input, float dt);
    Pose beltPose(float dt);
    Pose holster(Pose belt, int slot) const;
    void useGuns(const PlayerInput& input, float dt);
    void useNoseGuns(float dt);
    void flash(const ShotNet& shot);
    void coolGuns(float dt);
    void noseFlash(const ShotNet& shot);
    void spawnBullets(const ShotNet& shot, int shooter);  // shooter -1 is us
    void flyBullets(float dt);
    void drawGuns();
    // game_blasts.cpp
    void useGrenades(float dt);
    void soloGrenades(float dt);
    void launchRocket(const ShotNet& shot, int shooter);
    void flyRockets(float dt);
    void showBlast(const BlastNet& blast);
    void drawBlasts(float dt);
    bool isGrenadeBody(BodyId body) const;
    bool fingerTaken(int i) const { return player_.isGun(player_.hand(i).held) || isGrenadeBody(player_.hand(i).held); }  // its trigger does something else
    float engineHealth(bool heli) const;  // the jeep or the helicopter
    void getOut(const PlayerInput& input);
    void drawJeep(float dt);
    void followCars();
    void drawSedans(float dt);
    void useWrench(float dt);
    float ambientAt(Vec3 point) const;
    float lampAt(Vec3 point) const;
    void followHour(float dt);
    void useParts();
    void fitPart(const Gun& gun, GunPart part, bool on);
    const Gun* gunToFit() const;
    void drawLights();
    void lookThrough();
    void drawBench();

    PhysicsWorld physics_;
    Player player_;
    Avatar avatar_;
    Online online_;
    Daylight day_;
    float hourFade_ = 0;  // 0 to 1 and back: your eyes close while the sun jumps
    bool hourSeen_ = false, fitting_ = false;  // fitting_: the menu shows what goes on the gun
    bool switchWas_[2] = {};
    std::vector<SceneMesh::LampSpot> lamps_;
    float benchLamp_ = 0;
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
    float heliLamp_ = 0, tipped_ = 0;
    size_t heliCar_ = 0;       // its place in cars_
    Tank tank_;
    size_t tankCar_ = 0;
    bool switchWasDown_ = true, cannonPulled_ = true;
    float cannonCool_ = 0, crunchQuiet_ = 0, tankLamp_ = 0, tankHealth_ = 1, turretWas_ = 0;
    float wheelsOut_[2][tank::kWheels] = {};
    bool exitWasDown_ = false, shiftWasDown_ = false, wasSqueezing_[2] = {};
    float flipped_ = 0;        // seconds the jeep has been lying on its side
    float jeepLamp_ = 0, sincePlacard_ = 99;
    Effects effects_;
    std::vector<Gun> guns_;
    std::vector<Bullet> bullets_;
    std::deque<BulletHole> holes_;
    std::vector<Target> targets_;
    std::vector<float> targetLamp_;
    int worn_[2] = {-1, -1};       // guns put away: hip, back
    int carrying_[2] = {-1, -1};   // a magazine for this kind of gun, in that hand
    bool gripWas_[2] = {}, gunBusy_[2] = {}, reloadWas_[2] = {};
    float bodyYaw_ = 0;
    Pose belt_;
    std::vector<Rocket> rockets_;
    struct Scorch { Vec3 at; float size; };
    std::deque<Scorch> scorches_;
    bool freshGrip_[2] = {}, fingerWas_[2] = {};
    static constexpr size_t kGrenades = size_t(kMaxPlayers) * size_t(kGrenadesEach);
    float fuse_[kGrenades] = {}, smokeAge_[kGrenades] = {};
    int8_t thrownBy_[kGrenades] = {};   // the hand it was in a moment ago, or -1
    int thrown_ = 0;
    float rumble_ = 0;
    uint32_t dice_ = 20260101;
    float noseCool_ = 0, noseHeat_ = 0;
    bool noseHot_ = false;
    float noseSpin_ = 0, noseTurn_ = 0, sinceNose_ = 99;
    int healthWas_ = 100;
    bool down_ = false;
    float pain_ = 0, dark_ = 0;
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
    QuickMenu menu_;
    bool menuWasDown_ = false;
    MenuChoice chosen_ = MenuChoice::None;
    bool choosing_ = false;        // the panel asks where to get up
    int spawnChoice_ = 0, lifeSeen_ = -1;
    MatchNet matchWas_;
    std::string news_;             // floating in front of you for a moment
    Paint newsColor_;
    float newsFor_ = 0, clock_ = 0;
    std::string typed_;        // room code so far
    float sinceTyped_ = 0;
    float keyBuzz_[2] = {};
    float talk_ = 0;
    size_t playersBefore_ = 0;
    DrawList draw_;
    std::vector<Prop> props_;
    float bodyLamp_ = 0, bodyAmbient_ = 1.0f;
    float handLamp_[2] = {};
    size_t nextProp_ = 0;
};

}  // namespace vern
