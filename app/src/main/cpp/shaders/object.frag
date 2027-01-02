#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "light.glsl"
#include "surface.glsl"

layout(location = 0) in vec3 inWorld;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inColor;
layout(location = 3) in vec2 inLight;
layout(location = 4) flat in int inMaterial;
layout(location = 5) in vec3 inPattern;
layout(location = 6) in vec3 inOwn;

layout(location = 0) out vec4 outColor;

void main() {
    vec3 toEye = frame.eye[gl_ViewIndex].xyz - inWorld;
    float dist = length(toEye);
    vec3 v = toEye / max(dist, 1e-4), n = normalize(gl_FrontFacing ? inNormal : -inNormal), a = abs(inOwn);
    vec2 q = a.y > max(a.x, a.z) ? inPattern.xz : (a.x > a.z ? inPattern.zy : inPattern.xy);
    vec4 metal = texture(surfaceColor, vec3(q * 0.71, 17.0));  // scratched paint
    float stain = texture(surfaceColor, vec3(q * 0.45, SKIN_GRIME)).r;
    if (inMaterial == MAT_GLOW || inMaterial == MAT_EMISSIVE) {
        vec3 c = inColor.rgb * (inMaterial == MAT_GLOW ? 1.7 : 0.25 + 6.0 * smoothstep(0.55, 0.60, fract(frame.sunAndTime.w * 0.5)));
        outColor = vec4(finished(c * 0.62 / max(frame.horizon.w, 0.05), inWorld, v, dist, gl_FragCoord.xy), 1.0);
        return;
    }
    Look s = Look(inColor.rgb * (0.80 + 0.40 * stain), 0.62, 0.0, inLight.y, 0.0, inLight.x * fromAbove(n), 1.0);
    if (inMaterial == MAT_METAL) {
        s.albedo *= 0.35 + metal.r * 1.5;
        s.rough = clamp(metal.a * 0.85, 0.16, 0.9);
        s.metal = 0.25;
    }
    s.albedo = mix(s.albedo, vec3(0.20, 0.19, 0.18), inColor.a * 0.8);  // paint rubbed down to bare metal
    s.metal = mix(s.metal, 0.7, inColor.a);
    s.rough = mix(s.rough, 0.42, inColor.a);
    outColor = vec4(finished(shade(s, inWorld, n, n, v), inWorld, v, dist, gl_FragCoord.xy), 1.0);
}
