#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "metal.glsl"

// Bodywork that crumples. Otherwise as gear.vert.
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec4 inNormal;      // w: whether the picture is mirrored here
layout(location = 2) in vec4 inTangent;     // w: which picture
layout(location = 3) in vec2 inUv;
// One copy of it (Instance in render/draw_list.h).
layout(location = 4) in vec4 inRow0;
layout(location = 5) in vec4 inRow1;
layout(location = 6) in vec4 inRow2;
layout(location = 7) in vec4 inPaint;       // a: how brightly it shines
layout(location = 8) in vec4 inLight;       // lamp light, sky seen, burnt, whose cage

layout(location = 9) in uvec4 inNode;
layout(location = 10) in vec4 inWeight;

layout(location = 0) out vec3 outWorld;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec4 outTangent;
layout(location = 3) out vec3 outUv;
layout(location = 4) flat out vec3 outLight;
layout(location = 5) flat out vec4 outPaint;
layout(location = 6) out float outStrain;

void main() {
    vec4 p = vec4(bent(inPosition, int(inLight.w * 255.0 + 0.5), inNode, inWeight, outStrain), 1.0);
    outWorld = vec3(dot(inRow0, p), dot(inRow1, p), dot(inRow2, p));
    outNormal = vec3(dot(inRow0.xyz, inNormal.xyz), dot(inRow1.xyz, inNormal.xyz), dot(inRow2.xyz, inNormal.xyz));
    outTangent = vec4(dot(inRow0.xyz, inTangent.xyz), dot(inRow1.xyz, inTangent.xyz), dot(inRow2.xyz, inTangent.xyz), inNormal.w < 0.0 ? -1.0 : 1.0);
    outUv = vec3(inUv * 2.0, floor(inTangent.w * 127.0 + 0.5));
    outLight = inLight.xyz;
    outPaint = inPaint;
    gl_Position = frame.viewProj[gl_ViewIndex] * vec4(outWorld, 1.0);
}
