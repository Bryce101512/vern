// A small panel that the menu button opens in front of you, pressed with a fingertip.
#pragma once

#include <string>

#include "../core/math.h"
#include "../render/draw_list.h"

namespace vern {

enum class MenuChoice : uint8_t { None, RespawnMe, RespawnHelicopter };

class QuickMenu {
public:
    // Everything here is in tracking space, so the panel stays with you when you walk or fly.
    void toggle(Pose head);
    bool open() const { return open_; }
    void close() { open_ = false; }
    void say(std::string words) { words_ = std::move(words); closing_ = 2.2f; }  // then it closes by itself
    MenuChoice update(const Vec3 fingertips[2], const bool usable[2], float dt, int* hand);
    void draw(DrawList& out, Pose rig) const;

    static constexpr int kCount = 2;
    Vec3 centerOf(int index) const;  // on the face of the button
    Vec3 facing() const { return rotate(place_.rotation, {0, 0, 1}); }

private:
    bool open_ = false, inside_[2] = {true, true};
    Pose place_;
    float pressed_[kCount] = {};
    float age_ = 0, closing_ = -1;
    std::string words_;
};

}  // namespace vern
