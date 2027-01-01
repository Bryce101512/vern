// Shared look of the world: sky, sunlight, materials, haze and the camera
// response. Plain functions with no bindings, included by the other shaders.

const int MAT_PLAIN = 0;
const int MAT_ASPHALT = 1;
const int MAT_CONCRETE = 2;
const int MAT_BRICK = 3;
const int MAT_FACADE = 4;
const int MAT_GRASS = 5;
const int MAT_FOLIAGE = 6;
const int MAT_METAL = 7;
const int MAT_EMISSIVE = 8;
const int MAT_GLOW = 9;
const int MAT_WATER = 10;
const int MAT_WOOD = 11;

float hash21(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float valueNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + vec2(1.0, 0.0)), f.x),
               mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), f.x), f.y);
}

// 1 inside [lo, hi], with edges softened to the size of a pixel (no shimmer).
float softBand(float x, float lo, float hi, float px) {
    return smoothstep(lo - px, lo + px, x) * (1.0 - smoothstep(hi - px, hi + px, x));
}

// Colour of the sky in direction d. Overcast-leaning, hazy late afternoon.
vec3 skyColor(vec3 d, vec3 sun) {
    float up = max(d.y, 0.0);
    vec3 c = mix(vec3(0.62, 0.66, 0.70), vec3(0.17, 0.29, 0.50), pow(up, 0.55));
    float s = max(dot(d, sun), 0.0);
    return c + vec3(1.0, 0.78, 0.52) * (0.16 * pow(s, 6.0) + 0.35 * pow(s, 64.0));
}

vec3 skyWithClouds(vec3 d, vec3 sun, float time) {
    vec3 c = skyColor(d, sun);
    if (d.y > 0.02) {
        vec2 p = d.xz / (d.y + 0.12) * 1.4 + vec2(time * 0.004, time * 0.002);
        float n = valueNoise(p) * 0.55 + valueNoise(p * 2.3 + 7.1) * 0.28 + valueNoise(p * 5.1 + 3.7) * 0.17;
        float cover = smoothstep(0.42, 0.78, n) * smoothstep(0.02, 0.22, d.y);
        vec3 cloud = mix(vec3(0.52, 0.55, 0.60), vec3(0.98, 0.95, 0.90), 0.45 + 0.55 * max(dot(d, sun), 0.0));
        c = mix(c, cloud, cover * 0.75);
    }
    float s = max(dot(d, sun), 0.0);
    return c + vec3(9.0, 7.6, 5.6) * smoothstep(0.99965, 0.99990, s);
}

// Camera response: a small action camera, slightly washed and desaturated,
// with a soft highlight roll-off. Output is linear; the display surface
// applies the sRGB curve.
vec3 cameraResponse(vec3 c) {
    c *= 0.62;
    c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
    float grey = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = mix(vec3(grey), c, 0.88);
    return clamp(c * vec3(0.985, 1.0, 1.01) + 0.004, 0.0, 1.0);
}

// `pattern` is where surface detail is looked up: the world position for the map,
// or a position fixed to the object for things that move.
vec3 shadeSurface(vec3 world, vec3 pattern, vec3 n, vec3 albedo, float sunVis, float ao, int material,
                  float gridStart, vec3 eye, vec3 sun, float time) {
    vec3 toEye = eye - world;
    float dist = length(toEye);
    vec3 v = toEye / max(dist, 1e-4);
    vec3 sunLight = vec3(3.1, 2.75, 2.25);

    if (material == MAT_GLOW) return cameraResponse(albedo * 1.7);
    if (material == MAT_EMISSIVE) {
        float pulse = smoothstep(0.55, 0.60, fract(time * 0.5));
        return cameraResponse(albedo * (0.25 + 6.0 * pulse));
    }

    if (material == MAT_WATER) {  // slow current, small ripples that fade out with distance
        float fade = 1.0 - smoothstep(20.0, 160.0, dist);
        vec2 q = world.xz * 0.9 + vec2(time * 0.45, 0.0);
        float e = 0.12;
        float h0 = valueNoise(q) + 0.5 * valueNoise(q * 2.7 - time * 0.3);
        float hx = valueNoise(q + vec2(e, 0.0)) + 0.5 * valueNoise((q + vec2(e, 0.0)) * 2.7 - time * 0.3);
        float hz = valueNoise(q + vec2(0.0, e)) + 0.5 * valueNoise((q + vec2(0.0, e)) * 2.7 - time * 0.3);
        vec3 wn = normalize(vec3((h0 - hx) * 0.55 * fade, 1.0, (h0 - hz) * 0.55 * fade));
        float fresnel = 0.03 + 0.97 * pow(1.0 - max(dot(wn, v), 0.0), 5.0);
        vec3 r = reflect(-v, wn);
        r.y = abs(r.y);
        vec3 c = albedo * 1.3 + skyColor(r, sun) * fresnel + sunLight * 1.5 * pow(max(dot(r, sun), 0.0), 220.0);
        float haze = 1.0 - exp(-dist * 0.0032);
        return cameraResponse(mix(c, skyColor(normalize(vec3(-v.x, 0.03, -v.z)), sun) * 0.92, haze));
    }

    float gloss = 0.0;       // 0 = matte
    float mirror = 0.0;      // share of sky reflection
    // Wall coordinates: metres along the wall, metres up.
    vec2 wall = abs(n.x) > abs(n.z) ? vec2(pattern.z, pattern.y) : vec2(pattern.x, pattern.y);
    float px = clamp(dist * 0.0011, 0.002, 0.5);  // about one pixel, in metres

    if (material == MAT_ASPHALT) {
        float near = 1.0 - smoothstep(4.0, 22.0, dist);
        float grain = mix(0.5, hash21(floor(pattern.xz * 90.0)), near);
        float patches = valueNoise(pattern.xz * 0.35) * 0.6 + valueNoise(pattern.xz * 1.9) * 0.4;
        albedo *= (0.72 + 0.56 * patches) * (0.80 + 0.40 * grain);
        gloss = 0.12;
    } else if (material == MAT_CONCRETE) {
        vec2 q = abs(n.y) > 0.5 ? pattern.xz : wall;
        albedo *= 0.78 + 0.30 * valueNoise(q * 1.3) + 0.14 * valueNoise(q * 7.0);
        if (n.y > 0.5) {  // paving joints
            vec2 j = abs(fract(pattern.xz / 1.2) - 0.5) * 1.2;
            float line = max(smoothstep(0.588 - px, 0.588 + px, j.x), smoothstep(0.588 - px, 0.588 + px, j.y));
            albedo *= 1.0 - 0.45 * line * (1.0 - smoothstep(0.03, 0.15, px));
        }
    } else if (material == MAT_BRICK) {  // brick walls, and tiles on sloping roofs
        float fade = 1.0 - smoothstep(0.004, 0.016, px);
        float course = abs(fract(wall.y / (n.y > 0.5 ? 0.16 : 0.075)) - 0.5) * 2.0;
        albedo *= 1.0 - (n.y > 0.5 ? 0.35 : 0.22) * fade * smoothstep(0.72, 0.95, course);
        albedo *= 0.80 + 0.25 * valueNoise(wall * 0.55) + 0.12 * valueNoise(wall * vec2(3.0, 0.35));
        if (n.y < 0.5) albedo *= 0.72 + 0.28 * smoothstep(0.0, 1.6, world.y);
    } else if (material == MAT_FACADE && abs(n.y) < 0.5) {
        // 3.2 m storeys and 2.8 m bays, each with one window.
        vec2 bay = vec2(2.8, 3.2);
        vec2 grid = vec2(wall.x - gridStart * bay.x, wall.y);  // whole bays per wall
        vec2 id = floor(grid / bay);
        vec2 p = grid - id * bay;
        // Fine brick courses, faded out before they could shimmer.
        float fade = 1.0 - smoothstep(0.004, 0.016, px);
        float course = abs(fract(wall.y / 0.075) - 0.5) * 2.0;
        albedo *= 1.0 - 0.22 * fade * smoothstep(0.72, 0.95, course);
        albedo *= 0.80 + 0.25 * valueNoise(wall * 0.55) + 0.12 * valueNoise(wall * vec2(3.0, 0.35));
        albedo *= 0.72 + 0.28 * smoothstep(0.0, 1.6, world.y);  // grime near the street
        float frame = softBand(p.x, 0.62, 2.18, px) * softBand(p.y, 0.92, 2.58, px);
        float glass = softBand(p.x, 0.70, 2.10, px) * softBand(p.y, 1.00, 2.50, px);
        glass *= 1.0 - softBand(p.x, 1.37, 1.43, px) * (1.0 - smoothstep(0.03, 0.10, px));
        float sill = softBand(p.x, 0.52, 2.28, px) * softBand(p.y, 0.80, 0.92, px);
        albedo = mix(albedo, vec3(0.34, 0.33, 0.30), sill);
        albedo = mix(albedo, vec3(0.10, 0.10, 0.10), frame);
        float r = hash21(id + floor(n.xz * 3.0) * 17.0);
        vec3 room = r > 0.72 ? vec3(0.20, 0.18, 0.15) : vec3(0.012, 0.014, 0.017);  // blinds or dark
        albedo = mix(albedo, room, glass);
        mirror = glass * 0.85;
        gloss = glass;
    } else if (material == MAT_WOOD) {
        vec2 q = abs(n.y) > 0.5 ? pattern.xz : wall;
        float plank = floor(q.x / 0.14);
        float gap = smoothstep(0.455 - px * 3.0, 0.48, abs(fract(q.x / 0.14) - 0.5));
        albedo *= 0.75 + 0.45 * hash21(vec2(plank, floor(q.y / 2.3 + hash21(vec2(plank, 3.0)) * 7.0)));
        albedo *= (0.85 + 0.3 * valueNoise(q * vec2(40.0, 2.5))) * (1.0 - 0.55 * gap * (1.0 - smoothstep(0.004, 0.02, px)));
        gloss = 0.15;
    } else if (material == MAT_GRASS) {
        float near = 1.0 - smoothstep(6.0, 30.0, dist);
        float blades = mix(0.5, valueNoise(pattern.xz * vec2(38.0, 31.0)), near);
        albedo *= (0.55 + 0.9 * valueNoise(pattern.xz * 0.22)) * (0.65 + 0.7 * blades);
        albedo = mix(albedo, albedo * vec3(1.7, 1.25, 0.9), smoothstep(0.5, 0.85, valueNoise(pattern.xz * 0.09 + 4.0)));
    } else if (material == MAT_FOLIAGE) {
        vec3 a = abs(n);
        vec2 q = a.y > max(a.x, a.z) ? pattern.xz : (a.x > a.z ? pattern.zy : pattern.xy);
        float leaf = mix(0.5, valueNoise(q * 11.0), 1.0 - smoothstep(10.0, 45.0, dist));
        albedo *= 0.35 + 1.3 * leaf;
    } else if (material == MAT_METAL) {
        albedo *= 0.88 + 0.20 * valueNoise(wall * 2.5 + pattern.z);
        gloss = 0.35;
        mirror = 0.12;
    }

    float ndl = max(dot(n, sun), 0.0);
    if (material == MAT_FOLIAGE) ndl = ndl * 0.7 + 0.15;  // light leaks through leaves
    vec3 direct = sunLight * ndl * sunVis;
    vec3 ambient = mix(vec3(0.20, 0.18, 0.15), vec3(0.50, 0.57, 0.66), n.y * 0.5 + 0.5) * ao;
    vec3 color = albedo * (direct + ambient);

    if (gloss > 0.0) {
        vec3 h = normalize(sun + v);
        color += sunLight * sunVis * ndl * gloss * 0.5 * pow(max(dot(n, h), 0.0), 48.0);
    }
    if (mirror > 0.0) {
        float fresnel = 0.06 + 0.94 * pow(1.0 - max(dot(n, v), 0.0), 5.0);
        vec3 r = reflect(-v, n);
        color += skyColor(r, sun) * mirror * (fresnel + 0.10) * (0.35 + 0.65 * ao);
    }

    // Haze: thicker near the ground, glowing toward the sun.
    float haze = 1.0 - exp(-dist * 0.0032 * exp(-max(world.y, 0.0) * 0.012));
    vec3 hazeColor = skyColor(normalize(vec3(-v.x, 0.03, -v.z)), sun) * 0.92;
    return cameraResponse(mix(color, hazeColor, haze));
}

// Foliage movement: a slow lean plus a faster flutter that grows with height.
vec3 windOffset(vec3 p, float time) {
    float sway = clamp((p.y - 1.5) * 0.02, 0.0, 0.12);
    float a = sin(time * 1.1 + p.x * 0.35 + p.z * 0.25);
    float b = sin(time * 3.7 + p.x * 2.1 + p.y * 1.7);
    return vec3(a * sway + b * sway * 0.18, 0.0, a * sway * 0.5 + b * sway * 0.15);
}
