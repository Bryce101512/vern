#version 450
layout(location = 0) in vec3 inUv;
layout(set = 0, binding = 10) uniform sampler wrapped;
layout(set = 0, binding = 14) uniform texture2DArray propColor;
void main() { if (texture(sampler2DArray(propColor, wrapped), inUv).a < 0.5) discard; }
