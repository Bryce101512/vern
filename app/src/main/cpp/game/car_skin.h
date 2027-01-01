// The sheet metal you see, pulled along by the cage in physics/soft_body.h.
#pragma once

#include <vector>

#include "../physics/car_model.h"
#include "../world/scene.h"

namespace vern {

class CarSkin {
public:
    // Does nothing unless the shape has changed.
    void follow(const CarModel& model, const SoftBody& metal);

    const std::vector<Vertex>& vertices() const { return vertices_; }
    uint32_t version() const { return version_; }  // never 0 once it has been built
    const CarDamage& damage() const { return damage_; }

private:
    std::vector<Vertex> vertices_;
    std::vector<Vec3> place_, normal_;
    uint32_t version_ = 0;
    CarDamage damage_;
};

}  // namespace vern
