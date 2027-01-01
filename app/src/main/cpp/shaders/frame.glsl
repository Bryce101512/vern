// Per-frame data. Mirrors FrameUniforms in render/renderer.cpp.
layout(std140, set = 0, binding = 0) uniform Frame {
    mat4 viewProj[2];   // one per eye
    mat4 skyRay[2];
    vec4 eye[2];
    vec4 sunAndTime;    // xyz = direction toward the sun, w = seconds
    vec4 mood;          // x = hurt, y = darkness, zw = 1 / picture size
    vec4 smoke;         // the smoke your head is in: colour, and how much of the view each metre hides
} frame;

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
