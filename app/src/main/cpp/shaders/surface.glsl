// What the map is made of. Needs frame.glsl and light.glsl first.
// The numbers match Material in world/scene.h and Skin in render/skins.h.
const int MAT_PLAIN = 0;
const int MAT_PAINT = 1;     // white paint on a road
const int MAT_INSIDE = 2;    // out of the rain
const int MAT_FACADE = 4;    // a wall with windows painted on, seen from afar
const int MAT_ROAD = 5;      // with puddles
const int MAT_FOLIAGE = 6;
const int MAT_METAL = 7;
const int MAT_EMISSIVE = 8;  // blinks
const int MAT_GLOW = 9;      // steady light
const int MAT_WATER = 10;
const int MAT_WINDOW = 11;   // glass with a room behind it
const int MAT_LAMP = 12;     // a street lamp's glass: lit when it gets dark
const int MAT_GROUND = 13;   // grass and earth: blotches instead of streaks

const int SKIN_CURTAIN = 18;
const float SKIN_GRIME = 33.0;
const float SKIN_STREAKS = 34.0;

// 1 inside [lo, hi], with edges softened to the size of a pixel (no shimmer).
float softBand(float x, float lo, float hi, float px) {
    return smoothstep(lo - px, lo + px, x) * (1.0 - smoothstep(hi - px, hi + px, x));
}

// The room behind a window. `p` is the place on the pane within its bay (metres), `d` the way you look, along the wall, up and in.
vec3 roomBehind(vec2 p, vec3 d, vec2 id, out float glowing) {
    const vec3 size = vec3(2.8, 3.2, 4.2);
    vec3 at = vec3(p, 0.0), ray = vec3(d.xy, max(d.z, 0.05));
    vec3 to = (mix(vec3(0.0), size, step(vec3(0.0), ray)) - at) / (ray + vec3(1e-5) * sign(ray + 1e-9));
    float t = min(to.x, min(to.y, to.z));
    vec3 hit = at + ray * t;
    float r = hash21(id + 3.7), q = hash21(id * 1.3 + 9.1);
    vec3 wall = mix(vec3(0.42, 0.38, 0.31), vec3(0.30, 0.34, 0.36), r);
    vec3 c = t == to.z ? wall : (t == to.y ? (ray.y < 0.0 ? vec3(0.16, 0.11, 0.07) : vec3(0.5)) : wall * 0.8);
    if (t == to.z) {  // a door or a picture on the far wall, and furniture under it
        vec2 w = hit.xy;
        c = mix(c, vec3(0.13, 0.08, 0.05), step(abs(w.x - 0.6 - 1.5 * q), 0.42) * step(w.y, 2.05) * step(0.4, r));
        c = mix(c, vec3(0.10, 0.10, 0.12) + 0.2 * vec3(q, r, 1.0 - q), step(abs(w.x - 2.2 + 1.5 * q), 0.55) * step(w.y, 0.85));
    }
    glowing = step(0.80, hash21(id * 1.7 + 3.1)) * frame.sky.z;
    float deep = exp(-hit.z * 0.55);
    return c * (softLight(vec3(0.0, 1.0, 0.0)) * 0.22 * deep + kRoomColor * glowing * (0.35 + 0.4 * deep));
}
