#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "light.glsl"
#include "finish.glsl"

layout(location = 0) in vec3 inWorld;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inColor;
layout(location = 3) in vec3 inPattern;
layout(location = 4) in vec4 inLight;
layout(location = 5) flat in vec4 inPaint;
layout(location = 6) flat in vec2 inKind;
layout(location = 7) in vec3 inOwn;

layout(location = 0) out vec4 outColor;

void main() {
    vec3 eye = frame.eye[gl_ViewIndex].xyz;
    outColor = vec4(shadeFinish(inWorld, inPattern, inOwn, normalize(gl_FrontFacing ? inNormal : -inNormal), inColor, inLight, inPaint, int(inKind.x + 0.5), inKind.y, eye, gl_FragCoord.xy), 1.0);
}
