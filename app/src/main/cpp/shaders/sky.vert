#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"

layout(location = 0) out vec3 outDirection;

void main() {
    // One triangle that covers the screen, placed at depth 0 (infinitely far).
    vec2 p = vec2(gl_VertexIndex == 1 ? 3.0 : -1.0, gl_VertexIndex == 2 ? 3.0 : -1.0);
    outDirection = (frame.skyRay[gl_ViewIndex] * vec4(p, 1.0, 0.0)).xyz;
    gl_Position = vec4(p, 0.0, 1.0);
}
