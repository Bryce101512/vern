#version 450

layout(location = 0) in vec3 inPlace;
layout(location = 0) out vec4 outColor;

void main() {
    float d = clamp(1.0 - length(inPlace.xy), 0.0, 1.0);
    outColor = vec4(0.0, 0.0, 0.0, inPlace.z * d * d * (3.0 - 2.0 * d));
}
