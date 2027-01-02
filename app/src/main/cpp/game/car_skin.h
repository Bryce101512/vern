// What a car's damage means, kept up to date as its cage (physics/soft_body.h) is bent.
// The metal you see follows the cage on the graphics chip: shaders/metal.glsl.
#pragma once

#include "../physics/car_model.h"

namespace vern {

class CarSkin {
public:
    // Does nothing unless the shape has changed.
    void follow(const CarModel& model, const SoftBody& metal) {
        if (version_ == metal.version()) return;
        version_ = metal.version();
        damage_ = assessDamage(model, metal);
    }
    uint32_t version() const { return version_; }  // never 0 once it has been looked at
    const CarDamage& damage() const { return damage_; }

private:
    uint32_t version_ = 0;
    CarDamage damage_;
};

}  // namespace vern
