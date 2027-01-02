// The part of Game that shows a match: flags, markers, the score on your wrist
// and the news in front of you. The server decides everything.
#include <algorithm>
#include <cmath>

#include "displays.h"
#include "game.h"

namespace vern {
namespace {

constexpr Paint kSide[2] = {{0.75f, 0.85f, 0.35f, Material::Glow}, {0.35f, 0.60f, 1.0f, Material::Glow}};
constexpr Paint kCloth[2] = {{0.30f, 0.36f, 0.05f}, {0.04f, 0.13f, 0.48f}};
constexpr Paint kGrey{0.62f, 0.64f, 0.62f, Material::Glow};

std::string clock(int seconds) {
    const std::string s = std::to_string(seconds % 60);
    return std::to_string(seconds / 60) + (s.size() < 2 ? ":0" : ":") + s;
}

}  // namespace

void Game::announce(std::string words, Paint color, Sound sound) {
    news_ = std::move(words);
    newsColor_ = color;
    newsFor_ = 3.5f;
    sound_.notice(sound);
}

// Notices what has changed since the last time and tells you.
void Game::followMatch(float dt) {
    clock_ += dt;
    if (newsFor_ > 0 && (newsFor_ -= dt) <= 0) news_.clear();
    const MatchNet m = online_.match();
    const int team = online_.team();
    if (m.phase != matchWas_.phase) {
        if (m.phase == MatchPhase::Playing) announce(std::string("YOU ARE ") + kTeamNames[team] + "\nTAKE AND HOLD THE FLAGS", kSide[team], Sound::Taken);
        if (m.phase == MatchPhase::Over) {
            if (!m.winner) announce("A DRAW", kGrey, Sound::Taken);
            else announce(std::string(kTeamNames[m.winner - 1]) + " WINS " + std::to_string(std::max(m.score[0], m.score[1])) + " - " + std::to_string(std::min(m.score[0], m.score[1])),
                          kSide[m.winner - 1], m.winner == team + 1 ? Sound::Victory : Sound::Defeat);
            newsFor_ = 10;
        }
        if (m.phase == MatchPhase::Off) spawnChoice_ = 0;
    } else if (m.phase == MatchPhase::Playing) {
        for (int k = 0; k < kPoints; ++k) {
            const int now = m.points[k].owner, was = matchWas_.points[k].owner;
            if (now == was) continue;
            if (now) announce(std::string(kTeamNames[now - 1]) + " TOOK " + kStrongpoints[k].name, kSide[now - 1], now == team + 1 ? Sound::Taken : Sound::Lost);
            else if (was == team + 1) announce(std::string("WE ARE LOSING ") + kStrongpoints[k].name, {1.0f, 0.35f, 0.08f, Material::Glow}, Sound::Lost);
        }
    }
    matchWas_ = m;
}

// The server hands out a rifle and a pistol when you get up in a match.
void Game::wearGifts() {
    for (int slot = 0; slot < 2; ++slot) {
        const int prop = online_.gift(slot);
        if (prop == kNoGift || size_t(prop) >= props_.size() || online_.isOurs(size_t(prop)) || worn_[slot] >= 0) continue;
        for (size_t k = 0; k < guns_.size(); ++k) {
            if (guns_[k].prop != size_t(prop) || (guns_[k].kind == GunKind::Pistol) != (slot == 0)) continue;
            worn_[slot] = int(k);
            guns_[k].hand = guns_[k].support = guns_[k].boltHand = -1;
            guns_[k].bolt = 0;
            guns_[k].open = false;
            online_.setState(guns_[k].prop, GunState::full(guns_[k].kind).packed());
            physics_.setMotion(props_[guns_[k].prop].body, true, false);
        }
    }
}

std::vector<MenuItem> Game::menuItems() const {
    const Paint green{0.05f, 0.20f, 0.08f}, blue{0.09f, 0.14f, 0.26f}, red{0.28f, 0.06f, 0.04f}, sand{0.22f, 0.15f, 0.05f};
    const MatchNet m = online_.match();
    const int team = online_.team();
    if (choosing_) {
        std::vector<MenuItem> items{{MenuChoice::SpawnBase, "BASE", green, spawnChoice_ == 0 || m.points[std::max(spawnChoice_ - 1, 0)].owner != team + 1}};
        for (int k = 0; k < kPoints; ++k)
            if (m.points[k].owner == team + 1) items.push_back({MenuChoice(int(MenuChoice::Spawn1) + k), kStrongpoints[k].name, blue, spawnChoice_ == k + 1});
        return items;
    }
    if (const Gun* gun = fitting_ ? gunToFit() : nullptr) {
        const Fitted f = Fitted::of(GunState::of(online_.state(gun->prop)).parts);
        std::vector<MenuItem> items;
        for (int p = 0; p < kGunParts; ++p)
            if (partFits(GunPart(p), gun->kind)) items.push_back({MenuChoice(int(MenuChoice::Part0) + p), std::string(partName(GunPart(p))) + (f.has(GunPart(p)) ? ": TAKE OFF" : ""), f.has(GunPart(p)) ? green : blue, f.has(GunPart(p))});
        items.push_back({MenuChoice::PartsDone, "DONE", sand});
        return items;
    }
    static const char* const kHourNames[] = {"MORNING", "DAY", "EVENING", "NIGHT"};
    std::vector<MenuItem> items{{MenuChoice::RespawnMe, "RESPAWN ME", green}, {MenuChoice::RespawnHelicopter, "RESPAWN HELICOPTER", blue}, {MenuChoice::RespawnTank, "RESPAWN TANK", blue}};
    if (gunToFit()) items.push_back({MenuChoice::GunParts, "GUN PARTS", sand});
    items.push_back({MenuChoice::NextHour, std::string("TIME: ") + kHourNames[online_.hour()], sand});
    if (!online_.joined()) return items;
    if (m.phase == MatchPhase::Off) items.push_back({MenuChoice::StartMatch, "START MATCH", sand});
    else items.push_back({MenuChoice::EndMatch, "END MATCH", red});
    items.push_back({MenuChoice::SwitchTeam, team ? "JOIN WESTLAND" : "JOIN EASTMARK", blue});
    if (online_.bots() == BotState::Off) items.push_back({MenuChoice::BotsOn, "ADD TEST BOTS", sand});
    if (online_.bots() == BotState::On) items.push_back({MenuChoice::BotsOff, "REMOVE TEST BOTS", red});
    return items;
}

void Game::drawMatch() {
    const MatchNet m = online_.match();
    const Vec3 eye = player_.head().position;
    draw_.lamp = 0;
    draw_.ambient = 1;
    if (m.phase != MatchPhase::Off) {
        for (int k = 0; k < kPoints; ++k) {
            const Strongpoint& spot = kStrongpoints[k];
            const PointNet& p = m.points[k];
            // The cloth: whose it is becoming, and as high as they have got it.
            const int side = p.owner ? p.owner - 1 : p.progress > 0 ? 1 : 0;
            const float raised = std::fabs(float(p.progress)) / 100;
            if (raised > 0.02f && length(spot.flag - eye) < 260) {
                const Vec3 top = spot.flag + Vec3{0, 1.6f + 4.6f * raised, 0};
                const Vec3 wind = normalize(Vec3{0.9f, 0, 0.45f});
                Vec3 from = top;
                for (int i = 0; i < 5; ++i) {
                    const float wave = std::sin(clock_ * 5.5f - float(i) * 1.1f) * 0.05f * float(i + 1);
                    const Vec3 to = top + wind * (0.30f * float(i + 1)) + cross(wind, {0, 1, 0}) * wave - Vec3{0, 0.015f * float(i * i), 0};
                    const Vec3 along = (to - from) * 0.5f;
                    draw_.add(Shape::Cube, (from + to) * 0.5f, along * 1.04f, {0, 0.48f, 0}, normalize(cross(along, {0, 1, 0})) * 0.008f, kCloth[side]);
                    from = to;
                }
            }
            // A letter in the sky shows the way.
            const Vec3 way = spot.middle + Vec3{0, 4.5f, 0} - eye;
            const float far = length(flat(way));
            if (far < kPointRadius) continue;
            const float shown = std::min(length(way), 20.0f);
            // One behind the other on the same street: the further, the higher.
            float lift = 0;
            for (int other = 0; other < kPoints; ++other) {
                const Vec3 to = flat(kStrongpoints[other].middle - eye);
                if (other != k && length(to) > kPointRadius && length(to) < far && dot(normalize(to), normalize(flat(way))) > 0.985f) lift += 0.115f;
            }
            const Vec3 at = eye + normalize(way) * shown + Vec3{0, lift * shown, 0}, right = normalize(cross(flat(way), {0, 1, 0}));
            const bool blink = p.contested && std::fmod(clock_, 0.6f) < 0.3f;
            const Paint color = blink ? Paint{1.0f, 0.30f, 0.06f, Material::Glow} : p.owner ? kSide[p.owner - 1] : kGrey;
            drawText(draw_, std::string(1, spot.name[0]), at + Vec3{0, shown * 0.030f, 0}, right, {0, 1, 0}, shown * 0.045f, color);
            drawText(draw_, std::to_string(int(far)) + "M", at - Vec3{0, shown * 0.012f, 0}, right, {0, 1, 0}, shown * 0.018f, color);
        }

        // On your wrist, above the health.
        const HandState& left = player_.hand(0);
        const Vec3 toHand = left.shown.position - eye;
        if (left.tracked && length(toHand) < 0.52f && dot(normalize(toHand), rotate(player_.head().rotation, {0, 0, -1})) > 0.80f) {
            const Vec3 right = normalize(cross(toHand, {0, 1, 0})), up = normalize(cross(right, toHand)), at = left.shown.position + up * 0.155f;
            fill(draw_, at + up * 0.022f - cross(right, up) * 0.002f, right * 0.085f, up * 0.0360f, kScreenBack);
            drawText(draw_, std::to_string(m.score[0]), at + up * 0.022f - right * 0.045f, right, up, 0.022f, kSide[0]);
            drawText(draw_, std::to_string(m.score[1]), at + up * 0.022f + right * 0.045f, right, up, 0.022f, kSide[1]);
            drawText(draw_, clock(m.secondsLeft), at + up * 0.046f, right, up, 0.011f, kGrey);
            for (int k = 0; k < kPoints; ++k)
                drawText(draw_, std::string(1, kStrongpoints[k].name[0]), at + right * (0.028f * float(k - 1)), right, up, 0.014f, m.points[k].owner ? kSide[m.points[k].owner - 1] : kGrey);
        }
    }

    // In front of you: the news, and how a capture is going.
    const Quat turn = yawRotation(yawOf(player_.head().rotation));
    const Vec3 right = rotate(turn, {1, 0, 0}), up{0, 1, 0}, ahead = eye + rotate(turn, {0, 0, -2.2f});
    if (!news_.empty()) {
        const size_t cut = news_.find('\n');
        drawText(draw_, news_.substr(0, cut), ahead + Vec3{0, 0.56f, 0}, right, up, 0.060f, newsColor_);
        if (cut != std::string::npos) drawText(draw_, news_.substr(cut + 1), ahead + Vec3{0, 0.47f, 0}, right, up, 0.036f, newsColor_);
    }
    if (m.phase == MatchPhase::Playing && !down_)
        for (int k = 0; k < kPoints; ++k) {
            const Vec3 d = player_.feet() - kStrongpoints[k].middle;
            if (length(flat(d)) >= kPointRadius || std::fabs(d.y) > 7) continue;
            const PointNet& p = m.points[k];
            const int team = online_.team();
            const float ours = (team == kWestland ? -1.0f : 1.0f) * float(p.progress) / 100;  // -1 to 1
            const bool done = p.owner == team + 1 && ours > 0.99f;
            drawText(draw_, done ? std::string("HOLDING ") + kStrongpoints[k].name : (p.contested ? "CONTESTED " : "TAKING ") + std::string(kStrongpoints[k].name),
                     ahead + Vec3{0, 0.36f, 0}, right, up, 0.036f, p.contested ? Paint{1.0f, 0.30f, 0.06f, Material::Glow} : kSide[team]);
            if (done) continue;
            const Vec3 bar = ahead + Vec3{0, 0.30f, 0};
            draw_.add(Shape::Cube, bar, right * 0.25f, up * 0.008f, cross(right, up) * 0.002f, {0.05f, 0.05f, 0.05f});
            const float full = (ours + 1) * 0.5f;
            draw_.add(Shape::Cube, bar - right * (0.25f * (1 - full)) + cross(right, up) * 0.004f, right * (0.25f * full), up * 0.006f, cross(right, up) * 0.002f, kSide[team]);
        }
}

}  // namespace vern
