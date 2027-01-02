#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"

// The soldier: a picture-covered model that follows bones (PersonVertex in render/gear.h). Otherwise as gear.vert.
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec4 inNormal;      // w: whether the picture is mirrored here
layout(location = 2) in vec4 inTangent;     // w: which picture
layout(location = 3) in vec2 inUv;
// One copy of it (Instance in render/draw_list.h).
layout(location = 4) in vec4 inRow0;
layout(location = 5) in vec4 inRow1;
layout(location = 6) in vec4 inRow2;
layout(location = 7) in vec4 inPaint;       // a: the side he is on
layout(location = 8) in vec4 inLight;       // lamp light, sky seen, burnt, whose bones

layout(location = 9) in uvec4 inBone;
layout(location = 10) in vec4 inWeight;

const int BONES = 49;  // kBones in render/person_rig.h
layout(std140, set = 0, binding = 1) uniform Bones { vec4 rows[2352]; } bones;  // three for each bone

layout(location = 0) out vec3 outWorld;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec4 outTangent;
layout(location = 3) out vec3 outUv;
layout(location = 4) flat out vec3 outLight;
layout(location = 5) flat out vec4 outPaint;
layout(location = 6) out float outStrain;

void main() {
    int first = int(inLight.w * 255.0 + 0.5) * BONES * 3;
    vec4 r0 = vec4(0.0), r1 = vec4(0.0), r2 = vec4(0.0);
    for (int i = 0; i < 4; ++i) {
        int at = first + int(inBone[i]) * 3;
        r0 += bones.rows[at] * inWeight[i];
        r1 += bones.rows[at + 1] * inWeight[i];
        r2 += bones.rows[at + 2] * inWeight[i];
    }
    vec4 p = vec4(inPosition, 1.0);
    outWorld = vec3(dot(r0, p), dot(r1, p), dot(r2, p));
    outNormal = vec3(dot(r0.xyz, inNormal.xyz), dot(r1.xyz, inNormal.xyz), dot(r2.xyz, inNormal.xyz));
    outTangent = vec4(dot(r0.xyz, inTangent.xyz), dot(r1.xyz, inTangent.xyz), dot(r2.xyz, inTangent.xyz), inNormal.w < 0.0 ? -1.0 : 1.0);
    outUv = vec3(inUv * 2.0, floor(inTangent.w * 127.0 + 0.5) + floor(inPaint.a * 255.0 + 0.5));
    outLight = inLight.xyz;
    outPaint = inPaint;
    outStrain = 0.0;
    gl_Position = frame.viewProj[gl_ViewIndex] * vec4(outWorld, 1.0);
}
