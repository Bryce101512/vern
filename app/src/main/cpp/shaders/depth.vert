#version 450
// The map, seen from the sun: only how far away it is.
layout(push_constant) uniform Sun { mat4 view; } sun;
layout(location = 0) in vec3 inPosition;
void main() { gl_Position = sun.view * vec4(inPosition, 1.0); }
