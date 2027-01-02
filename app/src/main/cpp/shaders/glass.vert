#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"

// Things you can see through or that are only light: sights, lenses, windows, laser beams. Inputs as in model.vert.
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec4 inNormal;
layout(location = 2) in vec4 inColor;
layout(location = 3) in vec4 inSurface;
layout(location = 4) in vec4 inRow0;
layout(location = 5) in vec4 inRow1;
layout(location = 6) in vec4 inRow2;
layout(location = 7) in vec4 inPaint;
layout(location = 8) in vec4 inLight;

layout(location = 0) out vec3 outWorld;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec3 outPlace;          // on the model
layout(location = 3) flat out vec3 outX;         // the model's own directions, and where its middle is
layout(location = 4) flat out vec3 outY;
layout(location = 5) flat out vec3 outZ;
layout(location = 6) flat out vec3 outMiddle;
layout(location = 7) flat out vec4 outPaint;
layout(location = 8) flat out vec3 outKind;      // finish, lamp light, sky seen
layout(location = 9) out vec4 outColor;

void main() {
    vec4 p = vec4(inPosition, 1.0);
    outWorld = vec3(dot(inRow0, p), dot(inRow1, p), dot(inRow2, p));
    outX = normalize(vec3(inRow0.x, inRow1.x, inRow2.x));
    outY = normalize(vec3(inRow0.y, inRow1.y, inRow2.y));
    outZ = normalize(vec3(inRow0.z, inRow1.z, inRow2.z));
    outMiddle = vec3(inRow0.w, inRow1.w, inRow2.w);
    outNormal = outX * inNormal.x + outY * inNormal.y + outZ * inNormal.z;
    outPlace = inPosition;
    outPaint = inPaint;
    outKind = vec3(inSurface.y * 255.0, inLight.x, inLight.y);
    outColor = vec4(inColor.rgb * inColor.rgb, inColor.a);
    gl_Position = frame.viewProj[gl_ViewIndex] * vec4(outWorld, 1.0);
}
