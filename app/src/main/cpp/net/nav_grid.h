// Where soldiers can walk: the streets, pavements and courtyards between the two
// bases, one square per metre. Built once from the solid parts of the map.
#pragma once

#include <cstdint>
#include <vector>

#include "../world/scene.h"

namespace vern {

class NavGrid {
public:
    explicit NavGrid(const std::vector<Solid>& solids);
    bool walkable(Vec3 at) const { const int i = cell(at); return i >= 0 && open_[size_t(i)]; }
    bool straight(Vec3 a, Vec3 b) const;  // nothing in the way between these
    // `taste` makes different soldiers prefer different streets. Empty if there is no way.
    std::vector<Vec3> path(Vec3 from, Vec3 to, uint32_t taste, const std::vector<Vec3>& avoid) const;

private:
    static constexpr int kWide = 168, kLong = 324;
    static constexpr float kX0 = -84, kZ0 = -300;
    int cell(Vec3 p) const {
        const int x = int(std::floor(p.x - kX0)), z = int(std::floor(p.z - kZ0));
        return x < 0 || z < 0 || x >= kWide || z >= kLong ? -1 : z * kWide + x;
    }
    static Vec3 middle(int i) { return {kX0 + float(i % kWide) + 0.5f, 0, kZ0 + float(i / kWide) + 0.5f}; }
    int nearestOpen(Vec3 p) const;
    std::vector<uint8_t> open_;
};

}  // namespace vern
