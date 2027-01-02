// The weapons. All of them are made up.
#pragma once

#include "../core/math.h"
#include "../render/draw_list.h"

namespace vern {

enum class GunKind : uint8_t { Pistol, Rifle, Shotgun, Launcher, Nose, Cannon, Count };  // Nose: the miniguns on the helicopter, two rounds to every shot

// Places are in the gun's own space: origin in the middle of its box, -Z along the
// barrel, +Y up.
struct GunSpec {
    const char* name;
    int rounds;            // in a full magazine, or tube
    float perSecond;       // fastest rate of fire
    bool automatic;
    bool pump;             // loaded one shell at a time, worked by hand after every shot
    int pellets;
    float speed;           // metres per second
    float spread;          // radians
    float damage;          // to the body, per pellet; a player has 100
    float climb, shove;    // recoil: radians and metres per shot, in one hand
    float mass;
    Vec3 half;
    Vec3 grip;             // middle of the hand that fires it
    Vec3 fore;             // where the other hand steadies it
    Vec3 well;             // where a magazine or shell goes in
    Vec3 bolt;             // pull this back to load the first round
    Vec3 muzzle, port;     // port: where empty cases fly out
};
const GunSpec& gunSpec(GunKind kind);

// What everybody knows about a gun: sixteen bits, sent along with where it is.
struct GunState {
    int rounds = 0;
    bool magazine = false, chambered = false;
    uint8_t parts = 0;     // what is fitted to it: see Fitted in gun_parts.h
    uint16_t packed() const { return uint16_t((rounds & 63) | (magazine ? 64 : 0) | (chambered ? 128 : 0) | parts << 8); }
    static GunState of(uint16_t b) { return {b & 63, (b & 64) != 0, (b & 128) != 0, uint8_t(b >> 8)}; }
    static GunState full(GunKind kind) { return {gunSpec(kind).rounds, true, true}; }
};

// `bolt` is how far back the slide, bolt or pump is, 0 to 1.
void drawGun(DrawList& out, GunKind kind, Pose gun, const GunState& state, float bolt);
void drawMagazine(DrawList& out, GunKind kind, Pose at);  // or a shell; the top of it is at the origin

// From a hand that grips it to the gun. The barrel sits a little above where
// straight fingers would point, as your wrist expects.
Quat handToGun();

}  // namespace vern
