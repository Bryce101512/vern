#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"

// Vertex in world/scene.h.
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec4 inNormal;   // w = light from ceiling lamps
layout(location = 2) in vec4 inColor;    // a = light from street lamps
layout(location = 3) in vec4 inSurface;  // skin, sky seen, material, where the window grid starts
layout(location = 4) in vec2 inPlace;    // on the skin, +-32 repeats

layout(location = 0) out vec3 outWorld;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec3 outAcross;  // the way the skin's picture runs
layout(location = 3) out vec3 outTint;
layout(location = 4) out vec4 outLight;   // sky, street lamps, ceiling lamps, window grid start
layout(location = 5) out vec2 outPlace;
layout(location = 6) flat out ivec2 outKind;  // material, skin

void main() {
    outWorld = inPosition;
    vec3 n = inNormal.xyz;
    outNormal = n;
    outAcross = abs(n.y) > 0.99 ? vec3(1.0, 0.0, 0.0) : normalize(vec3(n.z, 0.0, -n.x));
    outTint = inColor.rgb * 2.0;
    outLight = vec4(inSurface.y, inColor.a, max(inNormal.w, 0.0), inSurface.w);
    outPlace = inPlace * 32.0;
    outKind = ivec2(inSurface.z * 255.0 + 0.5, inSurface.x * 255.0 + 0.5);
    // gl_ViewIndex is 0 for the left eye and 1 for the right eye.
    gl_Position = frame.viewProj[gl_ViewIndex] * vec4(inPosition, 1.0);
}
