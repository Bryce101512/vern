#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "surface.glsl"

layout(location = 0) in vec3 inDirection;
layout(location = 0) out vec4 outColor;

void main() {
    vec3 c = skyWithClouds(normalize(inDirection), frame.sunAndTime.xyz, frame.sunAndTime.w);
    outColor = vec4(withMood(inSmoke(cameraResponse(c), 99.0), gl_FragCoord.xy), 1.0);
}
