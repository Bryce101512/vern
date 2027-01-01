#include "keypad.h"

#include <algorithm>
#include <cmath>

#include "../render/text.h"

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
    return kKeypad + Vec3{1, 0, 0} * (kSpots[i].x * kPitch) + up() * ((kSpots[i].y + 0.5f) * kPitch) + facing() * 0.018f;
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
    out.add(Shape::RoundedBox, kKeypad - f * 0.012f, right * 0.135f, u * 0.215f, f * 0.018f, {0.045f, 0.050f, 0.052f});
    for (int i = 0; i < kCount; ++i) {
        const Spot& s = kSpots[i];
        Paint face{0.15f, 0.16f, 0.17f};
        if (s.key == Key::Join) face = {0.05f, 0.26f, 0.09f};
        if (s.key == Key::Clear) face = {0.30f, 0.07f, 0.05f};
        if (s.key == Key::NewRoom) face = {0.09f, 0.14f, 0.26f};
        const float glow = pressed_[i];
        face = {mixf(face.r, 0.8f, glow * 0.5f), mixf(face.g, 0.8f, glow * 0.5f), mixf(face.b, 0.8f, glow * 0.5f)};
        const Vec3 c = centerOf(i) - f * (0.008f * glow);
        out.add(Shape::RoundedBox, c - f * 0.008f, right * s.halfWidth, u * kHalf, f * 0.008f, face);
        const float size = s.label[1] ? 0.0125f : 0.030f;
        drawText(out, s.label, c + f * 0.0008f, right, u, size, {0.75f, 0.78f, 0.76f, Material::Glow});
    }
}

}  // namespace vern
