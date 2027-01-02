#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "light.glsl"
#include "surface.glsl"

layout(location = 0) in vec3 inWorld;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inAcross;
layout(location = 3) in vec3 inTint;
layout(location = 4) in vec4 inLight;
layout(location = 5) in vec2 inPlace;
layout(location = 6) flat in ivec2 inKind;

layout(location = 0) out vec4 outColor;

void main() {
    vec3 toEye = frame.eye[gl_ViewIndex].xyz - inWorld;
    float dist = length(toEye);
    vec3 v = toEye / max(dist, 1e-4), n = normalize(inNormal), across = normalize(inAcross), up = cross(n, across);
    int material = inKind.x;

    // Pictures are read before anything branches, so that their blurring with distance works.
    vec4 skin = texture(surfaceColor, vec3(inPlace, float(inKind.y)));
    vec4 bumps = texture(surfaceNormal, vec3(inPlace, float(inKind.y)));
    bool level = abs(n.y) > 0.6;
    vec2 wide = level ? inWorld.xz * 0.083 : vec2(dot(inWorld, across) * 0.16, inWorld.y * 0.055);
    float stain = texture(surfaceColor, vec3(wide, level ? SKIN_GRIME : SKIN_STREAKS)).r;

    if (material == MAT_LAMP || material == MAT_GLOW || material == MAT_EMISSIVE) {
        vec3 c = inTint * 0.5;
        if (material == MAT_LAMP) c = mix(c * 0.25 * softLight(vec3(0.0, 1.0, 0.0)), kLampColor * 4.0, frame.sky.z);
        else if (material == MAT_GLOW) c *= 2.2;
        else c *= 0.25 + 6.0 * smoothstep(0.55, 0.60, fract(frame.sunAndTime.w * 0.5));
        outColor = vec4(finished(c / max(frame.horizon.w, 0.05), inWorld, v, dist, gl_FragCoord.xy), 1.0);
        return;
    }
    float time = frame.sunAndTime.w, px = clamp(dist * 0.0011, 0.002, 0.5);  // about one pixel, in metres

    if (material == MAT_WATER) {  // slow current, small ripples that fade out with distance
        float fade = 1.0 - smoothstep(20.0, 160.0, dist);
        vec2 q = inWorld.xz * 0.9 + vec2(time * 0.45, 0.0);
        float e = 0.12;
        float h0 = valueNoise(q) + 0.5 * valueNoise(q * 2.7 - time * 0.3);
        float hx = valueNoise(q + vec2(e, 0.0)) + 0.5 * valueNoise((q + vec2(e, 0.0)) * 2.7 - time * 0.3);
        float hz = valueNoise(q + vec2(0.0, e)) + 0.5 * valueNoise((q + vec2(0.0, e)) * 2.7 - time * 0.3);
        vec3 wn = normalize(vec3((h0 - hx) * 0.40 * fade, 1.0, (h0 - hz) * 0.40 * fade));
        Look w = Look(inTint * 0.5, 0.08, 0.0, 1.0, inLight.y, 0.0, 1.0);
        outColor = vec4(finished(shade(w, inWorld, wn, vec3(0.0, 1.0, 0.0), v), inWorld, v, dist, gl_FragCoord.xy), 1.0);
        return;
    }

    vec3 slope = unpackNormal(bumps);
    vec3 b = normalize(across * slope.x + up * slope.y + n * slope.z);
    Look s = Look(skin.rgb * inTint, skin.a, 0.0, inLight.x, inLight.y, inLight.z, 1.0);

    if (material == MAT_WINDOW) {  // one pane; its place within the bay is in inPlace
        vec2 bay = inPlace, id = floor(vec2(dot(inWorld, across) + 400.0, inWorld.y) / vec2(2.8, 3.2)) + floor(n.xz * 7.0 + 0.5);
        vec3 d = vec3(dot(-v, across), -v.y, dot(v, n));
        float glowing;
        vec3 inside = roomBehind(bay, d, id, glowing);
        float cloth = hash21(id * 2.1 + 5.5);
        float side = abs(bay.x - 1.4);
        float curtain = cloth > 0.55 ? step(mix(0.72, 0.25, fract(cloth * 7.0)), side) : 0.0;  // drawn part of the way
        if (cloth > 0.86) curtain = max(curtain, step(1.0 + 1.5 * fract(cloth * 13.0), bay.y));  // or a blind, let down
        if (curtain > 0.0) inside = mix(vec3(0.42, 0.39, 0.33), vec3(0.20, 0.24, 0.30), step(0.5, fract(cloth * 31.0))) * (0.75 + 0.25 * sin(bay.x * 55.0)) * (softLight(n) * 0.35 + kRoomColor * glowing * 0.5);
        float dirt = 0.008 + 0.016 * stain * stain;
        // Office towers have coated glass: it mirrors more, and what is behind it looks darker and bluer.
        float coat = clamp(1.0 - inTint.r, 0.0, 1.0);
        // Glass is never quite flat.
        vec3 wavy = normalize(n + across * (valueNoise(inWorld.xz * 1.3 + inWorld.y) - 0.5) * 0.008 + up * (valueNoise(inWorld.zy * 1.1 + 7.0) - 0.5) * 0.008);
        vec3 f0 = mix(vec3(0.045), inTint * 0.42, coat);
        Look g = Look(mix(vec3(0.30, 0.28, 0.25) * dirt, inTint * 0.42, step(0.02, coat)), 0.05, step(0.02, coat), inLight.x, inLight.y, 0.0, 1.0);
        vec3 c = shade(g, inWorld, wavy, n, v);
        vec3 share = mirrorShare(f0, 0.05, max(dot(n, v), 0.02));
        outColor = vec4(finished(c + inside * inTint * (1.0 - share) * (1.0 - dirt * 3.0), inWorld, v, dist, gl_FragCoord.xy), 1.0);
        return;
    }

    vec3 more = vec3(0.0);
    if (material == MAT_ROAD || material == MAT_PAINT) {
        float worn = texture(surfaceColor, vec3(inWorld.zx * 0.21 + 0.3, SKIN_GRIME)).r;
        s.albedo *= 0.85 + 0.28 * stain;
        if (material == MAT_PAINT) {
            float grain = dot(skin.rgb, vec3(0.333)) * 9.0;
            s.albedo = mix(s.albedo, inTint * 0.5 * (0.75 + 0.35 * stain), smoothstep(0.20, 0.55, 1.25 - worn - 0.35 * grain));
        } else {
            // Water left in the low places, with damp ground round it.
            float low = texture(surfaceColor, vec3(inWorld.xz * 0.019 + 0.15, SKIN_GRIME), 5.0).r * 0.72 + texture(surfaceColor, vec3(inWorld.zx * 0.083 + 0.4, SKIN_GRIME), 4.0).r * 0.28 + (skin.g - 0.105) * 0.10;
            float damp = smoothstep(0.425, 0.345, low), pool = smoothstep(0.352, 0.338, low);
            s.albedo *= (1.0 - 0.34 * damp) * (1.0 - 0.30 * pool);
            s.rough = mix(mix(s.rough, s.rough * 0.62, damp), 0.06, pool);
            b = normalize(mix(b, n, pool * 0.97));
        }
    } else if (material == MAT_GROUND) {
        float broad = texture(surfaceColor, vec3(inWorld.xz * 0.011 + 0.4, SKIN_GRIME)).r;
        s.albedo *= 0.70 + 0.60 * stain;
        s.albedo = mix(s.albedo, s.albedo * vec3(1.25, 1.10, 0.90), smoothstep(0.40, 0.80, broad));
    } else if (material == MAT_INSIDE) {
        s.albedo *= 0.88 + 0.20 * stain;
    } else if (material == MAT_PLAIN || material == MAT_FACADE || material == MAT_METAL) {
        s.albedo *= level ? 0.90 + 0.18 * stain : 0.92 + 0.13 * stain;
        if (!level) s.albedo *= 0.88 + 0.12 * smoothstep(0.0, 0.8, inWorld.y + stain * 0.4);  // splashed from the street
        if (material == MAT_METAL) { s.metal = 0.55; s.rough *= 0.85; }
    }
    if (material == MAT_FACADE && !level) {
        // 3.2 m storeys and 2.8 m bays, with the windows that world/buildings.cpp builds for real close by:
        // 0 one upright window, 1 a wide one, 2 glass from side to side.
        int code = int(inLight.w * 255.0 + 0.5), style = code >> 6;
        vec2 bay = vec2(2.8, 3.2), grid = vec2(dot(inWorld, across), inWorld.y) - vec2(float(code & 63) / 64.0 * bay.x, 0.0), id = floor(grid / bay), p = grid - id * bay;
        vec4 edge = style == 0 ? vec4(0.70, 2.10, 1.00, 2.50) : style == 1 ? vec4(0.28, 2.52, 0.70, 2.62) : vec4(0.03, 2.77, 0.45, 3.05);
        float thick = style == 2 ? 0.02 : 0.055;
        float frame_ = softBand(p.x, edge.x, edge.y, px) * softBand(p.y, edge.z, edge.w, px);
        float glass = softBand(p.x, edge.x + thick, edge.y - thick, px) * softBand(p.y, edge.z + thick, edge.w - thick, px);
        glass *= 1.0 - softBand(p.x, 1.37, 1.43, px) * (1.0 - smoothstep(0.03, 0.10, px));
        vec3 wall = s.albedo;
        float r = hash21(id + floor(n.xz * 3.0) * 17.0), home = hash21(id * 1.7 + floor(n.xz * 3.0) * 5.0 + 3.1);
        if (style == 2) {
            s.albedo = mix(wall, mix(wall, vec3(0.45, 0.46, 0.47), 0.35), frame_);
            s.albedo = mix(s.albedo, inTint * 1.15 * (0.92 + 0.16 * r), glass);
            s.metal = mix(s.metal, 1.0, glass);
        } else {
            float sill = softBand(p.x, edge.x - 0.10, edge.y + 0.10, px) * softBand(p.y, edge.z - 0.10, edge.z, px);
            s.albedo = mix(s.albedo, vec3(0.32, 0.31, 0.29), sill * (style == 0 ? 1.0 : 0.4));
            s.albedo = mix(s.albedo, style == 0 ? vec3(0.38, 0.37, 0.35) : vec3(0.06), frame_);
            s.open *= 1.0 - 0.45 * frame_ * softBand(p.y, edge.w - 0.22, edge.w + 0.10, px);  // shade under the lintel
            s.albedo = mix(s.albedo, r > 0.80 ? vec3(0.16, 0.15, 0.13) : vec3(0.014, 0.015, 0.017), glass);
        }
        s.rough = mix(s.rough, 0.05, glass);
        b = normalize(mix(b, n, glass));
        if (style == 2) {  // offices: on some floors people still work, on most only a few lamps are left on
            float busy = hash21(vec2(id.y * 3.1, floor(grid.x / 60.0) + floor(n.x * 3.0 + n.z * 7.0) * 11.0));
            float ceiling = 0.45 + 0.55 * smoothstep(1.6, 2.9, p.y);
            if (home > 1.0 - 0.75 * busy * busy * busy - 0.02) more = mix(vec3(0.95, 0.90, 0.78), vec3(0.80, 0.88, 1.0), step(0.6, busy)) * (0.10 + 0.16 * fract(home * 37.0)) * ceiling * glass * frame.sky.z;
        } else if (home > 0.80) {
            more = mix(vec3(1.0, 0.70, 0.38), vec3(0.75, 0.80, 0.95), step(0.96, home)) * (0.22 + 0.4 * fract(home * 37.0)) * glass * frame.sky.z;
        }
    }
    outColor = vec4(finished(shade(s, inWorld, b, n, v) + more, inWorld, v, dist, gl_FragCoord.xy), 1.0);
}
