#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "smoke_seen.glsl"

layout(set = 0, binding = 5) uniform sampler2D skyPicture;  // the upper half: zenith at the top, horizon at the bottom

layout(location = 0) in vec3 inDirection;
layout(location = 0) out vec4 outColor;

void main() {
    vec3 d = normalize(inDirection);
    vec2 at = vec2(atan(d.x, -d.z) * 0.15915494 + 0.5, acos(clamp(d.y, 0.0, 1.0)) * 0.63661977);
    vec3 c = textureLod(skyPicture, at, 0.0).rgb * frame.sky.x;
    float s = max(dot(d, frame.sunAndTime.xyz), 0.0), night = frame.sunlight.w;
    if (night > 0.01 && d.y > 0.0) {  // stars
        vec3 q = d * 130.0, cell = floor(q);
        float h = hash21(cell.xy + cell.z * 37.0);
        if (h > 0.991) c += vec3(0.55, 0.58, 0.62) * 0.06 * night * smoothstep(0.42, 0.10, length(q - cell - 0.5)) * (0.25 + 110.0 * (h - 0.991)) * smoothstep(0.0, 0.25, d.y);
    }
    c += mix(frame.sunlight.rgb * 14.0, vec3(1.9, 1.95, 1.85), night) * smoothstep(0.99990, 0.99996, s);          // the disc
    c += frame.sunlight.rgb * (0.9 * pow(s, 1800.0) + 0.16 * pow(s, 180.0));
    // The same haze the ground fades into.
    c = mix(c, hazeColor(d), 0.92 * exp(-max(d.y, 0.0) * 14.0) * smoothstep(0.0, 0.6, frame.sky.y * 300.0));
    outColor = vec4(withMood(cameraResponse(seenThrough(c, d, 1e5, gl_FragCoord.xy)), gl_FragCoord.xy), 1.0);
}
