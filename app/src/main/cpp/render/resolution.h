// Lowers the picture's resolution when frames are late and raises it again when
// there is time to spare. A slightly softer picture is far better in VR than a stutter.
#pragma once

#include <algorithm>

namespace vern {

class Resolution {
public:
    // `passed` is the time between two frames, `period` what the display wants.
    void frame(float passed, float period) {
        if (period <= 0) period = 1.0f / 90;
        if (passed > 0.25f) { window_ = frames_ = late_ = 0; return; }  // back from a pause
        window_ += passed;
        ++frames_;
        if (passed > period * 1.4f) ++late_;
        if (window_ < 0.5f) return;
        const float share = float(late_) / float(frames_);
        window_ = 0;
        frames_ = late_ = 0;
        if (share > 0.06f) {
            scale_ = std::max(kLowest, scale_ - 0.08f);
            good_ = 0;
            patience_ = std::min(patience_ * 2, 32.0f);  // it has been too much before: wait longer before trying again
        } else {
            good_ = share < 0.01f ? good_ + 0.5f : 0;
            if (good_ >= patience_ && scale_ < 1) {
                scale_ = std::min(1.0f, scale_ + 0.04f);
                good_ = 0;
            }
            if (scale_ >= 1) patience_ = std::max(4.0f, patience_ - 0.05f);
        }
    }
    float scale() const { return scale_; }  // of width and height, 1 is full resolution
    static constexpr float kLowest = 0.68f;

private:
    float scale_ = 1, window_ = 0, good_ = 0, patience_ = 3;
    int frames_ = 0, late_ = 0;
};

}  // namespace vern
