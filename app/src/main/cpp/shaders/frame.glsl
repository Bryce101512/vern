// What every shader knows about this frame. Mirrors FrameUniforms in render/renderer.cpp.
layout(std140, set = 0, binding = 0) uniform Frame {
    mat4 viewProj[2];   // one per eye
    mat4 skyRay[2];
    vec4 eye[2];
    vec4 sunAndTime;    // xyz = direction toward the sun (or moon), w = seconds
    vec4 mood;          // x = hurt, y = darkness, zw = 1 / picture size
    vec4 smoke;         // the smoke your head is in: colour, and how much of the view each metre hides
    // The light of the hour (render/sky_light.h).
    vec4 sunlight;      // w: how much of a night it is
    vec4 sky;           // how bright a full white in the sky pictures is; haze per metre; how far the street lamps are up; how many lights there are below
    vec4 horizon;       // w: exposure of the camera
    vec4 soft[9];       // light from everywhere but the sun
    vec4 shadowNear[3]; // from the world into each shadow map
    vec4 shadowFar[3];
    vec4 shadowMoving[3];
    vec4 lights[3 * 6]; // flashlights and headlights: place and reach; direction and half angle; colour
} frame;

const vec3 kLampColor = vec3(1.00, 0.88, 0.70);  // street lamps
const vec3 kRoomColor = vec3(1.00, 0.88, 0.69);  // ceiling lights

// Inside a smoke cloud your hands are clear, and what is three metres away is gone.
vec3 inSmoke(vec3 c, float dist) {
    if (frame.smoke.w <= 0.0) return c;
    return mix(frame.smoke.rgb, c, exp(-dist * frame.smoke.w));
}

// Red edges when you are hurt, darkness when you are knocked out.
vec3 withMood(vec3 c, vec2 pixel) {
    if (frame.mood.x + frame.mood.y <= 0.0) return c;
    vec2 p = pixel * frame.mood.zw * 2.0 - 1.0;
    float edge = smoothstep(0.25, 1.05, length(p)) * frame.mood.x;
    float grey = dot(c, vec3(0.3, 0.6, 0.1));
    c = mix(c, vec3(grey), 0.55 * frame.mood.x);
    c = mix(c, vec3(0.30, 0.008, 0.004), edge * 0.85);
    return c * (1.0 - frame.mood.y);
}

// Camera response: a small action camera, slightly desaturated, with a soft
// highlight roll-off. Output is linear; the display surface applies the sRGB curve.
vec3 cameraResponse(vec3 c) {
    c *= frame.horizon.w;
    c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
    float grey = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = mix(vec3(grey), c, 0.90);
    return clamp(c * vec3(0.99, 1.0, 1.005) + 0.002, 0.0, 1.0);
}

float hash21(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float valueNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + vec2(1.0, 0.0)), f.x),
               mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), f.x), f.y);
}

// Air between you and what you look at. `v` points from the eye.
vec3 hazeColor(vec3 v) {
    float s = max(dot(v, frame.sunAndTime.xyz), 0.0);
    return frame.horizon.rgb * 0.85 + frame.sunlight.rgb * (0.05 * s * s * s * s + 0.10 * pow(s, 32.0));
}

vec3 throughAir(vec3 c, vec3 v, float dist, float height) {  // the air gets thinner higher up, so add up what lies on the way
    float here = exp(-max(height - v.y * dist, 0.0) * 0.011), there = exp(-max(height, 0.0) * 0.011), rise = (max(height, 0.0) - max(height - v.y * dist, 0.0)) * 0.011;
    float haze = 1.0 - exp(-dist * frame.sky.y * (abs(rise) < 0.02 ? 0.5 * (here + there) : (here - there) / rise));
    return mix(c, hazeColor(v), haze);
}
