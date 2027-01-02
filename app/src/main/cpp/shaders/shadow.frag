#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "smoke_seen.glsl"

layout(location = 0) in vec3 inPlace;
layout(location = 1) in vec3 inWorld;
layout(location = 0) out vec4 outColor;

void main() {
    vec3 way = inWorld - frame.eye[gl_ViewIndex].xyz;
    vec2 q = inPlace.xy * inPlace.xy;
    float d = inPlace.z > 0.0 ? clamp(1.0 - length(inPlace.xy), 0.0, 1.0) : clamp((1.0 - sqrt(length(q))) * 2.6, 0.0, 1.0), dist = length(way);
    outColor = vec4(0.0, 0.0, 0.0, abs(inPlace.z) * d * d * (3.0 - 2.0 * d) * exp(-dist * frame.sky.y) * clearTo(way / max(dist, 1e-4), dist, gl_FragCoord.xy));
}
