#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "surface.glsl"

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec4 inNormal;
layout(location = 2) in vec4 inColor;
layout(location = 3) in vec4 inSurface;

layout(location = 0) out vec3 outWorld;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec3 outColor;
layout(location = 3) out vec3 outLight;  // sun, ambient, window grid start
layout(location = 4) flat out int outMaterial;

void main() {
    vec3 world = inPosition;
    int material = int(inSurface.z * 255.0 + 0.5);
    if (material == MAT_FOLIAGE) world += windOffset(world, frame.sunAndTime.w);
    outWorld = world;
    outNormal = inNormal.xyz;
    outColor = inColor.rgb;
    outLight = inSurface.xyw;
    outMaterial = material;
    // gl_ViewIndex is 0 for the left eye and 1 for the right eye.
    gl_Position = frame.viewProj[gl_ViewIndex] * vec4(world, 1.0);
}
