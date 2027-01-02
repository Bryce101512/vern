#include "furniture.h"

#include "buildings.h"

namespace vern {

void place(Builder& b, Gear g, Vec3 at, const Placed& how) {
    b.mesh.furniture.push_back({uint8_t(g), at, how.yaw, how.scale, how.paint * how.tint, how.sky, 0, how.reach});
    if (how.half.y <= 0) return;
    const float c = std::fabs(std::cos(how.yaw)), s = std::fabs(std::sin(how.yaw));
    const Vec3 h{how.half.x * c + how.half.z * s, how.half.y, how.half.x * s + how.half.z * c};
    b.solid(at - Vec3{h.x, 0, h.z}, at + Vec3{h.x, 2 * h.y, h.z});
    b.occluder(at - Vec3{h.x, 0, h.z}, at + Vec3{h.x, 2 * h.y, h.z}, false);
}

void addParkedCar(Builder& b, float x, float z, float yaw, uint32_t which) {
    // Half width, height and half length; where its wheels are, and how large.
    struct Kind { Gear gear; Vec3 half; float front, back, track, radius; };
    constexpr Kind kKinds[] = {{Gear::Hatch, {0.87f, 0.73f, 2.13f}, -1.34f, 1.30f, 0.755f, 0.325f}, {Gear::Sedan, {0.89f, 0.71f, 2.34f}, -1.43f, 1.40f, 0.775f, 0.335f}, {Gear::Suv, {0.92f, 0.83f, 2.31f}, -1.40f, 1.38f, 0.800f, 0.365f}};
    Random rng{which * 7919u + 77u};
    const Kind& k = kKinds[rng.pick(3)];
    const Vec3 paint = kCarColors[size_t(rng.pick(int(std::size(kCarColors))))];
    yaw += rng.range(-0.02f, 0.02f);
    x += rng.range(-0.08f, 0.08f);
    const Vec3 at{x, 0, z};
    b.mesh.furniture.push_back({uint8_t(k.gear), at, yaw, 1, paint, 0.95f, 0, 320});
    const Quat turn = yawRotation(yaw);
    for (const float s : {-1.0f, 1.0f})
        for (const float along : {k.front, k.back}) b.mesh.furniture.push_back({uint8_t(Gear::CarWheel), at + rotate(turn, {s * k.track, k.radius, along}), yaw + (s < 0 ? kPi : 0), k.radius / 0.325f, {1, 1, 1}, 0.8f, 0, 95});
    const float c = std::fabs(std::cos(yaw)), s = std::fabs(std::sin(yaw));
    const auto block = [&](float y0, float y1, float halfX, float halfZ, float middle) {
        const Vec3 m = at + rotate(turn, {0, 0, middle}), h{halfX * c + halfZ * s, 0, halfX * s + halfZ * c};
        b.solid({m.x - h.x, y0, m.z - h.z}, {m.x + h.x, y1, m.z + h.z});
        b.occluder({m.x - h.x, y0, m.z - h.z}, {m.x + h.x, y1, m.z + h.z}, false);
    };
    const float belt = k.half.y * 2 * 0.68f;
    block(0.24f, belt, k.half.x, k.half.z, 0);
    block(belt, k.half.y * 2 - 0.02f, k.half.x * 0.78f, k.half.z * 0.55f, k.half.z * 0.12f);
}

// The kind of tree depends on where it grows.
void addTree(Builder& b, float x, float z, float height, uint32_t seed) {
    Random rng{seed * 7919u + 13u};
    const bool forest = x < -130 && z > -60;
    const float die = rng.next();
    const bool fir = forest && die < 0.72f, broad = !fir && (height > 7.2f || die > 0.55f);
    const float tall = fir ? 14.0f : broad ? 10.0f : 7.5f, thick = fir ? 0.16f : broad ? 0.22f : 0.13f;
    b.solid({x - thick, 0, z - thick}, {x + thick, height * 0.5f, z + thick});
    const float r = height * (fir ? 0.17f : broad ? 0.45f : 0.28f), low = fir ? 0.35f : broad ? 0.35f : 0.45f;
    b.occluder({x - r * 0.7f, height * low, z - r * 0.7f}, {x + r * 0.7f, height * 0.95f, z + r * 0.7f}, true);
    const Placed how{rng.range(0, 6.283f), height / tall, 1200, {}, rng.range(0.82f, 1.08f), 1};
    place(b, fir ? Gear::FirTreeWood : broad ? Gear::BroadTreeWood : Gear::StreetTreeWood, {x, -0.03f, z}, how);
    place(b, fir ? Gear::FirTreeLeaves : broad ? Gear::BroadTreeLeaves : Gear::StreetTreeLeaves, {x, -0.03f, z}, how);
}

void furnish(Builder& b) {
    Random rng{60661};
    const auto turn = [&] { return rng.range(0, 6.283f); };
    const auto bush = [&](float x, float z, float s) {
        const Placed how{turn(), s * rng.range(0.75f, 1.2f), 140, {}, rng.range(0.85f, 1.1f), 0.95f};
        place(b, Gear::BushWood, {x, -0.02f, z}, how);
        place(b, Gear::BushLeaves, {x, -0.02f, z}, how);
    };
    const auto drum = [&](Vec3 at) { place(b, Gear::Drum, at, {turn(), 1, 90, {0.28f, 0.46f, 0.28f}}); };
    const auto bag = [&](Vec3 at) { place(b, Gear::TrashBag, at, {turn(), rng.range(0.85f, 1.25f), 60}); };
    const auto box = [&](Vec3 at) { place(b, Gear::CardboardBox, at, {turn(), rng.range(0.9f, 1.3f), 55}); };
    const auto can = [&](Vec3 at, float yaw) { place(b, Gear::WheelieBin, at, {yaw + kPi, 1, 90, {0.29f, 0.53f, 0.34f}, rng.range(0.7f, 1.3f)}); };
    const auto tyre = [&](Vec3 at, int high) {
        for (int i = 0; i < high; ++i) b.mesh.furniture.push_back({uint8_t(Gear::Tyre), at + Vec3{rng.range(-0.03f, 0.03f), 0.085f + 0.165f * float(i), rng.range(-0.03f, 0.03f)}, turn(), 1, {1, 1, 1}, 0.8f, 0, 60, true});
        b.solid(at - Vec3{0.28f, 0, 0.28f}, at + Vec3{0.28f, 0.165f * float(high), 0.28f});
    };
    const auto plastic = [&](Vec3 at) { place(b, Gear::PlasticCrate, at, {turn(), 1, 60, {0.26f, 0.15f, 0.19f}}); };
    const auto crate = [&](Vec3 at, float yaw) { place(b, Gear::HardCase, at, {yaw, 1, 90, {0.43f, 0.17f, 0.26f}}); };
    const auto can20 = [&](Vec3 at) { place(b, Gear::JerryCan, at, {turn(), 1, 50, {0.17f, 0.24f, 0.09f}}); };
    const auto generator = [&](Vec3 at, float yaw) { place(b, Gear::Generator, at, {yaw, 1.15f, 90, {0.46f, 0.33f, 0.31f}}); };

    // The street you start in, and the two blocks beyond.
    for (float s : {-1.0f, 1.0f}) {
        const float facing = s < 0 ? kPi * 0.5f : -kPi * 0.5f;  // toward the road
        place(b, Gear::Hydrant, {s * 4.95f, 0.14f, s < 0 ? -25.5f : 8.5f}, {facing, 1, 80, {0.14f, 0.40f, 0.14f}});
        place(b, Gear::UtilityBox, {s * 7.72f, 0.14f, s < 0 ? -6.2f : -35.2f}, {facing, 1, 90, {0.46f, 0.56f, 0.20f}});
        can({s * 7.45f, 0.14f, s < 0 ? 9.0f : 28.5f}, facing);
        can({s * 7.45f, 0.14f, s < 0 ? 10.0f : 29.4f}, facing + 0.3f);
        bag({s * 7.35f, 0.14f, s < 0 ? 11.0f : 27.5f});
        bag({s * 7.05f, 0.14f, s < 0 ? 11.4f : 27.1f});
        box({s * 7.3f, 0.14f, s < 0 ? -20.0f : -14.0f});
        plastic({s * 6.95f, 0.14f, s < 0 ? -20.7f : -13.4f});
    }
    // The checkpoint.
    crate({3.25f, 0, -14.1f}, 0.2f);
    crate({3.3f, 0.345f, -14.15f}, 0.05f);
    drum({-5.5f, 0.14f, -17.4f}); drum({-6.1f, 0.14f, -17.1f});
    can20({4.0f, 0, -13.5f}); can20({4.25f, 0, -13.9f});
    generator({-5.9f, 0.14f, -14.6f}, 1.3f);
    tyre({-2.0f, 0, -18.7f}, 4); tyre({-1.35f, 0, -18.9f}, 3); tyre({5.4f, 0.14f, -21.6f}, 5);

    // Downtown pavements.
    for (float z = -52; z > -318; z -= 9.5f)
        for (float s : {-1.0f, 1.0f}) {
            const float q = z - 220 * 0 + rng.range(-2, 2);
            if ((q < -124 && q > -138) || (q < -213 && q > -229)) continue;  // crossings
            const float die = rng.next(), facing = s < 0 ? kPi * 0.5f : -kPi * 0.5f, x = s * 7.45f;
            if (die < 0.10f) place(b, Gear::Hydrant, {s * 4.95f, 0.14f, q}, {facing, 1, 80, {0.14f, 0.40f, 0.14f}});
            else if (die < 0.18f) place(b, Gear::UtilityBox, {s * 7.70f, 0.14f, q}, {facing, 1, 90, {0.46f, 0.56f, 0.20f}});
            else if (die < 0.42f) { can({x, 0.14f, q}, facing); if (die < 0.34f) can({x, 0.14f, q + 0.72f}, facing); if (die < 0.24f) bag({x, 0.14f, q + 1.5f}); }
            else if (die < 0.48f) { bag({x, 0.14f, q}); bag({x - s * 0.5f, 0.14f, q + 0.3f}); box({x, 0.14f, q - 0.8f}); }
            else if (die < 0.55f) { box({x, 0.14f, q}); plastic({x - s * 0.5f, 0.14f, q + 0.4f}); }
        }
    // Behind the houses.
    for (float z = -56; z > -310; z -= 17)
        for (float s : {-1.0f, 1.0f}) {
            const float x = s * rng.range(26.5f, 30.5f), q = z + rng.range(-3, 3);
            if ((q < -122 && q > -140) || (q < -211 && q > -231)) continue;
            if (rng.next() < 0.55f) { can({x, 0.14f, q}, turn()); bag({x + 0.8f, 0.14f, q + 0.4f}); bag({x + 0.3f, 0.14f, q - 0.9f}); }
            if (rng.next() < 0.30f) tyre({x + s * 2.0f, 0.14f, q + 1.5f}, 1 + rng.pick(3));
            if (rng.next() < 0.45f) bush(s * rng.range(38, 52), q + 3, 1.0f);
        }
    // The little park, and gardens.
    for (const auto& [x, z] : {std::pair{10.5f, -11.8f}, std::pair{14.0f, -12.0f}, std::pair{22.0f, -10.5f}, std::pair{24.5f, 0.8f}, std::pair{15.0f, 1.5f}, std::pair{-20.0f, -11.5f}, std::pair{-14.5f, -12.4f}}) bush(x, z, 1.0f);
    for (float z = -34; z < 120; z += 7.5f) {
        if (rng.next() < 0.6f) bush(-55.6f + rng.range(-0.8f, 0.3f), z, 0.75f);
        if (rng.next() < 0.6f) bush(-74.0f + rng.range(-0.3f, 0.8f), z, 0.75f);
    }
    // Industry.
    for (const Vec3 at : {Vec3{29.6f, 0, 52.0f}, Vec3{30.4f, 0, 52.3f}, Vec3{29.9f, 0, 53.0f}, Vec3{57.8f, 0, 6.5f}, Vec3{58.5f, 0, 6.9f}, Vec3{104.0f, 0, 22.5f}, Vec3{104.7f, 0, 22.1f}, Vec3{104.3f, 0, 23.2f}, Vec3{104.9f, 0, 23.0f}}) drum(at);
    for (const auto& [x, z] : {std::pair{35.0f, 73.0f}, std::pair{34.2f, 73.4f}, std::pair{56.0f, 74.5f}, std::pair{70.5f, 9.0f}}) tyre({x, 0, z}, 2 + rng.pick(4));
    for (const auto& [x, z] : {std::pair{72.2f, 60.0f}, std::pair{72.4f, 61.4f}, std::pair{58.2f, -24.0f}}) { box({x, 0, z}); box({x + 0.5f, 0, z + 0.4f}); bag({x + 0.2f, 0, z + 1.1f}); }
    generator({56.6f, 0, 84.0f}, 0.4f);
    // The base.
    for (int i = 0; i < 9; ++i) { const float x = 224.0f + 1.15f * float(i % 3), z = 12.5f + 0.75f * float(i / 3); crate({x, 0, z}, rng.range(-0.06f, 0.06f)); if (i % 4 != 3) crate({x, 0.345f, z}, rng.range(-0.1f, 0.1f)); }
    for (const Vec3 at : {Vec3{247.5f, 0, -3.0f}, Vec3{248.2f, 0, -3.3f}, Vec3{247.8f, 0, -2.2f}, Vec3{259.0f, 0, 10.0f}, Vec3{259.1f, 0, 10.8f}, Vec3{298.0f, 0, 62.0f}, Vec3{298.7f, 0, 62.4f}}) drum(at);
    for (const Vec3 at : {Vec3{246.9f, 0, -1.2f}, Vec3{247.2f, 0, -0.8f}, Vec3{258.7f, 0, 11.7f}, Vec3{297.5f, 0, 63.1f}}) can20(at);
    generator({259.3f, 0, 6.0f}, kPi * 0.5f); generator({206.0f, 0, 71.5f}, 0.1f);
    for (const auto& [x, z] : {std::pair{224.5f, 10.0f}, std::pair{223.8f, 9.6f}, std::pair{258.6f, 20.0f}}) tyre({x, 0, z}, 4);
    for (int i = 0; i < 5; ++i) bush(178.5f + rng.range(-0.4f, 0.8f), -20.0f + 11.0f * float(i), 0.8f);
    // Crossings: lights that look at who is coming, and bollards at the corners.
    for (const float cross : {-41.0f, -131.0f, -221.0f})
        for (float s : {-1.0f, 1.0f}) {
            place(b, Gear::TrafficLight, {s * 5.1f, 0.14f, cross - s * 6.0f}, {s > 0 ? kPi : 0.0f, 1, 160, {0.08f, 1.8f, 0.08f}});
            for (int i = 0; i < 4; ++i) place(b, Gear::Bollard, {s * (4.95f + 0.0f * float(i)), 0.14f, cross + s * (6.9f + 1.3f * float(i))}, {0, 1, 70, {0.06f, 0.49f, 0.06f}});
        }
    // Bushes in the country.
    for (int i = 0; i < 90; ++i) {
        const float x = rng.range(-335, -144), z = rng.range(-34, 146);
        if (std::fabs(z - 20) < 6 || std::fabs(x + 230) < 7) continue;
        bush(x, z, rng.range(0.7f, 1.3f));
    }
}

}  // namespace vern
