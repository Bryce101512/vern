#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "light.glsl"
#include "surface.glsl"

layout(location = 0) in vec3 inWorld;
layout(location = 1) flat in vec3 inNormal;
layout(location = 2) in vec2 inUv;
layout(location = 3) flat in vec3 inColor;
layout(location = 4) flat in vec2 inLight;
layout(location = 5) flat in int inMaterial;

layout(set = 0, binding = 18) uniform sampler2DArray font;  // how far each point is from the edge of its letter; 0.5 on it

layout(location = 0) out vec4 outColor;  // already multiplied by how solid it is

void main() {
    float far = texture(font, vec3(inUv, 0.0)).r - 0.5, soft = max(fwidth(far), 1e-4);
    float solid = clamp(far / soft + 0.5, 0.0, 1.0);
    if (solid <= 0.0) discard;
    vec3 toEye = frame.eye[gl_ViewIndex].xyz - inWorld;
    float dist = length(toEye);
    vec3 v = toEye / max(dist, 1e-4), c;
    if (inMaterial == MAT_GLOW) c = inColor * (1.05 / max(frame.horizon.w, 0.05));
    else c = shade(Look(inColor, 0.6, 0.0, inLight.y, 0.0, inLight.x * fromAbove(inNormal), 1.0), inWorld, inNormal, inNormal, v);
    outColor = vec4(finished(c, inWorld, v, dist, gl_FragCoord.xy), 1.0) * solid;
}
