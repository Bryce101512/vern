#include "game.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "../render/text.h"

namespace vern {

void Game::start(const SceneMesh& scene, Link* link, unsigned spawn) {
    physics_.addSolids(scene.solids);
    constexpr Vec3 kSpots[] = {{0, 0, 0}, {1.3f, 0, 0.4f}, {-1.4f, 0, 0.5f}, {0.3f, 0, 1.6f}, {1.9f, 0, 1.9f}, {-1.2f, 0, 2.1f}, {0.6f, 0, 3.1f}, {-0.6f, 0, 3.4f}};
    player_.spawn(kSpots[spawn % 8], 0, physics_, scene.solids);
    std::vector<BodyId> bodies;
    for (const PropSpec& spec : ravenCityProps()) {
        props_.push_back({spec.kind, addPropBody(physics_, spec), spec.home});
        bodies.push_back(props_.back().body);
    }
    online_.start(link, &physics_, bodies);
    sound_.start(mixer_, &physics_, scene.trees);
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
    }
    return WorldSoundKind::HitCrate;
}

// Everything we cause is heard here at once and sent to the others. What they
// cause arrives the same way, so both sides hear the same world.
void Game::playSounds(const PlayerInput& input, float dt) {
    sound_.update(player_.head(), dt);
    const auto ours = [&](const WorldSound& s) { sound_.worldSound(s); online_.send(s); };
    for (const WorldSound& s : player_.sounds()) ours(s);

    float loudest[32] = {};  // a tumbling crate knocks several corners at once: one sound
    Vec3 where[32];
    for (const PhysicsWorld::Impact& hit : physics_.takeImpacts())
        for (size_t i = 0; i < props_.size() && i < 32; ++i)
            if (props_[i].body == hit.body && online_.isOurs(i) && hit.speed > loudest[i]) { loudest[i] = hit.speed; where[i] = hit.position; }
    for (size_t i = 0; i < props_.size() && i < 32; ++i) {
        props_[i].quiet -= dt;
        if (loudest[i] <= 0 || props_[i].quiet > 0) continue;
        props_[i].quiet = 0.07f;
        ours({knockOf(props_[i].kind), where[i], clampf(loudest[i] / 6.0f, 0.03f, 1)});
    }
    for (const WorldSound& s : online_.takeSounds()) sound_.worldSound(s);

    Vec3 foot;
    if (avatar_.takeStep(&foot)) sound_.footstep(foot, length(player_.velocity()), true);
    for (auto& o : online_.others()) {
        if (o->avatar.takeStep(&foot)) sound_.footstep(foot, length(o->state.velocity), false);
        sound_.speaker(o->id, o->state.head.position + Vec3{0, -0.08f, 0});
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

float Game::sunAt(Vec3 point) const {
    // Starts a little toward the sun so an object does not shade itself.
    const Vec3 sun = sunDirection();
    return physics_.raycast(point + sun * 0.05f, sun, 60.0f, true) >= 60.0f ? 1.0f : 0.0f;
}

void Game::update(const PlayerInput& input, float dt) {
    online_.begin(dt, player_);
    player_.update(input, dt, physics_, [this](BodyId body) { return online_.mayGrab(body); });
    physics_.step(dt);
    online_.finish(dt, player_);

    // Alone, we look after things that escape the map. Online, the server does.
    if (!online_.joined())
        for (Prop& p : props_)
            if (propIsLost(physics_.pose(p.body).position)) physics_.teleport(p.body, p.home);

    AvatarInput body;
    body.head = player_.head();
    for (int i = 0; i < 2; ++i) {
        const HandState& h = player_.hand(i);
        body.hands[i] = h.pose;
        body.handTracked[i] = h.tracked;
        body.grip[i] = h.grip;
        body.trigger[i] = h.trigger;
        handSun_[i] = mixf(handSun_[i], sunAt(h.pose.position), easing(12.0f, dt));
    }
    body.groundY = player_.feet().y;
    body.velocity = player_.velocity();
    body.onGround = player_.onGround() && !player_.climbing();
    body.showHead = showOwnHead;
    body.side = online_.myId() & 1;
    body.showLight = true;
    body.light = {0.9f, 0.06f, 0.03f, Material::Glow};  // red: playing alone
    if (online_.status() == LinkStatus::Online) body.light = {0.08f, 0.9f, 0.15f, Material::Glow};
    else if (online_.status() == LinkStatus::Connecting || online_.status() == LinkStatus::Waking) body.light = {1.0f, 0.50f, 0.05f, Material::Glow};
    const MicState mic = voice_ ? voice_->mic() : MicState::Unavailable;
    body.micLight = mic == MicState::Talking ? Paint{0.9f, 0.95f, 1.0f, Material::Glow}
                    : mic == MicState::Quiet ? Paint{0.10f, 0.25f, 0.55f, Material::Glow}
                                             : Paint{0.9f, 0.06f, 0.03f, Material::Glow};
    avatar_.update(body, dt);

    playSounds(input, dt);

    draw_.clear();
    const Vec3 chest = player_.head().position + Vec3{0, -0.35f, 0};
    bodySun_ = mixf(bodySun_, sunAt(chest), easing(12.0f, dt));
    draw_.sun = bodySun_;
    draw_.ambient = 1.0f;
    avatar_.draw(body, draw_);

    // Each prop's sunlight is refreshed in turn: cheap, and never noticeable.
    if (!props_.empty()) {
        nextProp_ = (nextProp_ + 1) % props_.size();
        props_[nextProp_].sun = sunAt(online_.propPose(nextProp_).position);
    }
    for (size_t i = 0; i < props_.size(); ++i) drawProp(i);
    drawOthers(dt);
    drawBoard();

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
        o->sun = mixf(o->sun, sunAt(n.head.position + Vec3{0, -0.3f, 0}), easing(12.0f, dt));
        draw_.sun = o->sun;
        draw_.ambient = 1.0f;
        AvatarInput in;
        in.head = n.head;
        for (int h = 0; h < 2; ++h) {
            in.hands[h] = n.hands[h].pose;
            in.handTracked[h] = n.hands[h].tracked;
            in.grip[h] = n.hands[h].grip;
            in.trigger[h] = n.hands[h].trigger;
        }
        in.groundY = n.feet.y;
        in.velocity = n.velocity;
        in.onGround = n.onGround;
        in.showHead = true;
        in.side = o->id & 1;
        o->avatar.draw(in, draw_);

        const Vec3 tag = n.head.position + Vec3{0, 0.34f, 0};
        const Vec3 away = flat(tag - eye);
        if (length(away) > 0.3f && length(away) < 45.0f) {
            const Vec3 right = normalize(cross(away, {0, 1, 0}));
            const float size = 0.055f + length(away) * 0.004f;
            const Paint color = in.side ? Paint{0.35f, 0.60f, 1.0f, Material::Glow} : Paint{0.75f, 0.85f, 0.35f, Material::Glow};
            drawText(draw_, "PLAYER " + std::to_string(o->id + 1), tag, right, {0, 1, 0}, size, color);
            if (voice_ && voice_->isTalking(o->id)) {  // three bouncing bars beside the name
                for (int k = 0; k < 3; ++k) {
                    talk_ += dt * 3.0f;
                    const float h = size * (0.35f + 0.55f * std::fabs(std::sin(talk_ * 2.1f + float(k) * 1.9f)));
                    draw_.add(Shape::Cube, tag + right * (size * (4.3f + 0.45f * float(k))), right * (size * 0.13f), Vec3{0, h * 0.5f, 0},
                              cross(right, {0, 1, 0}) * (size * 0.05f), {0.9f, 0.95f, 1.0f, Material::Glow});
                }
            }
        }
        draw_.shadow(n.feet + Vec3{0, 0.012f, 0}, 0.46f, 0.38f, rotate(yawRotation(yawOf(n.head.rotation)), {1, 0, 0}), n.onGround ? 0.55f : 0.2f);
    }
}

void Game::drawBoard() {
    if (length(player_.head().position - kBoard) > 25.0f) return;
    const auto line = [&](const std::string& text, float y, float size, Paint p) {
        drawText(draw_, text, kBoard + Vec3{0, y, 0.006f}, {1, 0, 0}, {0, 1, 0}, size, p);
    };
    const Paint white{0.75f, 0.78f, 0.76f, Material::Glow}, dim{0.30f, 0.33f, 0.33f, Material::Glow};
    const Paint green{0.10f, 0.85f, 0.20f, Material::Glow}, amber{1.0f, 0.50f, 0.06f, Material::Glow}, red{0.95f, 0.10f, 0.06f, Material::Glow};
    line("RAVEN CITY", 0.25f, 0.13f, white);
    if (voice_) {
        switch (voice_->mic()) {
            case MicState::Unavailable: line("MIC NOT ALLOWED", -0.365f, 0.045f, dim); break;
            case MicState::Muted: line("MIC MUTED - PRESS X TO TALK", -0.365f, 0.045f, red); break;
            default: line("MIC ON - PRESS X TO MUTE", -0.365f, 0.045f, green); break;
        }
    }
    switch (online_.status()) {
        case LinkStatus::Online: {
            const size_t count = online_.others().size() + 1;
            line("ONLINE", 0.03f, 0.11f, green);
            line(count == 1 ? "WAITING FOR PLAYERS" : std::to_string(count) + " PLAYERS HERE", -0.14f, 0.065f, white);
            line(std::string("YOU ARE PLAYER ") + std::to_string(online_.myId() + 1) + (online_.myId() & 1 ? " - EASTMARK" : " - WESTLAND"), -0.265f, 0.045f, dim);
            break;
        }
        case LinkStatus::Connecting:
            line("CONNECTING", 0.0f, 0.11f, amber);
            break;
        case LinkStatus::Waking:
            line("WAKING SERVER", 0.03f, 0.10f, amber);
            line("CAN TAKE A MINUTE", -0.14f, 0.065f, white);
            break;
        case LinkStatus::UpdateNeeded:
            line("UPDATE NEEDED", 0.03f, 0.10f, red);
            line("INSTALL THE NEW APK", -0.14f, 0.065f, white);
            break;
        case LinkStatus::Full:
            line("SERVER FULL", 0.03f, 0.11f, red);
            line("TRYING AGAIN SOON", -0.14f, 0.065f, white);
            break;
        case LinkStatus::Off:
            line("OFFLINE", 0.0f, 0.11f, dim);
            break;
    }
}

static Paint paintOf(PropKind kind) {
    switch (kind) {
        case PropKind::Crate: return {0.21f, 0.145f, 0.075f};
        case PropKind::AmmoBox: return {0.070f, 0.085f, 0.045f};
        case PropKind::Can: return {0.36f, 0.055f, 0.045f};
        case PropKind::Bottle: return {0.035f, 0.105f, 0.060f};
        case PropKind::Ball: return {0.55f, 0.42f, 0.06f};
    }
    return {};
}

void Game::drawProp(size_t index) {
    const Prop& p = props_[index];
    const Pose pose = online_.propPose(index);
    const Vec3 half = propHalfSize(p.kind);
    const Paint paint = paintOf(p.kind);
    const auto at = [&](Vec3 v) { return Pose{pose.position + rotate(pose.rotation, v), pose.rotation}; };
    draw_.sun = p.sun;
    draw_.ambient = 1.0f;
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
    }
    const float radius = std::max({half.x, half.z, half.y * 0.7f});
    const float below = physics_.raycast(pose.position, {0, -1, 0}, 2.5f, true);
    const float lift = below - std::min(half.y, radius);
    const Vec3 x = flat(rotate(pose.rotation, {1, 0, 0}));
    draw_.shadow(pose.position + Vec3{0, 0.008f - below, 0}, radius * 1.45f, radius * 1.45f, length(x) > 0.1f ? normalize(x) : Vec3{1, 0, 0},
                 0.6f * clampf(1.0f - lift / 0.9f, 0, 1));
}

}  // namespace vern
