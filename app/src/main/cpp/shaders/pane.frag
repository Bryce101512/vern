#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "light.glsl"

// A window you look through: what it mirrors, a little dust, and glints of the sun. Inputs as in gear.frag.
layout(location = 0) in vec3 inWorld;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inTangent;
layout(location = 3) in vec3 inUv;
layout(location = 4) flat in vec3 inLight;
layout(location = 5) flat in vec4 inPaint;
layout(location = 6) in float inStrain;

layout(location = 0) out vec4 outColor;  // already multiplied by how solid it is

void main() {
    vec3 toEye = frame.eye[gl_ViewIndex].xyz - inWorld;
    float dist = length(toEye);
    vec3 v = toEye / max(dist, 1e-4), n = normalize(inNormal);
    bool within = dot(n, v) < 0.0;  // seen from the seat
    if (within) n = -n;
    float ndv = max(dot(n, v), 0.02), mirror = 0.04 + 0.96 * pow(1.0 - ndv, 5.0);
    vec3 r = reflect(-v, n), sun = frame.sunAndTime.xyz;
    vec3 c = mirrored(r, 0.03) * mirror * (within ? 0.25 : 0.9 * inLight.y);  // from inside it mirrors the dark cabin
    float solid = clamp(mirror * (within ? 0.3 : 0.9), 0.0, 1.0);
    // Dust and fine scratches light up when the sun is behind them.
    vec3 h = normalize(sun + v);
    float through = pow(max(dot(-v, sun), 0.0), 24.0), glint = pow(max(dot(n, h), 0.0), 900.0) * (within ? 0.0 : 14.0);
    float dust = 0.012 + 0.03 * valueNoise(inUv.xy * 900.0) * valueNoise(inUv.xy * 60.0);
    float lit = through > 0.02 || glint > 0.01 ? sunReaches(inWorld, n) : 0.0;
    c += frame.sunlight.rgb * lit * (through * dust * 2.5 + glint) + softLight(vec3(0.0, 1.0, 0.0)) * dust * 0.25;
    solid = clamp(solid + dust, 0.0, 1.0);
    // The light of smoke and mist is already on what lies behind.
    outColor = vec4(withMood(cameraResponse(c), gl_FragCoord.xy), solid) * clearTo(-v, dist, gl_FragCoord.xy);
}
