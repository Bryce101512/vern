// How a car's metal follows its cage (physics/soft_body.h). Each corner hangs from four points of it.
layout(std430, set = 0, binding = 17) readonly buffer Metal { vec4 moved[]; } metal;
const int NODES = 512;  // kCageNodes in render/draw_list.h

// Smooth bumps, about 7 cm across, that are always in the same place on the car.
float crease(vec3 p) {
    return sin(p.x * 41.0 + sin(p.z * 23.0) * 1.7) * sin(p.z * 37.0 + sin(p.y * 29.0) * 1.3) + 0.5 * sin(p.y * 61.0 + p.x * 53.0 + p.z * 47.0);
}

// car: whose cage, 255 for one that is as new. strain: how badly the metal is stretched here, 0 to 1.
vec3 bent(vec3 p, int car, uvec4 node, vec4 weight, out float strain) {
    strain = 0.0;
    if (car == 255) return p;
    vec3 m[4], mean = vec3(0.0);
    for (int i = 0; i < 4; ++i) { m[i] = metal.moved[car * NODES + int(node[i])].xyz; mean += m[i] * weight[i]; }
    for (int i = 0; i < 4; ++i) strain = max(strain, length(m[i] - mean) * min(1.0, weight[i] * 5.0));
    vec3 q = p + mean;
    if (strain > 0.008) {
        float fold = crease(p) * min(0.030, strain * 0.22);
        q += vec3(fold * 0.35, fold, fold * 0.35);
    }
    strain = clamp((strain - 0.03) * 4.5, 0.0, 1.0);
    return q;
}
