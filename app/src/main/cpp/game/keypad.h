// A keypad on a stand that you press with your fingertip.
#pragma once

#include "../core/math.h"
#include "../render/draw_list.h"

namespace vern {

enum class Key : uint8_t { None, D0, D1, D2, D3, D4, D5, D6, D7, D8, D9, Clear, Join, NewRoom };

class Keypad {
public:
    // Returns the key that went down this frame, and which hand pressed it.
    Key update(const Vec3 fingertips[2], const bool tracked[2], float dt, int* hand);
    void draw(DrawList& out) const;

    static constexpr int kCount = 13;
    static Key keyAt(int index);
    static Vec3 centerOf(int index);  // in the world, on the face of the button
    static Vec3 facing();             // the way the buttons point

private:
    bool inside_[2] = {};      // this finger is already through the surface
    float pressed_[kCount] = {};  // 1 fully in, springs back to 0
};

}  // namespace vern
