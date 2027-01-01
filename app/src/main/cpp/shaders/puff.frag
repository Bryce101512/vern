#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "surface.glsl"

layout(location = 0) in vec2 inPlace;
layout(location = 1) flat in vec4 inColor;
layout(location = 2) flat in vec2 inKind;
layout(location = 3) in vec4 inHaze;
layout(location = 0) out vec4 outColor;  // colour already multiplied by density, so light can simply be added

void main() {
    float d = length(inPlace);
    if (d > 1.0) discard;
    if (inKind.x > 0.5) {
        float core = pow(1.0 - d, 1.6);
        outColor = vec4(cameraResponse(inColor.rgb * 6.0) * core * inColor.a * (1.0 - inHaze.a) * (1.0 - frame.mood.y), 0.0);
        return;
    }
    vec2 p = inPlace * 1.7 + inKind.y * 61.0;
    float n = valueNoise(p) * 0.65 + valueNoise(p * 2.7 + 5.0) * 0.35;
    float density = clamp((1.0 - d * d) * (0.35 + 1.15 * n) - 0.10, 0.0, 1.0) * inColor.a;
    vec3 light = mix(vec3(0.42, 0.46, 0.52), vec3(1.55, 1.42, 1.22), clamp(0.5 + 0.35 * inPlace.y + 0.3 * n, 0.0, 1.0));
    vec3 c = cameraResponse(mix(inColor.rgb * light, inHaze.rgb, inHaze.a));
    outColor = vec4(withMood(c, gl_FragCoord.xy) * density, density);
}
