#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"

// One letter on a display, a sign or a menu (see render/text.cpp): a small square facing one way.
layout(location = 0) in vec4 inRow0;     // right, up and front as columns, each as long as half the square
layout(location = 1) in vec4 inRow1;
layout(location = 2) in vec4 inRow2;
layout(location = 3) in vec4 inColor;    // a: which letter
layout(location = 4) in vec4 inSurface;  // lamp light, sky seen, material

layout(location = 0) out vec3 outWorld;
layout(location = 1) flat out vec3 outNormal;
layout(location = 2) out vec2 outUv;
layout(location = 3) flat out vec3 outColor;
layout(location = 4) flat out vec2 outLight;
layout(location = 5) flat out int outMaterial;

void main() {
    vec4 p = vec4(float(gl_VertexIndex & 1) * 2.0 - 1.0, float(gl_VertexIndex >> 1) * 2.0 - 1.0, 0.0, 1.0);
    outWorld = vec3(dot(inRow0, p), dot(inRow1, p), dot(inRow2, p));
    outNormal = normalize(vec3(inRow0.z, inRow1.z, inRow2.z));
    int letter = int(inColor.a * 255.0 + 0.5);
    outUv = (vec2(letter & 15, letter >> 4) + vec2(p.x, -p.y) * 0.5 + 0.5) / vec2(16.0, 8.0);
    outColor = inColor.rgb;
    outLight = inSurface.xy;
    outMaterial = int(inSurface.z * 255.0 + 0.5);
    gl_Position = frame.viewProj[gl_ViewIndex] * vec4(outWorld, 1.0);
}
