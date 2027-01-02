// How the detailed models look: paint, steel, cloth, skin and so on.
// Needs frame.glsl and light.glsl first. The numbers match tools/models/kit.py and render/skins.h.
const int FIN_PAINT = 0;
const int FIN_GUNMETAL = 1;
const int FIN_POLYMER = 2;
const int FIN_STEEL = 3;
const int FIN_RUBBER = 4;
const int FIN_CLOTH = 5;
const int FIN_SKIN = 6;
const int FIN_GLASS = 7;
const int FIN_BRASS = 8;
const int FIN_GLOW = 9;
const int FIN_WEBBING = 10;
const int FIN_WOOD = 11;
const int FIN_LENS = 12;

// roughness, metal, bumps, how strongly the picture shows
const vec4 kFinish[13] = vec4[13](
    vec4(0.58, 0.0, 0.50, 0.75),   // paint
    vec4(0.40, 0.60, 0.35, 0.45),  // gunmetal
    vec4(0.58, 0.0, 0.55, 0.20),   // polymer
    vec4(0.36, 0.90, 0.35, 0.55),  // steel
    vec4(0.82, 0.0, 0.60, 0.40),   // rubber
    vec4(0.92, 0.0, 0.90, 0.80),   // cloth
    vec4(0.50, 0.0, 0.12, 0.10),   // skin
    vec4(0.06, 0.0, 0.0, 0.0),     // glass
    vec4(0.28, 1.0, 0.20, 0.30),   // brass
    vec4(1.0, 0.0, 0.0, 0.0),      // glow
    vec4(0.88, 0.0, 1.00, 0.90),   // webbing
    vec4(0.55, 0.0, 0.80, 0.90),   // wood
    vec4(0.10, 0.0, 0.0, 0.0));    // lens
// which skin lends its picture, and how often it repeats per metre
const vec2 kFinishSkin[13] = vec2[13](
    vec2(17.0, 0.71), vec2(17.0, 2.6), vec2(32.0, 9.0), vec2(17.0, 2.1), vec2(32.0, 4.0), vec2(30.0, 6.2), vec2(32.0, 14.0),
    vec2(17.0, 1.0), vec2(17.0, 3.0), vec2(17.0, 1.0), vec2(31.0, 13.0), vec2(23.0, 1.4), vec2(17.0, 1.0));

// Three tones of the same paint, in blotches.
vec3 camouflage(vec3 paint, vec2 q, float scale) {
    float a = valueNoise(q * scale) * 0.62 + valueNoise(q * scale * 3.1 + 17.0) * 0.28 + valueNoise(q * scale * 9.0 + 2.0) * 0.10;
    float b = valueNoise(q * scale * 1.3 + 41.0) * 0.62 + valueNoise(q * scale * 3.7 + 5.0) * 0.28 + valueNoise(q * scale * 11.0 + 8.0) * 0.10;
    vec3 c = mix(paint, paint * vec3(0.40, 0.42, 0.44), smoothstep(0.535, 0.560, a));
    c = mix(c, min(paint * vec3(1.75, 1.60, 1.38), vec3(0.8)), smoothstep(0.575, 0.600, b));
    return c;
}

// `tone`: colour, and the share the paint has in it. `light`: lamp light, sky seen, light inside a cab, wear. `own`: the normal in the model's own directions.
vec3 shadeFinish(vec3 world, vec3 pattern, vec3 own, vec3 n, vec4 tone, vec4 light, vec4 paint, int finish, float burnt, vec3 eye, vec2 pixel) {
    vec3 toEye = eye - world;
    float dist = length(toEye);
    vec3 v = toEye / max(dist, 1e-4);
    int f = clamp(finish, 0, 12);
    vec4 how = kFinish[f];
    vec2 from = kFinishSkin[f];
    vec3 an = abs(own);
    vec2 q = an.y > max(an.x, an.z) ? pattern.xz : (an.x > an.z ? pattern.zy : pattern.xy);
    vec4 skin = texture(surfaceColor, vec3(q * from.y, from.x));
    vec3 slope = unpackNormal(texture(surfaceNormal, vec3(q * from.y, from.x)));
    float stain = texture(surfaceColor, vec3(q * 0.9 + 0.3, 33.0)).r, fine = texture(surfaceColor, vec3(q * 5.3 + 0.7, 33.0)).r;
    if (finish == FIN_GLOW) return finished(tone.rgb * 1.05 / max(frame.horizon.w, 0.05), world, v, dist, pixel);

    vec3 coat = paint.rgb;
    int camo = int(paint.a * 255.0 + 0.5);
    if (camo > 0 && tone.a > 0.1 && finish != FIN_WEBBING) coat = camouflage(coat, q + pattern.yx * 0.35, camo == 1 ? 7.0 : 1.1);  // cloth, or a vehicle
    vec3 albedo = tone.rgb * mix(vec3(1.0), coat, tone.a);
    albedo *= mix(vec3(1.0), skin.rgb / 0.42, how.w) * (0.90 + 0.20 * stain);
    float rough = clamp(how.x + (skin.a - 0.55) * 0.5 * how.w + (fine - 0.5) * 0.22, 0.05, 1.0), metal = how.y;

    // The bumps of the picture, turned onto the surface.
    vec3 side = normalize(cross(abs(n.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), n)), up = cross(n, side);
    vec3 b = normalize(n + (side * slope.x + up * slope.y) * how.z);

    // Edges rubbed down to bare metal, unevenly.
    float bare = light.w <= 0.02 ? 0.0 : 0.45 * smoothstep(0.62, 0.95, light.w + (fine - 0.5) * 0.9 + (stain - 0.5) * 0.5);
    if (finish == FIN_PAINT || finish == FIN_GUNMETAL) {
        albedo = mix(albedo, vec3(0.30, 0.29, 0.27), bare * 0.7);
        metal = mix(metal, 0.8, bare);
        rough = mix(rough, 0.34, bare);
    } else {
        albedo *= 1.0 + 0.7 * bare;
    }
    if (burnt > 0.0) {
        float c = clamp(burnt * (0.6 + 0.8 * stain), 0.0, 1.0);
        albedo = mix(albedo, vec3(0.022, 0.018, 0.016) * (0.6 + 1.2 * fine), c * 0.93);
        rough = mix(rough, 0.95, c);
        metal *= 1.0 - c;
    }
    Look s = Look(albedo, rough, metal, light.y, 0.0, light.z + light.x * fromAbove(b), finish == FIN_CLOTH || finish == FIN_WEBBING || finish == FIN_RUBBER ? 0.45 : 1.0);
    vec3 color = shade(s, world, b, n, v);
    if (finish == FIN_CLOTH) color += albedo * softLight(n) * light.y * 0.6 * pow(1.0 - max(dot(n, v), 0.02), 3.0);  // fuzz catches the light at the edges
    if (finish == FIN_SKIN) color += albedo * vec3(0.9, 0.25, 0.12) * frame.sunlight.rgb * 0.10 * light.y * smoothstep(-0.35, 0.10, dot(n, frame.sunAndTime.xyz)) * smoothstep(0.45, 0.10, dot(n, frame.sunAndTime.xyz));
    return finished(color, world, v, dist, pixel);
}
