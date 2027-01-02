#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"

// Puff in render/draw_list.h, one per quad. Smoke is a ball that the fragment shader looks through; the card only
// has to cover it. Flames and sparks are cards.
layout(location = 0) in vec4 inCenterSize;
layout(location = 1) in vec4 inColor;     // linear colour, density
layout(location = 2) in vec4 inShape;     // rotation (turns), kind (0 smoke, 0.33 flame, 0.67 star of fire, 1 light), seed, stretch
layout(location = 3) in vec4 inPlane;     // the way out of the surface it comes from
layout(location = 4) in float inAbove;    // and how far its middle is from that

layout(location = 0) out vec2 outPlace;
layout(location = 1) flat out vec4 outColor;
layout(location = 2) flat out vec4 outKind;    // kind, seed, rotation in radians, size
layout(location = 3) out vec3 outWorld;
layout(location = 4) flat out vec3 outCenter;
layout(location = 5) flat out vec4 outPlane;   // w: see inAbove

void main() {
    vec2 corner = vec2((gl_VertexIndex & 1) * 2 - 1, (gl_VertexIndex >> 1) * 2 - 1);
    outPlace = corner;
    vec3 eye = (frame.eye[0].xyz + frame.eye[1].xyz) * 0.5;  // the same card for both eyes
    vec3 toEye = eye - inCenterSize.xyz;
    float dist = length(toEye), size = inCenterSize.w;
    bool smoke = inShape.y < 0.2;
    vec3 v = toEye / max(dist, 1e-3);
    vec3 right = normalize(abs(v.y) < 0.98 ? cross(vec3(0, 1, 0), v) : vec3(1, 0, 0));
    vec3 up = cross(v, right);
    float a = inShape.x * 6.2831853;
    vec2 p = vec2(cos(a) * corner.x - sin(a) * corner.y * (1.0 + 6.0 * inShape.w), sin(a) * corner.x + cos(a) * corner.y * (1.0 + 6.0 * inShape.w));
    // A ball looks larger than a disc of its size when you are close; from inside, the card stands right before the eyes.
    float grow = smoke ? 1.0 / sqrt(max(1.0 - size * size / max(dist * dist, 1e-4), 0.12)) * 1.06 : 1.0;
    vec3 middle = smoke ? inCenterSize.xyz + v * min(size * 0.35, max(dist - 0.12, 0.0)) : inCenterSize.xyz;
    outWorld = middle + (right * p.x + up * p.y) * size * grow;
    outColor = inColor;
    // Thin out instead of filling your eyes. Small wisps can come closer than big clouds.
    outColor.a *= smoothstep(min(0.3, 0.06 + size), min(2.4, 0.24 + size * 6.0), dist - size * 0.5);
    outKind = vec4(inShape.yz, a, size);
    outCenter = inCenterSize.xyz;
    outPlane = vec4(inPlane.xyz, inAbove);
    gl_Position = frame.viewProj[gl_ViewIndex] * vec4(outWorld, 1.0);
}
