// How the detailed models look: paint, steel, cloth, skin and so on, in the sun and out of it.
// Needs surface.glsl first. The numbers match tools/models/kit.py.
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

// roughness, metal, strength of the fine grain, its size (per metre)
const vec4 kFinish[13] = vec4[13](
    vec4(0.62, 0.0, 0.16, 26.0),    // paint
    vec4(0.42, 0.55, 0.18, 420.0),  // gunmetal
    vec4(0.56, 0.0, 0.14, 650.0),   // polymer
    vec4(0.38, 0.85, 0.10, 340.0),  // steel
    vec4(0.85, 0.0, 0.18, 90.0),    // rubber
    vec4(0.95, 0.0, 0.22, 900.0),   // cloth
    vec4(0.52, 0.0, 0.10, 260.0),   // skin
    vec4(0.06, 0.0, 0.0, 1.0),      // glass
    vec4(0.28, 1.0, 0.10, 80.0),    // brass
    vec4(1.0, 0.0, 0.0, 1.0),       // glow
    vec4(0.90, 0.0, 0.30, 700.0),   // webbing
    vec4(0.55, 0.0, 0.30, 60.0),    // wood
    vec4(0.10, 0.0, 0.0, 1.0));     // lens

// Three tones of the same paint, in blotches.
vec3 camouflage(vec3 paint, vec2 q, float scale) {
    float a = valueNoise(q * scale) * 0.72 + valueNoise(q * scale * 3.1 + 17.0) * 0.28;
    float b = valueNoise(q * scale * 1.3 + 41.0) * 0.72 + valueNoise(q * scale * 3.7 + 5.0) * 0.28;
    vec3 c = mix(paint, paint * vec3(0.40, 0.42, 0.44), smoothstep(0.545, 0.56, a));
    c = mix(c, min(paint * vec3(1.75, 1.60, 1.38), vec3(0.8)), smoothstep(0.585, 0.60, b));
    return c;
}

vec3 shadeFinish(vec3 world, vec3 pattern, vec3 n, vec4 tone, vec4 light, vec4 paint, int finish, float burnt, vec3 eye, vec3 sun) {
    vec3 toEye = eye - world;
    float dist = length(toEye);
    vec3 v = toEye / max(dist, 1e-4);
    if (finish == FIN_GLOW) return cameraResponse(tone.rgb * 1.7);

    vec4 f = kFinish[clamp(finish, 0, 12)];
    vec3 an = abs(n);
    vec2 q = an.y > max(an.x, an.z) ? pattern.xz : (an.x > an.z ? pattern.zy : pattern.xy);

    vec3 coat = paint.rgb;
    int camo = int(paint.a * 255.0 + 0.5);
    if (camo > 0 && tone.a > 0.1) coat = camouflage(coat, q + pattern.yx * 0.35, camo == 1 ? 7.0 : 1.1);  // cloth, or a vehicle
    vec3 albedo = tone.rgb * mix(vec3(1.0), coat, tone.a);

    // Grain that fades out before it is finer than a pixel.
    float shown = 1.0 - smoothstep(0.15, 0.5, f.w * dist * 0.0011);
    float grain = mix(0.5, valueNoise(q * f.w), shown);
    float broad = valueNoise(q * 9.0 + 3.0);
    float rough = f.x, metal = f.y;
    if (finish == FIN_CLOTH || finish == FIN_WEBBING) {  // threads over and under each other
        vec2 w = sin(q * f.w * 3.0);
        grain = mix(0.5, 0.5 + 0.5 * w.x * w.y, 1.0 - smoothstep(0.08, 0.3, f.w * dist * 0.0011));
    } else if (finish == FIN_WOOD) {
        grain = valueNoise(q * vec2(9.0, 90.0) + valueNoise(q * 6.0) * 2.0);
    }
    albedo *= 1.0 + (grain - 0.5) * f.z * 2.0;
    albedo *= 1.0 + (broad - 0.5) * (metal > 0.5 ? 0.08 : 0.20);
    rough = clamp(rough + (broad - 0.5) * 0.14, 0.05, 1.0);

    // Edges rubbed down to bare metal, unevenly.
    float bare = light.w <= 0.02 ? 0.0 : smoothstep(0.50, 0.80, light.w + (valueNoise(q * 31.0 + 9.0) - 0.5) * 0.75 + (broad - 0.5) * 0.5);
    if (finish == FIN_PAINT || finish == FIN_GUNMETAL) {
        albedo = mix(albedo, vec3(0.24, 0.23, 0.22), bare * 0.7);
        metal = mix(metal, 0.7, bare);
        rough = mix(rough, 0.34, bare);
    } else {
        albedo *= 1.0 + 0.7 * bare;
    }
    if (burnt > 0.0) {
        float b = clamp(burnt * (0.7 + 0.6 * broad), 0.0, 1.0);
        albedo = mix(albedo, vec3(0.022, 0.018, 0.016) * (0.6 + 1.2 * grain), b * 0.93);
        rough = mix(rough, 0.95, b);
        metal *= 1.0 - b;
    }

    vec3 sunLight = vec3(3.1, 2.75, 2.25);
    float ndl = max(dot(n, sun), 0.0), ndv = max(dot(n, v), 0.02);
    float soft = finish == FIN_SKIN ? max((dot(n, sun) + 0.25) / 1.25, 0.0) : ndl;
    vec3 direct = sunLight * light.x;
    vec3 sky = mix(vec3(0.20, 0.18, 0.15), vec3(0.50, 0.57, 0.66), n.y * 0.5 + 0.5) * light.y;
    vec3 lamp = vec3(1.0, 0.80, 0.54) * light.z * (0.55 + 0.45 * max(dot(n, v), 0.0));

    vec3 body = albedo * (1.0 - metal);
    vec3 color = body * (direct * (finish == FIN_SKIN ? mix(vec3(ndl), vec3(soft, ndl, ndl), 0.45) : vec3(soft)) + sky + lamp);
    if (finish == FIN_CLOTH) color += albedo * sky * 0.6 * pow(1.0 - ndv, 3.0);  // fuzz catches the light at the edges

    vec3 f0 = mix(vec3(0.04), albedo * 1.6, metal);
    vec3 fres = f0 + (max(vec3(1.0 - rough), f0) - f0) * pow(1.0 - ndv, 5.0);
    vec3 h = normalize(sun + v);
    float ndh = max(dot(n, h), 0.0), a2 = rough * rough * rough * rough;
    float d = ndh * ndh * (a2 - 1.0) + 1.0;
    color += direct * ndl * f0 * min(a2 / (d * d * (4.0 * rough + 0.6) * max(dot(h, v), 0.1)), 12.0);
    vec3 r = reflect(-v, n);
    vec3 around = mix(skyColor(r.y > 0.0 ? r : vec3(r.x, 0.0, r.z), sun), vec3(0.16, 0.15, 0.13), smoothstep(0.10, -0.25, r.y));  // sky above, street below
    around = mix(around, mix(vec3(0.20, 0.18, 0.15), vec3(0.50, 0.57, 0.66), r.y * 0.5 + 0.5), rough);
    color += fres * (around * light.y + lamp * 0.8) * (finish == FIN_CLOTH || finish == FIN_RUBBER ? 0.35 : 1.0);

    float haze = 1.0 - exp(-dist * 0.0032 * exp(-max(world.y, 0.0) * 0.012));
    vec3 hazeColor = skyColor(normalize(vec3(-v.x, 0.03, -v.z)), sun) * 0.92;
    return cameraResponse(mix(color, hazeColor, haze));
}
