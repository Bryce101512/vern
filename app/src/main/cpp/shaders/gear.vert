#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"

// A model covered with pictures (GearVertex in render/gear.h).
layout(constant_id = 0) const int KIND = 0;  // 0 the fine pictures, 1 those for props, 2 leaves, 3 and 4 cars with either picture
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec4 inNormal;      // w: whether the picture is mirrored here
layout(location = 2) in vec4 inTangent;     // w: which picture
layout(location = 3) in vec2 inUv;
// One copy of it (Instance in render/draw_list.h).
layout(location = 4) in vec4 inRow0;
layout(location = 5) in vec4 inRow1;
layout(location = 6) in vec4 inRow2;
layout(location = 7) in vec4 inPaint;
layout(location = 8) in vec4 inLight;       // lamp light, sky seen, burnt, light from street lamps when they are up

layout(location = 0) out vec3 outWorld;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec4 outTangent;
layout(location = 3) out vec3 outUv;
layout(location = 4) flat out vec3 outLight;
layout(location = 5) flat out vec4 outPaint;
layout(location = 6) out float outStrain;

void main() {
    vec4 p = vec4(inPosition, 1.0);
    outWorld = vec3(dot(inRow0, p), dot(inRow1, p), dot(inRow2, p));
    if (KIND == 2) {  // leaves and twigs move in the wind, more the further out they are
        float t = frame.sunAndTime.w, reach = 0.012 * min(length(inPosition.xz) + inPosition.y * 0.25, 5.0);
        vec2 gust = vec2(sin(t * 1.1 + outWorld.x * 0.35), sin(t * 0.8 + outWorld.z * 0.31)) + 0.45 * vec2(sin(t * 3.7 + outWorld.z * 2.3 + inPosition.y * 3.0), sin(t * 4.3 + outWorld.x * 2.7));
        outWorld += vec3(gust.x + 0.6, 0.35 * sin(t * 2.9 + outWorld.x * 1.9 + outWorld.z), gust.y + 0.3) * reach;
    }
    outNormal = vec3(dot(inRow0.xyz, inNormal.xyz), dot(inRow1.xyz, inNormal.xyz), dot(inRow2.xyz, inNormal.xyz));
    outTangent = vec4(dot(inRow0.xyz, inTangent.xyz), dot(inRow1.xyz, inTangent.xyz), dot(inRow2.xyz, inTangent.xyz), inNormal.w < 0.0 ? -1.0 : 1.0);
    outUv = vec3(inUv * 2.0, floor(inTangent.w * 127.0 + 0.5));
    outLight = vec3(inLight.x + inLight.w * frame.sky.z, inLight.yz);
    outPaint = inPaint;
    outStrain = 0.0;
    gl_Position = frame.viewProj[gl_ViewIndex] * vec4(outWorld, 1.0);
}
