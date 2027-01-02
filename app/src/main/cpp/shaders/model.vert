#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"

// A detailed model (ModelVertex in render/models.h).
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec4 inNormal;      // w: how worn the paint is here
layout(location = 2) in vec4 inColor;       // a: how much of it the paint decides
layout(location = 3) in vec4 inSurface;     // occlusion, finish, lamp light, free
// One copy of it (Instance in render/draw_list.h).
layout(location = 4) in vec4 inRow0;
layout(location = 5) in vec4 inRow1;
layout(location = 6) in vec4 inRow2;
layout(location = 7) in vec4 inPaint;       // a: camouflage
layout(location = 8) in vec4 inLight;       // lamp light, sky seen, burnt, free

layout(location = 0) out vec3 outWorld;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec4 outColor;
layout(location = 3) out vec3 outPattern;
layout(location = 4) out vec4 outLight;     // street lamps, sky, light inside, wear
layout(location = 5) flat out vec4 outPaint;
layout(location = 6) flat out vec2 outKind; // finish, burnt
layout(location = 7) out vec3 outOwn;       // the normal, in the model's own directions

void main() {
    vec4 p = vec4(inPosition, 1.0);
    outWorld = vec3(dot(inRow0, p), dot(inRow1, p), dot(inRow2, p));
    outNormal = vec3(dot(inRow0.xyz, inNormal.xyz), dot(inRow1.xyz, inNormal.xyz), dot(inRow2.xyz, inNormal.xyz));
    outColor = vec4(inColor.rgb * inColor.rgb, inColor.a);  // stored as square roots, for finer dark tones
    outPattern = inPosition;
    outOwn = inNormal.xyz;
    outLight = vec4(inLight.x, inLight.y * inSurface.x, inSurface.z, max(inNormal.w, 0.0));
    outPaint = inPaint;
    outKind = vec2(inSurface.y * 255.0, inLight.z);
    gl_Position = frame.viewProj[gl_ViewIndex] * vec4(outWorld, 1.0);
}
