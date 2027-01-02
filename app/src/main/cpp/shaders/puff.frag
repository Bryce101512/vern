#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "light.glsl"

layout(location = 0) in vec2 inPlace;
layout(location = 1) flat in vec4 inColor;
layout(location = 2) flat in vec4 inKind;
layout(location = 3) in vec3 inWorld;
layout(location = 4) flat in vec3 inCenter;
layout(location = 5) flat in vec4 inPlane;
layout(set = 0, binding = 10) uniform sampler wrapped;
layout(set = 0, binding = 21) uniform texture3D lumps;
layout(location = 0) out vec4 outColor;  // colour already multiplied by density, so light can simply be added

// The air, and any large cloud, between it and the eye.
float left(float dist, vec3 way) {
    return exp(-dist * frame.sky.y * exp(-max(inWorld.y, 0.0) * 0.011)) * clearTo(way, dist, gl_FragCoord.xy) * (1.0 - frame.mood.y);
}

void main() {
    vec3 eye = frame.eye[gl_ViewIndex].xyz, way = inWorld - eye;
    float dist = length(way), d = length(inPlace);
    way /= max(dist, 1e-4);
    if (inKind.x > 0.2) {
        if (d > 1.0) discard;
        float shown = inColor.a * (inPlane.w < 0.0 ? 1.0 : clamp((inPlane.w + dot(inPlane.xyz, inWorld - inCenter)) / (inKind.w * 0.55), 0.0, 1.0)) * left(dist, way);
        if (inKind.x < 0.8) {  // burning gas: white hot inside, torn orange edges
            float turn = atan(inPlace.y, inPlace.x), torn = valueNoise(inPlace * 2.6 + inKind.y * 83.0) * 0.6 + valueNoise(inPlace * 7.0 + inKind.y * 37.0) * 0.4;
            float reach = 1.0;
            if (inKind.x > 0.5) {  // tongues of different lengths
                float spikes = pow(0.5 + 0.5 * cos(turn * (3.0 + floor(inKind.y * 2.99)) + inKind.y * 40.0 + 1.3 * valueNoise(vec2(d * 3.0, inKind.y * 53.0))), 9.0);
                reach = 0.24 + 0.76 * spikes * (0.20 + 0.90 * valueNoise(vec2(turn * 1.3 + 9.0, inKind.y * 71.0)));
            }
            float heat = clamp(1.0 - d / reach - 0.85 * torn * smoothstep(0.1, 0.8, d / reach), 0.0, 1.0);
            vec3 fire = mix(vec3(1.0, 0.16, 0.02), vec3(1.0, 0.62, 0.20), smoothstep(0.05, 0.40, heat));
            fire = mix(fire, vec3(1.0, 0.93, 0.74), smoothstep(0.35, 0.75, heat));
            outColor = vec4(cameraResponse(fire * inColor.rgb * smoothstep(0.0, 0.25, heat) * (1.2 + 7.0 * heat)) * shown, 0.0);
            return;
        }
        outColor = vec4(cameraResponse(inColor.rgb * 6.0) * pow(1.0 - d, 1.6) * shown, 0.0);
        return;
    }
    // A ball of smoke. Look through it in four steps, each lit by how much of the ball lies between it and the sun.
    float size = inKind.w, b = dot(inCenter - eye, way), far2 = dot(inCenter - eye, inCenter - eye) - b * b;
    if (far2 >= size * size || inColor.a <= 0.004) discard;
    float half_ = sqrt(size * size - far2), from = max(b - half_, 0.02), dt = (b + half_ - from) * 0.25;
    if (dt <= 0.0) discard;
    float much = -log(1.0 - min(inColor.a, 0.985)) * 1.5 / size, cs = cos(inKind.z), sn = sin(inKind.z);
    vec3 sun = frame.sunAndTime.xyz, light = vec3(0.0), sky = softLight(vec3(0.0, 1.0, 0.0)), under = softLight(vec3(0.0, -1.0, 0.0));
    float clear = 1.0, lit = sunReaches(inCenter, sun), c = dot(way, sun), lobe = mix(0.75 / pow(1.25 - c, 1.5), 1.0, 0.5);
    for (int i = 0; i < 4; ++i) {
        vec3 p = eye + way * (from + (float(i) + 0.5) * dt), q = (p - inCenter) / size;
        float body = max(1.0 - dot(q, q), 0.0);
        vec3 at = vec3(cs * q.x - sn * q.z, q.y, sn * q.x + cs * q.z);
        vec4 n = textureLod(sampler3D(lumps, wrapped), at * 0.42 + vec3(inKind.y * 7.3, inKind.y * 3.1 + frame.sunAndTime.w * 0.02, inKind.y * 5.7), 1.0);
        float here = smoothstep(0.0, 0.55, body - 0.72 * (1.0 - mix(n.r, n.a, 0.4)) * (1.15 - 0.45 * body)) * much;
        if (inPlane.w >= 0.0) here *= clamp((inPlane.w + dot(inPlane.xyz, p - inCenter)) / (size * 0.35), 0.0, 1.0);
        float deep = exp(-much * size * (0.55 - 0.50 * dot(q, sun)) * body), stay = exp(-here * dt);
        vec3 glow = inColor.rgb * (frame.sunlight.rgb * (lit * (deep * lobe * 0.62 + sqrt(deep) * 0.20)) + mix(under * 0.35, sky * 0.80, 0.5 + 0.5 * q.y) + spotlights(p, normalize(eye - p)) * 0.3);
        light += clear * glow * (1.0 - stay);
        clear *= stay;
    }
    float solid = 1.0 - clear;
    if (solid < 0.003) discard;
    vec3 tone = throughAir(light / solid, way, b, inCenter.y), mist, unused;
    float misty = mistTo(eye, way, max(b, 0.05), gl_FragCoord.xy, gl_ViewIndex, mist);
    tone = mix(tone, mist, misty);
    float seen = solid * (1.0 - smokeTo(max(b, 0.05), gl_FragCoord.xy, unused));
    outColor = vec4(withMood(cameraResponse(tone), gl_FragCoord.xy) * seen, seen);
}
