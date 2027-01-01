// Ties the systems together for one local player. Knows nothing about OpenXR or
// Vulkan: input comes in, a list of things to draw comes out.
#pragma once

#include "../physics/physics_world.h"
#include "../player/avatar.h"
#include "../player/player.h"
#include "../render/draw_list.h"

namespace vern {

class Game {
public:
    void start(const SceneMesh& scene);
    void update(const PlayerInput& input, float dt);

    const Player& player() const { return player_; }
    const DrawList& drawList() const { return draw_; }
    const PhysicsWorld& physics() const { return physics_; }
    bool showOwnHead = false;  // used by tests to picture the body from outside

private:
    enum class Kind { Crate, AmmoBox, Can, Ball, Bottle };
    struct Prop {
        Kind kind;
        BodyId body;
        Vec3 half;
        Paint paint;
        Pose home;
        float sun = 1.0f;
    };

    void addProp(Kind kind, Vec3 position, float yaw);
    void drawProp(const Prop& p);
    float sunAt(Vec3 point) const;

    PhysicsWorld physics_;
    Player player_;
    Avatar avatar_;
    DrawList draw_;
    std::vector<Prop> props_;
    float bodySun_ = 1.0f;
    float handSun_[2] = {1.0f, 1.0f};
    size_t nextProp_ = 0;
};

}  // namespace vern
