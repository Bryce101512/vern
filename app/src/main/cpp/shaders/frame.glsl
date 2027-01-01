// Per-frame data. Mirrors FrameUniforms in render/renderer.cpp.
layout(std140, set = 0, binding = 0) uniform Frame {
    mat4 viewProj[2];   // one per eye
    mat4 skyRay[2];
    vec4 eye[2];
    vec4 sunAndTime;    // xyz = direction toward the sun, w = seconds
} frame;
