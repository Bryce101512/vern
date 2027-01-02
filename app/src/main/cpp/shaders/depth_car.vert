#version 450
#extension GL_GOOGLE_include_directive : require
#include "metal.glsl"

// Crumpled bodywork, seen from the sun.
layout(push_constant) uniform Sun { mat4 view; } sun;
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec4 inRow0;
layout(location = 2) in vec4 inRow1;
layout(location = 3) in vec4 inRow2;
layout(location = 4) in vec4 inLight;
layout(location = 5) in uvec4 inNode;
layout(location = 6) in vec4 inWeight;

void main() {
    float strain;
    vec4 p = vec4(bent(inPosition, int(inLight.w * 255.0 + 0.5), inNode, inWeight, strain), 1.0);
    gl_Position = sun.view * vec4(dot(inRow0, p), dot(inRow1, p), dot(inRow2, p), 1.0);
}
