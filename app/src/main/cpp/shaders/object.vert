#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"

// Shape, filling the cube from -1 to 1.
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec4 inNormal;
// One copy of it (Instance in render/draw_list.h).
layout(location = 2) in vec4 inRow0;
layout(location = 3) in vec4 inRow1;
layout(location = 4) in vec4 inRow2;
layout(location = 5) in vec4 inColor;
layout(location = 6) in vec4 inSurface;

layout(location = 0) out vec3 outWorld;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec3 outColor;
layout(location = 3) out vec2 outLight;
layout(location = 4) flat out int outMaterial;
layout(location = 5) out vec3 outPattern;

void main() {
    float taper = inSurface.w;
    float along = inPosition.y * 0.5 + 0.5;
    vec3 p = inPosition;
    p.xz *= mix(1.0, taper, along);
    vec3 world = vec3(dot(inRow0.xyz, p) + inRow0.w, dot(inRow1.xyz, p) + inRow1.w, dot(inRow2.xyz, p) + inRow2.w);

    // Normals need the inverse stretch of each axis.
    vec3 x = vec3(inRow0.x, inRow1.x, inRow2.x);
    vec3 y = vec3(inRow0.y, inRow1.y, inRow2.y);
    vec3 z = vec3(inRow0.z, inRow1.z, inRow2.z);
    vec3 size2 = max(vec3(dot(x, x), dot(y, y), dot(z, z)), vec3(1e-10));
    vec3 n = inNormal.xyz;
    outNormal = normalize(x * (n.x / size2.x) + y * (n.y / size2.y) + z * (n.z / size2.z));

    outWorld = world;
    outPattern = p * sqrt(size2);
    outColor = mix(inColor.rgb, vec3(0.16, 0.15, 0.145), max(inNormal.w, 0.0) * 0.8);  // paint rubbed down to bare metal
    outLight = inSurface.xy;
    outMaterial = int(inSurface.z * 255.0 + 0.5);
    gl_Position = frame.viewProj[gl_ViewIndex] * vec4(world, 1.0);
}
