#include "quick_menu.h"

#include <algorithm>
#include <cmath>

#include "../render/text.h"

namespace vern {
namespace {
constexpr float kHalfWide = 0.125f, kHalfHigh = 0.030f, kTip = 0.008f;
constexpr float kButtonY[QuickMenu::kCount] = {0.030f, -0.044f};
constexpr const char* kLabels[QuickMenu::kCount] = {"RESPAWN ME", "RESPAWN HELICOPTER"};
constexpr float kForgotten = 20.0f;  // seconds until it closes by itself
}  // namespace

void QuickMenu::toggle(Pose head) {
    open_ = !open_;
    if (!open_) return;
    // Within reach below the eyes, leaning back to face them.
    const Quat turn = yawRotation(yawOf(head.rotation));
    constexpr float kLean = -0.60f;
    place_ = {head.position + rotate(turn, {0, -0.25f, -0.40f}), turn * Quat{std::sin(kLean * 0.5f), 0, 0, std::cos(kLean * 0.5f)}};
    inside_[0] = inside_[1] = true;  // a hand that is already there does not press anything
    age_ = 0;
    closing_ = -1;
    words_.clear();
}

Vec3 QuickMenu::centerOf(int i) const { return (place_ * Pose{{0, kButtonY[i], 0.014f}, {}}).position; }

MenuChoice QuickMenu::update(const Vec3 tips[2], const bool usable[2], float dt, int* hand) {
    if (!open_) return MenuChoice::None;
    for (float& p : pressed_) p = std::max(0.0f, p - dt * 5.0f);
    age_ += dt;
    if (closing_ > 0 && (closing_ -= dt) <= 0) open_ = false;
    if (age_ > kForgotten) open_ = false;
    MenuChoice result = MenuChoice::None;
    for (int h = 0; h < 2; ++h) {
        if (!usable[h]) { inside_[h] = true; continue; }
        const Vec3 at = (inverse(place_) * Pose{tips[h], {}}).position;
        const float depth = 0.014f + kTip - at.z;  // positive once through the surface
        if (depth < -0.004f) { inside_[h] = false; continue; }
        if (depth < 0 || inside_[h]) continue;
        inside_[h] = true;
        if (depth > 0.07f || closing_ > 0) continue;  // from behind, or already answered
        for (int i = 0; i < kCount; ++i) {
            if (std::fabs(at.x) > kHalfWide || std::fabs(at.y - kButtonY[i]) > kHalfHigh + 0.003f) continue;
            pressed_[i] = 1;
            *hand = h;
            result = MenuChoice(i + 1);
        }
    }
    return result;
}

void QuickMenu::draw(DrawList& out, Pose rig) const {
    if (!open_) return;
    const Pose at = rig * place_;
    const Vec3 right = rotate(at.rotation, {1, 0, 0}), up = rotate(at.rotation, {0, 1, 0}), face = rotate(at.rotation, {0, 0, 1});
    const auto point = [&](float y, float z) { return at.position + up * y + face * z; };
    out.add(Shape::RoundedBox, point(0.006f, -0.010f), right * 0.145f, up * 0.105f, face * 0.010f, {0.045f, 0.050f, 0.052f});
    drawText(out, words_.empty() ? "MENU" : words_, point(0.085f, 0.0012f), right, up, words_.empty() ? 0.014f : 0.012f, {1.0f, 0.50f, 0.06f, Material::Glow});
    for (int i = 0; i < kCount; ++i) {
        const float in = pressed_[i], lit = in * 0.5f;
        const Paint color = i == 0 ? Paint{0.05f, 0.20f, 0.08f} : Paint{0.09f, 0.14f, 0.26f};
        const float z = 0.014f - 0.008f * in;
        out.add(Shape::RoundedBox, point(kButtonY[i], z - 0.008f), right * kHalfWide, up * kHalfHigh, face * 0.008f, {mixf(color.r, 0.8f, lit), mixf(color.g, 0.8f, lit), mixf(color.b, 0.8f, lit)});
        drawText(out, kLabels[i], point(kButtonY[i], z + 0.0008f), right, up, 0.0155f, {0.75f, 0.78f, 0.76f, Material::Glow});
    }
}

}  // namespace vern
