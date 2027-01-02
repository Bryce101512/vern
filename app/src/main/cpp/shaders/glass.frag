#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "light.glsl"

layout(location = 0) in vec3 inWorld;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inPlace;
layout(location = 3) flat in vec3 inX;
layout(location = 4) flat in vec3 inY;
layout(location = 5) flat in vec3 inZ;
layout(location = 6) flat in vec3 inMiddle;
layout(location = 7) flat in vec4 inPaint;
layout(location = 8) flat in vec3 inKind;
layout(location = 9) in vec4 inColor;
layout(location = 0) out vec4 outColor;  // already multiplied by how solid it is

layout(set = 0, binding = 2) uniform sampler2DArray scopePicture;

const float kLens = 0.0165;  // radius of the scope's eyepiece, see tools/models/guns.py

void main() {
    int kind = int(inKind.x + 0.5);
    vec3 eye = frame.eye[gl_ViewIndex].xyz, v = normalize(inWorld - eye), n = normalize(gl_FrontFacing ? inNormal : -inNormal);
    float shown = 1.0 - frame.mood.y;

    if (kind == 16) {  // a laser beam: dust in the air lights up, more when you look along it
        float fade = exp(-length(inWorld - inMiddle) * 0.05), along = abs(dot(v, inZ)), rim = abs(dot(n, v));
        float dusty = 0.55 + 0.45 * valueNoise(vec2(dot(inWorld, inZ) * 9.0 - frame.sunAndTime.w * 0.7, frame.sunAndTime.w * 0.9));
        vec3 mist;
        float hidden = smokeTo(distance(inWorld, eye), gl_FragCoord.xy, mist);
        float seen = (mix(0.035, 0.42, frame.sunlight.w) + 1.2 * hidden) * (1.0 - hidden);  // smoke lights up in it, and hides it
        outColor = vec4(cameraResponse(inPaint.rgb * 4.0) * seen * fade * dusty * rim * (0.5 + along) * shown, 0.0);
        return;
    }
    // Reflection of the sky on any pane.
    float ndv = max(-dot(n, v), 0.0), fresnel = 0.04 + 0.96 * pow(1.0 - ndv, 5.0);
    vec3 r = reflect(v, n), sky = cameraResponse(mirrored(r, 0.05) * inKind.z);

    if (kind == 15) {  // the picture in a scope, and its cross
        vec2 p = inPlace.xy / kLens;
        vec3 away = eye - inMiddle;
        vec2 off = vec2(dot(away, inX), dot(away, inY)) / 0.011;  // out of line, the picture slides behind a dark edge
        float back = dot(away, inZ);
        float edge = length(p + off * 0.85 * clamp(1.4 - back * 4.0, 0.5, 1.4));
        float open = (1.0 - smoothstep(0.80, 1.02, edge)) * (1.0 - smoothstep(0.90, 0.99, length(p))) * smoothstep(0.55, 0.30, back);
        vec3 c = texture(scopePicture, vec3(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5, 0.0)).rgb;
        vec2 a = abs(p);
        float w = 0.0035, px = 0.0030;
        float lines = (1.0 - smoothstep(w, w + px, a.x)) * step(0.028, a.y) + (1.0 - smoothstep(w, w + px, a.y)) * step(0.028, a.x);
        lines += (1.0 - smoothstep(0.014, 0.014 + px, a.x)) * step(0.46, a.y) + (1.0 - smoothstep(0.014, 0.014 + px, a.y)) * step(0.46, a.x);
        for (int i = 1; i < 5; ++i) {  // marks for distance below the middle
            vec2 q = vec2(a.x, abs(-p.y - 0.095 * float(i)));
            lines += (1.0 - smoothstep(0.030 - 0.004 * float(i), 0.033 - 0.004 * float(i), q.x)) * (1.0 - smoothstep(w, w + px, q.y));
        }
        c = mix(c, vec3(0.004), clamp(lines, 0.0, 1.0) * 0.95);
        c = mix(c, vec3(0.75, 0.05, 0.02), 1.0 - smoothstep(0.008, 0.012, length(p)));
        outColor = vec4(mix(sky * fresnel * 0.5 + vec3(0.002), c, open) * shown, 1.0);
        return;
    }
    if (kind == 13 || kind == 14) {  // a sight: the mark sits far away on the line of the barrel, whichever way you look through
        vec2 p = vec2(dot(v, inX), dot(v, inY));
        float d = length(p), px = 0.0006, mark = 0.0;
        if (dot(v, inZ) < 0.0) {
            mark = 1.0 - smoothstep(0.0013, 0.0013 + px * 1.6, d);
            if (kind == 14) {
                mark = max(mark, 1.0 - smoothstep(0.0005, 0.0005 + px * 1.5, abs(d - 0.0125)));
                vec2 a = abs(p);
                float ticks = (1.0 - smoothstep(0.0005, 0.0005 + px * 1.5, min(a.x, a.y))) * step(0.0125, d) * step(d, 0.0165);
                mark = max(mark, ticks);
            }
        }
        float glow = dot(v, inZ) < 0.0 ? 0.10 * exp(-d * (kind == 14 ? 260.0 : 420.0)) : 0.0;
        vec3 red = mix(vec3(1.0, 0.07, 0.03), vec3(1.0, 0.30, 0.20), mark);
        float solid = clamp(0.05 + fresnel * 0.6, 0.0, 1.0);
        outColor = vec4((sky * vec3(0.55, 0.75, 1.0) * (0.03 + fresnel * 0.6) * (1.0 - mark) + cameraResponse(red * 5.0) * (mark + glow)) * shown, max(solid * 0.6, mark));
        return;
    }
    // A window.
    float solid = clamp(inColor.a + fresnel, 0.0, 1.0);
    vec3 h = normalize(frame.sunAndTime.xyz - v);
    float lit = dot(n, h) > 0.97 ? sunReaches(inWorld, n) : 0.0;
    vec3 shine = frame.sunlight.rgb * lit * pow(max(dot(n, h), 0.0), 400.0) * 8.0;
    vec3 tint = inColor.rgb * (softLight(vec3(0.0, 1.0, 0.0)) * inKind.z + spotlights(inWorld, n) * 0.3);
    vec3 c = mix(cameraResponse(tint), sky, clamp(fresnel * 1.2 + 0.05, 0.0, 1.0)) * solid + cameraResponse(shine);
    // The light of smoke and mist is already on what lies behind.
    outColor = vec4(withMood(c, gl_FragCoord.xy), solid) * clearTo(v, distance(inWorld, eye), gl_FragCoord.xy);
}
