// Chooses which parts of the map need drawing this frame.
#pragma once

#include <vector>

#include "../world/scene.h"

namespace vern {

struct DrawRange { uint32_t first = 0, count = 0; };

// Fills `out` with the index ranges of every map square that either eye can see,
// nearest first so that close walls hide what is behind them cheaply.
void findVisible(const std::vector<Chunk>& chunks, const Mat4 viewProj[2], Vec3 eye, std::vector<DrawRange>* out, float nearDetail = kNearDetail);

// Is any part of the box inside this view? May say yes when it is just outside.
bool boxInView(const Mat4& viewProj, Vec3 lo, Vec3 hi);

float distanceToBox(Vec3 p, Vec3 lo, Vec3 hi);

}  // namespace vern
