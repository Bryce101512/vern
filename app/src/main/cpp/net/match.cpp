#include "match.h"

#include <algorithm>
#include <cmath>

namespace vern {

void Match::start() {
    *this = Match{};
    net_.phase = MatchPhase::Playing;
    left_ = kMatchSeconds;
    net_.secondsLeft = uint16_t(left_);
}

void Match::knockout(int byTeam) {
    if (playing()) score_[byTeam] += float(kKnockoutPays);
}

bool Match::step(float dt, const std::vector<Soldier>& soldiers) {
    if (!on()) return false;
    left_ -= dt;
    net_.secondsLeft = uint16_t(std::max(0.0f, std::ceil(left_)));
    if (net_.phase == MatchPhase::Over) {
        if (left_ > 0) return false;
        start();
        return true;
    }
    for (int i = 0; i < kPoints; ++i) {
        int here[2] = {};
        for (const Soldier& s : soldiers) {
            const Vec3 d = s.feet - kStrongpoints[i].middle;
            if (length(flat(d)) < kPointRadius && std::fabs(d.y) < 7) ++here[s.team];
        }
        PointNet& p = net_.points[i];
        float& at = progress_[i];
        const int push = std::clamp(here[1] - here[0], -3, 3);
        p.contested = here[0] && here[1];
        if (push) {
            at = clampf(at + float(push) * kCaptureRate * dt, -1, 1);
            if ((p.owner == 1 && at > 0) || (p.owner == 2 && at < 0)) p.owner = 0;  // the old flag comes down halfway
            if (at <= -1) p.owner = 1;
            if (at >= 1) p.owner = 2;
        } else if (!here[0] && !here[1]) {  // left alone, it goes back to how it was
            const float rest = p.owner == 1 ? -1.0f : p.owner == 2 ? 1.0f : 0.0f, step = 0.06f * dt;
            at = at < rest ? std::min(rest, at + step) : std::max(rest, at - step);
        }
        p.progress = int8_t(std::lround(at * 100));
        if (p.owner) score_[p.owner - 1] += kPointPays * dt;
    }
    for (int t = 0; t < 2; ++t) net_.score[t] = uint16_t(std::min(score_[t], float(kMatchScore)));
    if (left_ <= 0 || score_[0] >= kMatchScore || score_[1] >= kMatchScore) {
        net_.winner = net_.score[0] == net_.score[1] ? 0 : net_.score[0] > net_.score[1] ? 1 : 2;
        net_.phase = MatchPhase::Over;
        left_ = kRestSeconds;
        net_.secondsLeft = uint16_t(left_);
    }
    return false;
}

}  // namespace vern
