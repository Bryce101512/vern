#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "surface.glsl"

layout(location = 0) in vec3 inWorld;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inColor;
layout(location = 3) in vec2 inLight;
layout(location = 4) flat in int inMaterial;
layout(location = 5) in vec3 inPattern;

layout(location = 0) out vec4 outColor;

void main() {
    vec3 c = shadeSurface(inWorld, inPattern, normalize(gl_FrontFacing ? inNormal : -inNormal), inColor, inLight.x, inLight.y, inMaterial, 0.0,
                          frame.eye[gl_ViewIndex].xyz, frame.sunAndTime.xyz, frame.sunAndTime.w);
    outColor = vec4(withMood(inSmoke(c, distance(inWorld, frame.eye[gl_ViewIndex].xyz)), gl_FragCoord.xy), 1.0);
}
