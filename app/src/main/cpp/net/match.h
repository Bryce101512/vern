// The rules of a match: who holds what, the score, and when it is over. Knows
// nothing about networking or physics.
#pragma once

#include <vector>

#include "../game/match_spec.h"
#include "protocol.h"

namespace vern {

class Match {
public:
    struct Soldier { Vec3 feet; int team; };  // everyone who is up and on foot or in a vehicle

    void start();
    void stop() { net_ = {}; }
    bool on() const { return net_.phase != MatchPhase::Off; }
    bool playing() const { return net_.phase == MatchPhase::Playing; }
    void knockout(int byTeam);
    // Returns true when the pause is over and a new match has begun.
    bool step(float dt, const std::vector<Soldier>& soldiers);
    const MatchNet& net() const { return net_; }
    bool holds(int team, int point) const { return net_.points[point].owner == team + 1; }

private:
    MatchNet net_;
    float left_ = 0, score_[2] = {}, progress_[kPoints] = {};  // -1 is all Westland, 1 all Eastmark
};

}  // namespace vern
