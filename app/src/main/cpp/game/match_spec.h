// Where a match is fought and by which rules. Shared by the headsets and the server.
#pragma once

#include <cstdint>

#include "../core/math.h"

namespace vern {

// Computer soldiers, for testing matches alone. The full game does without them:
// set this to false and the menu button, and everything they do, is gone.
inline constexpr bool kTestBots = true;

enum Team : uint8_t { kWestland = 0, kEastmark = 1 };
inline constexpr const char* kTeamNames[2] = {"WESTLAND", "EASTMARK"};

inline constexpr int kPoints = 3;
struct Strongpoint { const char* name; Vec3 middle, flag; };
inline constexpr Strongpoint kStrongpoints[kPoints] = {
    {"ALPHA", {0, 0, -41}, {6.3f, 0.14f, -48.4f}},
    {"BRAVO", {0, 0, -131}, {6.3f, 0.14f, -137.6f}},
    {"CHARLIE", {0, 0, -221}, {6.3f, 0.14f, -227.6f}},
};
inline constexpr float kPointRadius = 11.0f;
inline constexpr Vec3 kBases[2] = {{0, 0, 4}, {0, 0, -270}};

inline constexpr float kMatchSeconds = 480, kRestSeconds = 14;  // a match, and the pause after it
inline constexpr int kMatchScore = 200;
inline constexpr float kCaptureRate = 0.13f;     // share per second for one person
inline constexpr float kPointPays = 0.5f;        // score per second for each point held
inline constexpr int kKnockoutPays = 1;
inline constexpr float kBackInMatch = 5, kBackInRoam = 4;  // seconds knocked out

// Where you get up. Choice 0 is the base, 1 to 3 a point your side holds.
inline Vec3 spawnPlace(bool match, int team, int choice, uint32_t dice) {
    const float a = float(dice & 255) / 255.0f, b = float((dice >> 8) & 255) / 255.0f;
    if (!match) return {-1.5f + 3.0f * a, 0, 2.5f + 3.0f * b};
    if (choice > 0 && choice <= kPoints) {  // behind the point, as seen from the enemy
        const Vec3 m = kStrongpoints[choice - 1].middle;
        return m + Vec3{-3.0f + 6.0f * a, 0, (team == kWestland ? 1.0f : -1.0f) * (9.0f + 4.0f * b)};
    }
    return kBases[team] + Vec3{-3.0f + 6.0f * a, 0, (team == kWestland ? 1.0f : -1.0f) * 5.0f * b};
}
inline float spawnYaw(bool match, int team) { return match && team == kEastmark ? 3.14159265f : 0.0f; }

}  // namespace vern
