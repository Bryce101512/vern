#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"

// ContactShadow in render/draw_list.h, one per quad.
layout(location = 0) in vec4 inCenterRadiusX;
layout(location = 1) in vec4 inAxisRadiusZStrength;

layout(location = 0) out vec3 outPlace;  // xy = position in the patch, z = strength, less than nothing if it has corners
layout(location = 1) out vec3 outWorld;

void main() {
    vec2 corner = vec2((gl_VertexIndex & 1) * 2 - 1, (gl_VertexIndex >> 1) * 2 - 1);
    vec2 axis = inAxisRadiusZStrength.xy;
    vec2 ground = axis * (corner.x * inCenterRadiusX.w) + vec2(-axis.y, axis.x) * (corner.y * abs(inAxisRadiusZStrength.z));
    outPlace = vec3(corner, inAxisRadiusZStrength.w * sign(inAxisRadiusZStrength.z));
    outWorld = inCenterRadiusX.xyz + vec3(ground.x, 0.0, ground.y);
    gl_Position = frame.viewProj[gl_ViewIndex] * vec4(outWorld, 1.0);
}
