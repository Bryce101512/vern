#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "surface.glsl"
#include "finish.glsl"

layout(location = 0) in vec3 inWorld;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inColor;
layout(location = 3) in vec3 inPattern;
layout(location = 4) in vec4 inLight;
layout(location = 5) flat in vec4 inPaint;
layout(location = 6) flat in vec2 inKind;

layout(location = 0) out vec4 outColor;

void main() {
    vec3 eye = frame.eye[gl_ViewIndex].xyz;
    vec3 c = shadeFinish(inWorld, inPattern, normalize(gl_FrontFacing ? inNormal : -inNormal), inColor, inLight, inPaint, int(inKind.x + 0.5), inKind.y,
                         eye, frame.sunAndTime.xyz);
    outColor = vec4(withMood(inSmoke(c, distance(inWorld, eye)), gl_FragCoord.xy), 1.0);
}
