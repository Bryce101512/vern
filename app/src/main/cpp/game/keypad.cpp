#include "keypad.h"

#include <algorithm>
#include <cmath>

#include "displays.h"

namespace vern {
namespace {

constexpr float kTilt = 0.70f;      // leans back 40 degrees, comfortable from above
constexpr float kPitch = 0.072f;    // distance between buttons
constexpr float kHalf = 0.031f;     // half a button
constexpr float kTip = 0.008f;      // roughly a gloved fingertip

Vec3 up() { return {0, std::cos(kTilt), -std::sin(kTilt)}; }

struct Spot { Key key; const char* label; float x, y, halfWidth; };
// Same order as a phone. Positions are in button steps from the middle.
constexpr Spot kSpots[Keypad::kCount] = {
    {Key::D1, "1", -1, 1.5f, kHalf}, {Key::D2, "2", 0, 1.5f, kHalf}, {Key::D3, "3", 1, 1.5f, kHalf},
    {Key::D4, "4", -1, 0.5f, kHalf}, {Key::D5, "5", 0, 0.5f, kHalf}, {Key::D6, "6", 1, 0.5f, kHalf},
    {Key::D7, "7", -1, -0.5f, kHalf}, {Key::D8, "8", 0, -0.5f, kHalf}, {Key::D9, "9", 1, -0.5f, kHalf},
    {Key::Clear, "CLR", -1, -1.5f, kHalf}, {Key::D0, "0", 0, -1.5f, kHalf}, {Key::Join, "JOIN", 1, -1.5f, kHalf},
    {Key::NewRoom, "NEW ROOM", 0, -2.5f, kHalf + kPitch}};

}  // namespace

Vec3 Keypad::facing() { return {0, std::sin(kTilt), std::cos(kTilt)}; }
Key Keypad::keyAt(int i) { return kSpots[i].key; }
Vec3 Keypad::centerOf(int i) {
    return kKeypad + Vec3{1, 0, 0} * (kSpots[i].x * kPitch) + up() * ((kSpots[i].y + 0.5f) * kPitch) + facing() * 0.010f;
}

Key Keypad::update(const Vec3 tips[2], const bool tracked[2], float dt, int* hand) {
    for (float& p : pressed_) p = std::max(0.0f, p - dt * 7.0f);
    Key result = Key::None;
    for (int h = 0; h < 2; ++h) {
        if (!tracked[h]) { inside_[h] = true; continue; }  // a hand that appears inside a button does not press it
        const float depth = dot(centerOf(0) - tips[h], facing()) + kTip;  // positive once through the surface
        if (depth < -0.004f) { inside_[h] = false; continue; }
        if (depth < 0 || inside_[h]) continue;
        inside_[h] = true;
        if (depth > 0.07f) continue;  // arrived from the side or behind
        for (int i = 0; i < kCount; ++i) {
            const Vec3 d = tips[h] - centerOf(i);
            if (std::fabs(d.x) > kSpots[i].halfWidth + 0.003f || std::fabs(dot(d, up())) > kHalf + 0.003f) continue;
            pressed_[i] = 1;
            result = kSpots[i].key;
            *hand = h;
        }
    }
    return result;
}

void Keypad::draw(DrawList& out) const {
    const Vec3 right{1, 0, 0}, u = up(), f = facing();
    out.add(Shape::RoundedBox, kKeypad - f * 0.004f, right * 0.128f, u * 0.208f, f * 0.008f, kScreenCase);
    fill(out, kKeypad + f * 0.0045f, right * 0.120f, u * 0.200f, kScreenBack);
    for (int i = 0; i < kCount; ++i) {
        const Spot& s = kSpots[i];
        const bool word = s.label[1];
        const Paint color = s.key == Key::Join ? kScreenGood : s.key == Key::Clear ? kScreenAlarm : s.key == Key::NewRoom ? Paint{0.10f, 0.38f, 0.95f} : kScreenText;
        const Vec3 c = centerOf(i) - f * (0.0015f + 0.0030f * pressed_[i]);
        drawKey(out, c, right * s.halfWidth, u * kHalf, color, pressed_[i], word ? 0.0015f : 0.0f);
        drawText(out, s.label, c + f * 0.0012f, right, u, word ? 0.0120f : 0.0230f, kScreenText);
    }
}

}  // namespace vern
