// Chunky 5x7 dot lettering for signs and name tags: A-Z, 0-9 and a little punctuation.
#pragma once

#include <string>

#include "draw_list.h"

namespace vern {

// Centred on `center`. `right` and `up` are unit vectors; `height` is the letter height in metres.
void drawText(DrawList& out, const std::string& text, Vec3 center, Vec3 right, Vec3 up, float height, Paint paint);

}  // namespace vern
