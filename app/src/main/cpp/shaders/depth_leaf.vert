#version 450
// Leaves, seen from the sun.
layout(push_constant) uniform Sun { mat4 view; } sun;
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec4 inRow0;
layout(location = 2) in vec4 inRow1;
layout(location = 3) in vec4 inRow2;
layout(location = 4) in vec4 inTangent;
layout(location = 5) in vec2 inUv;
layout(location = 0) out vec3 outUv;
void main() {
    vec4 p = vec4(inPosition, 1.0);
    outUv = vec3(inUv * 2.0, floor(inTangent.w * 127.0 + 0.5));
    gl_Position = sun.view * vec4(dot(inRow0, p), dot(inRow1, p), dot(inRow2, p), 1.0);
}
