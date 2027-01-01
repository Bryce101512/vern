#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "surface.glsl"

// Puff in render/draw_list.h, one per quad: smoke, dust, sparks and flames.
layout(location = 0) in vec4 inCenterSize;
layout(location = 1) in vec4 inColor;     // linear colour, density
layout(location = 2) in vec4 inShape;     // rotation (turns), kind (0 smoke, 0.33 flame, 0.67 star of fire, 1 light), seed, stretch

layout(location = 0) out vec2 outPlace;
layout(location = 1) flat out vec4 outColor;
layout(location = 2) flat out vec2 outKind;  // kind, seed
layout(location = 3) out vec4 outHaze;
layout(location = 4) out float outClear;  // how far above the street

void main() {
    vec2 corner = vec2((gl_VertexIndex & 1) * 2 - 1, (gl_VertexIndex >> 1) * 2 - 1);
    outPlace = corner;
    vec3 eye = (frame.eye[0].xyz + frame.eye[1].xyz) * 0.5;  // the same card for both eyes
    vec3 toEye = eye - inCenterSize.xyz;
    float dist = length(toEye);
    vec3 v = toEye / max(dist, 1e-3);
    vec3 right = normalize(abs(v.y) < 0.98 ? cross(vec3(0, 1, 0), v) : vec3(1, 0, 0));
    vec3 up = cross(v, right);
    float a = inShape.x * 6.2831853;
    vec2 p = vec2(cos(a) * corner.x - sin(a) * corner.y * (1.0 + 6.0 * inShape.w), sin(a) * corner.x + cos(a) * corner.y * (1.0 + 6.0 * inShape.w));
    vec3 world = inCenterSize.xyz + (right * p.x + up * p.y) * inCenterSize.w;
    // A flat card cut off by the street would show a straight edge: fade it out first.
    outClear = inCenterSize.y > 0.0 ? world.y / (inCenterSize.w * 0.55) : 1.0;
    outColor = inColor;
    // Thin out instead of filling your eyes. Small wisps can come closer than big clouds.
    outColor.a *= smoothstep(min(0.3, 0.06 + inCenterSize.w), min(2.4, 0.24 + inCenterSize.w * 6.0), dist - inCenterSize.w * 0.5);
    outKind = inShape.yz;
    float haze = 1.0 - exp(-dist * 0.0032 * exp(-max(world.y, 0.0) * 0.012));
    outHaze = vec4(skyColor(normalize(vec3(-v.x, 0.03, -v.z)), frame.sunAndTime.xyz) * 0.92, haze);
    gl_Position = frame.viewProj[gl_ViewIndex] * vec4(world, 1.0);
}
