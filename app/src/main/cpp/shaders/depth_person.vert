#version 450
// People, seen from the sun.
layout(push_constant) uniform Sun { mat4 view; } sun;
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec4 inLight;
layout(location = 2) in uvec4 inBone;
layout(location = 3) in vec4 inWeight;
const int BONES = 49;  // kBones in render/person_rig.h
layout(std140, set = 0, binding = 1) uniform Bones { vec4 rows[2352]; } bones;
void main() {
    int first = int(inLight.w * 255.0 + 0.5) * BONES * 3;
    vec4 r0 = vec4(0.0), r1 = vec4(0.0), r2 = vec4(0.0);
    for (int i = 0; i < 4; ++i) {
        int at = first + int(inBone[i]) * 3;
        r0 += bones.rows[at] * inWeight[i];
        r1 += bones.rows[at + 1] * inWeight[i];
        r2 += bones.rows[at + 2] * inWeight[i];
    }
    vec4 p = vec4(inPosition, 1.0);
    gl_Position = sun.view * vec4(dot(r0, p), dot(r1, p), dot(r2, p), 1.0);
}
