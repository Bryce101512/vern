#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"

layout(location = 0) in vec2 inPlace;
layout(location = 1) flat in vec4 inColor;
layout(location = 2) flat in vec2 inKind;
layout(location = 3) in vec4 inHaze;
layout(location = 4) in float inClear;
layout(location = 0) out vec4 outColor;  // colour already multiplied by density, so light can simply be added

void main() {
    float d = length(inPlace);
    if (d > 1.0) discard;
    float shown = inColor.a * clamp(inClear, 0.0, 1.0);
    if (inKind.x > 0.2 && inKind.x < 0.8) {  // burning gas: white hot inside, torn orange edges
        float turn = atan(inPlace.y, inPlace.x), torn = valueNoise(inPlace * 2.6 + inKind.y * 83.0) * 0.6 + valueNoise(inPlace * 7.0 + inKind.y * 37.0) * 0.4;
        float reach = 1.0;
        if (inKind.x > 0.5) {  // tongues of different lengths
            float spikes = pow(0.5 + 0.5 * cos(turn * (4.0 + floor(inKind.y * 2.99)) + inKind.y * 40.0), 3.0);
            reach = 0.22 + 0.78 * spikes * (0.25 + 0.85 * valueNoise(vec2(turn * 1.3 + 9.0, inKind.y * 71.0)));
        }
        float heat = clamp(1.0 - d / reach - 0.85 * torn * smoothstep(0.1, 0.8, d / reach), 0.0, 1.0);
        vec3 fire = mix(vec3(1.0, 0.16, 0.02), vec3(1.0, 0.62, 0.20), smoothstep(0.05, 0.40, heat));
        fire = mix(fire, vec3(1.0, 0.93, 0.74), smoothstep(0.35, 0.75, heat));
        float bright = smoothstep(0.0, 0.25, heat) * (1.2 + 7.0 * heat);
        outColor = vec4(cameraResponse(fire * inColor.rgb * bright) * shown * (1.0 - inHaze.a) * (1.0 - frame.mood.y), 0.0);
        return;
    }
    if (inKind.x > 0.5) {
        float core = pow(1.0 - d, 1.6);
        outColor = vec4(cameraResponse(inColor.rgb * 6.0) * core * shown * (1.0 - inHaze.a) * (1.0 - frame.mood.y), 0.0);
        return;
    }
    vec2 p = inPlace * 1.7 + inKind.y * 61.0;
    float n = valueNoise(p) * 0.65 + valueNoise(p * 2.7 + 5.0) * 0.35;
    float density = clamp((1.0 - d * d) * (0.35 + 1.15 * n) - 0.10, 0.0, 1.0) * shown;
    vec3 soft = frame.soft[0].rgb + frame.soft[1].rgb * 0.5;
    vec3 light = mix(soft * 0.75, soft + frame.sunlight.rgb * 0.42, clamp(0.5 + 0.35 * inPlace.y + 0.3 * n, 0.0, 1.0)) + 0.01;
    vec3 c = cameraResponse(mix(inColor.rgb * light, inHaze.rgb, inHaze.a));
    outColor = vec4(withMood(c, gl_FragCoord.xy) * density, density);
}
