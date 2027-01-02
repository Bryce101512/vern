// Lettering for displays, signs, menus and name tags: everything on a plain keyboard, and the five signs below.
#pragma once

#include <string>

#include "draw_list.h"

namespace vern {

inline constexpr char kDegree = 127;
inline constexpr char kPointer = char(128), kSpot = char(129), kUp = char(130), kDown = char(131);  // a small triangle pointing up, a dot, arrows

// Centred on `center`. `right` and `up` are unit vectors; `height` is the letter height in metres.
void drawText(DrawList& out, const std::string& text, Vec3 center, Vec3 right, Vec3 up, float height, Paint paint);
float textWidth(const std::string& text, float height);

}  // namespace vern
