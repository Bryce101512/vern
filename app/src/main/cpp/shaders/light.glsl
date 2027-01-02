// How light falls on things: the sun with its shadows, the sky, lamps, and what shiny things mirror.
// Needs frame.glsl first.
layout(set = 0, binding = 3) uniform sampler2DArray surfaceColor;   // a = roughness
layout(set = 0, binding = 4) uniform sampler2DArray surfaceNormal;  // r, a = slope
layout(set = 0, binding = 6) uniform samplerCube around;
layout(set = 0, binding = 7) uniform sampler2DShadow shadowNear;
layout(set = 0, binding = 8) uniform sampler2DShadow shadowFar;
layout(set = 0, binding = 9) uniform sampler2DShadow shadowMoving;
#ifndef SMOKE_ITSELF
#include "smoke_seen.glsl"
layout(set = 0, binding = 25) uniform texture2D smokeShade;  // the sun's light that is left behind the smoke, and how far down that is in shadowNear
#endif

struct Look {
    vec3 albedo;
    float rough;
    float metal;
    float open;    // how much of the sky it sees
    float lamp;    // light from street lamps
    float room;    // light from ceiling lights
    float shine;   // 1, less for what scatters its reflections
};

vec3 unpackNormal(vec4 t) {
    vec2 s = t.ra * 2.0 - 1.0;
    return vec3(s, sqrt(max(1.0 - dot(s, s), 0.0)));
}

// Light from everywhere but the sun, on a surface facing n.
vec3 softLight(vec3 n) {
    vec3 c = frame.soft[0].rgb + frame.soft[1].rgb * n.y + frame.soft[2].rgb * n.z + frame.soft[3].rgb * n.x + frame.soft[4].rgb * (n.x * n.y) +
             frame.soft[5].rgb * (n.y * n.z) + frame.soft[6].rgb * (3.0 * n.y * n.y - 1.0) + frame.soft[7].rgb * (n.x * n.z) + frame.soft[8].rgb * (n.x * n.x - n.z * n.z);
    return max(c, vec3(0.0));
}

vec3 mirrored(vec3 r, float rough) { return textureLod(around, r, rough * 5.0).rgb * frame.sky.x; }

vec3 into(vec4 m[3], vec3 p) { vec4 q = vec4(p, 1.0); return vec3(dot(m[0], q), dot(m[1], q), dot(m[2], q)); }

// A soft-edged look into a shadow map: nine texels from four reads.
float softShadow(sampler2DShadow map, vec3 s, float size) {
    vec2 uv = s.xy * size + 0.5, base = floor(uv), st = uv - base;
    base = (base - 0.5) / size;
    vec2 uw = vec2(3.0 - 2.0 * st.x, 1.0 + 2.0 * st.x), u = vec2((2.0 - st.x) / uw.x - 1.0, st.x / uw.y + 1.0) / size;
    vec2 vw = vec2(3.0 - 2.0 * st.y, 1.0 + 2.0 * st.y), v = vec2((2.0 - st.y) / vw.x - 1.0, st.y / vw.y + 1.0) / size;
    return (uw.x * vw.x * texture(map, vec3(base + vec2(u.x, v.x), s.z)) + uw.y * vw.x * texture(map, vec3(base + vec2(u.y, v.x), s.z)) +
            uw.x * vw.y * texture(map, vec3(base + vec2(u.x, v.y), s.z)) + uw.y * vw.y * texture(map, vec3(base + vec2(u.y, v.y), s.z))) * 0.0625;
}

// The share of sunlight that gets here. `n` is the real slope of the surface, not its bumps.
float sunReaches(vec3 world, vec3 n) {
    float lean = 1.0 - clamp(dot(n, frame.sunAndTime.xyz), 0.0, 1.0);
    vec3 s = into(frame.shadowNear, world + n * (0.03 + 0.05 * lean));
    vec2 e = abs(s.xy - 0.5);
    float lit;
    if (max(e.x, e.y) < 0.495) {
        lit = softShadow(shadowNear, s, 2048.0);
#ifndef SMOKE_ITSELF
        if (frame.volume.y > 0.5) {
            vec2 shade = textureLod(sampler2D(smokeShade, smokeEdge), s.xy, 0.0).rg;
            lit *= mix(1.0, shade.r, clamp((s.z - shade.g) * 120.0 + 0.5, 0.0, 1.0));
        }
#endif
    } else {
        s = into(frame.shadowFar, world + n * (0.15 + 0.30 * lean));
        e = abs(s.xy - 0.5);
        lit = max(e.x, e.y) < 0.498 ? texture(shadowFar, s) : 1.0;
    }
    s = into(frame.shadowMoving, world + n * (0.012 + 0.030 * lean));
    e = abs(s.xy - 0.5);
    if (max(e.x, e.y) < 0.495 && s.z < 1.0) lit = min(lit, softShadow(shadowMoving, s, 2048.0));
    return lit;
}

// What flashlights and headlights throw on a surface here.
vec3 spotlights(vec3 world, vec3 n) {
    vec3 sum = vec3(0.0);
    int count = int(frame.sky.w + 0.5);
    for (int i = 0; i < count; ++i) {
        vec4 from = frame.lights[i * 3], along = frame.lights[i * 3 + 1];
        vec3 to = from.xyz - world;
        float far = length(to);
        if (far > from.w) continue;
        vec3 d = to / max(far, 0.01);
        float inside = -dot(d, along.xyz), edge = along.w;  // cosines
        if (inside < edge) continue;
        float t = (inside - edge) / (1.0 - edge);
        float beam = edge < -0.99 ? 1.0 : 0.16 * smoothstep(0.0, 0.12, t) + 0.84 * smoothstep(0.35, 0.95, t);  // a fire shines all round; a lamp has a weak rim round a hot middle
        float fade = 1.0 - smoothstep(0.75, 1.0, far / from.w);
        sum += frame.lights[i * 3 + 2].rgb * (beam * fade * max(dot(n, d), 0.0) / (1.0 + far * far * 0.035));
    }
    return sum;
}

// Lamps hang overhead. What moves about only knows how much of their light gets to it, not from where.
float fromAbove(vec3 n) { return 0.50 + 0.50 * n.y; }

// How much of its surroundings a surface mirrors, seen at this angle.
vec3 mirrorShare(vec3 f0, float rough, float ndv) {
    vec4 r = rough * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
    vec2 ab = vec2(-1.04, 1.04) * (min(r.x * r.x, exp2(-9.28 * ndv)) * r.x + r.y) + r.zw;
    return f0 * ab.x + ab.y;
}

// Everything together. `v` points toward the eye, `n` has bumps, `flat_` has not.
vec3 shade(Look s, vec3 world, vec3 n, vec3 flat_, vec3 v) {
    vec3 sun = frame.sunAndTime.xyz;
    float ndl = max(dot(n, sun), 0.0), ndv = max(dot(n, v), 0.02);
    float lit = dot(flat_, sun) > -0.15 && ndl > 0.0 ? sunReaches(world, flat_) : 0.0;
    vec3 direct = frame.sunlight.rgb * (lit * ndl);
    vec3 torch = spotlights(world, n);
    vec3 lamps = kLampColor * (s.lamp * frame.sky.z) + kRoomColor * s.room;
    vec3 body = s.albedo * (1.0 - s.metal);
    vec3 color = body * (direct + softLight(n) * s.open + torch + lamps);

    vec3 f0 = mix(vec3(0.04), s.albedo, s.metal);
    vec3 h = normalize(sun + v);
    float ndh = max(dot(n, h), 0.0), hdv = max(dot(h, v), 0.1), a2 = s.rough * s.rough * s.rough * s.rough;
    float d = ndh * ndh * (a2 - 1.0) + 1.0;
    color += direct * f0 * min(a2 / (d * d * hdv * hdv * (4.0 * s.rough + 2.0)), 24.0) * s.shine;
    vec3 share = mirrorShare(f0, s.rough, ndv) * s.shine;
    vec3 r = reflect(-v, n);
    color += share * (mirrored(r, s.rough) * (s.open * s.open) + (lamps + torch) * 0.5);
    return color;
}

#ifndef SMOKE_ITSELF
vec3 finished(vec3 color, vec3 world, vec3 v, float dist, vec2 pixel) {
    return withMood(cameraResponse(seenThrough(throughAir(color, -v, dist, world.y), -v, dist, pixel)), pixel);
}
#endif
