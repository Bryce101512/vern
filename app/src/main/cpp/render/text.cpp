#include "text.h"

#include <algorithm>

#include "font_widths.h"

namespace vern {

namespace {

float width(char c) { return uint8_t(c) >= 32 && uint8_t(c) < 32 + kLetters ? kLetterWidth[uint8_t(c) - 32] : 0.0f; }

// The length of a line, and how much closer its letters are set: long ones a little, so that every board and button has room for its words.
float measure(const std::string& text, float height, float* narrow) {
    float whole = 0;
    for (char c : text) whole += width(c) * height / kCapHeight;
    *narrow = whole > 0 ? std::clamp((float(text.size()) * 6 - 1) / 7 * height / whole, 0.82f, 1.0f) : 1.0f;
    return whole;
}

}  // namespace

float textWidth(const std::string& text, float height) { float narrow; const float w = measure(text, height, &narrow); return w * narrow; }

void drawText(DrawList& out, const std::string& text, Vec3 center, Vec3 right, Vec3 up, float height, Paint paint) {
    const float em = height / kCapHeight, half = 0.5f * kLetterCell * em;
    float narrow = 1;
    const float whole = measure(text, height, &narrow);
    if (whole <= 0) return;
    const Vec3 x = right * (half * narrow), y = up * half, front = cross(right, up) * half;
    const Vec3 middle = center + up * (half - kLetterFoot * em - 0.5f * height);
    float pen = -0.5f * whole * narrow;
    for (char c : text) {
        const float w = width(c) * em * narrow;
        if (c != ' ' && w > 0) out.letter(uint8_t(uint8_t(c) - 32), middle + right * (pen + 0.5f * w), x, y, front, paint);
        pen += w;
    }
}

}  // namespace vern
