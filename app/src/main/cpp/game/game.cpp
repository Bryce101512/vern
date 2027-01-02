#include "game.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "displays.h"

namespace vern {

void Game::start(const SceneMesh& scene, Link* link, unsigned spawn) {
    physics_.addMap(PhysicsWorld::makeMap(scene.solids, countryHills()));
    constexpr Vec3 kSpots[] = {{0, 0, 0}, {1.3f, 0, 0.4f}, {-1.4f, 0, 0.5f}, {0.3f, 0, 1.6f}, {1.9f, 0, 1.9f}, {-1.2f, 0, 2.1f}, {0.6f, 0, 3.1f}, {-0.6f, 0, 3.4f}};
    player_.spawn(kSpots[spawn % 8], 0, physics_, scene.solids);
    std::vector<BodyId> bodies;
    for (const PropSpec& spec : ravenCityProps()) {
        props_.push_back({spec.kind, addPropBody(physics_, spec), spec.home});
        bodies.push_back(props_.back().body);
        if (isCar(spec.kind)) { cars_.emplace_back(); cars_.back().prop = props_.size() - 1; }
        if (spec.kind == PropKind::Helicopter) heliCar_ = cars_.size() - 1;
        if (spec.kind == PropKind::Tank) tankCar_ = cars_.size() - 1;
        if (isGun(spec.kind)) { guns_.emplace_back(); guns_.back().prop = props_.size() - 1; guns_.back().kind = gunOf(spec.kind); }
    }
    player_.isGun = [this](BodyId body) {
        for (const Gun& g : guns_) if (props_[g.prop].body == body) return true;
        return false;
    };
    player_.oneHanded = [this](BodyId body) { return isGrenadeBody(body); };
    std::fill(std::begin(thrownBy_), std::end(thrownBy_), int8_t(-1));
    for (const Vec3& at : kTargets) { targets_.push_back({at}); targetLamp_.push_back(lampAt(at + Vec3{0, kPlateHeight, 0})); }
    link_ = link;
    online_.start(link, &physics_, bodies);
    sound_.start(mixer_, &physics_, scene.trees);
    lamps_ = scene.lamps;
}

void Game::addSound(Mixer* mixer, Microphone* microphone) {
    mixer_ = mixer;
    voice_ = std::make_unique<VoiceChat>(mixer, microphone);
}

static WorldSoundKind knockOf(PropKind kind) {
    switch (kind) {
        case PropKind::Crate: return WorldSoundKind::HitCrate;
        case PropKind::AmmoBox: return WorldSoundKind::HitAmmoBox;
        case PropKind::Can: return WorldSoundKind::HitCan;
        case PropKind::Bottle: return WorldSoundKind::HitBottle;
        case PropKind::Ball: return WorldSoundKind::HitBall;
        case PropKind::Jeep: case PropKind::Sedan: case PropKind::Helicopter: case PropKind::Tank: return WorldSoundKind::Crash;
        case PropKind::Wrench: return WorldSoundKind::HitCan;
        case PropKind::Pistol: case PropKind::Rifle: case PropKind::Shotgun: case PropKind::Launcher: return WorldSoundKind::HitAmmoBox;
        case PropKind::Frag: case PropKind::SmokeGrenade: return WorldSoundKind::HitCan;
    }
    return WorldSoundKind::HitCrate;
}

// Everything we cause is heard here at once and sent to the others. What they
// cause arrives the same way, so both sides hear the same world.
void Game::playSounds(const PlayerInput& input, float dt) {
    sound_.update(player_.head(), dt);
    const auto show = [&](const WorldSound& s) {
        sound_.worldSound(s);
        if (s.kind == WorldSoundKind::Crash) effects_.crash(s.position, s.strength, physics_);
        if (s.kind == WorldSoundKind::Crunch) effects_.crash(s.position, s.strength * 0.5f, physics_);
        if (s.kind == WorldSoundKind::Repair) effects_.sparks(s.position, {0, 1, 0}, 3);
    };
    const auto ours = [&](const WorldSound& s) { show(s); online_.send(s); };
    for (const WorldSound& s : player_.sounds()) ours(s);

    float loudest[kMostProps] = {};  // a tumbling crate knocks several corners at once: one sound
    Vec3 where[kMostProps];
    const std::vector<PhysicsWorld::Impact> hits = physics_.takeImpacts();
    for (const PhysicsWorld::Impact& hit : hits)
        for (size_t i = 0; i < props_.size() && i < kMostProps; ++i)
            if (props_[i].body == hit.body && online_.isOurs(i) && hit.speed > loudest[i]) { loudest[i] = hit.speed; where[i] = hit.position; }
    for (size_t i = 0; i < props_.size() && i < kMostProps; ++i) {
        props_[i].quiet -= dt;
        if (loudest[i] <= 0 || props_[i].quiet > 0) continue;
        props_[i].quiet = 0.07f;
        if (isCar(props_[i].kind)) {
            if (loudest[i] < 1.3f) continue;  // cargo shifting about, not a crash
            props_[i].quiet = 0.30f;
            if (player_.seat() && i == vehicleOf(Seat(player_.seat()))) keyBuzz_[0] = keyBuzz_[1] = clampf(loudest[i] / 8.0f, 0.3f, 1);
        }
        ours({knockOf(props_[i].kind), where[i], clampf(loudest[i] / (isCar(props_[i].kind) ? 12.0f : 6.0f), 0.03f, 1)});
    }
    for (const WorldSound& s : online_.takeSounds()) show(s);

    Vec3 foot;
    if (avatar_.takeStep(&foot) && !player_.seat()) sound_.footstep(foot, length(player_.velocity()), true);
    for (auto& o : online_.others()) {
        if (o->avatar.takeStep(&foot) && !o->state.seat) sound_.footstep(foot, length(o->state.velocity), false);
        sound_.speaker(o->id, o->headInWorld() + Vec3{0, -0.08f, 0});
    }
    const size_t players = online_.others().size();
    if (players != playersBefore_) sound_.notice(players > playersBefore_ ? Sound::Join : Sound::Leave);
    playersBefore_ = players;

    if (!voice_) return;
    if (input.mute && !muteWasDown_) voice_->toggleMute();
    muteWasDown_ = input.mute;
    for (const VoicePacket& v : online_.takeSpeech()) voice_->hear(v.player, v.speech);
    voice_->update(dt);
    voice_->capture(players > 0, [this](const Bytes& speech) { online_.sendSpeech(speech); });
}

float Game::ambientAt(Vec3 point) const {  // dimmer under a roof
    const float above = physics_.raycast(point, {0, 1, 0}, 9.0f, true);
    return above >= 9.0f ? 1.0f : mixf(0.55f, 0.9f, clampf((above - 2) / 7, 0, 1));
}

void Game::update(const PlayerInput& wanted, float dt) {
    frameTime_ = mixf(frameTime_, dt, 0.02f);
    online_.begin(dt, player_);
    keyBuzz_[0] = keyBuzz_[1] = 0;
    PlayerInput input = feelHealth(wanted, dt);
    respawnNow(input);
    // Each hand reloads its own gun: B on the right, Y on the left. While B is
    // taken, and at any other time, clicking the right stick crouches.
    if (player_.isGun(player_.hand(1).held)) {
        input.reloadRight = input.stance;
        input.stance = false;
    }
    if (!player_.seat()) input.stance |= input.handbrake;
    if (online_.takeSeatLost() && player_.seat()) getOut(input);
    player_.ride(carSoon(dt), input);
    player_.update(input, dt, physics_, [this](BodyId body) { return online_.mayGrab(body); });
    getIn(input, dt);
    useJeep(input, dt);
    useHeli(input, dt);
    useTank(input, dt);
    physics_.step(dt);
    crushCars(dt);
    rideVehicle(input);
    useGuns(input, dt);
    useCannon(dt);
    useGrenades(dt);
    useNoseGuns(dt);
    coolGuns(dt);
    online_.finish(dt, player_);

    // Alone, we look after things that escape the map. Online, the server does.
    if (!online_.joined())
        for (Prop& p : props_)
            if (!isGrenade(p.kind) && propIsLost(physics_.pose(p.body).position)) {
                physics_.teleport(p.body, p.home);
                if (isCar(p.kind)) physics_.setMetal(p.body, {});
                if (p.kind == PropKind::Helicopter) online_.setHeli({});
                if (p.kind == PropKind::Tank) online_.newTank();
            }

    AvatarInput body;
    const bool seated = player_.seat() != 0;
    const Pose space = online_.seatSpace(Seat(player_.seat())), local = inverse(space);
    body.head = local * player_.head();
    for (int i = 0; i < 2; ++i) {
        const HandState& h = player_.hand(i);
        body.hands[i] = local * h.shown;
        body.handTracked[i] = h.tracked;
        body.grip[i] = h.grip;
        body.trigger[i] = h.trigger;
        handLamp_[i] = mixf(handLamp_[i], inTank(Seat(player_.seat())) ? 0 : lampAt(h.pose.position), easing(12.0f, dt));
    }
    body.groundY = seated ? seatFloor(Seat(player_.seat())) : player_.feet().y;
    body.seated = seated;
    if (seated) body.cushion = seatCushion(Seat(player_.seat()));
    body.driving = atControls(Seat(player_.seat()));
    body.velocity = player_.velocity();
    body.onGround = player_.onGround() && !player_.climbing();
    body.showHead = showOwnHead;
    body.side = online_.team();
    body.showLight = true;
    body.light = {0.9f, 0.06f, 0.03f, Material::Glow};  // red: playing alone
    if (online_.status() == LinkStatus::Online) body.light = {0.08f, 0.9f, 0.15f, Material::Glow};
    else if (online_.status() == LinkStatus::Connecting || online_.status() == LinkStatus::Waking) body.light = {1.0f, 0.50f, 0.05f, Material::Glow};
    const MicState mic = voice_ ? voice_->mic() : MicState::Unavailable;
    body.micLight = mic == MicState::Talking ? Paint{0.9f, 0.95f, 1.0f, Material::Glow}
                    : mic == MicState::Quiet ? Paint{0.10f, 0.25f, 0.55f, Material::Glow}
                                             : Paint{0.9f, 0.06f, 0.03f, Material::Glow};
    avatar_.update(body, dt);
    flyBullets(dt);
    flyRockets(dt);

    playSounds(input, dt);
    useKeypad(dt);
    useMenu(wanted, dt);
    followMatch(dt);
    useWrench(dt);

    draw_.clear();
    draw_.eye = player_.head().position;
    followHour(dt);
    lookThrough();
    const Vec3 chest = player_.head().position + Vec3{0, -0.35f, 0};
    bodyLamp_ = mixf(bodyLamp_, inTank(Seat(player_.seat())) ? 0 : lampAt(chest), easing(12.0f, dt));
    draw_.lamp = bodyLamp_;
    bodyAmbient_ = mixf(bodyAmbient_, ambientAt(chest), easing(8.0f, dt));
    draw_.ambient = bodyAmbient_;
    draw_.space = space;
    avatar_.draw(body, draw_);
    draw_.space = {};

    // Each prop's sunlight is refreshed in turn: cheap, and never noticeable.
    if (!props_.empty()) {
        nextProp_ = (nextProp_ + 1) % props_.size();
        props_[nextProp_].lamp = lampAt(online_.propPose(nextProp_).position);
        props_[nextProp_].ambient = ambientAt(online_.propPose(nextProp_).position + Vec3{0, 0.1f, 0});
    }
    for (size_t i = 0; i < props_.size(); ++i) if (!isCar(props_[i].kind) && !isGrenade(props_[i].kind)) drawProp(i);
    followCars();
    drawJeep(dt);
    drawSedans(dt);
    drawHeli(dt);
    drawTank(dt);
    drawOthers(dt);
    drawBoard();
    drawMatch();
    menu_.draw(draw_, player_.rig());
    drawGuns();
    drawBench();
    drawBlasts(dt);
    effects_.update(dt, &physics_);
    effects_.draw(draw_, player_.head().position, dt, int(float(Effects::kSmokeCells) * clampf(detail_, 0.5f, 1)));  // coarser when the headset is busy
    drawLights();

    if (seated) return;  // the car's own shadow covers it
    // Soft shadow under the body.
    const Vec3 feet = player_.feet();
    const float drop = physics_.raycast(feet + Vec3{0, 0.1f, 0}, {0, -1, 0}, 3.0f, true) - 0.1f;
    const Vec3 facing = rotate(yawRotation(yawOf(player_.head().rotation)), {1, 0, 0});
    draw_.shadow(feet + Vec3{0, 0.012f - drop, 0}, 0.46f, 0.38f, facing, 0.55f * clampf(1.0f - drop / 1.6f, 0, 1));
}

// Everyone else: body, name tag and shadow.
void Game::drawOthers(float dt) {
    const Vec3 eye = player_.head().position;
    for (auto& o : online_.others()) {
        const PlayerNet& n = o->state;
        o->lamp = mixf(o->lamp, inTank(Seat(o->state.seat)) ? 0 : lampAt(o->headInWorld() + Vec3{0, -0.3f, 0}), easing(12.0f, dt));
        draw_.lamp = o->lamp;
        draw_.ambient = ambientAt(o->headInWorld());
        draw_.space = o->space;
        o->avatar.draw(Online::bodyOf(*o), draw_);
        if (n.bot && n.health && length(n.feet - eye) < 130) {  // theirs is not one of the guns lying about
            const Quat aim = n.hands[1].pose.rotation * handToGun();
            GunState bots = GunState::full(GunKind::Rifle);
            Fitted f;
            f.sight = uint8_t(1 + o->id % 2);
            f.light = f.lightOn = day_.lamps > 0.5f;
            bots.parts = f.packed();
            drawGun(draw_, GunKind::Rifle, {n.hands[1].pose.position - rotate(aim, gunSpec(GunKind::Rifle).grip), aim}, bots, 0);
        }
        draw_.space = {};

        const bool secret = online_.match().phase != MatchPhase::Off && n.team != online_.team();  // enemies do not wear name tags
        const Vec3 tag = o->headInWorld() + Vec3{0, 0.34f, 0};
        const Vec3 away = flat(tag - eye);
        if (!secret && length(away) > 0.3f && length(away) < 45.0f) {
            const Vec3 right = normalize(cross(away, {0, 1, 0}));
            const float size = 0.055f + length(away) * 0.004f;
            const Paint color = n.team ? Paint{0.35f, 0.60f, 1.0f, Material::Glow} : Paint{0.75f, 0.85f, 0.35f, Material::Glow};
            drawText(draw_, (n.bot ? "BOT " : "PLAYER ") + std::to_string(o->id + 1), tag, right, {0, 1, 0}, size, color);
            if (voice_ && voice_->isTalking(o->id)) {  // three bouncing bars beside the name
                for (int k = 0; k < 3; ++k) {
                    talk_ += dt * 3.0f;
                    const float h = size * (0.35f + 0.55f * std::fabs(std::sin(talk_ * 2.1f + float(k) * 1.9f)));
                    draw_.add(Shape::Cube, tag + right * (size * (4.3f + 0.45f * float(k))), right * (size * 0.13f), Vec3{0, h * 0.5f, 0},
                              cross(right, {0, 1, 0}) * (size * 0.05f), {0.9f, 0.95f, 1.0f, Material::Glow});
                }
            }
        }
        if (!n.seat) draw_.shadow(n.feet + Vec3{0, 0.012f, 0}, 0.46f, 0.38f, rotate(yawRotation(yawOf(n.head.rotation)), {1, 0, 0}), n.onGround ? 0.55f : 0.2f);
    }
}

// Typing a room code with a fingertip.
void Game::useKeypad(float dt) {
    if (!link_ || player_.seat()) return;
    sinceTyped_ += dt;
    if (sinceTyped_ > 30.0f) typed_.clear();  // forgotten halfway

    Vec3 tips[2];
    bool tracked[2];
    for (int i = 0; i < 2; ++i) {
        const HandState& h = player_.hand(i);
        tracked[i] = h.tracked && h.held == kNoBody;
        tips[i] = indexFingertip(h.pose, i, h.grip, h.trigger);
    }
    int hand = 0;
    const Key key = keypad_.update(tips, tracked, dt, &hand);
    if (key == Key::None) return;
    keyBuzz_[hand] = 0.6f;
    sinceTyped_ = 0;
    sound_.notice(Sound::Key);

    const auto go = [&](uint32_t code) {
        typed_.clear();
        link_->setRoom(code);
        if (onRoomChanged) onRoomChanged(code);
    };
    if (key >= Key::D0 && key <= Key::D9) {
        if (typed_.size() < 6) typed_ += char('0' + int(key) - int(Key::D0));
    } else if (key == Key::Clear) {
        typed_.clear();
    } else if (key == Key::Join) {
        if (typed_.size() == 6) go(uint32_t(std::stoul(typed_)));
    } else if (key == Key::NewRoom) {
        go(randomRoomCode());
    }
}

// The menu button opens a small panel in front of you, on foot or in a vehicle.
void Game::useMenu(const PlayerInput& input, float dt) {
    if (input.menu && !menuWasDown_) menu_.toggle(input.head);
    menuWasDown_ = input.menu;
    const bool choosing = down_ && online_.match().phase == MatchPhase::Playing;
    if (choosing && !choosing_) menu_.close(), menu_.show(input.head);  // knocked out: where next?
    if (!choosing && choosing_) menu_.close();
    choosing_ = choosing;
    if (!menu_.open()) return;
    menu_.setItems(choosing_ ? "GET UP AT" : "MENU", menuItems());
    const Pose toRig = inverse(player_.rig());
    Vec3 tips[2];
    bool usable[2];
    for (int i = 0; i < 2; ++i) {
        const HandState& h = player_.hand(i);
        usable[i] = h.tracked && h.held == kNoBody && !h.busy && !h.climbing;
        tips[i] = (toRig * Pose{indexFingertip(h.pose, i, h.grip, h.trigger), {}}).position;
    }
    int hand = 0;
    const MenuChoice choice = menu_.update(tips, usable, dt, &hand);
    if (choice == MenuChoice::None) return;
    keyBuzz_[hand] = 0.6f;
    sound_.notice(Sound::Key);
    if (choice == MenuChoice::RespawnHelicopter && !(player_.seat() && Seat(player_.seat()) == Seat::Pilot))
        for (const auto& o : online_.others())
            if (Seat(o->state.seat) == Seat::Pilot) { menu_.say("SOMEONE IS FLYING IT"); return; }
    if (choice == MenuChoice::RespawnTank && Seat(player_.seat()) != Seat::TankDriver)
        for (const auto& o : online_.others())
            if (inTank(Seat(o->state.seat))) { menu_.say("SOMEONE IS IN IT"); return; }
    if (choice >= MenuChoice::SpawnBase && choice <= MenuChoice::Spawn3) { spawnChoice_ = int(choice) - int(MenuChoice::SpawnBase); return; }
    if (choice == MenuChoice::GunParts || choice == MenuChoice::PartsDone) { fitting_ = choice == MenuChoice::GunParts && gunToFit(); return; }
    if (choice >= MenuChoice::Part0) {
        const GunPart part = GunPart(int(choice) - int(MenuChoice::Part0));
        if (const Gun* gun = gunToFit()) fitPart(*gun, part, !Fitted::of(GunState::of(online_.state(gun->prop)).parts).has(part));
        return;
    }
    if (choice == MenuChoice::NextHour) { online_.nextHour(); return; }
    chosen_ = choice;  // carried out at the start of the next frame
    const char* said = "";
    switch (choice) {
        case MenuChoice::RespawnMe: said = online_.match().phase == MatchPhase::Off ? "YOU ARE BACK AT THE START" : "YOU ARE BACK AT YOUR BASE"; break;
        case MenuChoice::RespawnHelicopter: said = "NEW HELICOPTER ON THE PAD"; break;
        case MenuChoice::RespawnTank: said = online_.match().phase == MatchPhase::Off ? "NEW TANK BEHIND THE START" : "NEW TANK AT BRAVO"; break;
        case MenuChoice::StartMatch: said = "MATCH STARTED"; break;
        case MenuChoice::EndMatch: said = "MATCH ENDED"; break;
        case MenuChoice::SwitchTeam: said = "CHANGING SIDES"; break;
        case MenuChoice::BotsOn: said = "BOTS ARE COMING"; break;
        case MenuChoice::BotsOff: said = "BOTS REMOVED"; break;
        default: break;
    }
    menu_.say(said);
}

// Back to the start, standing, whatever you were doing. Guns come with you.
void Game::goHome(const PlayerInput& input) {
    dice_ = dice_ * 1664525u + 1013904223u;
    if (player_.seat()) getOut(input);
    const MatchNet m = online_.match();
    const bool on = m.phase != MatchPhase::Off;
    const int team = online_.team(), choice = on && spawnChoice_ > 0 && m.points[spawnChoice_ - 1].owner == team + 1 ? spawnChoice_ : 0;
    player_.stand(spawnPlace(on, team, choice, dice_ >> 8), spawnYaw(on, team), input, physics_);
    bodyYaw_ = yawOf(player_.head().rotation);
    dark_ = 1;  // a blink, so the world does not jump in front of your eyes
}

void Game::respawnNow(const PlayerInput& input) {
    const MenuChoice choice = std::exchange(chosen_, MenuChoice::None);
    if (choice == MenuChoice::RespawnMe) {
        player_.drop(physics_, false);
        goHome(input);
        online_.cameHome();
    } else if (choice == MenuChoice::StartMatch) {
        online_.ask(kStartMatch);
    } else if (choice == MenuChoice::EndMatch) {
        online_.ask(kEndMatch);
    } else if (choice == MenuChoice::SwitchTeam) {
        online_.ask(kSwitchTeam);
    } else if (choice == MenuChoice::BotsOn) {
        online_.ask(kBotsOn);
    } else if (choice == MenuChoice::BotsOff) {
        online_.ask(kBotsOff);
    } else if (choice == MenuChoice::RespawnTank) {
        online_.newTank();
        tank_.letGo();
    } else if (choice == MenuChoice::RespawnHelicopter) {
        online_.newHelicopter();
        flight_ = {};
        helicopter_.leavePilot();
        helicopter_.setLever(0);
        ranHeli_ = false;
        tipped_ = noseHeat_ = noseSpin_ = 0;
        noseHot_ = false;
        sincePlacard_ = 0;
        const Pose pad = props_[kHeli].home;
        if (!player_.seat() && length(flat(player_.feet() - pad.position)) < 3.2f)  // not on top of you
            player_.stand((pad * Pose{seatExit(Seat::Pilot) * 1.6f, {}}).position, yawOf(player_.head().rotation), input, physics_);
    }
}

void Game::drawBoard() {
    if (length(player_.head().position - kBoard) > 25.0f || !link_) return;
    keypad_.draw(draw_);
    const auto line = [&](const std::string& text, float y, float size, Paint p) {
        drawText(draw_, text, kBoard + Vec3{0, y, 0.006f}, {1, 0, 0}, {0, 1, 0}, size, p);
    };
    const Paint white = kScreenText, dim{0.24f, 0.33f, 0.39f, Material::Glow}, green = kScreenGood, amber = kScreenWarn, red = kScreenAlarm;
    fill(draw_, kBoard + Vec3{0, 0, 0.002f}, {0.780f, 0, 0}, {0, 0.400f, 0}, kScreenBack);
    if (!typed_.empty()) {  // someone is using the keypad
        std::string shown;
        for (size_t d = 0; d < 6; ++d) shown += std::string(d == 3 ? "  " : d ? " " : "") + (d < typed_.size() ? typed_[d] : '-');
        line("ENTER ROOM CODE", 0.25f, 0.075f, white);
        line(shown, 0.02f, 0.14f, amber);
        line(typed_.size() == 6 ? "NOW PRESS JOIN" : "THEN PRESS JOIN", -0.22f, 0.065f, typed_.size() == 6 ? green : dim);
        return;
    }
    line(std::to_string(int(1.0f / std::max(frameTime_, 0.001f) + 0.5f)) + " FPS     PICTURE " + std::to_string(int(detail_ * 100 + 0.5f)) + "%" + (worstCrumple_ > 0 ? "     CRASH " + std::to_string(int(worstCrumple_ * 10 + 0.5f) / 10) + "." + std::to_string(int(worstCrumple_ * 10 + 0.5f) % 10) + " MS" : ""), 0.375f, 0.028f, dim);
    line("ROOM " + roomText(link_ ? link_->room() : 0), 0.28f, 0.105f, white);
    line("Friends type this code on the keypad", 0.165f, 0.034f, dim);
    line("Menu button on your left controller: matches, time of day, respawning", 0.115f, 0.025f, amber);
    line(online_.score() ? "KNOCKOUTS " + std::to_string(online_.score()) : "Guns on your left, grenades on your chest, tank and helicopter behind you", -0.322f, online_.score() ? 0.036f : 0.025f, amber);
    if (voice_) {
        switch (voice_->mic()) {
            case MicState::Unavailable: line("MIC NOT ALLOWED", -0.365f, 0.045f, dim); break;
            case MicState::Muted: line("MIC MUTED: PRESS X TO TALK", -0.365f, 0.045f, red); break;
            default: line("MIC ON: PRESS X TO MUTE", -0.365f, 0.045f, green); break;
        }
    }
    const auto status = [&](const char* big, Paint color, const std::string& small) {
        line(big, 0.02f, 0.10f, color);
        line(small, -0.14f, 0.060f, white);
    };
    switch (online_.status()) {
        case LinkStatus::Online: {
            const size_t count = online_.others().size() + 1;
            status("ONLINE", green, count == 1 ? "ONLY YOU ARE HERE" : std::to_string(count) + " PLAYERS HERE");
            line("YOU ARE PLAYER " + std::to_string(online_.myId() + 1) + (online_.team() ? ", EASTMARK" : ", WESTLAND"), -0.265f, 0.045f, dim);
            break;
        }
        case LinkStatus::Connecting: status("CONNECTING", amber, ""); break;
        case LinkStatus::Waking: status("WAKING SERVER", amber, "CAN TAKE A MINUTE"); break;
        case LinkStatus::UpdateNeeded: status("UPDATE NEEDED", red, "INSTALL THE NEW APK"); break;
        case LinkStatus::Full: status("ROOM FULL", red, "TRYING AGAIN SOON"); break;
        case LinkStatus::TooMany: status("TOO MANY CODES", red, "WAIT A FEW MINUTES"); break;
        case LinkStatus::Off: status("OFFLINE", dim, ""); break;
    }
}

static Paint paintOf(PropKind kind) {
    switch (kind) {
        case PropKind::Crate: return {0.21f, 0.145f, 0.075f};
        case PropKind::AmmoBox: return {0.070f, 0.085f, 0.045f};
        case PropKind::Can: return {0.36f, 0.055f, 0.045f};
        case PropKind::Bottle: return {0.035f, 0.105f, 0.060f};
        case PropKind::Ball: return {0.55f, 0.42f, 0.06f};
        case PropKind::Jeep: case PropKind::Sedan: case PropKind::Helicopter: case PropKind::Tank: break;  // see jeep.cpp
        case PropKind::Wrench: return {0.42f, 0.43f, 0.45f, Material::Metal};
        case PropKind::Pistol: case PropKind::Rifle: case PropKind::Shotgun: case PropKind::Launcher: break;  // see gun_spec.cpp
        case PropKind::Frag: case PropKind::SmokeGrenade: break;  // see game_blasts.cpp
    }
    return {};
}

void Game::drawProp(size_t index) {
    const Prop& p = props_[index];
    const Pose pose = online_.propPose(index);
    const Vec3 half = propHalfSize(p.kind);
    const Paint paint = paintOf(p.kind);
    const auto at = [&](Vec3 v) { return Pose{pose.position + rotate(pose.rotation, v), pose.rotation}; };
    draw_.lamp = p.lamp;
    draw_.ambient = p.ambient;
    const Paint dark{paint.r * 0.55f, paint.g * 0.55f, paint.b * 0.55f};
    switch (p.kind) {
        case PropKind::Crate:
            draw_.add(Shape::Cube, pose, half * 0.94f, paint);
            for (int y = -1; y <= 1; y += 2) {  // frame along the top and bottom edges
                for (int s = -1; s <= 1; s += 2) {
                    draw_.add(Shape::Cube, at({0, y * 0.22f, s * 0.235f}), {0.25f, 0.03f, 0.015f}, dark);
                    draw_.add(Shape::Cube, at({s * 0.235f, y * 0.22f, 0}), {0.015f, 0.03f, 0.25f}, dark);
                }
            }
            break;
        case PropKind::AmmoBox:
            draw_.add(Shape::RoundedBox, pose, half, paint);
            draw_.add(Shape::Cube, at({0, 0.055f, 0}), {0.153f, 0.006f, 0.088f}, dark);
            draw_.add(Shape::Cube, at({0.152f, 0.045f, 0}), {0.006f, 0.028f, 0.020f}, dark);
            break;
        case PropKind::Can:
            draw_.add(Shape::Cylinder, pose, half, paint);
            draw_.add(Shape::Cylinder, pose, {0.0345f, 0.018f, 0.0345f}, {0.55f, 0.53f, 0.48f});
            draw_.add(Shape::Cylinder, pose, {0.030f, 0.0612f, 0.030f}, {0.40f, 0.41f, 0.42f});
            break;
        case PropKind::Bottle:
            draw_.add(Shape::Cylinder, at({0, -0.040f, 0}), {0.036f, 0.080f, 0.036f}, paint);
            draw_.add(Shape::Cylinder, at({0, 0.060f, 0}), {0.036f, 0.022f, 0.036f}, paint, 0.38f);
            draw_.add(Shape::Cylinder, at({0, 0.100f, 0}), {0.0137f, 0.020f, 0.0137f}, paint);
            break;
        case PropKind::Ball:
            draw_.add(Shape::Sphere, pose, half, paint);
            break;
        case PropKind::Jeep: case PropKind::Sedan: case PropKind::Helicopter: case PropKind::Tank: break;
        case PropKind::Wrench:
            draw_.add(Shape::RoundedBox, pose, {0.095f, 0.007f, 0.014f}, paint);
            for (float end : {-1.0f, 1.0f})
                for (float side : {-1.0f, 1.0f}) draw_.add(Shape::RoundedBox, at({end * 0.112f, 0, side * 0.017f}), {0.024f, 0.011f, 0.010f}, paint);
            break;
        case PropKind::Frag: case PropKind::SmokeGrenade: return;
        case PropKind::Pistol: case PropKind::Rifle: case PropKind::Shotgun: case PropKind::Launcher: {
            if (length(pose.position - player_.head().position) > 90) return;
            const Gun* gun = nullptr;
            for (const Gun& g : guns_) if (g.prop == index) gun = &g;
            drawGun(draw_, gunOf(p.kind), pose, GunState::of(online_.state(index)), gun ? gun->bolt : 0);
            if (gun && gun->hand >= 0) return;
            break;
        }
    }
    const float radius = isGun(p.kind) ? half.z * 0.5f : std::max({half.x, half.z, half.y * 0.7f});
    const float below = physics_.raycast(pose.position, {0, -1, 0}, 2.5f, true);
    const float lift = below - std::min(half.y, radius);
    const Vec3 x = flat(rotate(pose.rotation, {1, 0, 0}));
    draw_.shadow(pose.position + Vec3{0, 0.008f - below, 0}, radius * 1.45f, radius * 1.45f, length(x) > 0.1f ? normalize(x) : Vec3{1, 0, 0},
                 0.6f * clampf(1.0f - lift / 0.9f, 0, 1));
}

}  // namespace vern
