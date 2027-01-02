#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "light.glsl"

layout(constant_id = 0) const int KIND = 0;  // see gear.vert
layout(location = 0) in vec3 inWorld;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inTangent;
layout(location = 3) in vec3 inUv;
layout(location = 4) flat in vec3 inLight;
layout(location = 5) flat in vec4 inPaint;  // a: how brightly a car's lamps shine
layout(location = 6) in float inStrain;      // how crumpled the metal is

layout(set = 0, binding = 10) uniform sampler wrapped;
layout(set = 0, binding = 11) uniform texture2DArray fineColor;   // a = 1, less where it glows; on cars how much paint there is
layout(set = 0, binding = 12) uniform texture2DArray fineNormal;
layout(set = 0, binding = 13) uniform texture2DArray fineMask;    // crevices, roughness, metal
layout(set = 0, binding = 14) uniform texture2DArray propColor;   // leaves: a = where there is any
layout(set = 0, binding = 15) uniform texture2DArray propNormal;
layout(set = 0, binding = 16) uniform texture2DArray propMask;

layout(location = 0) out vec4 outColor;

void main() {
    const bool FINE = KIND == 0 || KIND == 3, CAR = KIND >= 3;
    vec4 tone = FINE ? texture(sampler2DArray(fineColor, wrapped), inUv) : texture(sampler2DArray(propColor, wrapped), inUv);
    float solid = 1.0;
    if (KIND == 2) {  // the edge of a leaf covers part of a pixel
        solid = clamp((tone.a - 0.5) / max(fwidth(tone.a), 0.05) + 0.5, 0.0, 1.0);
        if (solid < 0.02) discard;
        tone.a = 1.0;
    }
    vec3 slope = unpackNormal(FINE ? texture(sampler2DArray(fineNormal, wrapped), inUv) : texture(sampler2DArray(propNormal, wrapped), inUv));
    vec3 mask = (FINE ? texture(sampler2DArray(fineMask, wrapped), inUv) : texture(sampler2DArray(propMask, wrapped), inUv)).rgb;
    vec3 n = normalize(inNormal), t = normalize(inTangent.xyz - n * dot(n, inTangent.xyz)), b = cross(n, t) * inTangent.w;
    if (KIND == 2 && !gl_FrontFacing) { n = -n; t = -t; }
    vec3 bump = normalize(t * slope.x + b * slope.y + n * slope.z);

    vec3 toEye = frame.eye[gl_ViewIndex].xyz - inWorld;
    float dist = length(toEye);
    vec3 v = toEye / max(dist, 1e-4), albedo = CAR ? tone.rgb + inPaint.rgb * tone.a : tone.rgb * inPaint.rgb;  // a: how much of the car's paint shows here
    float rough = mask.g, metal = mask.b;
    if (CAR && inStrain > 0.01) {  // folded metal has flat faces, and the paint comes off where it folds
        vec3 facet = normalize(cross(dFdx(inWorld), dFdy(inWorld)));
        facet = dot(facet, v) < 0.0 ? -facet : facet;
        float fold = smoothstep(0.02, 0.45, inStrain), chip = smoothstep(0.45, 0.95, inStrain + 0.5 * valueNoise(inUv.xy * 260.0) - 0.25);
        n = normalize(mix(n, facet, 0.75 * fold));
        bump = normalize(mix(bump, facet, 0.75 * fold));
        albedo = mix(albedo, vec3(0.30, 0.29, 0.28), chip * 0.7 * tone.a);
        rough = mix(rough, 0.45, 0.6 * fold);
        metal = mix(metal, 0.8, chip * 0.7 * tone.a);
    }
    if (inLight.z > 0.0) {  // burnt
        albedo = mix(albedo, vec3(0.022, 0.018, 0.016), inLight.z * 0.9);
        rough = mix(rough, 0.95, inLight.z);
        metal *= 1.0 - inLight.z;
    }
    Look s = Look(albedo, rough, metal, inLight.y * mask.r, 0.0, inLight.x * mask.r * fromAbove(bump), KIND == 2 ? 0.5 : 1.0);
    vec3 color = shade(s, inWorld, bump, n, v);
    if (KIND == 2) {  // sunlight coming through a leaf from behind
        float behind = max(-dot(bump, frame.sunAndTime.xyz), 0.0);
        if (behind > 0.0) color += albedo * vec3(1.15, 1.30, 0.55) * frame.sunlight.rgb * (behind * 0.55 * sunReaches(inWorld, -n));
    }
    color += tone.rgb * ((CAR ? inPaint.a * 6.0 : 1.0 - tone.a) * 1.05 / max(frame.horizon.w, 0.05));
    outColor = vec4(finished(color, inWorld, v, dist, gl_FragCoord.xy), solid);
}
